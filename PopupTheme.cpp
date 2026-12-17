#include "PopupTheme.h"
#include "NativePortrait.h"

#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <list>
#include <mutex>

namespace popup {
namespace {

struct LogoTexture {
    int databaseTeamID;
    IDirect3DTexture9* texture;
};

struct AssetTexture {
    char path[MAX_PATH];
    IDirect3DTexture9* texture;
    DWORD retryAfter = 0;
};

std::vector<TeamVisual> g_teams;
struct OverlayTeamCatalog {
    bool attempted = false;
    std::vector<TeamVisual> teams;
};
std::map<std::string, OverlayTeamCatalog*> g_overlayTeams;
// Payload capture and render can run on different threads. Catalogs are
// immutable snapshots: retain old records across F5 so an in-flight payload
// lookup cannot be invalidated by the render thread reloading its theme.
std::list<OverlayTeamCatalog> g_overlayTeamStorage;
std::mutex g_overlayTeamMutex;
std::vector<LogoTexture> g_logos;
std::vector<AssetTexture> g_assets;
IDirect3DDevice9* g_textureDevice = nullptr;
bool g_loadAttempted = false;
char g_loadedTheme[64] = {};
thread_local char g_lastError[512] = {};
char g_themeDirectory[MAX_PATH] = {};

void SetLastError(const char* format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(g_lastError, sizeof(g_lastError), format, arguments);
    va_end(arguments);
    g_lastError[sizeof(g_lastError) - 1] = '\0';
}

typedef HRESULT (WINAPI *D3DXCreateTextureFromFileExAFn)(
    IDirect3DDevice9*, const char*, UINT, UINT, UINT, DWORD,
    D3DFORMAT, D3DPOOL, DWORD, DWORD, D3DCOLOR,
    void*, PALETTEENTRY*, IDirect3DTexture9**);

D3DXCreateTextureFromFileExAFn GetTextureLoader()
{
    static bool attempted = false;
    static D3DXCreateTextureFromFileExAFn function = nullptr;
    if (attempted) return function;
    attempted = true;

    // Games in this series may ship with different legacy D3DX runtimes.
    for (int version = 43; version >= 24 && !function; --version) {
        char moduleName[32];
        std::sprintf(moduleName, "d3dx9_%d.dll", version);
        HMODULE module = GetModuleHandleA(moduleName);
        if (!module) module = LoadLibraryA(moduleName);
        if (module) {
            function = reinterpret_cast<D3DXCreateTextureFromFileExAFn>(
                GetProcAddress(module, "D3DXCreateTextureFromFileExA"));
        }
    }
    return function;
}

void ReleaseTextures()
{
    for (size_t i = 0; i < g_logos.size(); ++i) {
        if (g_logos[i].texture)
            g_logos[i].texture->Release();
    }
    g_logos.clear();
    for (size_t i = 0; i < g_assets.size(); ++i)
        if (g_assets[i].texture) g_assets[i].texture->Release();
    g_assets.clear();
    g_textureDevice = nullptr;
}

std::string GetGameDirectory()
{
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return std::string();
    char* slash = std::strrchr(path, '\\');
    if (slash) *slash = '\0';
    return path;
}

bool ReadFile(const char* path, std::string* output)
{
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file);
    std::fseek(file, 0, SEEK_SET);
    if (size < 0 || size > 4 * 1024 * 1024) {
        std::fclose(file);
        return false;
    }
    output->resize(static_cast<size_t>(size));
    const bool okay = size == 0 ||
        std::fread(&(*output)[0], 1, static_cast<size_t>(size), file) ==
            static_cast<size_t>(size);
    std::fclose(file);
    return okay;
}

size_t SkipWhitespace(const std::string& text, size_t position)
{
    while (position < text.size() &&
           (text[position] == ' ' || text[position] == '\t' ||
            text[position] == '\r' || text[position] == '\n'))
        ++position;
    return position;
}

bool FindValue(const std::string& object, const char* key, size_t* position)
{
    const std::string token = std::string("\"") + key + "\"";
    size_t found = object.find(token);
    if (found == std::string::npos) return false;
    found = object.find(':', found + token.size());
    if (found == std::string::npos) return false;
    *position = SkipWhitespace(object, found + 1);
    return *position < object.size();
}

bool ReadInteger(const std::string& object, const char* key,
                 unsigned long* value)
{
    size_t position = 0;
    if (!FindValue(object, key, &position)) return false;
    char* end = nullptr;
    *value = std::strtoul(object.c_str() + position, &end, 10);
    return end != object.c_str() + position;
}

bool ReadString(const std::string& object, const char* key,
                char* destination, size_t capacity)
{
    if (!destination || !capacity) return false;
    destination[0] = '\0';
    size_t position = 0;
    if (!FindValue(object, key, &position) || object[position] != '"')
        return false;
    ++position;
    size_t output = 0;
    while (position < object.size() && object[position] != '"') {
        char character = object[position++];
        if (character == '\\' && position < object.size()) {
            const char escaped = object[position++];
            if (escaped == 'n') character = '\n';
            else if (escaped == 'r') character = '\r';
            else if (escaped == 't') character = '\t';
            else character = escaped;
        }
        if (output + 1 < capacity) destination[output++] = character;
    }
    destination[output] = '\0';
    return position < object.size();
}

bool ExtractObject(const std::string& text, size_t start,
                   std::string* object, size_t* next)
{
    const size_t opening = text.find('{', start);
    if (opening == std::string::npos) return false;
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    for (size_t i = opening; i < text.size(); ++i) {
        const char c = text[i];
        if (inString) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) {
            *object = text.substr(opening, i - opening + 1);
            *next = i + 1;
            return true;
        }
    }
    return false;
}

D3DCOLOR PackedRgb(unsigned long value, D3DCOLOR fallback)
{
    if (value > 0xFFFFFFul) return fallback;
    return 0xFF000000u | static_cast<D3DCOLOR>(value);
}

bool SafeRelativeAssetPath(const char* path)
{
    if (!path || !*path || *path == '/' || *path == '\\' || std::strchr(path, ':'))
        return false;
    const char* segment = path;
    for (const char* p = path;; ++p) {
        if (*p != '/' && *p != '\\' && *p) continue;
        if (p - segment == 2 && segment[0] == '.' && segment[1] == '.') return false;
        if (!*p) break;
        segment = p + 1;
    }
    return true;
}

bool ParseTeams(const std::string& json, const std::string& themeDirectory,
                std::vector<TeamVisual>& output)
{
    size_t teamsPosition = json.find("\"teams\"");
    if (teamsPosition == std::string::npos) return false;

    size_t position = json.find('{', teamsPosition);
    if (position == std::string::npos) return false;
    ++position;

    while (position < json.size()) {
        size_t teamNumberPosition = json.find("\"TEAMNUM\"", position);
        if (teamNumberPosition == std::string::npos) break;

        const size_t objectStart = json.rfind('{', teamNumberPosition);
        if (objectStart == std::string::npos) break;
        std::string object;
        size_t next = 0;
        if (!ExtractObject(json, objectStart, &object, &next)) break;

        unsigned long teamNumber = 0;
        unsigned long primary = 0;
        unsigned long secondary = 0;
        if (!ReadInteger(object, "TEAMNUM", &teamNumber)) {
            position = next;
            continue;
        }

        TeamVisual team = {};
        team.databaseTeamID = static_cast<int>(teamNumber);
        ReadString(object, "TEAMNAME", team.teamName,
            sizeof(team.teamName));
        ReadString(object, "CITYNAME", team.cityName,
            sizeof(team.cityName));
        ReadString(object, "ABBREV", team.abbreviation,
            sizeof(team.abbreviation));
        ReadString(object, "TEAMABR2", team.shortCode,
            sizeof(team.shortCode));
        char relativeLogo[MAX_PATH] = {};
        ReadString(object, "logo", relativeLogo, sizeof(relativeLogo));
        if (!relativeLogo[0] && team.shortCode[0])
            std::snprintf(relativeLogo, sizeof(relativeLogo), "teams\\%s.png", team.shortCode);
        if (SafeRelativeAssetPath(relativeLogo)) {
            std::string path = themeDirectory + "\\" + relativeLogo;
            for (size_t i = 0; i < path.size(); ++i)
                if (path[i] == '/') path[i] = '\\';
            if (path.size() < MAX_PATH)
                std::strncpy(team.logoPath, path.c_str(), MAX_PATH - 1);
        }
        if (ReadInteger(object, "PRIRGB", &primary))
            team.primaryColor = PackedRgb(primary,
                D3DCOLOR_XRGB(46, 63, 92));
        else
            team.primaryColor = D3DCOLOR_XRGB(46, 63, 92);
        if (ReadInteger(object, "SECRGB", &secondary))
            team.secondaryColor = PackedRgb(secondary,
                D3DCOLOR_XRGB(220, 220, 220));
        else
            team.secondaryColor = D3DCOLOR_XRGB(220, 220, 220);

        output.push_back(team);
        position = next;
    }
    return !output.empty();
}

std::string NormalizeTeamLookup(const char* value)
{
    std::string result;
    if (!value) return result;
    bool pendingSpace = false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(value);
         *p; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            if (!result.empty()) pendingSpace = true;
            continue;
        }
        if (pendingSpace && !result.empty()) result.push_back(' ');
        pendingSpace = false;
        const unsigned char c = *p;
        result.push_back(static_cast<char>(
            c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
    }
    return result;
}

bool LookupEquals(const char* candidate, const std::string& wanted)
{
    return !wanted.empty() && NormalizeTeamLookup(candidate) == wanted;
}

std::string NormalizeTeamCode(const char* value)
{
    std::string result;
    if (value) for (const unsigned char* p =
            reinterpret_cast<const unsigned char*>(value); *p && result.size() < 2; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') continue;
        result.push_back(static_cast<char>(*p >= 'A' && *p <= 'Z' ? *p - 'A' + 'a' : *p));
    }
    return result.size() == 2 ? result : std::string();
}

OverlayTeamCatalog* OverlayCatalog(const char* themeName, const char* directory)
{
    if (!SafeRelativeAssetPath(themeName) || !SafeRelativeAssetPath(directory)) {
        SetLastError("Invalid local overlay team directory.");
        return nullptr;
    }
    const std::string game = GetGameDirectory();
    if (game.empty()) { SetLastError("Could not resolve the game directory."); return nullptr; }
    std::string root = game + "\\assets\\popups\\" + themeName + "\\" + directory;
    for (char& c : root) if (c == '/') c = '\\';
    if (root.size() + sizeof("\\teams.json") > MAX_PATH) {
        SetLastError("Overlay team directory is too long.");
        return nullptr;
    }
    std::string key = root;
    for (char& c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    std::lock_guard<std::mutex> lock(g_overlayTeamMutex);
    auto found = g_overlayTeams.find(key);
    if (found == g_overlayTeams.end()) {
        g_overlayTeamStorage.emplace_back();
        found = g_overlayTeams.emplace(key, &g_overlayTeamStorage.back()).first;
    }
    auto& catalog = *found->second;
    if (!catalog.attempted) {
        catalog.attempted = true;
        std::string json;
        const std::string path = root + "\\teams.json";
        if (!ReadFile(path.c_str(), &json)) {
            SetLastError("Could not read %s", path.c_str());
            return &catalog;
        }
        if (!ParseTeams(json, root, catalog.teams)) {
            SetLastError("No valid team records in %s", path.c_str());
            return &catalog;
        }
        g_lastError[0] = '\0';
    }
    return &catalog;
}

IDirect3DTexture9* OverlayLogoPathTexture(IDirect3DDevice9* device, const char* path)
{
    if (!device || !path || !*path) return nullptr;
    if (device != g_textureDevice) { ReleaseTextures(); g_textureDevice = device; }
    for (const auto& asset : g_assets)
        if (_stricmp(asset.path, path) == 0) return asset.texture;
    AssetTexture asset = {};
    std::strncpy(asset.path, path, MAX_PATH - 1);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        SetLastError("Overlay team logo does not exist: %s", path);
        g_assets.push_back(asset);
        return nullptr;
    }
    const auto loader = GetTextureLoader();
    if (!loader) { SetLastError("No usable D3DX texture loader found."); return nullptr; }
    const HRESULT result = loader(device, path, 0xFFFFFFFFu, 0xFFFFFFFFu,
        1, 0, D3DFMT_UNKNOWN, D3DPOOL_MANAGED, 3, 3, 0, nullptr, nullptr, &asset.texture);
    if (FAILED(result)) {
        asset.texture = nullptr;
        SetLastError("Could not load local team logo: %s", path);
    } else g_lastError[0] = '\0';
    g_assets.push_back(asset);
    return asset.texture;
}

} // namespace

bool Load(const char* themeName)
{
    if (!themeName || !*themeName) {
        SetLastError("Theme name is empty.");
        return false;
    }
    if (g_loadAttempted && std::strcmp(g_loadedTheme, themeName) == 0)
        return !g_teams.empty();

    ReleaseTextures();
    g_teams.clear();
    g_loadAttempted = true;
    std::strncpy(g_loadedTheme, themeName, sizeof(g_loadedTheme) - 1);

    const std::string gameDirectory = GetGameDirectory();
    if (gameDirectory.empty()) {
        SetLastError("Could not resolve the game directory.");
        return false;
    }
    const std::string themeDirectory =
        gameDirectory + "\\assets\\popups\\" + themeName + "\\scoreboard";
    std::strncpy(g_themeDirectory, themeDirectory.c_str(), MAX_PATH - 1);
    const std::string jsonPath = themeDirectory + "\\teams.json";
    std::string json;
    if (!ReadFile(jsonPath.c_str(), &json)) {
        SetLastError("Could not read %s", jsonPath.c_str());
        return false;
    }
    if (!ParseTeams(json, themeDirectory, g_teams)) {
        SetLastError("No valid team records in %s", jsonPath.c_str());
        return false;
    }
    g_lastError[0] = '\0';
    return true;
}

bool Reload(const char* themeName)
{
    {
        std::lock_guard<std::mutex> lock(g_overlayTeamMutex);
        g_overlayTeams.clear();
    }
    ReleaseTextures();
    g_teams.clear();
    g_loadAttempted = false;
    g_loadedTheme[0] = '\0';
    return Load(themeName);
}

const TeamVisual* FindTeam(int databaseTeamID)
{
    for (size_t i = 0; i < g_teams.size(); ++i)
        if (g_teams[i].databaseTeamID == databaseTeamID)
            return &g_teams[i];
    return nullptr;
}

const TeamVisual* FindTeamByShortCode(const char* shortCode)
{
    if (!shortCode || !*shortCode) return nullptr;
    char wanted[3] = {};
    int wantedLength = 0;
    for (const unsigned char* p =
             reinterpret_cast<const unsigned char*>(shortCode);
         *p && wantedLength < 2; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') continue;
        wanted[wantedLength++] = static_cast<char>(
            *p >= 'A' && *p <= 'Z' ? *p - 'A' + 'a' : *p);
    }
    if (wantedLength != 2) return nullptr;

    for (const TeamVisual& team : g_teams) {
        char candidate[3] = {};
        int candidateLength = 0;
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(
                 team.shortCode); *p && candidateLength < 2; ++p) {
            if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') continue;
            candidate[candidateLength++] = static_cast<char>(
                *p >= 'A' && *p <= 'Z' ? *p - 'A' + 'a' : *p);
        }
        if (candidateLength == 2 && candidate[0] == wanted[0] &&
            candidate[1] == wanted[1])
            return &team;
    }
    return nullptr;
}

const TeamVisual* FindTeamByName(const char* value)
{
    const std::string wanted = NormalizeTeamLookup(value);
    if (wanted.empty()) return nullptr;

    // Codes are intended to be unique, so prefer those first.
    for (const TeamVisual& team : g_teams) {
        if (LookupEquals(team.abbreviation, wanted) ||
            LookupEquals(team.shortCode, wanted))
            return &team;
    }

    const TeamVisual* match = nullptr;
    for (const TeamVisual& team : g_teams) {
        char fullName[160] = {};
        std::snprintf(fullName, sizeof(fullName), "%s %s",
            team.cityName, team.teamName);
        const bool matches = LookupEquals(team.cityName, wanted) ||
            LookupEquals(team.teamName, wanted) ||
            LookupEquals(fullName, wanted);
        if (!matches) continue;
        if (match && match->databaseTeamID != team.databaseTeamID)
            return nullptr; // e.g. an ambiguous city such as Los Angeles.
        match = &team;
    }
    return match;
}

bool LoadOverlayTeams(const char* themeName, const char* overlayDirectory)
{
    const auto* catalog = OverlayCatalog(themeName, overlayDirectory);
    return catalog && !catalog->teams.empty();
}

const TeamVisual* FindOverlayTeam(const char* themeName,
    const char* overlayDirectory, int databaseTeamID)
{
    const auto* catalog = OverlayCatalog(themeName, overlayDirectory);
    if (catalog) for (const auto& team : catalog->teams)
        if (team.databaseTeamID == databaseTeamID) return &team;
    return nullptr;
}

const TeamVisual* FindOverlayTeamByShortCode(const char* themeName,
    const char* overlayDirectory, const char* shortCode)
{
    const auto* catalog = OverlayCatalog(themeName, overlayDirectory);
    const std::string wanted = NormalizeTeamCode(shortCode);
    if (wanted.empty() || !catalog) return nullptr;
    for (const auto& team : catalog->teams)
        if (NormalizeTeamCode(team.shortCode) == wanted) return &team;
    return nullptr;
}

const TeamVisual* FindOverlayTeamByName(const char* themeName,
    const char* overlayDirectory, const char* value)
{
    const auto* catalog = OverlayCatalog(themeName, overlayDirectory);
    const std::string wanted = NormalizeTeamLookup(value);
    if (wanted.empty() || !catalog) return nullptr;
    for (const auto& team : catalog->teams)
        if (LookupEquals(team.abbreviation, wanted) || LookupEquals(team.shortCode, wanted))
            return &team;
    const TeamVisual* match = nullptr;
    for (const auto& team : catalog->teams) {
        char full[160] = {};
        std::snprintf(full, sizeof(full), "%s %s", team.cityName, team.teamName);
        if (!LookupEquals(team.cityName, wanted) && !LookupEquals(team.teamName, wanted) &&
            !LookupEquals(full, wanted)) continue;
        if (match && match->databaseTeamID != team.databaseTeamID) return nullptr;
        match = &team;
    }
    return match;
}

IDirect3DTexture9* GetOverlayLogoTexture(IDirect3DDevice9* device,
    const char* themeName, const char* overlayDirectory, int databaseTeamID)
{
    const auto* team = FindOverlayTeam(themeName, overlayDirectory, databaseTeamID);
    return team ? OverlayLogoPathTexture(device, team->logoPath) : nullptr;
}

IDirect3DTexture9* GetLogoTexture(
    IDirect3DDevice9* device, int databaseTeamID)
{
    if (!device) return nullptr;
    if (device != g_textureDevice) {
        ReleaseTextures();
        g_textureDevice = device;
    }
    for (size_t i = 0; i < g_logos.size(); ++i)
        if (g_logos[i].databaseTeamID == databaseTeamID)
            return g_logos[i].texture;

    const TeamVisual* team = FindTeam(databaseTeamID);
    if (!team) {
        SetLastError("No teams.json entry for databaseTeamID=%d.",
            databaseTeamID);
        return nullptr;
    }
    if (!team->logoPath[0]) {
        SetLastError("Team %d has no logo path.", databaseTeamID);
        return nullptr;
    }
    if (GetFileAttributesA(team->logoPath) == INVALID_FILE_ATTRIBUTES) {
        SetLastError("Logo file does not exist: %s", team->logoPath);
        LogoTexture missing = { databaseTeamID, nullptr };
        g_logos.push_back(missing);
        return nullptr;
    }
    const D3DXCreateTextureFromFileExAFn loadTexture = GetTextureLoader();
    if (!loadTexture) {
        SetLastError("No usable d3dx9_24.dll through d3dx9_43.dll found.");
        return nullptr;
    }

    IDirect3DTexture9* texture = nullptr;
    const HRESULT result = loadTexture(
        device, team->logoPath, 0xFFFFFFFFu, 0xFFFFFFFFu,
        1, 0, D3DFMT_UNKNOWN, D3DPOOL_MANAGED,
        0x00000003u, 0x00000003u, 0, nullptr, nullptr, &texture);
    LogoTexture cached = { databaseTeamID,
        SUCCEEDED(result) ? texture : nullptr };
    g_logos.push_back(cached);
    if (FAILED(result))
        SetLastError("D3DX failed to load %s (HRESULT=%08X).",
            team->logoPath, static_cast<unsigned int>(result));
    else
        g_lastError[0] = '\0';
    return cached.texture;
}

IDirect3DTexture9* GetThemeTexture(
    IDirect3DDevice9* device, const char* relativePath)
{
    if (!device || !relativePath || !*relativePath) return nullptr;
    if (device != g_textureDevice) {
        ReleaseTextures();
        g_textureDevice = device;
    }
    char fullPath[MAX_PATH] = {};
    std::snprintf(fullPath, sizeof(fullPath), "%s\\%s",
        g_themeDirectory, relativePath);
    for (char* p = fullPath; *p; ++p)
        if (*p == '/') *p = '\\';
    for (size_t i = 0; i < g_assets.size(); ++i)
        if (_stricmp(g_assets[i].path, fullPath) == 0)
            return g_assets[i].texture;

    AssetTexture asset = {};
    std::strncpy(asset.path, fullPath, MAX_PATH - 1);
    if (GetFileAttributesA(fullPath) == INVALID_FILE_ATTRIBUTES) {
        SetLastError("Theme image does not exist: %s", fullPath);
        g_assets.push_back(asset);
        return nullptr;
    }
    const D3DXCreateTextureFromFileExAFn loadTexture = GetTextureLoader();
    if (!loadTexture) return nullptr;
    HRESULT result = loadTexture(device, fullPath,
        0xFFFFFFFFu, 0xFFFFFFFFu, 1, 0, D3DFMT_UNKNOWN,
        D3DPOOL_MANAGED, 0x00000003u, 0x00000003u,
        0, nullptr, nullptr, &asset.texture);
    if (FAILED(result)) {
        asset.texture = nullptr;
        SetLastError("D3DX failed to load %s (HRESULT=%08X).",
            fullPath, static_cast<unsigned int>(result));
    }
    g_assets.push_back(asset);
    return asset.texture;
}

IDirect3DTexture9* GetOverlayTexture(IDirect3DDevice9* device,
    const char* themeName, const char* overlayDirectory,
    const char* relativePath)
{
    if (!device || !themeName || !*themeName || !overlayDirectory ||
        !*overlayDirectory || !relativePath || !*relativePath) return nullptr;
    if (device != g_textureDevice) {
        ReleaseTextures();
        g_textureDevice = device;
    }
    const std::string path = GetGameDirectory() + "\\assets\\popups\\" + themeName +
        "\\" + overlayDirectory + "\\" + relativePath;
    char fullPath[MAX_PATH] = {};
    std::strncpy(fullPath, path.c_str(), MAX_PATH - 1);
    for (char* p = fullPath; *p; ++p) if (*p == '/') *p = '\\';
    for (size_t i = 0; i < g_assets.size(); ++i)
        if (_stricmp(g_assets[i].path, fullPath) == 0) {
            if (g_assets[i].texture ||
                static_cast<LONG>(GetTickCount() - g_assets[i].retryAfter) < 0)
                return g_assets[i].texture;
            g_assets.erase(g_assets.begin() + i); // Retry a missing/failed image.
            break;
        }

    AssetTexture asset = {};
    std::strncpy(asset.path, fullPath, MAX_PATH - 1);
    if (GetFileAttributesA(fullPath) == INVALID_FILE_ATTRIBUTES) {
        SetLastError("Overlay image does not exist: %s", fullPath);
        asset.retryAfter = GetTickCount() + 2000;
        g_assets.push_back(asset);
        return nullptr;
    }
    const D3DXCreateTextureFromFileExAFn loadTexture = GetTextureLoader();
    if (!loadTexture) {
        SetLastError("No usable D3DX texture loader found for %s", fullPath);
        asset.retryAfter = GetTickCount() + 2000;
        g_assets.push_back(asset);
        return nullptr;
    }
    const HRESULT result = loadTexture(device, fullPath,
        0xFFFFFFFFu, 0xFFFFFFFFu, 1, 0, D3DFMT_UNKNOWN,
        D3DPOOL_MANAGED, 0x00000003u, 0x00000003u,
        0, nullptr, nullptr, &asset.texture);
    if (FAILED(result)) {
        asset.texture = nullptr;
        asset.retryAfter = GetTickCount() + 2000;
        SetLastError("D3DX failed to load %s (HRESULT=%08X).",
            fullPath, static_cast<unsigned int>(result));
    }
    g_assets.push_back(asset);
    return asset.texture;
}

IDirect3DTexture9* GetNativePortraitTexture(IDirect3DDevice9* device, const char* package)
{
    if (!device || !nativeportrait::safePackage(package)) return nullptr;
    if (device != g_textureDevice) {
        ReleaseTextures();
        g_textureDevice = device;
    }
    char cacheKey[MAX_PATH] = {};
    if (sprintf_s(cacheKey, "native-portrait:%s", package) < 0) return nullptr;
    for (size_t i = 0; i < g_assets.size(); ++i) {
        if (_stricmp(g_assets[i].path, cacheKey) != 0) continue;
        if (g_assets[i].texture ||
            static_cast<LONG>(GetTickCount() - g_assets[i].retryAfter) < 0)
            return g_assets[i].texture;
        g_assets.erase(g_assets.begin() + i);
        break;
    }
    AssetTexture asset = {};
    strcpy_s(asset.path, cacheKey);
    nativeportrait::Bytes pixels;
    if (nativeportrait::render(GetGameDirectory(), package, pixels) &&
        SUCCEEDED(device->CreateTexture(128, 128, 1, 0, D3DFMT_A8R8G8B8,
            D3DPOOL_MANAGED, &asset.texture, nullptr))) {
        D3DLOCKED_RECT locked = {};
        if (SUCCEEDED(asset.texture->LockRect(0, &locked, nullptr, 0))) {
            for (int y = 0; y < 128; ++y)
                std::memcpy(static_cast<unsigned char*>(locked.pBits) + y * locked.Pitch,
                    pixels.data() + y * 128 * 4, 128 * 4);
            asset.texture->UnlockRect(0);
        } else {
            asset.texture->Release();
            asset.texture = nullptr;
        }
    }
    if (!asset.texture) asset.retryAfter = GetTickCount() + 10000;
    g_assets.push_back(asset);
    return asset.texture;
}

const char* GetLastError()
{
    return g_lastError;
}

void Shutdown()
{
    {
        std::lock_guard<std::mutex> lock(g_overlayTeamMutex);
        g_overlayTeams.clear();
        g_overlayTeamStorage.clear();
    }
    ReleaseTextures();
    g_teams.clear();
    g_loadAttempted = false;
    g_loadedTheme[0] = '\0';
    g_lastError[0] = '\0';
    g_themeDirectory[0] = '\0';
}

} // namespace popup
