#pragma once

#include <d3d9.h>

namespace scoreboard {

void SetRenderTargetScale(float scale);

struct Frame {
    unsigned int gameClockRaw;
    unsigned int clockUnitsPerSecond;
    bool shotClockValid;
    unsigned int shotClockRaw;
    int awayScore;
    int homeScore;
    int quarter;
    int awayFouls;
    int homeFouls;
    int awayTimeouts;
    int homeTimeouts;
    int awayDatabaseTeamID;
    int homeDatabaseTeamID;
    D3DCOLOR awayColor;
    D3DCOLOR homeColor;
    D3DCOLOR awaySecondaryColor;
    D3DCOLOR homeSecondaryColor;
    IDirect3DTexture9* awayLogo;
    IDirect3DTexture9* homeLogo;
    const char* awayTeamName;
    const char* homeTeamName;

    // Dynamic postseason presentation.
    bool playoffActive;
    int playoffStage;
    const char* playoffRoundText;
    const char* playoffSeriesText;
    char playoffSeriesTextStorage[96];
    int playoffSeriesGame;
    int playoffHomeWins;
    int playoffAwayWins;
    IDirect3DTexture9* playoffRoundImage;
    IDirect3DTexture9* playoffSeriesLeaderLogo;
    const char* violationTitle;
    const char* violationPossession;
    const char* violationTeamName;
    D3DCOLOR violationTeamColor;
    IDirect3DTexture9* violationTeamLogo;
    const char* playCallTeam;
    const char* playCallName;
    D3DCOLOR playCallTeamColor;
    const char* playCallValues[4];
    const char* introValues[15];
    const char* starting5Values[11];
    const char* starting5PlayerFirstNames[5];
    const char* starting5PlayerLastNames[5];
    const char* starting5PlayerFullNames[5];
    const char* starting5PlayerNumbers[5];
    const char* starting5PlayerPositions[5];
    const char* starting5TeamName;
    const char* starting5CityName;
    const char* starting5Side;
    D3DCOLOR starting5TeamColor;
    D3DCOLOR starting5PrimaryColor;
    D3DCOLOR starting5SecondaryColor;
    IDirect3DTexture9* starting5TeamLogo;
    IDirect3DTexture9* starting5PlayerPortraits[5];
    bool starting5Both;
    const char* starting5BothNames[2][5]; // 0=away, 1=home; PG through C
    const char* starting5BothFullNames[2][5];
    const char* starting5BothNumbers[2][5];
    const char* starting5BothTeamNames[2];
    const char* starting5BothCityNames[2];
    IDirect3DTexture9* starting5BothLogos[2];
    IDirect3DTexture9* starting5BothPortraits[2][5];
    const char* outroValues[15];
    const char* lineupsValues[14];
    const char* playerFirstName;
    const char* playerLastName;
    const char* playerJerseyNumber;
    const char* statLabel1;
    const char* statValue1;
    const char* statLabel2;
    const char* statValue2;
    const char* statTeamName;
    D3DCOLOR statTeamColor;
    D3DCOLOR statPrimaryColor;
    D3DCOLOR statSecondaryColor;
    IDirect3DTexture9* statTeamLogo;
    IDirect3DTexture9* playerPortrait;

    // Team Leaders semantic bindings. Each row is resolved independently
    // against the live 24-player cache; row order does not imply team side.
    const char* player1Name;
    const char* player1Value;
    D3DCOLOR player1TeamColor;
    IDirect3DTexture9* player1TeamLogo;
    const char* player2Name;
    const char* player2Value;
    D3DCOLOR player2TeamColor;
    IDirect3DTexture9* player2TeamLogo;

    const char* statValues[15];
    int statValueCount;
    // Appended so all existing frame fields keep their current offsets.
    const char* statCityName;
};

void Render(IDirect3DDevice9* device, const Frame& frame,
            const char* overlayName);
void RenderViolation(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderPlayCall(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderIntro(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderStarting5(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderOutro(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderLineups(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderPlayerFoul(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);
void RenderStat(IDirect3DDevice9* device, const Frame& frame,
    const char* overlayName, float animationOffsetX,
    float animationOffsetY, float animationOpacity);

} // namespace scoreboard
