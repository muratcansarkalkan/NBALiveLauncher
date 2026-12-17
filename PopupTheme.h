#pragma once

#include <d3d9.h>

namespace popup {

struct TeamVisual {
    int databaseTeamID;
    char teamName[64];
    char cityName[64];
    char abbreviation[16];
    char shortCode[16];
    char logoPath[MAX_PATH];
    D3DCOLOR primaryColor;
    D3DCOLOR secondaryColor;
};

// Legacy helpers use assets/popups/<themeName>/scoreboard/teams.json.
bool Load(const char* themeName);
bool Reload(const char* themeName);
const TeamVisual* FindTeam(int databaseTeamID);
const TeamVisual* FindTeamByShortCode(const char* shortCode);
// Matches exact team identity text from stat payloads. The lookup accepts
// abbreviation, two-character short code, city, nickname, or full name.
// Ambiguous city/nickname matches return nullptr.
const TeamVisual* FindTeamByName(const char* value);

// Each overlay package owns its teams.json and relative logo paths.
// Catalogs are cached independently; missing local data never falls back
// to another package. Immutable records survive Reload, until Shutdown.
bool LoadOverlayTeams(const char* themeName, const char* overlayDirectory);
const TeamVisual* FindOverlayTeam(const char* themeName,
    const char* overlayDirectory, int databaseTeamID);
const TeamVisual* FindOverlayTeamByShortCode(const char* themeName,
    const char* overlayDirectory, const char* shortCode);
const TeamVisual* FindOverlayTeamByName(const char* themeName,
    const char* overlayDirectory, const char* value);
IDirect3DTexture9* GetOverlayLogoTexture(IDirect3DDevice9* device,
    const char* themeName, const char* overlayDirectory, int databaseTeamID);

// Loaded lazily from TeamVisual::logoPath and cached per D3D device.
IDirect3DTexture9* GetLogoTexture(
    IDirect3DDevice9* device, int databaseTeamID);
IDirect3DTexture9* GetThemeTexture(
    IDirect3DDevice9* device, const char* relativePath);
// Load and cache a native player portrait from sgsm, nba, or fe/plyrprts.viv.
IDirect3DTexture9* GetNativePortraitTexture(IDirect3DDevice9* device, const char* package);

IDirect3DTexture9* GetOverlayTexture(IDirect3DDevice9* device,
    const char* themeName, const char* overlayDirectory,
    const char* relativePath);

// Human-readable reason for the most recent theme/logo loading failure.
const char* GetLastError();

void Shutdown();

} // namespace popup
