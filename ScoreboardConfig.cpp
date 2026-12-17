#include "ScoreboardConfig.h"

#include <Windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace scoreboardconfig {
namespace {

Config g_config = {};
Config g_violationConfig = {};
Config g_playCallConfig = {};
Config g_introConfig = {};
Config g_starting5Config = {};
Config g_starting5BothConfig = {};
Config g_outroConfig = {};
Config g_lineupsConfig = {};
Config g_playerFoulConfig = {};
Config g_statConfig = {};
PlayoffTextConfig g_playoffText = {};
bool g_loaded = false;
bool g_violationLoaded = false;
bool g_playCallLoaded = false;
bool g_introLoaded = false;
bool g_starting5Loaded = false;
bool g_starting5BothLoaded = false;
bool g_outroLoaded = false;
bool g_lineupsLoaded = false;
bool g_playerFoulLoaded = false;
bool g_statLoaded = false;
bool g_playerFoulAvailable = false;
bool g_statAvailable = false;
char g_theme[64] = {};
char g_violationTheme[64] = {};
char g_playCallTheme[64] = {};
char g_introTheme[64] = {};
char g_starting5Theme[64] = {};
char g_starting5BothTheme[64] = {};
char g_outroTheme[64] = {};
char g_lineupsTheme[64] = {};
char g_playerFoulTheme[64] = {};
char g_statTheme[64] = {};
char g_statSubtype[64] = {};
int g_statValueCase = 0;
char g_statLayoutName[64] = {};
char g_statLayoutFamilyName[64] = {};
char g_playerFoulLayoutName[64] = {};
char g_lastError[512] = {};

struct StatLayoutCacheEntry {
    std::string path;
    Config playerConfig;
    Config teamConfig;
    bool playerParsed;
    bool teamParsed;
};

struct StatResolutionCacheEntry {
    std::string theme;
    std::string subtype;
    bool playerPayload;
    int valueCase;
    bool available;
    std::string resolvedPath;
};

std::vector<StatLayoutCacheEntry> g_statLayoutCache;
std::vector<StatResolutionCacheEntry> g_statResolutionCache;



void String(const std::string& json, const char* key,
            char* output, size_t capacity, const char* fallback);

void SetPlayoffTextDefaults(PlayoffTextConfig* c)
{
    std::memset(c, 0, sizeof(*c));
    std::strcpy(c->roundPlayoffs, "NBA Playoffs");
    std::strcpy(c->roundECR1, "Eastern Conference First Round");
    std::strcpy(c->roundWCR1, "Western Conference First Round");
    std::strcpy(c->roundECSF, "Eastern Conference Semifinals");
    std::strcpy(c->roundWCSF, "Western Conference Semifinals");
    std::strcpy(c->roundECF, "Eastern Conference Finals");
    std::strcpy(c->roundWCF, "Western Conference Finals");
    std::strcpy(c->roundFinals, "NBA Finals");

    std::strcpy(c->tied00, "Series tied 0-0");
    std::strcpy(c->tied11, "Series tied 1-1");
    std::strcpy(c->tied22, "Series tied 2-2");
    std::strcpy(c->tied33, "Series tied 3-3");

    std::strcpy(c->leadTemplate,
        "{TEAM} leads {LEADER_WINS}-{LOSER_WINS}");
}

void ParsePlayoffText(const std::string& json, PlayoffTextConfig* c)
{
    String(json, "roundPlayoffs", c->roundPlayoffs,
        sizeof(c->roundPlayoffs), c->roundPlayoffs);
    String(json, "roundECR1", c->roundECR1,
        sizeof(c->roundECR1), c->roundECR1);
    String(json, "roundWCR1", c->roundWCR1,
        sizeof(c->roundWCR1), c->roundWCR1);
    String(json, "roundECSF", c->roundECSF,
        sizeof(c->roundECSF), c->roundECSF);
    String(json, "roundWCSF", c->roundWCSF,
        sizeof(c->roundWCSF), c->roundWCSF);
    String(json, "roundECF", c->roundECF,
        sizeof(c->roundECF), c->roundECF);
    String(json, "roundWCF", c->roundWCF,
        sizeof(c->roundWCF), c->roundWCF);
    String(json, "roundFinals", c->roundFinals,
        sizeof(c->roundFinals), c->roundFinals);

    String(json, "seriesTied0-0", c->tied00,
        sizeof(c->tied00), c->tied00);
    String(json, "seriesTied1-1", c->tied11,
        sizeof(c->tied11), c->tied11);
    String(json, "seriesTied2-2", c->tied22,
        sizeof(c->tied22), c->tied22);
    String(json, "seriesTied3-3", c->tied33,
        sizeof(c->tied33), c->tied33);

    String(json, "seriesLeadTemplate", c->leadTemplate,
        sizeof(c->leadTemplate), c->leadTemplate);
}

void SetDefaults(Config* c)
{
    std::memset(c, 0, sizeof(*c));
    c->referenceWidth = 1366;
    c->referenceHeight = 768;
    c->scaleMode = ScaleMode::Uniform;
    c->offsetX = 0.0f;
    c->offsetY = 18.0f;
    c->width = 620.0f;
    c->height = 68.0f;
    c->overlayZ = 10;
    c->backgroundColor = D3DCOLOR_XRGB(15, 18, 24);
    c->backgroundAlpha = 232;
    c->showBackgroundImage = false;
    std::strcpy(c->backgroundImage, "images/background.png");
    c->backgroundImageAlpha = 255;
    c->showAccent = true;
    c->accentHeight = 6.0f;
    c->visibilityMode = VisibilityMode::Always;
    c->showAfterScoreMilliseconds = 5000;
    c->alwaysShowBelowSeconds = 120;
    c->shotClockVisibility = ShotClockVisibility::Always;
    c->shotClockThreshold = 10;
    c->urgentShotClockThreshold = 10;
    c->shotClockPrefix[0] = '\0';
    c->shotClockTwoDigits = false;
    c->shotClockNormalColor = D3DCOLOR_XRGB(255, 210, 64);
    c->shotClockUrgentColor = D3DCOLOR_XRGB(255, 48, 48);
    c->showTeamNames = false;
    c->showAwayLogo = true;
    c->showHomeLogo = true;
    c->teamNameFormat = TeamNameFormat::Abbreviation;
    c->periodFormat = PeriodFormat::Ordinal;
    c->foulMode = IndicatorMode::None;
    c->timeoutMode = IndicatorMode::None;
    c->maximumTeamFouls = 5;
    c->maximumTimeouts = 6;
    c->timeoutCountRemaining = true;
    std::strcpy(c->foulImage, "images/foul.png");
    std::strcpy(c->timeoutImage, "images/timeout.png");
    c->showBonus = false;
    c->bonusThreshold = 5;
    c->doubleBonusThreshold = 0;
    std::strcpy(c->bonusText, "BONUS");
    std::strcpy(c->doubleBonusText, "BONUS+");

    c->awayPanel = { 0, 0, 186, 68 };
    c->homePanel = { 434, 0, 186, 68 };
    c->awayLogo = { 12, 5, 162, 48 };
    c->homeLogo = { 446, 5, 162, 48 };
    c->awayName = { 12, 49, 162, 15 };
    c->homeName = { 446, 49, 162, 15 };
    c->awayScore = { 190, 14, 46, 36 };
    c->homeScore = { 376, 14, 46, 36 };
    c->gameClock = { 248, 7, 124, 30 };
    c->shotClock = { 334, 41, 30, 18 };
    c->period = { 256, 42, 68, 18 };
    c->awayFouls = { 12, 49, 80, 15 };
    c->homeFouls = { 528, 49, 80, 15 };
    c->awayTimeouts = { 94, 49, 80, 15 };
    c->homeTimeouts = { 446, 49, 80, 15 };
    c->awayBonus = { 188, 51, 58, 13 };
    c->homeBonus = { 374, 51, 58, 13 };
    std::strcpy(c->enterAnimation, "slideFade");
    c->enterFromX = -80.0f;
    c->enterFromY = 0.0f;
    c->enterMilliseconds = 250;
    c->holdMilliseconds = 2500;
    std::strcpy(c->exitAnimation, "fade");
    c->exitToX = 0.0f;
    c->exitToY = 0.0f;
    c->exitMilliseconds = 200;
    c->freezeWhilePaused = true;
}

const char* SharedStatLayoutKey(const char* subtypeKey)
{
    if (!subtypeKey || !*subtypeKey)
        return nullptr;

    if (std::strcmp(subtypeKey, "leaders_centers") == 0 ||
        std::strcmp(subtypeKey, "leaders_point_guards") == 0 ||
        std::strcmp(subtypeKey, "leaders_power_forwards") == 0 ||
        std::strcmp(subtypeKey, "leaders_shooting_guards") == 0 ||
        std::strcmp(subtypeKey, "leaders_small_forwards") == 0)
        return "position_leaders";

    if (std::strcmp(subtypeKey, "season_assists") == 0 ||
        std::strcmp(subtypeKey, "season_blocks") == 0 ||
        std::strcmp(subtypeKey, "season_rebounds") == 0 ||
        std::strcmp(subtypeKey, "season_steals") == 0)
        return "season_comparison";

    if (std::strcmp(subtypeKey, "team_makes_quarter") == 0 ||
        std::strcmp(subtypeKey, "team_misses_quarter") == 0 ||
        std::strcmp(subtypeKey, "team_makes_game") == 0 ||
        std::strcmp(subtypeKey, "team_misses_game") == 0)
        return "team_streak";

    return nullptr;
}

void CopyFileName(const std::string& path, char* output, size_t capacity)
{
    if (!output || capacity == 0) return;
    output[0] = '\0';
    const size_t slash = path.find_last_of("\\/");
    const char* name = slash == std::string::npos ?
        path.c_str() : path.c_str() + slash + 1;
    std::strncpy(output, name, capacity - 1);
    output[capacity - 1] = '\0';
}

std::string GameDirectory()
{
    char path[MAX_PATH] = {};
    DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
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
    long size = std::ftell(file);
    std::fseek(file, 0, SEEK_SET);
    if (size < 0 || size > 1024 * 1024) {
        std::fclose(file);
        return false;
    }
    output->resize(static_cast<size_t>(size));
    bool okay = size == 0 ||
        std::fread(&(*output)[0], 1, static_cast<size_t>(size), file) ==
            static_cast<size_t>(size);
    std::fclose(file);
    return okay;
}

size_t ValuePosition(const std::string& json, const char* key)
{
    if (!key || !*key) return std::string::npos;
    const size_t keyLength = std::strlen(key);
    int objectDepth = 0;
    int arrayDepth = 0;

    for (size_t i = 0; i < json.size(); ++i) {
        const char ch = json[i];
        if (ch == '{') {
            ++objectDepth;
            continue;
        }
        if (ch == '}') {
            if (objectDepth > 0) --objectDepth;
            continue;
        }
        if (ch == '[') {
            ++arrayDepth;
            continue;
        }
        if (ch == ']') {
            if (arrayDepth > 0) --arrayDepth;
            continue;
        }
        if (ch != '"') continue;

        const size_t stringStart = ++i;
        bool escaped = false;
        while (i < json.size()) {
            const char stringChar = json[i];
            if (escaped) escaped = false;
            else if (stringChar == '\\') escaped = true;
            else if (stringChar == '"') break;
            ++i;
        }
        if (i >= json.size()) return std::string::npos;

        const size_t stringLength = i - stringStart;
        if (objectDepth != 1 || arrayDepth != 0 ||
            stringLength != keyLength ||
            json.compare(stringStart, keyLength, key) != 0)
            continue;

        size_t colon = i + 1;
        while (colon < json.size() &&
            (json[colon] == ' ' || json[colon] == '\t' ||
             json[colon] == '\r' || json[colon] == '\n'))
            ++colon;
        if (colon >= json.size() || json[colon] != ':') continue;

        size_t value = colon + 1;
        while (value < json.size() &&
            (json[value] == ' ' || json[value] == '\t' ||
             json[value] == '\r' || json[value] == '\n'))
            ++value;
        return value;
    }

    return std::string::npos;
}

long Integer(const std::string& json, const char* key, long fallback)
{
    size_t p = ValuePosition(json, key);
    if (p == std::string::npos) return fallback;
    char* end = nullptr;
    long value = std::strtol(json.c_str() + p, &end, 10);
    return end == json.c_str() + p ? fallback : value;
}

float Number(const std::string& json, const char* key, float fallback)
{
    size_t p = ValuePosition(json, key);
    if (p == std::string::npos) return fallback;
    char* end = nullptr;
    double value = std::strtod(json.c_str() + p, &end);
    return end == json.c_str() + p ? fallback : static_cast<float>(value);
}

bool Boolean(const std::string& json, const char* key, bool fallback)
{
    size_t p = ValuePosition(json, key);
    if (p == std::string::npos) return fallback;
    if (json.compare(p, 4, "true") == 0) return true;
    if (json.compare(p, 5, "false") == 0) return false;
    return fallback;
}

void String(const std::string& json, const char* key,
            char* output, size_t capacity, const char* fallback)
{
    std::strncpy(output, fallback ? fallback : "", capacity - 1);
    output[capacity - 1] = '\0';
    size_t p = ValuePosition(json, key);
    if (p == std::string::npos || p >= json.size() || json[p] != '"')
        return;
    ++p;
    size_t length = 0;
    while (p < json.size() && json[p] != '"') {
        char ch = json[p++];
        if (ch == '\\' && p < json.size()) ch = json[p++];
        if (length + 1 < capacity) output[length++] = ch;
    }
    output[length] = '\0';
}

std::string StringValue(const std::string& json, const char* key,
                        const char* fallback)
{
    char value[128] = {};
    String(json, key, value, sizeof(value), fallback);
    return value;
}

D3DCOLOR Color(const std::string& json, const char* key, D3DCOLOR fallback)
{
    long value = Integer(json, key, -1);
    if (value < 0 || value > 0xFFFFFF) return fallback;
    return 0xFF000000u | static_cast<D3DCOLOR>(value);
}

Rect ReadRect(const std::string& json, const char* name, const Rect& fallback)
{
    std::string prefix(name);
    Rect r = fallback;
    r.x = Number(json, (prefix + "X").c_str(), r.x);
    r.y = Number(json, (prefix + "Y").c_str(), r.y);
    r.width = Number(json, (prefix + "Width").c_str(), r.width);
    r.height = Number(json, (prefix + "Height").c_str(), r.height);
    return r;
}

IndicatorMode Indicator(const std::string& value)
{
    if (value == "number") return IndicatorMode::Number;
    if (value == "text") return IndicatorMode::Text;
    if (value == "dots") return IndicatorMode::Dots;
    if (value == "bars") return IndicatorMode::Bars;
    if (value == "images") return IndicatorMode::Images;
    return IndicatorMode::None;
}

size_t MatchingDelimiter(const std::string& text, size_t start,
                         char open, char close)
{
    int depth = 0;
    bool quoted = false;
    for (size_t i = start; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '"' && (i == 0 || text[i - 1] != '\\')) quoted = !quoted;
        if (quoted) continue;
        if (ch == open) ++depth;
        else if (ch == close && --depth == 0) return i;
    }
    return std::string::npos;
}

std::string ObjectValue(const std::string& json, const char* key)
{
    size_t p = ValuePosition(json, key);
    if (p == std::string::npos || p >= json.size() || json[p] != '{')
        return std::string();
    size_t end = MatchingDelimiter(json, p, '{', '}');
    return end == std::string::npos ? std::string() :
        json.substr(p, end - p + 1);
}

void ParseElements(const std::string& json, Config* c)
{
    c->elementCount = 0;
    size_t p = ValuePosition(json, "elements");
    if (p == std::string::npos || p >= json.size() || json[p] != '[') return;
    const size_t arrayEnd = MatchingDelimiter(json, p, '[', ']');
    if (arrayEnd == std::string::npos) return;
    ++p;
    while (p < arrayEnd && c->elementCount < MAX_ELEMENTS) {
        p = json.find('{', p);
        if (p == std::string::npos || p >= arrayEnd) break;
        const size_t end = MatchingDelimiter(json, p, '{', '}');
        if (end == std::string::npos || end > arrayEnd) break;
        const std::string object = json.substr(p, end - p + 1);
        Element& e = c->elements[c->elementCount];
        std::memset(&e, 0, sizeof(e));
        String(object, "id", e.id, sizeof(e.id), "element");
        const std::string type = StringValue(object, "type", "rectangle");
        e.type = type == "image" ? ElementType::Image :
            type == "text" ? ElementType::Text :
            type == "indicator" ? ElementType::Indicator :
            ElementType::Rectangle;
        String(object, "binding", e.binding, sizeof(e.binding), "");
        String(object, "text", e.text, sizeof(e.text), "");
        String(object, "template", e.textTemplate,
            sizeof(e.textTemplate), "");
        String(object, "image", e.image, sizeof(e.image), "");
        String(object, "font", e.font, sizeof(e.font), "");
        e.rect.x = Number(object, "x", 0.0f);
        e.rect.y = Number(object, "y", 0.0f);
        e.rect.width = Number(object, "width", 100.0f);
        e.rect.height = Number(object, "height", 30.0f);
        e.z = Integer(object, "z", c->elementCount);
        e.visible = Boolean(object, "visible", true);
        e.locked = Boolean(object, "locked", false);
        const std::string imageFit = StringValue(object, "imageFit",
            std::strcmp(e.id, "backgroundImage") == 0 ? "stretch" : "contain");
        e.imageFit = imageFit == "stretch" ? ImageFit::Stretch : ImageFit::Contain;
        e.tintEnabled = Boolean(object, "tintEnabled", false);
        String(object, "tintBinding", e.tintBinding,
            sizeof(e.tintBinding), "");
        e.tintColor = Color(object, "tintColor",
            D3DCOLOR_XRGB(255, 255, 255));
        const std::string alignment = StringValue(object, "alignment", "center");
        e.alignment = alignment == "left" ? TextAlignment::Left :
            alignment == "right" ? TextAlignment::Right : TextAlignment::Center;
        const std::string overflow = StringValue(object, "overflow", "overflow");
        e.overflow = overflow == "fit" ? TextOverflow::Fit :
            overflow == "fitWidth" ? TextOverflow::FitWidth :
            TextOverflow::Overflow;
        const std::string textTransform = StringValue(object,
            "textTransform", "none");
        e.textTransform = textTransform == "uppercase" ? TextTransform::Uppercase :
            textTransform == "lowercase" ? TextTransform::Lowercase :
            textTransform == "capitalize" ? TextTransform::Capitalize :
            textTransform == "smallCaps" ? TextTransform::SmallCaps :
            TextTransform::None;
        e.smallCapsScale = Number(object, "smallCapsScale", 0.82f);
        if (e.smallCapsScale <= 0.0f) e.smallCapsScale = 0.82f;
        if (e.smallCapsScale > 1.0f) e.smallCapsScale = 1.0f;
        e.fontHeight = Number(object, "fontHeight", 0.0f);
        e.fontVerticalScale = Number(object, "fontVerticalScale", 1.0f);
        if (e.fontVerticalScale < 0.25f) e.fontVerticalScale = 0.25f;
        if (e.fontVerticalScale > 4.0f) e.fontVerticalScale = 4.0f;
        e.textColor = Color(object, "textColor", D3DCOLOR_XRGB(255, 255, 255));
        const std::string stroke = ObjectValue(object, "stroke");
        e.strokeEnabled = Boolean(stroke, "enabled", false);
        e.strokeColor = Color(stroke, "color", D3DCOLOR_XRGB(0, 0, 0));
        e.strokeWidth = Number(stroke, "width", 1.0f);
        if (e.strokeWidth < 0.0f) e.strokeWidth = 0.0f;
        if (e.strokeWidth > 8.0f) e.strokeWidth = 8.0f;
        const std::string shadow = ObjectValue(object, "shadow");
        e.shadowEnabled = Boolean(shadow, "enabled", false);
        e.shadowColor = Color(shadow, "color", D3DCOLOR_XRGB(0, 0, 0));
        e.shadowAlpha = Integer(shadow, "alpha", 180);
        if (e.shadowAlpha < 0) e.shadowAlpha = 0;
        if (e.shadowAlpha > 255) e.shadowAlpha = 255;
        e.shadowOffsetX = Number(shadow, "offsetX", 2.0f);
        e.shadowOffsetY = Number(shadow, "offsetY", 2.0f);
        e.opacity = Integer(object, "opacity", 255);

        const std::string fill = ObjectValue(object, "fill");
        e.fillType = StringValue(fill, "type", "solid") == "linearGradient" ?
            FillType::LinearGradient : FillType::Solid;
        String(fill, "binding", e.fillBinding, sizeof(e.fillBinding), "");
        e.fillColor = Color(fill, "color", D3DCOLOR_XRGB(255, 255, 255));
        e.gradientStartColor = Color(fill, "startColor", e.fillColor);
        e.gradientEndColor = Color(fill, "endColor", D3DCOLOR_XRGB(0, 0, 0));
        String(fill, "startBinding", e.gradientStartBinding,
            sizeof(e.gradientStartBinding), "");
        String(fill, "endBinding", e.gradientEndBinding,
            sizeof(e.gradientEndBinding), "");
        e.gradientHorizontal =
            StringValue(fill, "direction", "vertical") == "horizontal";
        ++c->elementCount;
        p = end + 1;
    }
}

void Parse(const std::string& json, Config* c)
{
    c->starting5Both = StringValue(json, "displayMode", "sequential") == "both";
    c->referenceWidth = Integer(json, "referenceWidth", c->referenceWidth);
    c->referenceHeight = Integer(json, "referenceHeight", c->referenceHeight);
    std::string scale = StringValue(json, "scaleMode", "uniform");
    c->scaleMode = scale == "fixed" ? ScaleMode::Fixed :
        scale == "positionOnly" ? ScaleMode::PositionOnly : ScaleMode::Uniform;
    c->offsetX = Number(json, "offsetX", c->offsetX);
    c->offsetY = Number(json, "offsetY", c->offsetY);
    c->width = Number(json, "scoreboardWidth", c->width);
    c->height = Number(json, "scoreboardHeight", c->height);
    c->overlayZ = Integer(json, "overlayZ", c->overlayZ);
    c->backgroundColor = Color(json,
        "backgroundColor", c->backgroundColor);
    c->backgroundAlpha = Integer(json,
        "backgroundAlpha", c->backgroundAlpha);
    c->showBackgroundImage = Boolean(json,
        "showBackgroundImage", c->showBackgroundImage);
    String(json, "backgroundImage", c->backgroundImage,
        sizeof(c->backgroundImage), "images/background.png");
    c->backgroundImageAlpha = Integer(json,
        "backgroundImageAlpha", c->backgroundImageAlpha);
    c->showAccent = Boolean(json, "showAccent", c->showAccent);
    c->accentHeight = Number(json, "accentHeight", c->accentHeight);

    std::string visibility = StringValue(json, "visibilityMode", "always");
    c->visibilityMode = visibility == "afterScore" ? VisibilityMode::AfterScore :
        visibility == "lateGameOnly" ? VisibilityMode::LateGameOnly :
        visibility == "afterScoreAndLateGame" ? VisibilityMode::AfterScoreAndLateGame :
        VisibilityMode::Always;
    c->showAfterScoreMilliseconds = Integer(json,
        "showAfterScoreMilliseconds", c->showAfterScoreMilliseconds);
    c->alwaysShowBelowSeconds = Integer(json,
        "alwaysShowBelowSeconds", c->alwaysShowBelowSeconds);

    std::string shot = StringValue(json, "shotClockVisibility", "always");
    c->shotClockVisibility = shot == "underThreshold" ?
        ShotClockVisibility::UnderThreshold : shot == "never" ?
        ShotClockVisibility::Never : ShotClockVisibility::Always;
    c->shotClockThreshold = Integer(json,
        "shotClockThreshold", c->shotClockThreshold);
    c->urgentShotClockThreshold = Integer(json,
        "urgentShotClockThreshold", c->urgentShotClockThreshold);
    String(json, "shotClockPrefix", c->shotClockPrefix,
        sizeof(c->shotClockPrefix), "");
    c->shotClockTwoDigits = Boolean(json,
        "shotClockTwoDigits", c->shotClockTwoDigits);
    c->shotClockNormalColor = Color(json,
        "shotClockNormalColor", c->shotClockNormalColor);
    c->shotClockUrgentColor = Color(json,
        "shotClockUrgentColor", c->shotClockUrgentColor);

    c->showTeamNames = Boolean(json, "showTeamNames", c->showTeamNames);
    c->showAwayLogo = Boolean(json, "showAwayLogo", c->showAwayLogo);
    c->showHomeLogo = Boolean(json, "showHomeLogo", c->showHomeLogo);
    std::string team = StringValue(json, "teamNameFormat", "abbreviation");
    c->teamNameFormat = team == "city" ? TeamNameFormat::City :
        team == "nickname" ? TeamNameFormat::Nickname :
        team == "fullName" ? TeamNameFormat::FullName :
        team == "shortCode" ? TeamNameFormat::ShortCode :
        TeamNameFormat::Abbreviation;
    std::string period = StringValue(json, "periodFormat", "ordinal");
    c->periodFormat = period == "number" ? PeriodFormat::Number :
        period == "ordinalQuarter" ? PeriodFormat::OrdinalQuarter :
        period == "shortQuarter" ? PeriodFormat::ShortQuarter :
        period == "longQuarter" ? PeriodFormat::LongQuarter :
        PeriodFormat::Ordinal;

    c->foulMode = Indicator(StringValue(json, "foulMode", "none"));
    c->timeoutMode = Indicator(StringValue(json, "timeoutMode", "none"));
    c->maximumTeamFouls = Integer(json,
        "maximumTeamFouls", c->maximumTeamFouls);
    c->maximumTimeouts = Integer(json,
        "maximumTimeouts", c->maximumTimeouts);
    c->timeoutCountRemaining = StringValue(json,
        "timeoutCountMode", "remaining") != "used";
    String(json, "foulImage", c->foulImage,
        sizeof(c->foulImage), "images/foul.png");
    String(json, "timeoutImage", c->timeoutImage,
        sizeof(c->timeoutImage), "images/timeout.png");

    c->showBonus = Boolean(json, "showBonus", c->showBonus);
    c->bonusThreshold = Integer(json, "bonusThreshold", c->bonusThreshold);
    c->doubleBonusThreshold = Integer(json,
        "doubleBonusThreshold", c->doubleBonusThreshold);
    String(json, "bonusText", c->bonusText,
        sizeof(c->bonusText), "BONUS");
    String(json, "doubleBonusText", c->doubleBonusText,
        sizeof(c->doubleBonusText), "BONUS+");

#define READ_RECT(field) c->field = ReadRect(json, #field, c->field)
    READ_RECT(awayPanel); READ_RECT(homePanel);
    READ_RECT(awayLogo); READ_RECT(homeLogo);
    READ_RECT(awayName); READ_RECT(homeName);
    READ_RECT(awayScore); READ_RECT(homeScore);
    READ_RECT(gameClock); READ_RECT(shotClock); READ_RECT(period);
    READ_RECT(awayFouls); READ_RECT(homeFouls);
    READ_RECT(awayTimeouts); READ_RECT(homeTimeouts);
    READ_RECT(awayBonus); READ_RECT(homeBonus);
#undef READ_RECT
    ParseElements(json, c);

    const std::string animation = ObjectValue(json, "animation");
    const std::string enter = ObjectValue(animation, "enter");
    const std::string exit = ObjectValue(animation, "exit");
    String(enter, "type", c->enterAnimation,
        sizeof(c->enterAnimation), "slideFade");
    c->enterFromX = Number(enter, "fromX", c->enterFromX);
    c->enterFromY = Number(enter, "fromY", c->enterFromY);
    c->enterMilliseconds = Integer(enter, "duration", c->enterMilliseconds);
    c->holdMilliseconds = Integer(animation,
        "holdMilliseconds", c->holdMilliseconds);
    String(exit, "type", c->exitAnimation,
        sizeof(c->exitAnimation), "fade");
    c->exitToX = Number(exit, "toX", c->exitToX);
    c->exitToY = Number(exit, "toY", c->exitToY);
    c->exitMilliseconds = Integer(exit, "duration", c->exitMilliseconds);
    c->freezeWhilePaused = Boolean(animation,
        "freezeWhilePaused", c->freezeWhilePaused);
}


StatLayoutCacheEntry* FindStatLayoutCache(const std::string& path)
{
    for (size_t i = 0; i < g_statLayoutCache.size(); ++i)
        if (_stricmp(g_statLayoutCache[i].path.c_str(), path.c_str()) == 0)
            return &g_statLayoutCache[i];
    return nullptr;
}

bool GetCachedStatConfig(const std::string& path, bool playerPayload, Config* output)
{
    StatLayoutCacheEntry* entry = FindStatLayoutCache(path);
    if (!entry) return false;

    const bool parsed = playerPayload ? entry->playerParsed : entry->teamParsed;
    if (!parsed) return false;

    *output = playerPayload ? entry->playerConfig : entry->teamConfig;
    return true;
}

void StoreCachedStatConfig(const std::string& path, bool playerPayload,
                           const Config& config)
{
    StatLayoutCacheEntry* entry = FindStatLayoutCache(path);
    if (!entry) {
        StatLayoutCacheEntry fresh = {};
        fresh.path = path;
        fresh.playerParsed = false;
        fresh.teamParsed = false;
        g_statLayoutCache.push_back(fresh);
        entry = &g_statLayoutCache.back();
    }

    if (playerPayload) {
        entry->playerConfig = config;
        entry->playerParsed = true;
    } else {
        entry->teamConfig = config;
        entry->teamParsed = true;
    }
}

StatResolutionCacheEntry* FindStatResolution(
    const char* themeName, const char* subtypeKey,
    bool playerPayload, int valueCase)
{
    for (size_t i = 0; i < g_statResolutionCache.size(); ++i) {
        StatResolutionCacheEntry& entry = g_statResolutionCache[i];
        if (entry.playerPayload == playerPayload &&
            entry.valueCase == valueCase &&
            _stricmp(entry.theme.c_str(), themeName) == 0 &&
            _stricmp(entry.subtype.c_str(), subtypeKey) == 0)
            return &entry;
    }
    return nullptr;
}

void StoreStatResolution(const char* themeName, const char* subtypeKey,
                         bool playerPayload, int valueCase,
                         bool available, const std::string& resolvedPath)
{
    StatResolutionCacheEntry entry;
    entry.theme = themeName ? themeName : "";
    entry.subtype = subtypeKey ? subtypeKey : "";
    entry.playerPayload = playerPayload;
    entry.valueCase = valueCase;
    entry.available = available;
    entry.resolvedPath = resolvedPath;
    g_statResolutionCache.push_back(entry);
}

void ClearStatCachesForTheme(const char* themeName)
{
    if (!themeName || !*themeName) {
        g_statLayoutCache.clear();
        g_statResolutionCache.clear();
        return;
    }

    const std::string needle = std::string("\\assets\\popups\\") +
        themeName + "\\stats\\";

    for (size_t i = 0; i < g_statLayoutCache.size();) {
        if (g_statLayoutCache[i].path.find(needle) != std::string::npos)
            g_statLayoutCache.erase(g_statLayoutCache.begin() + i);
        else
            ++i;
    }

    for (size_t i = 0; i < g_statResolutionCache.size();) {
        if (_stricmp(g_statResolutionCache[i].theme.c_str(), themeName) == 0)
            g_statResolutionCache.erase(g_statResolutionCache.begin() + i);
        else
            ++i;
    }
}

} // namespace

const PlayoffTextConfig& GetPlayoffText() { return g_playoffText; }
const Config& Get() { return g_config; }
const Config& GetViolation() { return g_violationConfig; }
const Config& GetPlayCall() { return g_playCallConfig; }
const Config& GetIntro() { return g_introConfig; }
const Config& GetStarting5() { return g_starting5Config; }
const Config& GetStarting5Both() { return g_starting5BothConfig; }
const Config& GetOutro() { return g_outroConfig; }
const Config& GetLineups() { return g_lineupsConfig; }
const Config& GetPlayerFoul() { return g_playerFoulConfig; }
const Config& GetStat() { return g_statConfig; }

bool Load(const char* themeName)
{
    if (g_loaded && std::strcmp(g_theme, themeName) == 0) return true;
    Config next;
    SetDefaults(&next);
    std::string path = GameDirectory() + "\\assets\\popups\\" +
        themeName + "\\scoreboard\\scoreboard.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError),
            "Could not read %s", path.c_str());
        PlayoffTextConfig playoffText;
        SetPlayoffTextDefaults(&playoffText);
        std::string playoffPath = GameDirectory() + "\\assets\\popups\\" +
            themeName + "\\scoreboard\\playoffs.json";
        std::string playoffJson;
        if (ReadFile(playoffPath.c_str(), &playoffJson))
            ParsePlayoffText(playoffJson, &playoffText);
        g_playoffText = playoffText;

        g_config = next;
        g_loaded = true;
        std::strncpy(g_theme, themeName, sizeof(g_theme) - 1);
        return false;
    }
    Parse(json, &next);

    PlayoffTextConfig playoffText;
    SetPlayoffTextDefaults(&playoffText);
    std::string playoffPath = GameDirectory() + "\\assets\\popups\\" +
        themeName + "\\scoreboard\\playoffs.json";
    std::string playoffJson;
    if (ReadFile(playoffPath.c_str(), &playoffJson))
        ParsePlayoffText(playoffJson, &playoffText);

    g_config = next;
    g_playoffText = playoffText;
    g_loaded = true;
    std::strncpy(g_theme, themeName, sizeof(g_theme) - 1);
    g_lastError[0] = '\0';
    return true;
}

bool Reload(const char* themeName)
{
    g_loaded = false;
    g_theme[0] = '\0';
    return Load(themeName);
}

bool LoadViolation(const char* themeName)
{
    if (g_violationLoaded &&
        std::strcmp(g_violationTheme, themeName) == 0) return true;
    Config next;
    SetDefaults(&next);
    next.width = 420.0f;
    next.height = 80.0f;
    next.offsetY = 90.0f;
    next.overlayZ = 30;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\violation\\violation.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError),
            "Could not read %s", path.c_str());
        g_violationConfig = next;
        g_violationLoaded = true;
        std::strncpy(g_violationTheme, themeName,
            sizeof(g_violationTheme) - 1);
        return false;
    }
    Parse(json, &next);
    g_violationConfig = next;
    g_violationLoaded = true;
    std::strncpy(g_violationTheme, themeName,
        sizeof(g_violationTheme) - 1);
    g_lastError[0] = '\0';
    return true;
}

bool ReloadViolation(const char* themeName)
{
    g_violationLoaded = false;
    g_violationTheme[0] = '\0';
    return LoadViolation(themeName);
}

bool LoadPlayCall(const char* themeName)
{
    if (g_playCallLoaded &&
        std::strcmp(g_playCallTheme, themeName) == 0) return true;
    Config next;
    SetDefaults(&next);
    next.width = 360.0f;
    next.height = 64.0f;
    next.offsetY = 90.0f;
    next.overlayZ = 25;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\playcall\\playcall.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError),
            "Could not read %s", path.c_str());
        g_playCallConfig = next;
        g_playCallLoaded = true;
        std::strncpy(g_playCallTheme, themeName,
            sizeof(g_playCallTheme) - 1);
        return false;
    }
    Parse(json, &next);
    g_playCallConfig = next;
    g_playCallLoaded = true;
    std::strncpy(g_playCallTheme, themeName,
        sizeof(g_playCallTheme) - 1);
    g_playCallTheme[sizeof(g_playCallTheme) - 1] = '\0';
    g_lastError[0] = '\0';
    return true;
}

bool ReloadPlayCall(const char* themeName)
{
    g_playCallLoaded = false;
    g_playCallTheme[0] = '\0';
    return LoadPlayCall(themeName);
}

bool LoadIntro(const char* themeName)
{
    if (g_introLoaded && std::strcmp(g_introTheme, themeName) == 0)
        return true;
    Config next;
    SetDefaults(&next);
    next.width = 760.0f;
    next.height = 230.0f;
    next.offsetY = 120.0f;
    next.overlayZ = 40;
    next.holdMilliseconds = 6500;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\intro\\intro.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError),
            "Could not read %s", path.c_str());
        g_introConfig = next;
        g_introLoaded = true;
        std::strncpy(g_introTheme, themeName, sizeof(g_introTheme) - 1);
        g_introTheme[sizeof(g_introTheme) - 1] = '\0';
        return false;
    }
    Parse(json, &next);
    g_introConfig = next;
    g_introLoaded = true;
    std::strncpy(g_introTheme, themeName, sizeof(g_introTheme) - 1);
    g_introTheme[sizeof(g_introTheme) - 1] = '\0';
    g_lastError[0] = '\0';
    return true;
}

bool ReloadIntro(const char* themeName)
{
    g_introLoaded = false;
    g_introTheme[0] = '\0';
    return LoadIntro(themeName);
}

bool LoadStarting5(const char* themeName)
{
    if (g_starting5Loaded && std::strcmp(g_starting5Theme, themeName) == 0)
        return true;
    Config next;
    SetDefaults(&next);
    next.width = 760.0f;
    next.height = 300.0f;
    next.offsetY = 110.0f;
    next.overlayZ = 45;
    next.holdMilliseconds = 5000;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\starting5\\starting5.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError), "Could not read %s",
            path.c_str());
        g_starting5Config = next;
        g_starting5Loaded = true;
        std::strncpy(g_starting5Theme, themeName,
            sizeof(g_starting5Theme) - 1);
        g_starting5Theme[sizeof(g_starting5Theme) - 1] = '\0';
        return false;
    }
    Parse(json, &next);
    g_starting5Config = next;
    g_starting5Loaded = true;
    std::strncpy(g_starting5Theme, themeName,
        sizeof(g_starting5Theme) - 1);
    g_starting5Theme[sizeof(g_starting5Theme) - 1] = '\0';
    g_lastError[0] = '\0';
    return true;
}

bool ReloadStarting5(const char* themeName)
{
    g_starting5Loaded = false;
    g_starting5Theme[0] = '\0';
    return LoadStarting5(themeName);
}

bool LoadStarting5Both(const char* themeName)
{
    if (g_starting5BothLoaded && std::strcmp(g_starting5BothTheme, themeName) == 0)
        return true;
    Config next;
    SetDefaults(&next);
    next.width = 1160.0f;
    next.height = 345.0f;
    next.offsetY = 90.0f;
    next.overlayZ = 45;
    next.holdMilliseconds = 6500;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\starting5\\starting5_both.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError), "Could not read %s", path.c_str());
        return false;
    }
    Parse(json, &next);
    g_starting5BothConfig = next;
    g_starting5BothLoaded = true;
    std::strncpy(g_starting5BothTheme, themeName, sizeof(g_starting5BothTheme) - 1);
    g_starting5BothTheme[sizeof(g_starting5BothTheme) - 1] = '\0';
    g_lastError[0] = '\0';
    return true;
}

bool ReloadStarting5Both(const char* themeName)
{
    g_starting5BothLoaded = false;
    g_starting5BothTheme[0] = '\0';
    return LoadStarting5Both(themeName);
}

bool LoadOutro(const char* themeName)
{
    if (g_outroLoaded && std::strcmp(g_outroTheme, themeName) == 0)
        return true;
    Config next;
    SetDefaults(&next);
    next.width = 760.0f;
    next.height = 230.0f;
    next.offsetY = 120.0f;
    next.overlayZ = 45;
    next.holdMilliseconds = 6500;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\outro\\outro.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError), "Could not read %s",
            path.c_str());
        g_outroConfig = next;
        g_outroLoaded = true;
        std::strncpy(g_outroTheme, themeName, sizeof(g_outroTheme) - 1);
        g_outroTheme[sizeof(g_outroTheme) - 1] = '\0';
        return false;
    }
    Parse(json, &next);
    g_outroConfig = next;
    g_outroLoaded = true;
    std::strncpy(g_outroTheme, themeName, sizeof(g_outroTheme) - 1);
    g_outroTheme[sizeof(g_outroTheme) - 1] = '\0';
    g_lastError[0] = '\0';
    return true;
}

bool ReloadOutro(const char* themeName)
{
    g_outroLoaded = false;
    g_outroTheme[0] = '\0';
    return LoadOutro(themeName);
}

bool LoadLineups(const char* themeName)
{
    if (g_lineupsLoaded && std::strcmp(g_lineupsTheme, themeName) == 0)
        return true;
    Config next;
    SetDefaults(&next);
    next.width = 900.0f;
    next.height = 330.0f;
    next.offsetY = 105.0f;
    next.overlayZ = 45;
    next.holdMilliseconds = 5500;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\lineups\\lineups.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        std::snprintf(g_lastError, sizeof(g_lastError), "Could not read %s",
            path.c_str());
        g_lineupsConfig = next;
        g_lineupsLoaded = true;
        std::strncpy(g_lineupsTheme, themeName,
            sizeof(g_lineupsTheme) - 1);
        g_lineupsTheme[sizeof(g_lineupsTheme) - 1] = '\0';
        return false;
    }
    Parse(json, &next);
    g_lineupsConfig = next;
    g_lineupsLoaded = true;
    std::strncpy(g_lineupsTheme, themeName, sizeof(g_lineupsTheme) - 1);
    g_lineupsTheme[sizeof(g_lineupsTheme) - 1] = '\0';
    g_lastError[0] = '\0';
    return true;
}

bool ReloadLineups(const char* themeName)
{
    g_lineupsLoaded = false;
    g_lineupsTheme[0] = '\0';
    return LoadLineups(themeName);
}

bool LoadPlayerFoul(const char* themeName)
{
    if (g_playerFoulLoaded &&
        std::strcmp(g_playerFoulTheme, themeName) == 0)
        return g_playerFoulAvailable;
    Config next;
    SetDefaults(&next);
    next.width = 520.0f;
    next.height = 100.0f;
    next.offsetY = 90.0f;
    next.overlayZ = 20;
    std::string path = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\stats\\player_foul.json";
    std::string json;
    if (!ReadFile(path.c_str(), &json)) {
        path = GameDirectory() + "\\assets\\popups\\" + themeName +
            "\\stats\\player.json";
        if (!ReadFile(path.c_str(), &json)) {
            std::snprintf(g_lastError, sizeof(g_lastError),
                "Could not read player_foul.json or player.json");
            g_playerFoulConfig = next;
            g_playerFoulLoaded = true;
            g_playerFoulAvailable = false;
            std::strncpy(g_playerFoulTheme, themeName,
                sizeof(g_playerFoulTheme) - 1);
            g_playerFoulTheme[sizeof(g_playerFoulTheme) - 1] = '\0';
            g_playerFoulLayoutName[0] = '\0';
            return false;
        }
    }
    Parse(json, &next);
    g_playerFoulConfig = next;
    g_playerFoulLoaded = true;
    g_playerFoulAvailable = true;
    std::strncpy(g_playerFoulTheme, themeName,
        sizeof(g_playerFoulTheme) - 1);
    g_playerFoulTheme[sizeof(g_playerFoulTheme) - 1] = '\0';
    CopyFileName(path, g_playerFoulLayoutName,
        sizeof(g_playerFoulLayoutName));
    g_lastError[0] = '\0';
    return true;
}

bool ReloadPlayerFoul(const char* themeName)
{
    g_playerFoulLoaded = false;
    g_playerFoulAvailable = false;
    g_playerFoulTheme[0] = '\0';
    g_playerFoulLayoutName[0] = '\0';
    return LoadPlayerFoul(themeName);
}

bool LoadStat(const char* themeName, const char* subtypeKey,
    bool playerPayload, int valueCase)
{
    if (!themeName || !subtypeKey || !*subtypeKey)
        return false;

    if (g_statLoaded && std::strcmp(g_statTheme, themeName) == 0 &&
        std::strcmp(g_statSubtype, subtypeKey) == 0 &&
        g_statValueCase == valueCase)
        return g_statAvailable;

    Config next;
    SetDefaults(&next);
    next.width = playerPayload ? 520.0f : 560.0f;
    next.height = playerPayload ? 100.0f : 90.0f;
    next.offsetY = 90.0f;
    next.overlayZ = 20;

    const std::string base = GameDirectory() + "\\assets\\popups\\" + themeName +
        "\\stats\\";
    const char* sharedLayoutKey = SharedStatLayoutKey(subtypeKey);
    g_statLayoutFamilyName[0] = '\0';
    if (sharedLayoutKey) {
        std::strncpy(g_statLayoutFamilyName, sharedLayoutKey,
            sizeof(g_statLayoutFamilyName) - 1);
        g_statLayoutFamilyName[sizeof(g_statLayoutFamilyName) - 1] = '\0';
    }

    // First reuse a previously resolved subtype -> layout mapping.
    if (StatResolutionCacheEntry* resolved = FindStatResolution(
            themeName, subtypeKey, playerPayload, valueCase)) {
        if (!resolved->available) {
            g_statLoaded = true;
            g_statAvailable = false;
            std::strncpy(g_statTheme, themeName, sizeof(g_statTheme) - 1);
            g_statTheme[sizeof(g_statTheme) - 1] = '\0';
            std::strncpy(g_statSubtype, subtypeKey, sizeof(g_statSubtype) - 1);
            g_statSubtype[sizeof(g_statSubtype) - 1] = '\0';
            g_statValueCase = valueCase;
            g_statLayoutName[0] = '\0';
            return false;
        }

        if (GetCachedStatConfig(resolved->resolvedPath, playerPayload, &next)) {
            g_statConfig = next;
            g_statLoaded = true;
            g_statAvailable = true;
            std::strncpy(g_statTheme, themeName, sizeof(g_statTheme) - 1);
            g_statTheme[sizeof(g_statTheme) - 1] = '\0';
            std::strncpy(g_statSubtype, subtypeKey, sizeof(g_statSubtype) - 1);
            g_statSubtype[sizeof(g_statSubtype) - 1] = '\0';
            g_statValueCase = valueCase;
            CopyFileName(resolved->resolvedPath, g_statLayoutName,
                sizeof(g_statLayoutName));
            g_lastError[0] = '\0';
            return true;
        }
    }

    // Resolution order:
    //   1. exact semantic subtype
    //   2. shared semantic family
    //   3. generic value-count family
    //   4. generic payload fallback
    std::string path = base + subtypeKey + ".json";
    std::string json;

    auto tryPath = [&](const std::string& candidate) -> bool {
        path = candidate;

        if (GetCachedStatConfig(path, playerPayload, &next))
            return true;

        json.clear();
        if (!ReadFile(path.c_str(), &json))
            return false;

        Config parsed;
        SetDefaults(&parsed);
        parsed.width = playerPayload ? 520.0f : 560.0f;
        parsed.height = playerPayload ? 100.0f : 90.0f;
        parsed.offsetY = 90.0f;
        parsed.overlayZ = 20;
        Parse(json, &parsed);
        StoreCachedStatConfig(path, playerPayload, parsed);
        next = parsed;
        return true;
    };

    bool found = tryPath(path);

    if (!found && sharedLayoutKey)
        found = tryPath(base + sharedLayoutKey + ".json");

    const int maximumCase = playerPayload ? 5 : 3;
    if (!found && valueCase >= 1 && valueCase <= maximumCase) {
        char caseName[32];
        std::snprintf(caseName, sizeof(caseName), "%s_%d.json",
            playerPayload ? "player" : "team", valueCase);
        found = tryPath(base + caseName);
    }

    if (!found)
        found = tryPath(base + (playerPayload ? "player.json" : "team.json"));

    if (!found) {
        std::snprintf(g_lastError, sizeof(g_lastError),
            "Could not read subtype or family stat layout for %s", subtypeKey);
        g_statLoaded = true;
        g_statAvailable = false;
        std::strncpy(g_statTheme, themeName, sizeof(g_statTheme) - 1);
        g_statTheme[sizeof(g_statTheme) - 1] = '\0';
        std::strncpy(g_statSubtype, subtypeKey, sizeof(g_statSubtype) - 1);
        g_statSubtype[sizeof(g_statSubtype) - 1] = '\0';
        g_statValueCase = valueCase;
        g_statLayoutName[0] = '\0';
        StoreStatResolution(themeName, subtypeKey, playerPayload,
            valueCase, false, std::string());
        return false;
    }

    g_statConfig = next;
    g_statLoaded = true;
    g_statAvailable = true;
    std::strncpy(g_statTheme, themeName, sizeof(g_statTheme) - 1);
    g_statTheme[sizeof(g_statTheme) - 1] = '\0';
    std::strncpy(g_statSubtype, subtypeKey, sizeof(g_statSubtype) - 1);
    g_statSubtype[sizeof(g_statSubtype) - 1] = '\0';
    g_statValueCase = valueCase;
    CopyFileName(path, g_statLayoutName, sizeof(g_statLayoutName));
    StoreStatResolution(themeName, subtypeKey, playerPayload,
        valueCase, true, path);
    g_lastError[0] = '\0';
    return true;
}

bool ReloadStat(const char* themeName, const char* subtypeKey,
    bool playerPayload, int valueCase)
{
    g_statLoaded = false;
    g_statAvailable = false;
    g_statTheme[0] = '\0';
    g_statSubtype[0] = '\0';
    g_statValueCase = 0;
    g_statLayoutName[0] = '\0';
    g_statLayoutFamilyName[0] = '\0';

    // Explicit reload means the user expects modified JSON to be reread.
    ClearStatCachesForTheme(themeName);

    if (!subtypeKey || !*subtypeKey)
        return true;
    return LoadStat(themeName, subtypeKey, playerPayload, valueCase);
}

const char* GetLoadedStatLayoutName()
{
    return g_statLayoutName;
}

const char* GetLoadedStatLayoutFamilyName()
{
    return g_statLayoutFamilyName;
}

const char* GetLoadedPlayerFoulLayoutName()
{
    return g_playerFoulLayoutName;
}

const char* GetLastError() { return g_lastError; }

} // namespace scoreboardconfig
