// EnhancedAudio.cpp
// NBA Live 06 only: experimental NBA Live 07 generic-ditties compatibility.
// No ABK/AST modifications. Changes the two *game-side* ditty selection pools.
// v1.11.2: suppress unmapped 06 semantic chants in the 07 bank; release
//          their unsubmitted native event allocations before returning null.
// v1.11.1: bound the entry-hook patch buffer; team unload uses 11 bytes.
// v1.11: four public switches; verified audio choices are built-in defaults.
// v1.10: scoped All-Star/Rookie/contest openings and custom postseason cues.
// v1.9.1: neutral team gain; shared/native chant volume is applied only once.
// v1.9: automatic native home-bank lookup and exclusive, game-owned chant routing.
// v1.8.1: supplemental 07 team controls, temporary audition values and dispatch/graph proof.
// v1.8: 06 Starting5/Outro renderer bridge and optional F8 Seattle bank audition.
// v1.7.1: match runtime dirbank aliases INTRO/END_GAME, not internal SBK
//         resource names INTROD/EOG; re-arm opening music for each match.
// v1.7: EOG director-owned 07 outro music, with native 07 result selection.
// v1.6.4: correct the 06 TransitionStart event mapping (16DE, not Tick 0B30)
//         and stop only a post-lineup transition into non-scripted gameplay.
// v1.6.2: replace only native 06 player-roll-call request 29; scene loading
//         never starts the custom player-introduction playlist.
// v1.6.1: end intro music at the native INTROD director stop boundary,
//         with late-request suppression and a fresh-director reset.
// v1.6: shared 07 chant/arena volume targets; custom 90..133 player-intro
//       playlist with scene/native-request handoff, including playoffs.
// v1.5.4: optional reversible timeout Chant_Volume target using 07's
//         verified 848 * native audio setting conversion (volume mode 3).
// v1.5.3: release an occupied C_Chant_Music graph through native teardown
//         before the timeout callback allocates its replacement instance.
// v1.5.2: observe C_Chant_Music listener instance limits and trace sample
//         callbacks by the exact event-owned graph allocation (read only).
// v1.5.1: stop/block native ditties from the timeout request; use the native
//         animation lifetime before accepting a clock-resume fallback.
// v1.5: native timeout animation start/end, fade-control reset, and one cue
//       per accepted scene. Scene-sync no longer uses UI/delay starts.
// v1.4: native AEMS request status + reversible 06 Chant_Volume scene gain;
//       bounded bank-play observations (no guessed request-to-sample mapping).
// v1.3: 07 timeout-manager parity and deferred bank-callback gain;
// v1.2: self-contained timeout audio; optional per-cue bank-player gain;
//        preserve scene-hide signals until cue can start; stop active
// v1.1 experimental: self-contained native clock/event hooks; stop active
//                 06 ditties on accepted timeout; no ShotClock.cpp dependency.
// v1.0.2: end timeout cue when native presentation restores gameplay,
//          with a game-clock resume fallback and a maximum lifetime.
// v1.0.1: initialize timeout cue bag in playback mode (fixes silent mode 1);
// v1.0: accepted-timeout playback using the engine's authoritative timeout
// counters, followed by a short scheduling delay.
// Mode 1 also hooks verified CallTimeout submissions to quiet native ditties;
// accepted counters plus animation start still authorize timeout playback.
// 07 timeout cues 156..159 were heard in Live 06; mixer loudness differs.
// Launcher-owned dynamic native 07 game-music
// playlists (ditties.bin pools 0..2), preserving original 06 timing;
// configurable per-category playlists with optional high-tier inclusion;
// expanded 22-item long-form shuffle (pool 8),
// and optional explicit mappings for unsupported 06 situational chants.
// The existing v0.5 defense modes are preserved.
// Preserves the Live 06 game's eligibility, 3-level context and handle guards.
// Mode 3 is request diversification, NOT proof of every physical AST recording.
// This does NOT prove that all 07 event IDs address the same-numbered AST
// streams. The timeout bridge implements the 07 fade reset only; other
// 07-specific ABK control behavior remains unverified.
// No ABK/AST modifications are made.

#include "plugin-std.h"
#include "Games.h"
#include "GameSetup.h"
#include "TimeoutAcceptanceGate_v1.0.h"
#include "PresentationBridge06.h"
#include "Live07Features06.h"
#include <Windows.h>
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <limits>
#include <intrin.h>
#include <string>
#include <vector>

using namespace plugin;

namespace enhanced_audio {
namespace {

constexpr uintptr_t kPoolA = 0x00C3CEB0;
constexpr uintptr_t kPoolB = 0x00C3CF30;
constexpr size_t kCountA = 32;
constexpr size_t kCountB = 35;
constexpr uintptr_t kChantWrapper06 = 0x0042F3D0;
// Native AEMS helper-27 type-0 callback: bank sample playback CALL.
// 0x7282E1 = E8 40 43 00 00 -> 0x72C626 (verified in stock Live 06).
// The final pointer argument is the 24-byte per-play sound-parameter block.
// Its first byte feeds per-channel level multiplication at 0x726BF1.
constexpr uintptr_t kBankSamplePlay06 = 0x0072C626;
constexpr uintptr_t kBankSamplePlayCall06 = 0x007282E1;
// Both calls are inside C_Chant_Music: initial dispatch and one retry.
// Native wrapper returns its input event object even after a failed retry.
// Bank/index callback calls the native voice creator with five arguments.
// 0x0072C67C: E8 6D 48 00 00 -> 0x00730EEE in original Live 06 PC.
constexpr uintptr_t kAemsVoiceCreate06 = 0x00730EEE;
constexpr uintptr_t kAemsVoiceCreateCall06 = 0x0072C67C;
constexpr uintptr_t kAemsSubmit06 = 0x0072240E;
constexpr uintptr_t kAemsSubmitInitial06 = 0x0042F3F8;
constexpr uintptr_t kAemsSubmitRetry06 = 0x0042F41A;
constexpr uintptr_t kChantVolumeNative06 = 0x00432840;
constexpr uintptr_t kChantVolumeObject06 = 0x00CAF798;
constexpr uintptr_t kArenaVolumeNative06 = 0x004327E0;
constexpr uintptr_t kArenaVolumeObject06 = 0x00CAF648;
constexpr uintptr_t kGlobalSettingsOwner06 = 0x00CB2A2C;
constexpr uintptr_t kAemsControlRegister06 = 0x0072232F;
constexpr uintptr_t kAemsControlSet06 = 0x00722473;
constexpr int kUnknownDispatchStatus = (std::numeric_limits<int>::min)();
// Native Live 06 CallTimeout uses a 0x22 command payload, created by
// 0x007ED890 and submitted through 0x0062FE50. These three E8 sites are
// independently validated at startup; they include UI/scripted call paths.
// Exact AI timeout coverage and command acceptance are not yet established.
constexpr uintptr_t kTimeoutSubmit06 = 0x0062FE50;
constexpr uintptr_t kTimeoutSubmitSites[] = {0x004B7FAB, 0x004BB9DC, 0x005091C3};
constexpr size_t kTimeoutSubmitSiteCount = _countof(kTimeoutSubmitSites);
constexpr uintptr_t kEventAllocate06 = 0x00721FEB;
constexpr uintptr_t kEventEnd06 = 0x00722106;
constexpr uintptr_t kEventRelease06 = 0x00722006;
// Verified against original NBA Live 06 PC 1.0 executable (9,113,600 bytes).
// Native game clock and frontend event entries are detoured with validated
// complete instruction boundaries. These are independent of ShotClock.cpp.
constexpr uintptr_t kGameClock06 = 0x005EE070;
constexpr uintptr_t kGetTeamFromSide06 = 0x005E97C0;
constexpr uintptr_t kGetTeamTimeouts06 = 0x005E99C0;
constexpr uintptr_t kGlobalTeamService06 = 0x00CB2C8C;
constexpr uintptr_t kSendUiEvent06 = 0x00532A80;
// These game-owned AuDittyManager helpers end and release the handles in
// its +0x8C (music), +0xA0 and +0xA4 slots. Never free the handles ourselves.
constexpr uintptr_t kNativeDittyManager06 = 0x00CAF580;
constexpr uintptr_t kStopGameMusic06 = 0x00442DB0;
constexpr uintptr_t kStopGameExtra06 = 0x00442CC0;
constexpr uint32_t kTimeoutEventCode06 = 0x22;
constexpr int kTimeout07Ids[] = {156, 157, 158, 159};
constexpr uintptr_t kSelector06 = 0x00435E80;
constexpr uintptr_t kDefenseChantDispatchCall06 = 0x00436062;
constexpr uintptr_t kIntroRandomCall06 = 0x00433D8E;
constexpr uintptr_t kNativePregameChantCall06 = 0x00442E2C;
constexpr uintptr_t kIntroAsfPlaybackCall06 = 0x00462AF7;
constexpr uintptr_t kPlayAsf06 = 0x0045BD00;
constexpr uintptr_t kAnimBankPair06 = 0x00645D10;
constexpr uintptr_t kAnimBankPairCalls06[] = {0x00645F29, 0x00646006, 0x006460F3};
constexpr int kArenaOpeningBank06 = 70;
constexpr int kLineupPlayoffBank06 = 121;
constexpr int kLineupPlayNowBank06 = 122;
constexpr int kLineupSequenceStartBank06 = 124;
constexpr int kFirst07PregameRequest = 171;
constexpr int kLast07PregameRequest = 179;
constexpr DWORD kPregameMaxMs = 45000;
SRWLOCK gPregameLock = SRWLOCK_INIT;
void* gPregameHandle = nullptr;
bool gPregameLineupStarted = false;
DWORD gPregameStartedAt = 0;
unsigned int gPregameClock = 0;
int gNextPregameRequest = kFirst07PregameRequest;
bool gPregameHookReady = false;
bool gSpecialOpeningReady06 = false;
bool gSpecialOpeningsEnabled06 = true;
bool gPostseasonOpeningEnabled06 = true;
struct SpecialOpening06 {
    void* director = nullptr;
    bool submitted = false;
    unsigned epoch = 0;
};
SpecialOpening06 gSpecialOpening06; // protected by gPregameLock
bool gPlayerIntroPlaying06 = false; // protected by gPregameLock
bool gPlayerIntroMusicEnabled = true;
bool gStopIntroAtTipoff06 = true;
bool gIntroBoundaryReady06 = false;
bool gIntroTransitionStartReady06 = false;
constexpr uintptr_t kNativeBroadcast06 = 0x00637980;
constexpr uintptr_t kTransitionStartCalls06[] = {
    0x005F82F1, 0x005FF51C, 0x008088FE};
constexpr uint16_t kTransitionStartEvent06 = 0x16DE;
bool gIntroTransitionClosed06 = false; // protected by gPregameLock
void* gNativePlayerIntroHandle06 = nullptr; // identity only; engine owns it
void* gIntroDirectorStopTrampoline06 = nullptr;
void* gIntroDirectorSelectTrampoline06 = nullptr;
constexpr uintptr_t kIntroDirectorStop06 = 0x006481A0;
constexpr uintptr_t kIntroDirectorSelect06 = 0x006489C0;
constexpr uintptr_t kCurrentScriptDirector06 = 0x00CB8BB8;
constexpr uintptr_t kReferenceScoreSide06 = 0x00480EE0;
constexpr uintptr_t kScoreDifference06 = 0x0062E370;
constexpr uintptr_t kInfoCentral06 = 0x00CB2C74;
constexpr DWORD kOutroMaxMs06 = 120000;
bool gOutroEnabled06 = true;
bool gOutroHooksReady06 = false;
SRWLOCK gOutroLock06 = SRWLOCK_INIT;
struct OutroPlayback06 {
    void* director = nullptr;
    void* handle = nullptr;
    unsigned epoch = 0;
    DWORD startedAt = 0;
    bool open = false;
    bool submitted = false;
};
OutroPlayback06 gOutro06;
bool gMatch07DittyVolume = true;
void* gChantVolumeTrampoline06 = nullptr;
void* gArenaVolumeTrampoline06 = nullptr;
volatile LONG gGlobalVolumeLogCount06 = 0;
volatile LONG gVolumeRefreshTick06 = 0;
// CALL sites pass (eventCode=1, variant=1..3) into 0x00435E80.
constexpr uintptr_t kDefenseSelectorCalls[] = {0x00459FD5, 0x0045A1EC};
constexpr size_t kDefenseSelectorCallCount =
    sizeof(kDefenseSelectorCalls) / sizeof(kDefenseSelectorCalls[0]);
// All 12 direct E8 references to 0x0042F3D0 in the supplied 06 1.0 exe.
constexpr uintptr_t kChantCallsites[] = {
    0x00433D8E, 0x00433DD4, 0x00436062, 0x00442E2C,
    0x00442EDF, 0x00442F50, 0x00459F86, 0x0045A159,
    0x0045A2C4, 0x0045A554, 0x0045A635, 0x0045A726
};
constexpr size_t kChantCallsiteCount =
    sizeof(kChantCallsites) / sizeof(kChantCallsites[0]);
uint8_t g07SampleTypes[187] = {};
volatile LONG gChantLogCount = 0;
// 0=off, 1=only verified low/medium/high samples 11/12/13,
// 2=legacy v0.4 11/12 plus shuffled 13..31 for high (experimental).
// 3=shuffled 07 request families: 11,14..17 / 12,18..24 / 13,25..31.
// Requests 11/12/13 use the 07 ABK's seven-sample selection graph, while
// 14..31 take the graph's direct-request branch. Physical AST indices aren't
// guaranteed without runtime verification of the 07-only control states.
int gDefenseMode = 0;
DWORD gDefenseTls = TLS_OUT_OF_INDEXES;
volatile LONG gDefenseLogCount = 0;
constexpr LONG kMaxDefenseLogEntries = 1000;
SRWLOCK gDefenseBagLock = SRWLOCK_INIT;
std::array<int, 19> gDefenseHighBag = {};
size_t gDefenseHighNext = gDefenseHighBag.size();
int gLastHigh = -1;
uint32_t gDefenseRng = 0x5C91E1A7;
// Opt-in additional 07 content mappings. Default 0 retains v0.5 behavior.
int gOffenseMode = 0;          // 1 = fixed native 07 pool; 2 = dynamic 07 pool selector
int gIntroMode = 0;            // 1 = shuffle all 22 native intro/loop IDs
int gUnmappedChantPolicy = 1; // Skip unavailable 06 semantic chants in the 07 bank.
int gAutoSituationalMap = 0;     // 1 = enable user-verified 06->07 IDs 6..10

// Native NBA Live 07 ditties.bin pools 0, 1, 2, with inactive ABK entries
// removed. These values are checked against stock 07 ABK at initialization.
// 06 calls from 0x00442F50 use native pool A; calls from 0x00442EDF
// use native pool B. 07's high-intensity third pool is an optional
// independent variation until a grounded 06->07 intensity hook exists.
constexpr int k07MusicA[] = {38, 41, 43, 86, 87, 91, 93, 95, 97, 99, 101, 103, 105, 107, 109, 111, 113, 115, 117, 119, 121, 123, 125, 127, 129, 131, 133};
constexpr int k07MusicB[] = {35, 36, 39, 40, 42, 44, 71, 73, 76, 77, 90, 92, 94, 96, 98, 100, 102, 104, 106, 108, 110, 112, 114, 116, 118, 120, 122, 124, 126, 128, 130, 132};
constexpr int k07MusicHigh[] = {34, 37, 67, 68, 69, 75, 84};

struct DynamicMusicBag {
    std::vector<int> ids;
    size_t cursor = 0;
    int last = -1;
};
DynamicMusicBag gMusicA, gMusicB, gMusicHigh;
DynamicMusicBag gMusicTeamB, gMusicTeamHigh, gDefenseTeamLow, gDefenseTeamLowExpanded;
DynamicMusicBag gPlayerIntroMusic;
DynamicMusicBag gPostseasonOpeningMusic;
int gOffenseHighPercent = 0;
// 07_TIMEOUT_MODE=1: native 06 remaining-timeout decrease -> shuffled 07 cue.
// 07_TIMEOUT_POOL=0: both 07 pools (156..159); =6: 156/157; =7: 158/159.
// 07's original context-dependent pool 6/7 decision is not yet reconstructed
// for the 06 event payload, so the selection is explicitly configurable.
int gTimeoutMode = 0; // 0 off; 1 playback; 2 trace CallTimeout commands only
int gTimeoutPool = 0;
int gTimeoutVolumePercent = 100; // 0..100; mode 3 scales the 07 target
// 0=none; 1=save/scale/restore native Chant_Volume for the timeout scene;
// 2=legacy experimental sample-index matcher (v1.3 behavior);
// 3=07 native Chant_Volume target, capped at the current level (never boost).
// Modes 1/3 can affect other chants during the same timeout scene.
int gTimeoutVolumeMethod = 0;
int gTimeoutChantSettingsSaved = -1;
int gTimeoutBankMatchMode = 1; // 1=exact selected physical index, 2=any 156..159 while active
int gTimeoutSceneSync = 1; // 1 = native timeout animation; 0 = legacy delay/UI
bool gTimeoutSceneHookReady = false;
bool gDirectorStartHookReady = false;
bool gDirectorFinishedHookReady = false;
int gTimeoutStopOriginal = 1; // 0=no, 1=music only (safe), 2=music + two extra handles
// Runtime hooks are owned by EnhancedAudio, not the rendering/scoreboard code.
void* gAudioClockTrampoline = nullptr;
void* gAudioUiTrampoline = nullptr;
volatile LONG gAudioServiceBusy = 0;
volatile LONG gAudioServiceLastTick = 0;
bool gTimeoutBridgeReady = false;
// Delayed AEMS bank callbacks may run on a different thread. A TLS marker
// around C_Chant_Music therefore cannot identify the eventual physical voice.
// Instead, recognize only the currently selected timeout sample while the
// native timeout voice is active, without changing any mixer/global controls.
bool gTimeoutVolumeHookReady = false;
bool gTimeoutVoiceObserverReady = false;
bool gTimeoutDispatchHookReady = false;
volatile PVOID gTimeoutDispatchInFlight = nullptr;
volatile LONG gTimeoutDispatchAttempts = 0;
volatile LONG gTimeoutDispatchFirst = kUnknownDispatchStatus;
volatile LONG gTimeoutDispatchLast = kUnknownDispatchStatus;
bool gTimeoutChantLevelActive = false;
int gTimeoutChantLevelSaved = -1;
int gTimeoutChantLevelApplied = -1;
volatile LONG gTimeoutPhysicalCalls = 0;
LONG gTimeoutPhysicalBaseline = 0;
volatile LONG gTimeoutSelectedSampleId = -1;
volatile LONG gTimeoutGainApplications = 0;
volatile LONG gTimeoutBankMatches = 0;
LONG gTimeoutCueGainBaseline = 0;
LONG gTimeoutCueMatchBaseline = 0;
bool gTimeoutCueGainLogged = false;
DWORD gTimeoutMinGapMs = 8000;
DWORD gTimeoutDelayMs = 450;
timeout_acceptance::Gate gTimeoutGate;
timeout_acceptance::SceneLatch gTimeoutSceneLatch;
DynamicMusicBag gTimeoutBag;
void* gTimeoutHandle = nullptr;
// Scene hooks request cleanup through the game-thread service. Legacy mode
// (sceneSync=0) also accepts the old frontend cancellation hints.
volatile LONG gTimeoutPresentationEndRequested = 0;
DWORD gTimeoutAcceptedAt = 0;
int gTimeoutAcceptedSide = -1;
volatile LONG gTimeoutPhase = 0; // 0=idle, 1=accepted/pending, 2=playing
volatile LONG gTimeoutRequestQuietTick = 0;
volatile LONG gTimeoutRequestQuietArmed = 0;
constexpr DWORD kTimeoutUnacceptedQuietMs = 2500;
bool gTimeoutClockHintLogged = false;
DWORD gTimeoutCueStartedAt = 0;
DWORD gTimeoutClockAtPlay = 0xFFFFFFFFu;
DWORD gTimeoutLastObservedClock = 0xFFFFFFFFu;
DWORD gTimeoutMaxCueMs = 20000;
constexpr DWORD kTimeoutClockResumeGraceMs = 600;
volatile LONG gTimeoutLogCount = 0;
constexpr LONG kMaxTimeoutLogs = 100;

constexpr uintptr_t kMusicAChantCall06 = 0x00442F50;
constexpr uintptr_t kMusicBChantCall06 = 0x00442EDF;
volatile LONG gMusicLogCount = 0;
constexpr LONG kMaxMusicLogEntries = 2000;

std::array<int, 37> gManualChantMap = {}; // -1 absent, explicit mapping otherwise

// Native Live 07 ditties.bin pool 8. These are loop-pair request IDs,
// not necessarily in-game player/pregame introductions. The original
// 07 presentation intro/outro one-shots are a separate subsystem.
std::array<int, 22> gIntroBag = {{
    134,135,136,137,138,139,140,141,142,143,144,
    145,146,147,148,149,150,151,152,153,154,155
}};
size_t gIntroNext = gIntroBag.size();
int gIntroLast = -1;
// Mode 3: one shuffled bag for each 07 request family. No direct bank edits.
std::array<int, 5> gLowRequests = {{11, 14, 15, 16, 17}};
std::array<int, 8> gMediumRequests = {{12, 18, 19, 20, 21, 22, 23, 24}};
std::array<int, 8> gHighRequests = {{13, 25, 26, 27, 28, 29, 30, 31}};
size_t gLowNext = gLowRequests.size();
size_t gMediumNext = gMediumRequests.size();
size_t gHighNext = gHighRequests.size();
int gLastLowRequest = -1;
int gLastMediumRequest = -1;
int gLastHighRequest = -1;
constexpr LONG kMaxChantLogEntries = 20000;
// Native 06 0x00433D50 randomly chooses 184..197. In the original 06 ABK
// these are intro+loop samples; the 07 ABK groups intro+loop at 134..155.
// This preserves the 14-choice distribution but does NOT claim exact
// content correspondence between the two games.
constexpr int k06LongFormFirst = 184;
constexpr int k06LongFormLast = 197;
constexpr int k07LongFormFirst = 134;
int Translate06Request(int requestId) {
    if (requestId >= k06LongFormFirst && requestId <= k06LongFormLast)
        return k07LongFormFirst + (requestId - k06LongFormFirst);
    return requestId;
}

// Expected original Live 06 values, verified in supplied nbalive06.exe.
constexpr uint32_t kOriginalA[kCountA] = {
    33,35,40,42,44,46,48,50,52,54,145,147,149,150,152,154,
    155,157,158,159,161,163,165,166,167,169,171,173,175,177,179,181
};
constexpr uint32_t kOriginalB[kCountB] = {
    34,36,37,38,39,41,43,45,47,49,51,53,55,56,57,58,59,
    144,146,148,151,153,156,160,162,164,168,170,172,174,176,178,180,182,183
};

// Native 07 ditties.bin sources: pool 0 (27 entries), pool 1 (34 entries,
// two inactive requests 2/5), and pool 2 (9 entries, two inactive 0/3).
// All 66 active one-shots from the native category!=3 selector are packed
// into the original 06 32+35 slots. One duplicate ID 38 is necessary to
// fill 67 slots; 07's separate three-intensity selection cannot be fully
// reproduced with 06's original two fixed-length pool arrays.
constexpr uint32_t kNative07OffenseA[kCountA] = {
    38,41,43,86,87,91,93,95,97,99,101,103,105,107,109,111,113,
    115,117,119,121,123,125,127,129,131,133,
    34,37,67,68,69
};
constexpr uint32_t kNative07OffenseB[kCountB] = {
    35,36,39,40,42,44,71,73,76,77,90,92,94,96,98,100,102,104,
    106,108,110,112,114,116,118,120,122,124,126,128,130,132,
    75,84,38
};

// Experimental playlist subset for 07's generic xditties.
// Chosen only from type-1 (one-shot) entries in 07's ABK. The 134..155
// type-2 intro+loop range is intentionally excluded to avoid long introductions
// playing where short gameplay ditties are expected.
// NOTE: Exact sound categories have NOT been established without the 07 AST.
constexpr uint32_t kExperimental07[kCountA + kCountB] = {
    67,68,69,71,73,75,76,77,78,79,81,82,83,84,86,87,
    90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,
    106,107,108,109,110,111,112,113,114,115,116,117,118,119,
    120,121,122,123,124,125,126,127,128,129,130,131,132,133,
    156,157,158,159,160,161,162
};

void Log(const char* message) {
    OutputDebugStringA(message);
    HANDLE file = CreateFileA(".\\EnhancedAudio.log", FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, message, static_cast<DWORD>(std::strlen(message)), &written, nullptr);
    CloseHandle(file);
}

bool IsLive06() {
    return FM::GetEntryPoint() == 0x40109F &&
        patch::GetFloat(0x00BD832C) == 1.3333334f;
}

bool ReadExactly(HANDLE file, void* bytes, DWORD count) {
    DWORD read = 0;
    return ReadFile(file, bytes, count, &read, nullptr) && read == count;
}

// Validate a specific known Live 07 xditties sample table; don't mistake the
// Live 06 bank for 07, or apply the mapping to a custom/unknown ABK.
bool Validate07Bank(const char* bankPath, const char* streamPath) {
    HANDLE file = CreateFileA(bankPath,
        GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        Log("[EnhancedAudio] Missing audio\\aems\\xditties.abk; disabled.\r\n");
        return false;
    }

    LARGE_INTEGER length = {};
    bool ok = GetFileSizeEx(file, &length) && length.QuadPart == 11752;
    std::vector<uint8_t> data;
    if (ok) {
        data.resize(static_cast<size_t>(length.QuadPart));
        ok = ReadExactly(file, data.data(), static_cast<DWORD>(data.size()));
    }
    CloseHandle(file);
    if (!ok) {
        Log("[EnhancedAudio] ABK size/read mismatch; expected stock Live 07 xditties. Disabled.\r\n");
        return false;
    }

    constexpr size_t kTable = 0xD4C;
    constexpr size_t kRecord = kTable + 4;
    if (std::memcmp(data.data(), "ABKC", 4) != 0 ||
        std::memcmp(data.data() + 4, "\x01\x01\x01\x00", 4) != 0 ||
        data[kTable] != 187 || data[kTable+1] != 0 ||
        data[kTable+2] != 0 || data[kTable+3] != 0) {
        Log("[EnhancedAudio] 07 ABK header/sample table mismatch; disabled.\r\n");
        return false;
    }
    // Read the entire slot type table for logging fixed, pooled, and calculated
    // game-side requests. Never assume a requested event ID is a sample ID.
    for (size_t id = 0; id < 187; ++id) {
        const size_t record = kRecord + 12 * id;
        if (record + 12 > data.size()) return false;
        g07SampleTypes[id] = data[record];
    }
    for (uint32_t id : kExperimental07) {
        const size_t offset = kRecord + 12 * id;
        if (offset + 12 > data.size() || data[offset] != 1) {
            Log("[EnhancedAudio] Target sample is not a 07 one-shot; disabled.\r\n");
            return false;
        }
    }
    // Validate the target intro+loop group too; don't apply a partially
    // compatible mapping to an altered 07 bank.
    for (int id = k07LongFormFirst;
         id <= k07LongFormFirst + (k06LongFormLast - k06LongFormFirst); ++id) {
        if (g07SampleTypes[id] != 2) {
            Log("[EnhancedAudio] 07 intro/loop mapping signature mismatch; disabled.\r\n");
            return false;
        }
    }
    // The native offense preset is validated independently, even if the
    // legacy experimental pool remains the selected startup preset.
    for (uint32_t id : kNative07OffenseA) {
        if (g07SampleTypes[id] != 1) return false;
    }
    for (uint32_t id : kNative07OffenseB) {
        if (g07SampleTypes[id] != 1) return false;
    }
    for (int id : gIntroBag) {
        if (g07SampleTypes[id] != 2) return false;
    }
    DWORD attrs = GetFileAttributesA(streamPath);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        Log("[EnhancedAudio] Missing companion xditties.ast; disabled.\r\n");
        return false;
    }
    return true;
}


bool InitDynamicMusic() {
    for (int id : k07MusicA) if (g07SampleTypes[id] != 1) return false;
    for (int id : k07MusicB) if (g07SampleTypes[id] != 1) return false;
    for (int id : k07MusicHigh) if (g07SampleTypes[id] != 1) return false;
    gMusicA.ids.assign(std::begin(k07MusicA), std::end(k07MusicA));
    gMusicB.ids.assign(std::begin(k07MusicB), std::end(k07MusicB));
    gMusicHigh.ids.assign(std::begin(k07MusicHigh), std::end(k07MusicHigh));
    for (auto* bag : {&gMusicA, &gMusicB, &gMusicHigh}) {
        bag->cursor = bag->ids.size();
        bag->last = -1;
    }
    gOffenseHighPercent = 0;
    return true;
}

bool IsReadable(const void* p, size_t bytes) {
    MEMORY_BASIC_INFORMATION info = {};
    if (VirtualQuery(p, &info, sizeof(info)) != sizeof(info) ||
        info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    uintptr_t start = reinterpret_cast<uintptr_t>(p);
    uintptr_t end = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
    return start <= end && bytes <= end - start;
}

// Both literals must be writable before the startup code changes either one.
// Restore permissions in reverse order because the two literals may share a page.
class AssetNamePair {
public:
    AssetNamePair(uintptr_t first, const char* firstOriginal,
                  uintptr_t second, const char* secondOriginal)
        : first_(reinterpret_cast<char*>(first)), second_(reinterpret_cast<char*>(second)),
          firstSize_(std::strlen(firstOriginal) + 1), secondSize_(std::strlen(secondOriginal) + 1) {
        if (!IsReadable(first_, firstSize_) || !IsReadable(second_, secondSize_) ||
            std::memcmp(first_, firstOriginal, firstSize_) != 0 ||
            std::memcmp(second_, secondOriginal, secondSize_) != 0)
            return;
        firstProtected_ = VirtualProtect(first_, firstSize_, PAGE_READWRITE, &firstProtection_) != 0;
        if (firstProtected_)
            secondProtected_ = VirtualProtect(second_, secondSize_, PAGE_READWRITE, &secondProtection_) != 0;
    }

    AssetNamePair(const AssetNamePair&) = delete;
    AssetNamePair& operator=(const AssetNamePair&) = delete;

    ~AssetNamePair() {
        DWORD ignored = 0;
        if (secondProtected_)
            VirtualProtect(second_, secondSize_, secondProtection_, &ignored);
        if (firstProtected_)
            VirtualProtect(first_, firstSize_, firstProtection_, &ignored);
    }

    explicit operator bool() const { return secondProtected_; }

    void Apply(const char* first, const char* second) {
        if (!secondProtected_ || std::strlen(first) + 1 != firstSize_ ||
            std::strlen(second) + 1 != secondSize_)
            return;
        std::memcpy(first_, first, firstSize_);
        std::memcpy(second_, second, secondSize_);
    }

private:
    char* first_;
    char* second_;
    size_t firstSize_;
    size_t secondSize_;
    DWORD firstProtection_ = 0;
    DWORD secondProtection_ = 0;
    bool firstProtected_ = false;
    bool secondProtected_ = false;
};

bool HasAsset(const char* path) {
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    return GetFileAttributesExA(path, GetFileExInfoStandard, &data) &&
        !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
        (data.nFileSizeHigh != 0 || data.nFileSizeLow != 0);
}

bool gHybridScenesSelected = false;
bool gLineupSceneProfileSelected = false;

void InitializeLive07Cutscenes() {
    if (!live07features06::Read().cutscenes)
        return;
    const bool useLineupScenes =
        HasAsset(".\\scripter\\scdatl.sbk") &&
        HasAsset(".\\scripter\\xscriptl.viv");
    if (!useLineupScenes)
        Log("[Presentation] 07 lineup scene pair missing. Trying the standard hybrid.\r\n");
    if (!useLineupScenes &&
        (!HasAsset(".\\scripter\\scdat7.sbk") || !HasAsset(".\\scripter\\xscript7.viv"))) {
        Log("[Presentation] Missing Live 07 scene asset pair. Using stock Live 06 scenes.\r\n");
        return;
    }
    AssetNamePair names(0x00BCB788, "%s\\scdata.sbk", 0x00BCA378, "xscripts.viv");
    if (!names) {
        Log("[Presentation] Live 06 scene filenames could not be redirected.\r\n");
        return;
    }
    names.Apply(useLineupScenes ? "%s\\scdatl.sbk" : "%s\\scdat7.sbk",
        useLineupScenes ? "xscriptl.viv" : "xscript7.viv");
    gHybridScenesSelected = true;
    gLineupSceneProfileSelected = useLineupScenes;
    Log(useLineupScenes ?
        "[Presentation] Live 07 pre-tip huddle scene profile selected.\r\n" :
        "[Presentation] Live 07 hybrid scene assets selected.\r\n");
}

bool WritePool(uintptr_t address, const uint32_t* values, size_t count) {
    const size_t bytes = count * sizeof(uint32_t);
    DWORD oldProtect = 0;
    void* destination = reinterpret_cast<void*>(address);
    if (!VirtualProtect(destination, bytes, PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;
    std::memcpy(destination, values, bytes);
    DWORD ignored = 0;
    VirtualProtect(destination, bytes, oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), destination, bytes);
    return true;
}


#if defined(_M_IX86)
// Original: __thiscall(ECX=eventData, stack int requestId), RET 4,
// returns the eventData pointer in EAX. __fastcall's spare EDX argument
// preserves the native register/stack ABI at a patched CALL site.
using ChantWrapperFn = void* (__thiscall*)(void*, int);
using Selector06Fn = void* (__thiscall*)(void*, int, int);
using TimeoutSubmit06Fn = void* (__thiscall*)(void*, void*);
using EventAllocate06Fn = void* (__cdecl*)(int);
using EventEnd06Fn = void (__thiscall*)(void*);
using EventRelease06Fn = void (__cdecl*)(void*);
using GameClock06Fn = unsigned int (__thiscall*)(void*);
using GetTeamFromSide06Fn = void* (__stdcall*)(void*, int);
using GetTeamTimeouts06Fn = int (__stdcall*)(int);
using UiEvent06Fn = int (__cdecl*)(void*,const char*,const char*,const char*,
                                    const char*,const char*,const char*,const char*);
using StopGameManaged06Fn = void (__thiscall*)(void*);
using BankSamplePlay06Fn = int (__cdecl*)(int, int, void*);
using AemsSubmit06Fn = int (__cdecl*)(void*,void*,void*);
using AemsVoiceCreate06Fn = int (__cdecl*)(void*,void*,int,int,void*);
using ModuleEventStart06Fn = void (__cdecl*)(void*, void*, void*);
using SampleHelper06Fn = int (__cdecl*)(void*, void*);
constexpr uintptr_t kModuleEventStart06 = 0x007287C5;
bool FilterTeamSoundTest06(void* payload, void* description);
void TickTeamSoundTest06();
void StopTeamSoundTest06();
void TraceTeamSoundSample06(int bank, int sample);
void NoteTeamSoundSubmit06(void* payload, int status);
void NoteTeamSoundGraph06(void* event, void* payload, void* description);
void* DispatchTeamGameplay06(void* eventData, int request, uintptr_t caller);
bool PrepareAutomaticTeamBank06();
int GenericTeamFallback06(uintptr_t caller, int teamRequest);
constexpr uintptr_t kSampleHelper06 = 0x0072828A;
void* gSampleHelperTrampoline = nullptr;
thread_local const void* gExpectedTimeoutPayload06 = nullptr;
thread_local const void* gExpectedPlayerIntroPayload06 = nullptr;
thread_local void* gPlayerIntroDispatch06 = nullptr;
thread_local void* gOutroDispatch06 = nullptr;
thread_local const void* gExpectedOutroPayload06 = nullptr;
thread_local unsigned gOwnedTimeoutHelperEpoch06 = 0;
struct TimeoutOwnedRange06 { uintptr_t begin = 0, end = 0; };
struct TimeoutListenerObservation06 {
    void* description = nullptr;
    int before = -1, limit = -1, after = -1;
    unsigned mapped = 0;
    unsigned retired = 0;
    int afterRetire = -1;
};
struct TimeoutOwnedVoice06 { int bank = -1, sample = -1, status = 0, level = -1; };
struct TimeoutRoute06 {
    unsigned epoch = 0, bound = 0, callbackCount = 0, ranges = 0;
    unsigned helpers = 0, voices = 0;
    int lastBank = -1, lastSample = -1, lastResult = 0;
    void* event = nullptr;
    TimeoutListenerObservation06 listeners[4] = {};
    TimeoutOwnedRange06 allocations[4] = {};
    TimeoutOwnedVoice06 physical[4] = {};
};
SRWLOCK gTimeoutRouteLock06 = SRWLOCK_INIT;
TimeoutRoute06 gTimeoutRoute06;
bool gTimeoutInstanceReleaseReady06 = false;

template <typename T> bool ReadRouteField06(const void* base, size_t offset, T& out) {
    const auto p = reinterpret_cast<uintptr_t>(base);
    if (!p || p > (std::numeric_limits<uintptr_t>::max)() - offset ||
        !IsReadable(reinterpret_cast<void*>(p + offset), sizeof(T))) return false;
    std::memcpy(&out, reinterpret_cast<void*>(p + offset), sizeof(T));
    return true;
}

// Mirror the native unload path at 0x72894E..0x72895D for this one event
// class only: mark its instance for teardown, then call 0x727642. That
// routine removes callbacks/list entries, destroys sample helpers, ends
// child events, decrements the real instance count and frees the graph.
// Never write the count or raise the limit to bypass channel occupancy.
unsigned RetireOccupiedChantGraph06(void* description, void* newEvent) {
    if (!gTimeoutInstanceReleaseReady06) return 0;
    using LockFn = void (__cdecl*)();
    using DestroyFn = int (__cdecl*)(void*);
    reinterpret_cast<LockFn>(0x00726EDE)();
    unsigned retired = 0;
    for (unsigned i = 0; i < 4; ++i) {
        int16_t count = 0, limit = 0;
        uint32_t size = 0, offset = 0;
        void* instance = nullptr; void* ownerDescription = nullptr;
        void* allocation = nullptr; void* oldEvent = nullptr;
        if (!ReadRouteField06(description, 0x1C, count) ||
            !ReadRouteField06(description, 0x1E, limit) ||
            limit <= 0 || count < limit ||
            !ReadRouteField06(description, 0x30, size) || size < 16 || size > 16 * 1024 * 1024 ||
            !ReadRouteField06(description, 0x34, offset) || offset > size - 16 ||
            !ReadRouteField06(description, 0x38, instance) || !instance ||
            !ReadRouteField06(instance, offset, ownerDescription) || ownerDescription != description ||
            !ReadRouteField06(instance, offset + 4, allocation) || allocation != instance ||
            !ReadRouteField06(instance, offset + 8, oldEvent) || !oldEvent || oldEvent == newEvent)
            break;
        const auto base = reinterpret_cast<uintptr_t>(instance);
        if (base > (std::numeric_limits<uintptr_t>::max)() - size) break;
        const auto bookkeeping = base + offset;
        const uint32_t end = 1;
        if (!WritePool(bookkeeping + 0x0C, &end, 1)) break;
        reinterpret_cast<DestroyFn>(0x00727642)(reinterpret_cast<void*>(bookkeeping));
        ++retired;
        // Do not access the freed instance or cached next pointer. Native
        // teardown can recursively end child events; reacquire the head.
        void* head = nullptr;
        if (!ReadRouteField06(description, 0x38, head) || head == instance) break;
    }
    reinterpret_cast<LockFn>(0x00726EEC)();
    return retired;
}

void ResetTimeoutRoute06() {
    AcquireSRWLockExclusive(&gTimeoutRouteLock06);
    unsigned epoch = gTimeoutRoute06.epoch + 1;
    if (!epoch) epoch = 1;
    gTimeoutRoute06 = {};
    gTimeoutRoute06.epoch = epoch;
    ReleaseSRWLockExclusive(&gTimeoutRouteLock06);
}

// 0x7287C5 takes (native event, payload, module-event descriptor). It can
// return without allocation when descriptor+1Ch >= descriptor+1Eh. Capture
// that outcome and map only graph allocations whose bookkeeping explicitly
// names this native event. A timeout-owned start may first retire the old
// instance through native cleanup; limits and counters are never patched.
void __cdecl TimeoutModuleEventStart06(void* event, void* payload, void* description) {
    if (FilterTeamSoundTest06(payload, description)) return;
    const bool ours = gExpectedTimeoutPayload06 && payload == gExpectedTimeoutPayload06;
    const bool intro = gExpectedPlayerIntroPayload06 && payload == gExpectedPlayerIntroPayload06;
    const bool outro = gExpectedOutroPayload06 && payload == gExpectedOutroPayload06;
    if (outro && !ours && !intro) {
        const unsigned retired = RetireOccupiedChantGraph06(description, event);
        reinterpret_cast<ModuleEventStart06Fn>(kModuleEventStart06)(event, payload, description);
        if (retired) Log("[Presentation] OUTRO previous chant graph retired through native teardown.\r\n");
        return;
    }
    if (intro && !ours) {
        const unsigned retired = RetireOccupiedChantGraph06(description, event);
        reinterpret_cast<ModuleEventStart06Fn>(kModuleEventStart06)(event, payload, description);
        if (retired) Log("[Presentation] PLAYER_INTRO previous chant graph retired through native teardown.\r\n");
        return;
    }
    TimeoutListenerObservation06 observation;
    observation.description = description;
    int16_t before = -1, limit = -1, after = -1;
    if (ours) {
        ReadRouteField06(description, 0x1C, before);
        ReadRouteField06(description, 0x1E, limit);
        observation.retired = RetireOccupiedChantGraph06(description, event);
        int16_t available = -1;
        ReadRouteField06(description, 0x1C, available);
        observation.afterRetire = available;
    }
    reinterpret_cast<ModuleEventStart06Fn>(kModuleEventStart06)(event, payload, description);
    NoteTeamSoundGraph06(event, payload, description);
    if (!ours) return;
    ReadRouteField06(description, 0x1C, after);
    observation.before = before; observation.limit = limit; observation.after = after;
    uint32_t size = 0, bookkeeping = 0;
    void* instance = nullptr;
    TimeoutOwnedRange06 found[4] = {};
    unsigned count = 0;
    if (ReadRouteField06(description, 0x30, size) && size >= 16 && size <= 16 * 1024 * 1024 &&
        ReadRouteField06(description, 0x34, bookkeeping) && bookkeeping <= size - 16 &&
        ReadRouteField06(description, 0x38, instance)) {
        for (unsigned i = 0; instance && i < 16; ++i) {
            void* next = nullptr; void* owner = nullptr; void* allocation = nullptr;
            void* native = nullptr;
            if (!ReadRouteField06(instance, 0, next)) break;
            if (ReadRouteField06(instance, bookkeeping, owner) && owner == description &&
                ReadRouteField06(instance, bookkeeping + 4, allocation) && allocation == instance &&
                ReadRouteField06(instance, bookkeeping + 8, native) && native == event) {
                const auto start = reinterpret_cast<uintptr_t>(instance);
                if (count < 4 && start <= (std::numeric_limits<uintptr_t>::max)() - size)
                    found[count++] = {start, start + size};
            }
            if (next == instance) break;
            instance = next;
        }
    }
    observation.mapped = count;
    AcquireSRWLockExclusive(&gTimeoutRouteLock06);
    gTimeoutRoute06.event = event;
    const unsigned index = gTimeoutRoute06.callbackCount++;
    if (index < 4) gTimeoutRoute06.listeners[index] = observation;
    for (unsigned i = 0; i < count && gTimeoutRoute06.ranges < 4; ++i)
        gTimeoutRoute06.allocations[gTimeoutRoute06.ranges++] = found[i];
    ReleaseSRWLockExclusive(&gTimeoutRouteLock06);
}

// Subscribe at the existing C_Chant_Music listener's callback field. This
// uses the same native event mutex as registration/dispatch, installs only
// over the verified module callback, and forwards each callback exactly once.
void BindTimeoutRouteObserver06(void* descriptor) {
    using MutexFn = int (__cdecl*)();
    reinterpret_cast<MutexFn>(0x007219AD)();
    void* definition = nullptr; void* node = nullptr;
    unsigned bound = 0;
    if (ReadRouteField06(descriptor, 0, definition) &&
        ReadRouteField06(definition, 0, node)) {
        for (unsigned i = 0; node && i < 16; ++i) {
            void* next = nullptr; uintptr_t callback = 0;
            if (!ReadRouteField06(node, 0, next) || !ReadRouteField06(node, 8, callback)) break;
            const auto thunk = reinterpret_cast<uintptr_t>(&TimeoutModuleEventStart06);
            if (callback == thunk) ++bound;
            else if (callback == kModuleEventStart06) {
                const uint32_t target = static_cast<uint32_t>(thunk);
                if (WritePool(reinterpret_cast<uintptr_t>(node) + 8, &target, 1)) ++bound;
            }
            if (next == node) break;
            node = next;
        }
    }
    reinterpret_cast<MutexFn>(0x007219BE)();
    AcquireSRWLockExclusive(&gTimeoutRouteLock06);
    gTimeoutRoute06.bound = bound;
    ReleaseSRWLockExclusive(&gTimeoutRouteLock06);
}

int __cdecl TimeoutOwnedSampleHelper06(void* node, void* input) {
    unsigned epoch = 0;
    const auto address = reinterpret_cast<uintptr_t>(node);
    AcquireSRWLockShared(&gTimeoutRouteLock06);
    const LONG phase = InterlockedCompareExchange(&gTimeoutPhase, 0, 0);
    for (unsigned i = 0; (phase == 1 || phase == 2) && i < gTimeoutRoute06.ranges; ++i) {
        const auto& range = gTimeoutRoute06.allocations[i];
        if (address >= range.begin && address < range.end) {
            epoch = gTimeoutRoute06.epoch;
            break;
        }
    }
    ReleaseSRWLockShared(&gTimeoutRouteLock06);
    const unsigned previous = gOwnedTimeoutHelperEpoch06;
    gOwnedTimeoutHelperEpoch06 = epoch;
    const int result = reinterpret_cast<SampleHelper06Fn>(gSampleHelperTrampoline)(node, input);
    gOwnedTimeoutHelperEpoch06 = previous;
    if (epoch) {
        void* module = nullptr; int bank = -1, sample = -1;
        if (ReadRouteField06(node, 0, module)) ReadRouteField06(module, 0x40, bank);
        ReadRouteField06(input, 4, sample);
        AcquireSRWLockExclusive(&gTimeoutRouteLock06);
        if (gTimeoutRoute06.epoch == epoch) {
            ++gTimeoutRoute06.helpers;
            gTimeoutRoute06.lastBank = bank;
            gTimeoutRoute06.lastSample = sample;
            gTimeoutRoute06.lastResult = result;
        }
        ReleaseSRWLockExclusive(&gTimeoutRouteLock06);
    }
    return result;
}

void LogTimeoutRoute06() {
    AcquireSRWLockShared(&gTimeoutRouteLock06);
    const TimeoutRoute06 snapshot = gTimeoutRoute06;
    ReleaseSRWLockShared(&gTimeoutRouteLock06);
    char line[320] = {};
    sprintf_s(line, sizeof(line),
        "[EnhancedAudio] TIMEOUT ROUTE bound=%u callbacks=%u mappedGraphs=%u "
        "ownedHelpers=%u ownedVoices=%u lastBank=%d lastSample=%d helperResult=%d.\r\n",
        snapshot.bound, snapshot.callbackCount, snapshot.ranges, snapshot.helpers,
        snapshot.voices, snapshot.lastBank, snapshot.lastSample, snapshot.lastResult);
    Log(line);
    for (unsigned i = 0; i < snapshot.callbackCount && i < 4; ++i) {
        const auto& event = snapshot.listeners[i];
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT EVENT #%u instancesBefore=%d limit=%d "
            "retired=%u afterRetire=%d instancesAfter=%d mapped=%u.\r\n", i + 1, event.before,
            event.limit, event.retired, event.afterRetire, event.after, event.mapped);
        Log(line);
    }
    for (unsigned i = 0; i < snapshot.voices && i < 4; ++i) {
        const auto& voice = snapshot.physical[i];
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT OWNED VOICE #%u bank=%d sample=%d "
            "createStatus=%d levelByte=%d.\r\n", i + 1,
            voice.bank, voice.sample, voice.status, voice.level);
        Log(line);
    }
}
using ChantVolume06Fn = void (__cdecl*)(int);
struct AemsControlRef06 { void* object = nullptr; int generation = -6; };
struct AemsControlName06 { const char* name; uint32_t hash; };
static_assert(sizeof(AemsControlRef06) == 8, "06 AEMS control descriptor ABI");
static_assert(sizeof(AemsControlName06) == 8, "06 AEMS name/hash ABI");
using AemsControlRegister06Fn = int (__thiscall*)(AemsControlRef06*, const AemsControlName06*);
using AemsControlSet06Fn = int (__cdecl*)(AemsControlRef06*, const int*);
AemsControlRef06 gTimeoutFadeControl;
const AemsControlName06 kTimeoutFadeName = {"Kill_Chant_Fade", 0x177F2BBB};
bool gTimeoutFadeFailureLogged = false;

// Native 07 0x47FF20 writes zero before C_Chant_Music. Use the matching
// 06 registration/set APIs, not a 07 global address. Clear only on start;
// 06 gameplay does not have 07's automatic reset after a global fade=1.
bool ResetTimeoutFade06() {
    const int zero = 0;
    const auto set = reinterpret_cast<AemsControlSet06Fn>(kAemsControlSet06);
    int status = set(&gTimeoutFadeControl, &zero);
    if (status < 0) {
        const int registration = reinterpret_cast<AemsControlRegister06Fn>(
            kAemsControlRegister06)(&gTimeoutFadeControl, &kTimeoutFadeName);
        status = registration < 0 ? registration : set(&gTimeoutFadeControl, &zero);
    }
    int actual = -1;
    if (status >= 0 && gTimeoutFadeControl.object &&
        IsReadable(gTimeoutFadeControl.object, 8))
        std::memcpy(&actual, static_cast<uint8_t*>(gTimeoutFadeControl.object) + 4, 4);
    if (status >= 0 && actual == 0) return true;
    if (!gTimeoutFadeFailureLogged) {
        char line[180] = {};
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT fade reset unavailable status=%d value=%d; "
            "continuing without control reset.\r\n", status, actual);
        Log(line);
        gTimeoutFadeFailureLogged = true;
    }
    return false;
}


uint32_t NextDefenseRandomLocked() {
    // Called under gDefenseBagLock; zero would cause xorshift to stick.
    if (!gDefenseRng) gDefenseRng = 0x5C91E1A7;
    gDefenseRng ^= gDefenseRng << 13;
    gDefenseRng ^= gDefenseRng >> 17;
    gDefenseRng ^= gDefenseRng << 5;
    return gDefenseRng;
}


int PickFromBagLocked(DynamicMusicBag& bag) {
    if (bag.ids.empty()) return -1;
    if (bag.cursor >= bag.ids.size()) {
        for (size_t n = bag.ids.size(); n > 1; --n) {
            const size_t j = NextDefenseRandomLocked() % n;
            std::swap(bag.ids[n - 1], bag.ids[j]);
        }
        if (bag.ids.size() > 1 && bag.ids[0] == bag.last) {
            for (size_t i = 1; i < bag.ids.size(); ++i) {
                if (bag.ids[i] != bag.last) {
                    std::swap(bag.ids[0], bag.ids[i]);
                    break;
                }
            }
        }
        bag.cursor = 0;
    }
    const int id = bag.ids[bag.cursor++];
    bag.last = id;
    return id;
}

int NextDynamicMusicRequest(uintptr_t caller, bool& highPoolUsed) {
    const bool teamAvailable = PrepareAutomaticTeamBank06();
    AcquireSRWLockExclusive(&gDefenseBagLock);
    highPoolUsed = gOffenseHighPercent > 0 &&
        static_cast<int>(NextDefenseRandomLocked() % 100) < gOffenseHighPercent;
    DynamicMusicBag& bag = highPoolUsed ? (teamAvailable ? gMusicTeamHigh : gMusicHigh) :
        (caller == kMusicAChantCall06 ? gMusicA : (teamAvailable ? gMusicTeamB : gMusicB));
    const int result = PickFromBagLocked(bag);
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    return result;
}

// Own a playback handle just like the original 06 ditty manager at
// 0x00442DB0: end a currently managed voice, then release the handle.
void CleanupTimeoutHandle(void* handle) {
    if (!handle || !IsReadable(handle, sizeof(void*))) return;
    void* voice = nullptr;
    std::memcpy(&voice, handle, sizeof(voice));
    if (voice)
        reinterpret_cast<EventEnd06Fn>(kEventEnd06)(voice);
    reinterpret_cast<EventRelease06Fn>(kEventRelease06)(handle);
}

// Called from our own interception of the native frontend SendEvent entry.
// No native playback/release occurs inside the UI event callback.
void NotifyTimeoutPresentationEvent(const char* name) {
    if (gTimeoutMode != 1 || !gTimeoutBridgeReady || !name) return;
    // Native animation start/end owns the scene-sync lifetime. Generic UI
    // show/unpause events also occur on entry and controller-menu changes.
    if (gTimeoutSceneSync) return;
    if (InterlockedCompareExchange(&gTimeoutPhase, 0, 0) == 0) return;
    if (std::strcmp(name, "ShowOverlaysEvent") == 0 ||
        std::strcmp(name, "ScoreShowEvent") == 0 ||
        std::strcmp(name, "UnPauseEvent") == 0 ||
        std::strcmp(name, "ResumeEvent") == 0) {
        InterlockedExchange(&gTimeoutPresentationEndRequested, 1);
    }
}

void StopExistingGameDitties06();

// Submission quiets the existing native voice but does not authorize a cue.
// A rejected request's suppression expires; accepted counts take over phase 1.
void OnTimeoutRequest(uint32_t eventArgument, uintptr_t caller) {
    StopTeamSoundTest06();
    if (gTimeoutMode == 1 && gTimeoutBridgeReady) {
        InterlockedExchange(&gTimeoutRequestQuietTick, static_cast<LONG>(GetTickCount()));
        InterlockedExchange(&gTimeoutRequestQuietArmed, 1);
        StopExistingGameDitties06();
        Log("[EnhancedAudio] TIMEOUT request: native ditties quieted; awaiting acceptance.\r\n");
        return;
    }
    if (gTimeoutMode != 2) return;
    const LONG n = InterlockedIncrement(&gTimeoutLogCount);
    if (n <= kMaxTimeoutLogs) {
        char line[220] = {};
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT TRACE caller=%08lX event=0x22 arg=%lu.\r\n",
            static_cast<unsigned long>(caller),
            static_cast<unsigned long>(eventArgument));
        Log(line);
    }
}

void StopExistingGameDitties06() {
    if (gTimeoutStopOriginal == 0) return;
    // The original manager owns these handles. Its own cleanup routines
    // also clear their slots, avoiding stale pointers and double releases.
    void* manager = nullptr;
    __try {
        if (IsReadable(reinterpret_cast<void*>(kNativeDittyManager06), sizeof(void*)))
            manager = *reinterpret_cast<void**>(kNativeDittyManager06);
        if (!manager || !IsReadable(manager, 0xA8)) return;
        reinterpret_cast<StopGameManaged06Fn>(kStopGameMusic06)(manager);
        if (gTimeoutStopOriginal >= 2)
            reinterpret_cast<StopGameManaged06Fn>(kStopGameExtra06)(manager);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("[EnhancedAudio] TIMEOUT game-owned ditty stop failed; continuing.\r\n");
        return;
    }
    Log("[EnhancedAudio] TIMEOUT stopped native 06 ditty handles (configured).\r\n");
}

// The backing native control keeps the current 15-bit parameter at +4.
// Verified against NBA Live 06 0x00722204 (set) and 0x00432840 (wrapper).
// Save it on cue start, apply the temporary level, and restore on scene end.
// Do not touch it when the registration object is absent/unreadable.
bool NativeChantLevel06(int& result) {
    result = -1;
    if (!IsReadable(reinterpret_cast<void*>(kChantVolumeObject06), sizeof(void*)))
        return false;
    void* object = *reinterpret_cast<void**>(kChantVolumeObject06);
    if (!object || !IsReadable(object, 8)) return false;
    const int value = *reinterpret_cast<int*>(static_cast<uint8_t*>(object)+4);
    if (value < 0 || value > 32767) return false;
    result = value;
    return true;
}

// 06 0x4B8870 returns [0xCB2A2C]; its +0x58 points at settings.
// 0x4EA3D0(id, 0) reads settings+0xBC+id*4. Native 06 volume setup
// uses id 0x44; corresponding 07 setup uses id 0x47 (0x479848,
// 0x48EB7B). The 07 override is (setting * 0x35000) / 256 = 848*setting.
// This is a control target, not proof of the imported bank's audible gain.
bool ReadDittySetting06(unsigned id, int& setting) {
    setting = -1;
    if (id != 0x44 && id != 0x47) return false;
    constexpr uint8_t ownerGetter[] = {0xA1,0x2C,0x2A,0xCB,0x00,0xC3};
    constexpr uint8_t settingRead[] = {
        0x8B,0x44,0x24,0x04,0x8B,0x84,0x81,0xBC,0x00,0x00,0x00,
        0xC2,0x08,0x00};
    if (!IsReadable(reinterpret_cast<void*>(0x004B8870), sizeof(ownerGetter)) ||
        std::memcmp(reinterpret_cast<void*>(0x004B8870), ownerGetter,
            sizeof(ownerGetter)) != 0 ||
        !IsReadable(reinterpret_cast<void*>(0x004EA3DD), sizeof(settingRead)) ||
        std::memcmp(reinterpret_cast<void*>(0x004EA3DD), settingRead,
            sizeof(settingRead)) != 0 ||
        !IsReadable(reinterpret_cast<void*>(kGlobalSettingsOwner06), sizeof(void*)))
        return false;
    auto owner = *reinterpret_cast<uint8_t**>(kGlobalSettingsOwner06);
    if (!owner || !IsReadable(owner + 0x58, sizeof(void*))) return false;
    auto settings = *reinterpret_cast<uint8_t**>(owner + 0x58);
    const size_t offset = 0xBC + id * sizeof(int);
    if (!settings || !IsReadable(settings + offset, sizeof(int))) return false;
    const int value = *reinterpret_cast<int*>(settings + offset);
    if (value < 0 || value > 16) return false;
    setting = value;
    return true;
}

bool ReadTimeoutChantSetting06(int& setting) {
    return ReadDittySetting06(0x44, setting);
}

// Both shared controls use 848*their own setting in the researched 07
// setup. Retain quieter/mute requests; do not multiply an already-adjusted
// value again. Non-ditty SFX/crowd control setters are not hooked.
int Matched07DittyLevel06(int requested, unsigned settingId) {
    int setting = -1;
    if (!gMatch07DittyVolume || !ReadDittySetting06(settingId, setting)) return requested;
    const int clamped = (std::max)(0, (std::min)(32767, requested));
    return (std::min)(clamped, setting * 848);
}

void __cdecl ChantVolume07Target06(int requested) {
    reinterpret_cast<ChantVolume06Fn>(gChantVolumeTrampoline06)(
        Matched07DittyLevel06(requested, 0x44));
}

void __cdecl ArenaVolume07Target06(int requested) {
    reinterpret_cast<ChantVolume06Fn>(gArenaVolumeTrampoline06)(
        Matched07DittyLevel06(requested, 0x47));
}

void Refresh07DittyVolumes06() {
    if (!gMatch07DittyVolume) return;
    const uintptr_t objects[] = {kChantVolumeObject06, kArenaVolumeObject06};
    const uintptr_t setters[] = {kChantVolumeNative06, kArenaVolumeNative06};
    void* originals[] = {gChantVolumeTrampoline06, gArenaVolumeTrampoline06};
    const unsigned settings[] = {0x44, 0x47};
    for (unsigned i = 0; i < 2; ++i) {
        if (!originals[i]) continue; // this control's hook was not verified
        void* object = nullptr;
        int current = -1;
        if (!ReadRouteField06(reinterpret_cast<void*>(objects[i]), 0, object) ||
            !ReadRouteField06(object, 4, current) || current < 0 || current > 32767)
            continue;
        const int target = Matched07DittyLevel06(current, settings[i]);
        if (target == current) continue;
        reinterpret_cast<ChantVolume06Fn>(setters[i])(target);
        int actual = -1;
        if (ReadRouteField06(object, 4, actual) && actual == target &&
            InterlockedIncrement(&gGlobalVolumeLogCount06) <= 24) {
            char line[180] = {};
            sprintf_s(line, sizeof(line),
                "[EnhancedAudio] 07 VOLUME control=%s previous=%d applied=%d (control-readback).\r\n",
                i == 0 ? "Chant_Volume" : "Arena_Music_Volume", current, actual);
            Log(line);
        }
    }
}

int TimeoutChantTargetLevel(int original, int setting, int percent, int mode) {
    if (original < 0 || original > 32767 || percent < 0 || percent > 100)
        return -1;
    if (mode == 1)
        return static_cast<int>((static_cast<int64_t>(original) * percent + 50) / 100);
    if (mode != 3 || setting < 0 || setting > 16) return -1;
    const int target07 = (setting * 848 * percent + 50) / 100;
    // Retain native muting/ducking if it has already made the level quieter.
    return (std::min)(original, target07);
}

bool BeginTimeoutChantLevel() {
    if ((gTimeoutVolumeMethod != 1 && gTimeoutVolumeMethod != 3) ||
        (gTimeoutVolumeMethod == 1 && gTimeoutVolumePercent == 100))
        return false;
    if (gTimeoutChantLevelActive) return true;
    int original = -1;
    if (!NativeChantLevel06(original)) {
        Log("[EnhancedAudio] TIMEOUT VOLUME: Chant_Volume control unavailable; "
            "native level retained.\r\n");
        return false;
    }
    int setting = -1;
    if (gTimeoutVolumeMethod == 3 && !ReadTimeoutChantSetting06(setting)) {
        Log("[EnhancedAudio] TIMEOUT VOLUME: 06 native setting unavailable; "
            "native level retained.\r\n");
        return false;
    }
    const int level = TimeoutChantTargetLevel(original, setting,
        gTimeoutVolumePercent, gTimeoutVolumeMethod);
    if (level < 0) return false;
    if (level == original) {
        Log("[EnhancedAudio] TIMEOUT VOLUME: current native level already at/below target.\r\n");
        return false;
    }
    reinterpret_cast<ChantVolume06Fn>(kChantVolumeNative06)(level);
    int actual = -1;
    if (!NativeChantLevel06(actual) || actual != level) {
        // If the setter did not reach the AEMS control, do not claim gain.
        reinterpret_cast<ChantVolume06Fn>(kChantVolumeNative06)(original);
        Log("[EnhancedAudio] TIMEOUT VOLUME: native control did not latch; "
            "native level retained.\r\n");
        return false;
    }
    gTimeoutChantLevelSaved = original;
    gTimeoutChantLevelApplied = level;
    gTimeoutChantSettingsSaved = setting;
    gTimeoutChantLevelActive = true;
    char line[240] = {};
    sprintf_s(line, sizeof(line),
        "[EnhancedAudio] TIMEOUT VOLUME mode=%d setting=%d native06=%d "
        "applied=%d scale=%d%% (control-readback; audible level unverified).\r\n",
        gTimeoutVolumeMethod, setting, original, level, gTimeoutVolumePercent);
    Log(line);
    return true;
}

void RestoreTimeoutChantLevel() {
    if (!gTimeoutChantLevelActive) return;
    const int saved = gTimeoutChantLevelSaved;
    gTimeoutChantLevelActive = false;
    gTimeoutChantLevelSaved = -1;
    const int applied = gTimeoutChantLevelApplied;
    gTimeoutChantLevelApplied = -1;
    const int oldSetting = gTimeoutChantSettingsSaved;
    gTimeoutChantSettingsSaved = -1;
    int setting = -1;
    if (oldSetting >= 0 && ReadTimeoutChantSetting06(setting) && setting != oldSetting)
        return; // a changed audio preference supersedes our saved level
    int current = -1;
    // Respect a game/user setting changed while the timeout was active.
    // Also avoid invoking native controls after their registration is gone.
    if (saved >= 0 && saved <= 32767 && NativeChantLevel06(current) &&
        current == applied) {
        reinterpret_cast<ChantVolume06Fn>(kChantVolumeNative06)(saved);
    }
}

// This is *downstream* of AEMS module event dispatch and bank sample
// lookup. It returns the result from the native voice creation routine.
// The callsite includes five stack arguments as proven by the 06 assembly.
// The owner-scoped helper marker is set only after matching a graph
// allocation to the current native event, on the actual helper thread.
int __cdecl TimeoutAemsVoiceCreate06(void* bankBase, void* sampleEntry,
                                    int bankIndex, int sampleIndex,
                                    void* parameters) {
    const int result = reinterpret_cast<AemsVoiceCreate06Fn>(kAemsVoiceCreate06)(
        bankBase, sampleEntry, bankIndex, sampleIndex, parameters);
    const LONG phase = InterlockedCompareExchange(&gTimeoutPhase, 0, 0);
    if (gTimeoutVoiceObserverReady && (phase == 1 || phase == 2)) {
        InterlockedIncrement(&gTimeoutPhysicalCalls);
        if (gOwnedTimeoutHelperEpoch06) {
            uint8_t level = 0;
            const int rawLevel = ReadRouteField06(parameters, 0, level) ? level : -1;
            AcquireSRWLockExclusive(&gTimeoutRouteLock06);
            if (gTimeoutRoute06.epoch == gOwnedTimeoutHelperEpoch06) {
                const unsigned i = gTimeoutRoute06.voices++;
                if (i < 4) gTimeoutRoute06.physical[i] = {bankIndex, sampleIndex, result, rawLevel};
            }
            ReleaseSRWLockExclusive(&gTimeoutRouteLock06);
        }
    }
    return result;
}

// Scope to the two verified C_Chant_Music E8 callsites. This records what
// native AEMS dispatch actually returned, unlike the wrapper's always-nonnull
// event pointer. Nonnegative => submitted, NOT proof of audible playback.
int __cdecl TimeoutAemsSubmit06(void* desc, void* payload, void* eventObject) {
    const void* pending = InterlockedCompareExchangePointer(
        &gTimeoutDispatchInFlight, nullptr, nullptr);
    const bool ours = pending == eventObject && pending && desc == reinterpret_cast<void*>(0x00CAFA0C);
    const bool intro = gPlayerIntroDispatch06 && gPlayerIntroDispatch06 == eventObject &&
        desc == reinterpret_cast<void*>(0x00CAFA0C);
    const bool outro = gOutroDispatch06 && gOutroDispatch06 == eventObject &&
        desc == reinterpret_cast<void*>(0x00CAFA0C);
    if (ours || intro || outro) BindTimeoutRouteObserver06(desc);
    const void* previous = gExpectedTimeoutPayload06;
    const void* previousIntro = gExpectedPlayerIntroPayload06;
    const void* previousOutro = gExpectedOutroPayload06;
    gExpectedTimeoutPayload06 = ours ? payload : nullptr;
    gExpectedPlayerIntroPayload06 = intro ? payload : nullptr;
    gExpectedOutroPayload06 = outro ? payload : nullptr;
    const int result = reinterpret_cast<AemsSubmit06Fn>(kAemsSubmit06)(desc, payload, eventObject);
    if (desc == reinterpret_cast<void*>(0x00CAFA0C)) NoteTeamSoundSubmit06(payload, result);
    gExpectedTimeoutPayload06 = previous;
    gExpectedPlayerIntroPayload06 = previousIntro;
    gExpectedOutroPayload06 = previousOutro;
    if (ours) {
        const LONG attempt = InterlockedIncrement(&gTimeoutDispatchAttempts);
        if (attempt == 1) InterlockedExchange(&gTimeoutDispatchFirst, result);
        InterlockedExchange(&gTimeoutDispatchLast, result);
    }
    return result;
}

void StopTimeoutAudio(const char* reason, DWORD now) {
    void* handle = nullptr;
    AcquireSRWLockExclusive(&gDefenseBagLock);
    handle = gTimeoutHandle;
    gTimeoutHandle = nullptr;
    gTimeoutGate.CancelPending();
    gTimeoutSceneLatch.Stop();
    InterlockedExchange(&gTimeoutRequestQuietArmed, 0);
    const DWORD elapsed = gTimeoutCueStartedAt ? now - gTimeoutCueStartedAt : 0;
    gTimeoutCueStartedAt = 0;
    gTimeoutClockAtPlay = 0xFFFFFFFFu;
    gTimeoutAcceptedAt = 0;
    gTimeoutAcceptedSide = -1;
    InterlockedExchange(&gTimeoutSelectedSampleId, -1);
    InterlockedExchange(&gTimeoutPhase, 0);
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    CleanupTimeoutHandle(handle);
    RestoreTimeoutChantLevel();
    if (handle) {
        char line[320] = {};
        const LONG matched = InterlockedCompareExchange(&gTimeoutBankMatches, 0, 0) -
            gTimeoutCueMatchBaseline;
        const LONG gain = InterlockedCompareExchange(&gTimeoutGainApplications, 0, 0) -
            gTimeoutCueGainBaseline;
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT STOP reason=%s tick=%lu elapsedMs=%lu "
            "bankSampleMatches=%ld volumeApplied=%ld physicalCalls=%ld.\r\n",
            reason, static_cast<unsigned long>(now), static_cast<unsigned long>(elapsed), matched, gain,
            InterlockedCompareExchange(&gTimeoutPhysicalCalls, 0, 0) -
                gTimeoutPhysicalBaseline);
        Log(line);
        LogTimeoutRoute06();
    }
}

// 07's 0x00480480 pool selector ultimately feeds its manager at 0x0047FF20.
// The v1.3 physical-sample-ID matcher is retained only in volume mode 2.
// Modes 1/3 use the native, reversible Chant_Volume control instead.
// The independent voice-creator observer is below this AEMS layer.
int __cdecl TimeoutBankSamplePlay06(int bank, int sample, void* parameters) {
    TraceTeamSoundSample06(bank, sample);
    const auto native = reinterpret_cast<BankSamplePlay06Fn>(kBankSamplePlay06);
    const LONG phase = InterlockedCompareExchange(&gTimeoutPhase, 0, 0);
    const int requested = static_cast<int>(InterlockedCompareExchange(
        &gTimeoutSelectedSampleId, 0, 0));
    const bool matched = gTimeoutVolumeMethod == 2 &&
        gTimeoutVolumeHookReady && (phase == 1 || phase == 2) &&
        requested >= 156 && requested <= 159 &&
        (sample == requested ||
         (gTimeoutBankMatchMode == 2 && sample >= 156 && sample <= 159));
    if (!matched) return native(bank, sample, parameters);
    InterlockedIncrement(&gTimeoutBankMatches);
    if (gTimeoutVolumePercent == 100 || !IsReadable(parameters, 24))
        return native(bank, sample, parameters);
    auto* bytes = static_cast<unsigned char*>(parameters);
    const unsigned char original = bytes[0];
    bytes[0] = static_cast<unsigned char>(
        (static_cast<unsigned int>(original) *
         static_cast<unsigned int>(gTimeoutVolumePercent) + 50u) / 100u);
    // Call through while the stack-owned parameter block is modified.
    const int result = native(bank, sample, parameters);
    bytes[0] = original;
    InterlockedIncrement(&gTimeoutGainApplications);
    return result;
}

void PlayAcceptedTimeoutAudio(int side, DWORD elapsedMs,
                              uint32_t gameClockRaw, const char* startReason) {
    int cue = -1;
    void* oldHandle = nullptr;
    AcquireSRWLockExclusive(&gDefenseBagLock);
    cue = PickFromBagLocked(gTimeoutBag);
    if (cue >= 0) {
        oldHandle = gTimeoutHandle;
        gTimeoutHandle = nullptr;
    }
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    if (cue < 0) {
        Log("[EnhancedAudio] TIMEOUT PLAY blocked: timeout playlist empty.\r\n");
        InterlockedExchange(&gTimeoutPhase, 0);
        return;
    }
    CleanupTimeoutHandle(oldHandle);
    RestoreTimeoutChantLevel();
    void* newHandle = reinterpret_cast<EventAllocate06Fn>(kEventAllocate06)(8);
    if (!newHandle) {
        InterlockedExchange(&gTimeoutSelectedSampleId, -1);
        Log("[EnhancedAudio] TIMEOUT accepted but audio allocation failed.\r\n");
        InterlockedExchange(&gTimeoutPhase, 0);
        return;
    }
    // Publish the selected request before invoking C_Chant_Music. The AEMS
    // sample callback may execute synchronously OR on a deferred audio tick.
    InterlockedExchange(&gTimeoutSelectedSampleId, cue);
    gTimeoutCueGainBaseline = InterlockedCompareExchange(&gTimeoutGainApplications, 0, 0);
    gTimeoutCueMatchBaseline = InterlockedCompareExchange(&gTimeoutBankMatches, 0, 0);
    gTimeoutCueGainLogged = false;
    gTimeoutPhysicalBaseline = InterlockedCompareExchange(&gTimeoutPhysicalCalls, 0, 0);
    ResetTimeoutRoute06();
    StopExistingGameDitties06();
    const bool fadeReset = ResetTimeoutFade06();
    Refresh07DittyVolumes06();
    const bool volumeAppliedByControl = BeginTimeoutChantLevel();
    InterlockedExchange(&gTimeoutDispatchAttempts, 0);
    InterlockedExchange(&gTimeoutDispatchFirst, kUnknownDispatchStatus);
    InterlockedExchange(&gTimeoutDispatchLast, kUnknownDispatchStatus);
    InterlockedExchangePointer(&gTimeoutDispatchInFlight, newHandle);
    void* playing = reinterpret_cast<ChantWrapperFn>(kChantWrapper06)(newHandle, cue);
    InterlockedExchangePointer(&gTimeoutDispatchInFlight, nullptr);
    const LONG submissions = InterlockedCompareExchange(&gTimeoutDispatchAttempts, 0, 0);
    const LONG initialStatus = InterlockedCompareExchange(&gTimeoutDispatchFirst, 0, 0);
    const LONG lastStatus = InterlockedCompareExchange(&gTimeoutDispatchLast, 0, 0);
    if (!playing || (gTimeoutDispatchHookReady &&
                     (submissions == 0 || lastStatus < 0))) {
        // C_Chant_Music always returns the input handle, even after a failed
        // second native dispatch. We can reject that false positive here.
        RestoreTimeoutChantLevel();
        reinterpret_cast<EventRelease06Fn>(kEventRelease06)(newHandle);
        InterlockedExchange(&gTimeoutSelectedSampleId, -1);
        char failure[220] = {};
        sprintf_s(failure, sizeof(failure),
            "[EnhancedAudio] TIMEOUT request rejected: attempts=%ld first=%ld "
            "last=%ld.\r\n", submissions, initialStatus, lastStatus);
        Log(failure);
        InterlockedExchange(&gTimeoutPhase, 0);
        return;
    }
    AcquireSRWLockExclusive(&gDefenseBagLock);
    gTimeoutHandle = playing;  // explicitly end on presentation exit
    gTimeoutCueStartedAt = GetTickCount();
    gTimeoutClockAtPlay = gameClockRaw;
    gTimeoutClockHintLogged = false;
    InterlockedExchange(&gTimeoutPhase, 2);
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    const LONG seq = InterlockedIncrement(&gTimeoutLogCount);
    if (seq <= kMaxTimeoutLogs) {
        char line[512] = {};
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT PLAY seq=%ld selected07=%d side=%s "
            "delayAfterAcceptance=%lu pool=%d source=EnhancedAudioClock "
            "start=%s fadeReset=%s volume=%d%% volumeControl=%s "
            "aemsAttempts=%ld aemsFirst=%ld aemsFinal=%ld "
            "(submitted-not-audible-proof).\r\n",
            seq, cue, side == 0 ? "home" : "away",
            static_cast<unsigned long>(elapsedMs), gTimeoutPool,
            startReason ? startReason : "unspecified", fadeReset ? "yes" : "no", gTimeoutVolumePercent,
            volumeAppliedByControl ? "control-updated" :
                (gTimeoutVolumeMethod == 2 ? "legacy-bank" : "unchanged"),
            submissions, initialStatus, lastStatus);
        Log(line);
    }
}

// Polls native, IDTeam-based counters on a throttled game-clock service.
// A drop by one is the accepted-timeout signal, without a request hook.
void TimeoutFrame(int home, int away, int homeTeam, int awayTeam,
                  uint32_t gameClockRaw) {
    if (gTimeoutMode != 1) return;
    const DWORD now = GetTickCount();
    // Report only after the asynchronous AEMS bank callback actually runs.
    // Never claim gainApplied merely because C_Chant_Music returned a handle.
    if (!gTimeoutCueGainLogged &&
        InterlockedCompareExchange(&gTimeoutPhase, 0, 0) == 2 &&
        InterlockedCompareExchange(&gTimeoutGainApplications, 0, 0) >
            gTimeoutCueGainBaseline) {
        gTimeoutCueGainLogged = true;
        Log("[EnhancedAudio] TIMEOUT BANK PLAY: selected sample reached native "
            "AEMS callback; isolated volume applied.\r\n");
    }
    // The matching director scene ends the animation-owned cue. Legacy
    // mode also accepts generic UI hints. Native calls run on this service.
    if (InterlockedExchange(&gTimeoutPresentationEndRequested, 0) != 0) {
        StopTimeoutAudio(gTimeoutSceneSync ? "animation-ended" : "presentation-return", now);
        return; // next frame establishes fresh counter baseline
    }
    if (InterlockedCompareExchange(&gTimeoutPhase, 0, 0) == 2) {
        if (gTimeoutCueStartedAt &&
            now - gTimeoutCueStartedAt >= gTimeoutMaxCueMs) {
            StopTimeoutAudio("maximum-lifetime", now);
            return;
        }
        // Equivalent to native 0x76E480: the scene is running while both
        // player+10h and player+1Ch are non-null. Polling also catches exits
        // that don't pass the hooked completion CALL (seen in home tests).
        bool sceneKnown = false, sceneRunning = false;
        const auto owner = gTimeoutSceneLatch.PlayingOwner();
        if (gTimeoutSceneSync && owner && IsReadable(reinterpret_cast<void*>(owner), 0x20)) {
            uint32_t first = 0, second = 0;
            std::memcpy(&first, reinterpret_cast<void*>(owner + 0x10), 4);
            std::memcpy(&second, reinterpret_cast<void*>(owner + 0x1C), 4);
            sceneKnown = true;
            sceneRunning = first != 0 && second != 0;
            if (!sceneRunning) {
                StopTimeoutAudio("animation-ended-poll", now);
                return;
            }
        }
        // A clock hint cannot override a native animation known to be active.
        if (gTimeoutCueStartedAt &&
            now - gTimeoutCueStartedAt >= kTimeoutClockResumeGraceMs &&
            gameClockRaw != 0xFFFFFFFFu &&
            gTimeoutClockAtPlay != 0xFFFFFFFFu &&
            gameClockRaw < gTimeoutClockAtPlay) {
            if (!sceneKnown) {
                StopTimeoutAudio("game-clock-resumed", now);
                return;
            }
            if (sceneRunning && !gTimeoutClockHintLogged) {
                Log("[EnhancedAudio] TIMEOUT clock changed while animation active; cue retained.\r\n");
                gTimeoutClockHintLogged = true;
            }
        }
    }
    AcquireSRWLockExclusive(&gDefenseBagLock);
    const timeout_acceptance::Decision d =
        gTimeoutGate.Frame(now, home, away, homeTeam, awayTeam);
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    if (d.kind == timeout_acceptance::Decision::Accepted) {
        StopTeamSoundTest06();
        // Like 07's manager ownership, a new timeout never inherits an active
        // voice from the preceding cutscene. Preserve the gate's new decision.
        void* replaced = gTimeoutHandle;
        gTimeoutHandle = nullptr;
        InterlockedExchange(&gTimeoutSelectedSampleId, -1);
        CleanupTimeoutHandle(replaced);
        RestoreTimeoutChantLevel();
        if (replaced)
            Log("[EnhancedAudio] TIMEOUT STOP reason=replaced-by-new-timeout.\r\n");
        InterlockedExchange(&gTimeoutPresentationEndRequested, 0);
        gTimeoutAcceptedAt = now;
        gTimeoutAcceptedSide = d.side;
        gTimeoutSceneLatch.Accept(now);
        InterlockedExchange(&gTimeoutPhase, 1);
        InterlockedExchange(&gTimeoutRequestQuietArmed, 0);
        StopExistingGameDitties06();
        char line[180] = {};
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] TIMEOUT ACCEPTED side=%s (native count -1).\r\n",
            d.side == 0 ? "home" : "away");
        Log(line);
    } else if (d.kind == timeout_acceptance::Decision::Play &&
               !gTimeoutSceneSync &&
               InterlockedCompareExchange(&gTimeoutPhase, 0, 0) == 1) {
        PlayAcceptedTimeoutAudio(d.side, d.ageMs, gameClockRaw,
            "delay-fallback");
    }
    if (gTimeoutSceneSync && InterlockedCompareExchange(&gTimeoutPhase, 0, 0) == 1) {
        if (gTimeoutSceneLatch.TryStart(now))
            PlayAcceptedTimeoutAudio(gTimeoutAcceptedSide, now - gTimeoutAcceptedAt,
                gameClockRaw, "timeout-animation");
        else if (now - gTimeoutAcceptedAt > 10000u) {
            StopTimeoutAudio("animation-not-observed", now);
            Log("[EnhancedAudio] TIMEOUT pending cue expired: no matching animation start.\r\n");
        }
    }
}

// Self-contained 06 runtime hooks. The clock getter is called regularly by
// gameplay and presentation; it supplies a game-thread servicing point, so
// no scoreboard or Direct3D dependency is required. This is NOT proven to
// be the game's native audio-update callback. Avoid duplicate services and
// re-entry; the clock getter itself is always forwarded first.
void NativeTimeoutTick06(unsigned int gameClockRaw, bool force = false) {
    if (!gTimeoutBridgeReady || gTimeoutMode != 1) return;
    const DWORD now = GetTickCount();
    if (!force && now - static_cast<DWORD>(InterlockedCompareExchange(
            &gAudioServiceLastTick, 0, 0)) < 16u)
        return;
    if (InterlockedCompareExchange(&gAudioServiceBusy, 1, 0) != 0)
        return;
    InterlockedExchange(&gAudioServiceLastTick, static_cast<LONG>(now));
    int home = -1, away = -1, homeTeam = -1, awayTeam = -1;
    __try {
        // Do not call virtual team services before the game has created them.
        if (IsReadable(reinterpret_cast<void*>(kGlobalTeamService06), sizeof(void*)) &&
            *reinterpret_cast<void**>(kGlobalTeamService06)) {
            int ids[2] = {0, 0};
            const auto side = reinterpret_cast<GetTeamFromSide06Fn>(kGetTeamFromSide06);
            const auto timeout = reinterpret_cast<GetTeamTimeouts06Fn>(kGetTeamTimeouts06);
            side(&ids[0], 0);
            side(&ids[1], 1);
            homeTeam = ids[0]; awayTeam = ids[1];
            if (homeTeam > 0 && awayTeam > 0 && homeTeam != awayTeam) {
                home = timeout(homeTeam);
                away = timeout(awayTeam);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        home = away = -1;
        homeTeam = awayTeam = -1;
    }
    TimeoutFrame(home, away, homeTeam, awayTeam, gameClockRaw);
    InterlockedExchange(&gAudioServiceBusy, 0);
}

// Scope to dirbank.log index 9, runtime alias INTRO (column 2).
// INTROD is its internal SBK resource name (column 4), not the runtime name.
// 0x644500 copies column 2 into the alias entry; 0x6489C0 copies that name
// to +0x14 and writes kind/id to +0/+4.
// 0x6481A0 ends its scene player and resets state +0x324 to zero.
bool IsIntroDirector06(const void* director, bool requireRunning) {
    int kind = -1, id = -1, state = 0;
    if (!ReadRouteField06(director, 0, kind) || kind != 1 ||
        !ReadRouteField06(director, 4, id) || id != 9 ||
        !ReadRouteField06(director, 0x324, state) ||
        state < 0 || state > 4 ||
        (requireRunning && state == 0)) return false;
    const auto name = static_cast<const uint8_t*>(director) + 0x14;
    return IsReadable(name, sizeof("INTRO")) &&
        std::memcmp(name, "INTRO", sizeof("INTRO")) == 0;
}

// Stock 06 dirbank aliases, not 07's animation-bank indices. These two
// directors contain all four verified special-event opening scenes.
int SpecialOpeningDirectorId06(const void* director, bool requireRunning) {
    int kind = -1, id = -1, state = 0;
    if (!ReadRouteField06(director, 0, kind) || kind != 1 ||
        !ReadRouteField06(director, 4, id) || (id != 1 && id != 3) ||
        !ReadRouteField06(director, 0x324, state) || state < 0 || state > 4 ||
        (requireRunning && state == 0)) return -1;
    const char* expected = id == 1 ? "ASW_AS_RS_INTRO" : "ASW_DUNK_3PT_INTRO";
    const size_t bytes = std::strlen(expected) + 1;
    const auto name = static_cast<const uint8_t*>(director) + 0x14;
    return IsReadable(name, bytes) && std::memcmp(name, expected, bytes) == 0 ? id : -1;
}

int PickSpecialOpeningRequest06(const void* director, unsigned bank) {
    const int id = SpecialOpeningDirectorId06(director, true);
    if (id == 1 && (bank == 55 || bank == 58)) return 184;
    if (id == 3 && bank == 3) return 185;
    if (id == 3 && bank == 1) return 186;
    return -1;
}

// Only original 06 music requests are intercepted here. Owned 07 cues call
// the wrapper directly, bypassing 06's 184..197 -> 134..147 translation.
bool QuietSpecialOpeningRequest06(void* event, uintptr_t caller, int request) {
    if (!gSpecialOpeningReady06) return false;
    const bool longForm = (caller == kIntroRandomCall06 || caller == 0x00433DD4) &&
        request >= k06LongFormFirst && request <= k06LongFormLast;
    const bool opening = (caller == kNativePregameChantCall06 || caller == 0x00433DD4) &&
        (request == 29 || request == 30);
    const bool gameplayMusic = caller == kMusicAChantCall06 || caller == kMusicBChantCall06;
    if (!longForm && !opening && !gameplayMusic) return false;
    void* director = nullptr;
    if (!ReadRouteField06(reinterpret_cast<void*>(kCurrentScriptDirector06), 0, director) ||
        SpecialOpeningDirectorId06(director, true) < 0) return false;
    if (event) reinterpret_cast<EventRelease06Fn>(kEventRelease06)(event);
    Log("[Presentation] SPECIAL_INTRO native 06 music request suppressed.\r\n");
    return true;
}

void StopPregameForTransition06(const char* reason);

void ResetIntroTransition06() {
    // Discard any previous match's still-tracked cue before arming this one.
    StopPregameForTransition06("new-intro");
    AcquireSRWLockExclusive(&gPregameLock);
    gIntroTransitionClosed06 = false;
    ReleaseSRWLockExclusive(&gPregameLock);
    Log("[Presentation] PREGAME new INTRO director selected; cue re-armed.\r\n");
}

bool ConsumeLateIntroRequest06(void* nativeEvent) {
    AcquireSRWLockExclusive(&gPregameLock);
    const bool closed = gStopIntroAtTipoff06 &&
        (gIntroBoundaryReady06 || gIntroTransitionStartReady06) &&
        gIntroTransitionClosed06;
    ReleaseSRWLockExclusive(&gPregameLock);
    if (closed && nativeEvent) {
        reinterpret_cast<EventRelease06Fn>(kEventRelease06)(nativeEvent);
        Log("[Presentation] PREGAME late intro request suppressed after pregame exit.\r\n");
    }
    return closed;
}

void StopPregameForTransition06(const char* reason) {
    void* owned = nullptr;
    void* native = nullptr;
    AcquireSRWLockExclusive(&gPregameLock);
    owned = gPregameHandle;
    native = gNativePlayerIntroHandle06;
    gPregameHandle = nullptr;
    gNativePlayerIntroHandle06 = nullptr;
    gPregameLineupStarted = false;
    gPlayerIntroPlaying06 = false;
    gPregameClock = 0;
    gIntroTransitionClosed06 = true;
    ++gSpecialOpening06.epoch; // invalidate a special cue still being submitted
    ReleaseSRWLockExclusive(&gPregameLock);
    CleanupTimeoutHandle(owned);
    bool stoppedNative = false;
    void* manager = nullptr;
    void* current = nullptr;
    // A native-owned handle is never released directly by this plugin.
    // If it has already been replaced, leave the current music alone.
    if (native && native != owned &&
        ReadRouteField06(reinterpret_cast<void*>(kNativeDittyManager06), 0, manager) &&
        ReadRouteField06(manager, 0x8C, current) && current == native) {
        reinterpret_cast<StopGameManaged06Fn>(kStopGameMusic06)(manager);
        stoppedNative = true;
    }
    if (owned || stoppedNative) {
        char line[180] = {};
        sprintf_s(line, sizeof(line),
            "[Presentation] PREGAME STOP reason=%s owned=%s native=%s.\r\n",
            reason, owned ? "yes" : "no", stoppedNative ? "yes" : "no");
        Log(line);
    }
}

// The standard end-game director is dirbank index 6, runtime alias END_GAME.
// EOG is the internal SBK resource name, not director+0x14. Its
// scene banks overlap other modes, so a bank number alone never starts audio.
bool IsOutroDirector06(const void* director, bool requireRunning) {
    int kind = -1, id = -1, state = 0;
    if (!ReadRouteField06(director, 0, kind) || kind != 1 ||
        !ReadRouteField06(director, 4, id) || id != 6 ||
        !ReadRouteField06(director, 0x324, state) || state < 0 || state > 4 ||
        (requireRunning && state == 0)) return false;
    const auto name = static_cast<const uint8_t*>(director) + 0x14;
    return IsReadable(name, sizeof("END_GAME")) &&
        std::memcmp(name, "END_GAME", sizeof("END_GAME")) == 0;
}

// Port the 07 EOG scene commands, not a random choice of the two samples.
// FINAL/TOURN use pools 18/19 and 16/17 (181/180); REG/STAR/LOST_STAR
// use pools 14/15, 20/22 and 21/23 respectively. The latter two pairs
// contain the same request in BOTH outcome branches (183 and 182).
// Positive reference-side difference selects 181 or 183 for FINAL/TOURN/REG.
int PickOutroRequest06(unsigned bank, int scoreDifference) {
    if (scoreDifference == 0) return -1;
    switch (bank) {
    case 47: case 50: return scoreDifference > 0 ? 181 : 180;
    case 48: return scoreDifference > 0 ? 183 : 182;
    case 49: return 183;
    case 54: return 182;
    default: return -1;
    }
}

void StopOutroAudio06(const char* reason, void* director = nullptr,
                      unsigned expectedEpoch = 0) {
    AcquireSRWLockExclusive(&gOutroLock06);
    if ((director && gOutro06.director != director) ||
        (expectedEpoch && gOutro06.epoch != expectedEpoch)) {
        ReleaseSRWLockExclusive(&gOutroLock06);
        return;
    }
    void* handle = gOutro06.handle;
    const DWORD elapsed = gOutro06.submitted ? GetTickCount() - gOutro06.startedAt : 0;
    gOutro06.handle = nullptr;
    gOutro06.open = false;
    ++gOutro06.epoch; // invalidate an allocation/submission in progress
    ReleaseSRWLockExclusive(&gOutroLock06);
    CleanupTimeoutHandle(handle);
    if (handle) {
        char line[160] = {};
        sprintf_s(line, sizeof(line), "[Presentation] OUTRO STOP reason=%s elapsedMs=%lu.\r\n",
            reason, static_cast<unsigned long>(elapsed));
        Log(line);
    }
}

void BeginOutroDirector06(void* director) {
    if (!gOutroHooksReady06 || !IsOutroDirector06(director, false)) return;
    AcquireSRWLockExclusive(&gOutroLock06);
    const unsigned epoch = gOutro06.epoch + 1;
    gOutro06 = {};
    gOutro06.director = director;
    gOutro06.epoch = epoch;
    gOutro06.open = true;
    ReleaseSRWLockExclusive(&gOutroLock06);
    Log("[Presentation] OUTRO END_GAME director selected; awaiting scene start.\r\n");
}

void StartOutroScene06(unsigned bank, int duration) {
    if (!gOutroHooksReady06 || PickOutroRequest06(bank, 1) < 0) return;
    void* director = nullptr;
    if (!ReadRouteField06(reinterpret_cast<void*>(kCurrentScriptDirector06), 0, director) ||
        !IsOutroDirector06(director, true)) return;
    if (duration <= 0) {
        char line[160] = {};
        sprintf_s(line, sizeof(line),
            "[Presentation] OUTRO scene did not start bank=%u duration=%d; cue not submitted.\r\n",
            bank, duration);
        Log(line);
        return;
    }
    AcquireSRWLockExclusive(&gOutroLock06);
    if (gOutro06.director != director || !gOutro06.open || gOutro06.submitted) {
        ReleaseSRWLockExclusive(&gOutroLock06);
        return;
    }
    const unsigned epoch = gOutro06.epoch;
    gOutro06.submitted = true; // reserve exactly one cue for this director
    gOutro06.startedAt = GetTickCount();
    ReleaseSRWLockExclusive(&gOutroLock06);

    void* info = nullptr;
    if (!ReadRouteField06(reinterpret_cast<void*>(kInfoCentral06), 0, info) ||
        !IsReadable(info, 0x1A4)) {
        Log("[Presentation] OUTRO score context unavailable; cue not submitted.\r\n");
        return;
    }
    using ReferenceFn = int (__cdecl*)();
    using DifferenceFn = int (__stdcall*)(int);
    const int reference = reinterpret_cast<ReferenceFn>(kReferenceScoreSide06)();
    const int difference = reinterpret_cast<DifferenceFn>(kScoreDifference06)(reference);
    const int request = PickOutroRequest06(bank, difference);
    if (request < 0) {
        Log("[Presentation] OUTRO tied/unknown result; cue not submitted.\r\n");
        return;
    }
    void* handle = reinterpret_cast<EventAllocate06Fn>(kEventAllocate06)(8);
    if (!handle) {
        Log("[Presentation] OUTRO allocation failed.\r\n");
        return;
    }
    // End prior presentation music and the native manager's music slot.
    // Commentary and crowd ambience are outside these tracked handles.
    if (gTimeoutBridgeReady && InterlockedCompareExchange(&gTimeoutPhase, 0, 0) != 0)
        StopTimeoutAudio("outro-start", GetTickCount());
    StopPregameForTransition06("outro-start");
    void* manager = nullptr;
    if (ReadRouteField06(reinterpret_cast<void*>(kNativeDittyManager06), 0, manager) &&
        IsReadable(manager, 0x90))
        reinterpret_cast<StopGameManaged06Fn>(kStopGameMusic06)(manager);
    ResetTimeoutFade06();
    Refresh07DittyVolumes06();
    AcquireSRWLockExclusive(&gOutroLock06);
    const bool stillOpen = gOutro06.epoch == epoch && gOutro06.director == director && gOutro06.open;
    ReleaseSRWLockExclusive(&gOutroLock06);
    if (!stillOpen) {
        CleanupTimeoutHandle(handle);
        return;
    }
    void* previous = gOutroDispatch06;
    gOutroDispatch06 = handle;
    void* playing = reinterpret_cast<ChantWrapperFn>(kChantWrapper06)(handle, request);
    gOutroDispatch06 = previous;
    AcquireSRWLockExclusive(&gOutroLock06);
    const bool current = gOutro06.epoch == epoch && gOutro06.director == director && gOutro06.open;
    if (current) gOutro06.handle = playing;
    ReleaseSRWLockExclusive(&gOutroLock06);
    if (!current) {
        CleanupTimeoutHandle(playing);
        return;
    }
    char line[240] = {};
    sprintf_s(line, sizeof(line),
        "[Presentation] OUTRO PLAY bank=%u selected07=%d referenceSide=%d scoreDifference=%d "
        "source=EOG-scene-start volume=shared (submitted-not-audible-proof).\r\n",
        bank, request, reference ? 1 : 0, difference);
    Log(line);
}

void CheckOutroLifetime06() {
    if (!gOutroHooksReady06) return;
    AcquireSRWLockExclusive(&gOutroLock06);
    const OutroPlayback06 snapshot = gOutro06;
    ReleaseSRWLockExclusive(&gOutroLock06);
    if (!snapshot.handle) return;
    if (GetTickCount() - snapshot.startedAt >= kOutroMaxMs06)
        StopOutroAudio06("maximum-lifetime", snapshot.director, snapshot.epoch);
    else if (!IsOutroDirector06(snapshot.director, true))
        StopOutroAudio06("director-ended-poll", snapshot.director, snapshot.epoch);
}

// 06 TransitionStart is 16DEh -> virtual +38h, with a four-byte scripted
// sequence flag at event+4. 0B30h -> +28h is Tick, NOT TransitionStart.
// Script callbacks submit flag=1; the screen transition controller submits
// flag=0 before entering gameplay. Preserve music through scripted entries
// and through initial transitions before the lineup stage has begun.
// Preserve the two original stack arguments, including the opaque metadata
// reference, and forward each broadcast exactly once after stopping ours.
void __fastcall IntroTransitionStartBroadcast06(
    void* broadcaster, void*, const void* eventData, const void* metadata) {
    uint16_t id = 0;
    uint8_t payloadSize = 0;
    int32_t scripted = -1;
    if (gIntroTransitionStartReady06 &&
        ReadRouteField06(eventData, 2, id) && id == kTransitionStartEvent06 &&
        ReadRouteField06(eventData, 1, payloadSize) && payloadSize == 4 &&
        ReadRouteField06(eventData, 4, scripted) && scripted == 0) {
        AcquireSRWLockExclusive(&gPregameLock);
        const bool active = !gIntroTransitionClosed06 &&
            (gPregameLineupStarted || gNativePlayerIntroHandle06) &&
            (gPregameHandle || gNativePlayerIntroHandle06);
        ReleaseSRWLockExclusive(&gPregameLock);
        const auto graphics = presentation06::Read();
        if (graphics.phase == presentation06::Phase::HomeStarting5 ||
            graphics.phase == presentation06::Phase::AwayStarting5)
            presentation06::Hide();
        if (active && gStopIntroAtTipoff06) StopPregameForTransition06("tipoff-transition");
    }
    using BroadcastFn = void (__thiscall*)(void*, const void*, const void*);
    reinterpret_cast<BroadcastFn>(kNativeBroadcast06)(broadcaster, eventData, metadata);
}

void __fastcall IntroDirectorStop06(void* director, void*, int restore) {
    presentation06::Hide(reinterpret_cast<uintptr_t>(director));
    if (gOutroHooksReady06) StopOutroAudio06("director-exit", director);
    AcquireSRWLockExclusive(&gPregameLock);
    const bool special = gSpecialOpeningReady06 && gSpecialOpening06.director == director;
    ReleaseSRWLockExclusive(&gPregameLock);
    if (special) StopPregameForTransition06("special-director-exit");
    // Keep the user-verified tipoff transition as the primary boundary.
    // Director stop is a fallback only when that event hook is unavailable.
    if (gStopIntroAtTipoff06 && !gIntroTransitionStartReady06 &&
        gIntroBoundaryReady06 && IsIntroDirector06(director, true))
        StopPregameForTransition06("director-exit");
    using StopFn = void (__thiscall*)(void*, int);
    reinterpret_cast<StopFn>(gIntroDirectorStopTrampoline06)(director, restore);
}

void __fastcall IntroDirectorSelect06(void* director, void*, int id, int variant) {
    StopTeamSoundTest06();
    AcquireSRWLockExclusive(&gPregameLock);
    const bool specialWasActive = gSpecialOpening06.director != nullptr;
    ReleaseSRWLockExclusive(&gPregameLock);
    if (specialWasActive) StopPregameForTransition06("special-director-reselected");
    if (gOutroHooksReady06) StopOutroAudio06("director-reselected", director);
    using SelectFn = void (__thiscall*)(void*, int, int);
    reinterpret_cast<SelectFn>(gIntroDirectorSelectTrampoline06)(director, id, variant);
    // The original selector first closes any previous director; reset AFTER
    // it finishes selecting the new intro, before any scene update runs.
    if ((gIntroBoundaryReady06 || gIntroTransitionStartReady06) &&
        id == 9 && IsIntroDirector06(director, false))
        ResetIntroTransition06();
    AcquireSRWLockExclusive(&gPregameLock);
    const unsigned specialEpoch = gSpecialOpening06.epoch + 1;
    gSpecialOpening06 = {};
    gSpecialOpening06.epoch = specialEpoch;
    ReleaseSRWLockExclusive(&gPregameLock);
    if (gSpecialOpeningReady06 && SpecialOpeningDirectorId06(director, false) >= 0) {
        ResetIntroTransition06();
        AcquireSRWLockExclusive(&gPregameLock);
        gSpecialOpening06.director = director;
        ReleaseSRWLockExclusive(&gPregameLock);
    }
    if (IsIntroDirector06(director, false) || IsOutroDirector06(director, false))
        presentation06::Select(reinterpret_cast<uintptr_t>(director));
    BeginOutroDirector06(director);
}

void CheckPregameEnd06(unsigned int clock) {
    if ((!gPregameHookReady && !gSpecialOpeningReady06) ||
        !TryAcquireSRWLockExclusive(&gPregameLock))
        return;
    if (clock == 0xFFFFFFFFu) clock = 0;
    const bool clockStarted = clock != 0 && gPregameClock != 0 && clock < gPregameClock;
    const bool expired = GetTickCount() - gPregameStartedAt >= kPregameMaxMs;
    const bool specialEnded = gSpecialOpening06.director &&
        SpecialOpeningDirectorId06(gSpecialOpening06.director, true) < 0;
    void* handle = nullptr;
    if (gPregameHandle || gPregameLineupStarted) {
        if (clockStarted || expired || specialEnded) {
            handle = gPregameHandle;
            gPregameHandle = nullptr;
            gPregameLineupStarted = false;
            gPlayerIntroPlaying06 = false;
            if (gIntroBoundaryReady06 || gIntroTransitionStartReady06)
                gIntroTransitionClosed06 = true;
        }
        if (clock != 0) gPregameClock = clock;
    }
    ReleaseSRWLockExclusive(&gPregameLock);
    if (!handle) return;
    CleanupTimeoutHandle(handle);
    Log(specialEnded ? "[Presentation] PREGAME special opening director ended.\r\n" : clockStarted ?
        "[Presentation] PREGAME cue ended on the first game clock decrement.\r\n" :
        "[Presentation] PREGAME cue ended at its maximum lifetime.\r\n");
}

bool IsPlayerIntroRequest06(uintptr_t caller, int requested) {
    // User-verified 06 roll-call ditty 29, at the native music dispatches.
    // Request 30 retains the preceding opening-cue policy. Loading a
    // stadium, warmup, huddle or lineup asset is not a roll-call request.
    return requested == 29 &&
        (caller == kNativePregameChantCall06 || caller == 0x00433DD4);
}

void* DispatchPlayerIntroMusic06(void* handle, int request) {
    void* previous = gPlayerIntroDispatch06;
    gPlayerIntroDispatch06 = handle;
    Refresh07DittyVolumes06();
    void* result = reinterpret_cast<ChantWrapperFn>(kChantWrapper06)(handle, request);
    gPlayerIntroDispatch06 = previous;
    return result;
}

int PickPlayerIntroMusic06() {
    AcquireSRWLockExclusive(&gDefenseBagLock);
    const int request = PickFromBagLocked(gPlayerIntroMusic);
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    return request;
}

void StartSpecialOpeningScene06(void* director, unsigned bank, int duration) {
    if (!gSpecialOpeningReady06 || duration <= 0) return;
    const int request = PickSpecialOpeningRequest06(director, bank);
    if (request < 0) return;
    AcquireSRWLockExclusive(&gPregameLock);
    if (gSpecialOpening06.director != director || gSpecialOpening06.submitted ||
        gIntroTransitionClosed06) {
        ReleaseSRWLockExclusive(&gPregameLock);
        return;
    }
    gSpecialOpening06.submitted = true; // one opening per selected director
    const unsigned epoch = gSpecialOpening06.epoch;
    ReleaseSRWLockExclusive(&gPregameLock);
    StopTeamSoundTest06();
    void* manager = nullptr;
    if (ReadRouteField06(reinterpret_cast<void*>(kNativeDittyManager06), 0, manager) &&
        IsReadable(manager, 0x90))
        reinterpret_cast<StopGameManaged06Fn>(kStopGameMusic06)(manager);
    ResetTimeoutFade06();
    void* handle = reinterpret_cast<EventAllocate06Fn>(kEventAllocate06)(8);
    if (!handle) {
        Log("[Presentation] SPECIAL_INTRO allocation failed.\r\n");
        return;
    }
    void* playing = DispatchPlayerIntroMusic06(handle, request);
    AcquireSRWLockExclusive(&gPregameLock);
    const bool current = gSpecialOpening06.director == director &&
        gSpecialOpening06.epoch == epoch && !gIntroTransitionClosed06;
    if (current) {
        gPregameHandle = playing;
        gPregameLineupStarted = true; // permit the non-scripted gameplay transition stop
        gPregameClock = 0;
        gPregameStartedAt = GetTickCount();
    }
    ReleaseSRWLockExclusive(&gPregameLock);
    if (!current) { CleanupTimeoutHandle(playing); return; }
    char line[240] = {};
    sprintf_s(line, sizeof(line),
        "[Presentation] SPECIAL_INTRO PLAY bank=%u selected07=%d source=scene-start "
        "volume=shared (submitted-not-audible-proof).\r\n", bank, request);
    Log(line);
}

// Only a native request-29 event may hand off to the roll-call playlist.
// Scene/asset callbacks cannot allocate a replacement cue here. The existing
// pregame exit/clock/max-lifetime service still owns the replacement handle.
bool SelectPlayerIntroMusic06(void* nativeEvent, const char* source) {
    if (!nativeEvent || !gPlayerIntroMusicEnabled || !gPregameHookReady) return false;
    if (ConsumeLateIntroRequest06(nativeEvent)) return true;
    AcquireSRWLockExclusive(&gPregameLock);
    if (gPlayerIntroPlaying06 && gPregameHandle) {
        ReleaseSRWLockExclusive(&gPregameLock);
        if (nativeEvent) reinterpret_cast<EventRelease06Fn>(kEventRelease06)(nativeEvent);
        return true;
    }
    const int request = PickPlayerIntroMusic06();
    void* handle = request < 0 ? nullptr : nativeEvent;
    if (!handle) {
        ReleaseSRWLockExclusive(&gPregameLock);
        return false;
    }
    void* opening = gPregameHandle;
    gPregameHandle = nullptr;
    CleanupTimeoutHandle(opening);
    DispatchPlayerIntroMusic06(handle, request);
    gPregameHandle = handle;
    gPregameLineupStarted = true;
    gPlayerIntroPlaying06 = true;
    // Keep the existing observed clock: resetting it here could lose the
    // first decrement on a rapid skip straight from introductions to play.
    gPregameStartedAt = GetTickCount();
    ReleaseSRWLockExclusive(&gPregameLock);
    char line[200] = {};
    sprintf_s(line, sizeof(line),
        "[Presentation] PLAYER_INTRO selected07=%d source=%s range=90-133 openingStopped=%s.\r\n",
        request, source, opening ? "yes" : "no");
    Log(line);
    return true;
}

// When the native opening cue arrives first, take its freshly allocated
// event object. Returning null to that caller leaves the native music slot
// empty, so the presentation hook is the sole owner of the replacement.
bool SelectPregameCue06(void* nativeEvent, const char* source) {
    if (ConsumeLateIntroRequest06(nativeEvent)) return true;
    if (!gPregameHookReady || !TryAcquireSRWLockExclusive(&gPregameLock))
        return false;
    if (gPregameLineupStarted) {
        ReleaseSRWLockExclusive(&gPregameLock);
        // A late native 06 opening request must not restart the old cue on
        // top of the 07 lineup. The caller owns the event until we release it.
        if (nativeEvent) {
            reinterpret_cast<EventRelease06Fn>(kEventRelease06)(nativeEvent);
            Log("[Presentation] PREGAME late native opening cue suppressed.\r\n");
        }
        return true;
    }
    if (gPregameHandle) {
        ReleaseSRWLockExclusive(&gPregameLock);
        if (nativeEvent) {
            reinterpret_cast<EventRelease06Fn>(kEventRelease06)(nativeEvent);
            Log("[Presentation] PREGAME duplicate native opening cue suppressed.\r\n");
        }
        return true;
    }
    void* handle = nativeEvent ? nativeEvent :
        reinterpret_cast<EventAllocate06Fn>(kEventAllocate06)(8);
    if (!handle) {
        ReleaseSRWLockExclusive(&gPregameLock);
        Log("[Presentation] PREGAME audio allocation failed.\r\n");
        return false;
    }
    GameSetupPostseasonPresentation postseason = {};
    const bool usePostseason = gPostseasonOpeningEnabled06 &&
        GetGameSetupPostseasonPresentation(&postseason) && postseason.active;
    int request = -1;
    if (usePostseason) {
        AcquireSRWLockExclusive(&gDefenseBagLock);
        request = PickFromBagLocked(gPostseasonOpeningMusic);
        ReleaseSRWLockExclusive(&gDefenseBagLock);
    }
    if (request < 0) {
        request = gNextPregameRequest++;
        if (gNextPregameRequest > kLast07PregameRequest)
            gNextPregameRequest = kFirst07PregameRequest;
    }
    Refresh07DittyVolumes06();
    reinterpret_cast<ChantWrapperFn>(kChantWrapper06)(handle, request);
    gPregameHandle = handle;
    gPregameClock = 0;
    gPregameStartedAt = GetTickCount();
    const bool voice = IsReadable(handle, sizeof(void*)) &&
        *reinterpret_cast<void**>(handle) != nullptr;
    ReleaseSRWLockExclusive(&gPregameLock);
    char line[192] = {};
    sprintf_s(line, sizeof(line),
        "[Presentation] PREGAME request=%d source=%s immediateVoice=%s postseason=%s.\r\n",
        request, source, voice ? "yes" : "no", usePostseason ? "yes" : "no");
    Log(line);
    return true;
}

// The native caller formats xintro%d.asf on its stack and passes channel 1.
using PlayAsf06Fn = void (__thiscall*)(void*, const char*, int);

void __fastcall IntroAsfPlayback06(void* streamManager, void*,
                                  const char* filename, int channel) {
    // This validated callsite is the native xintro%d.asf formatter. It can
    // run before the 07 cue exists, during the opening, or after lineup
    // handoff; none of those phases should play the old ASF when the 07
    // presentation profile is selected.
    if (gHybridScenesSelected && channel == 1) {
        char line[192] = {};
        sprintf_s(line, sizeof(line),
            "[Presentation] PREGAME ASF %.48s suppressed by 07 cutscenes.\r\n",
            filename ? filename : "(null)");
        Log(line);
        return;
    }
    reinterpret_cast<PlayAsf06Fn>(kPlayAsf06)(streamManager, filename, channel);
}

void NoteLineupSceneSequence06() {
    AcquireSRWLockExclusive(&gPregameLock);
    const bool firstStart = !gPregameLineupStarted;
    const bool openingActive = gPregameHandle != nullptr;
    gPregameLineupStarted = true;
    ReleaseSRWLockExclusive(&gPregameLock);
    if (firstStart)
        Log(openingActive ?
            "[Presentation] PREGAME opening cue retained during scene sequence; awaiting native roll-call ditty.\r\n" :
            "[Presentation] PREGAME scene sequence observed without an opening cue.\r\n");
}

using AnimBankPair06Fn = void (__thiscall*)(void*, int, int, const char*);

void __fastcall PregameAnimBankPair06(
    void* director, void*, int index, int variant, const char* stem) {
    if (gPregameHookReady && variant == 0 &&
        ((gLineupSceneProfileSelected && index == kLineupSequenceStartBank06) ||
         index == kLineupPlayNowBank06 || index == kLineupPlayoffBank06))
        NoteLineupSceneSequence06();

    reinterpret_cast<AnimBankPair06Fn>(kAnimBankPair06)(director, index, variant, stem);
    if (index == kArenaOpeningBank06 && variant == 0 &&
        stem && IsReadable(stem, sizeof("00000071")) &&
        std::memcmp(stem, "00000071", sizeof("00000071")) == 0)
        SelectPregameCue06(nullptr, "arena-opening");
}

unsigned int __fastcall AudioClock06Thunk(void* info, void*) {
    const auto original = reinterpret_cast<GameClock06Fn>(gAudioClockTrampoline);
    const unsigned int gameClockRaw = original(info);
    gTimeoutLastObservedClock = gameClockRaw;
    const DWORD now = GetTickCount();
    if (now - static_cast<DWORD>(InterlockedCompareExchange(&gVolumeRefreshTick06, 0, 0)) >= 100u) {
        InterlockedExchange(&gVolumeRefreshTick06, static_cast<LONG>(now));
        Refresh07DittyVolumes06();
    }
    CheckPregameEnd06(gameClockRaw);
    NativeTimeoutTick06(gameClockRaw);
    CheckOutroLifetime06();
    TickTeamSoundTest06();
    return gameClockRaw;
}

int __cdecl AudioUiEvent06Thunk(void* event, const char* path, const char* name,
    const char* p0, const char* p1, const char* p2, const char* p3, const char* p4) {
    if (name && IsReadable(name, 1)) NotifyTimeoutPresentationEvent(name);
    const auto original = reinterpret_cast<UiEvent06Fn>(gAudioUiTrampoline);
    return original(event, path, name, p0, p1, p2, p3, p4);
}

// A minimal x86 trampoline with exact original-byte checks. Both overwritten
// prologues consist solely of independent instructions without relative
// addressing: clock 5-byte MOV, UI 4-byte MOV + 6-byte SUB.
struct NativeEntryPatch06 {
    uintptr_t address;
    const uint8_t* expected;
    size_t count;
    void* replacement;
    void** original;
};

bool InstallAudioNativeEntry06(const NativeEntryPatch06& hook) {
    constexpr size_t kMaxEntryPatchBytes06 = 32;
    if (!hook.expected || !hook.replacement || !hook.original ||
        hook.count < 5 || hook.count > kMaxEntryPatchBytes06 ||
        !IsReadable(reinterpret_cast<void*>(hook.address), hook.count) ||
        std::memcmp(reinterpret_cast<void*>(hook.address), hook.expected,
                    hook.count) != 0)
        return false;
    auto* trampoline = static_cast<uint8_t*>(VirtualAlloc(nullptr, hook.count + 5,
        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!trampoline) return false;
    std::memcpy(trampoline, reinterpret_cast<void*>(hook.address), hook.count);
    const intptr_t back = reinterpret_cast<uintptr_t>(
        reinterpret_cast<void*>(hook.address + hook.count)) -
        reinterpret_cast<uintptr_t>(trampoline + hook.count + 5);
    const intptr_t forward = reinterpret_cast<uintptr_t>(hook.replacement) -
        (hook.address + 5);
    if (back < INT32_MIN || back > INT32_MAX ||
        forward < INT32_MIN || forward > INT32_MAX) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    trampoline[hook.count] = 0xE9;
    const int32_t relBack = static_cast<int32_t>(back);
    std::memcpy(trampoline + hook.count + 1, &relBack, 4);
    // Publish the trampoline before enabling the jump to our replacement.
    *hook.original = trampoline;
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(hook.address), hook.count,
                        PAGE_EXECUTE_READWRITE, &oldProtect)) {
        *hook.original = nullptr;
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    uint8_t patch[kMaxEntryPatchBytes06];
    std::memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xE9;
    const int32_t relForward = static_cast<int32_t>(forward);
    std::memcpy(patch + 1, &relForward, 4);
    std::memcpy(reinterpret_cast<void*>(hook.address), patch, hook.count);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void*>(hook.address), hook.count,
                   oldProtect, &ignored);
    FlushInstructionCache(GetCurrentProcess(),
                          reinterpret_cast<void*>(hook.address), hook.count);
    FlushInstructionCache(GetCurrentProcess(), trampoline, hook.count + 5);
    return true;
}

void InstallIntroTransitionHooks06() {
    if (gIntroBoundaryReady06) return;
    // Entire independent instructions; no relative branch is relocated.
    constexpr uint8_t select[] = {0x56,0x8B,0xF1,0x8B,0x86,0x24,0x03,0x00,0x00};
    constexpr uint8_t stop[] = {0x53,0x56,0x8B,0xF1,0x8B,0x86,0x24,0x03,0x00,0x00};
    if (!IsReadable(reinterpret_cast<void*>(kIntroDirectorSelect06), sizeof(select)) ||
        !IsReadable(reinterpret_cast<void*>(kIntroDirectorStop06), sizeof(stop)) ||
        std::memcmp(reinterpret_cast<void*>(kIntroDirectorSelect06), select, sizeof(select)) != 0 ||
        std::memcmp(reinterpret_cast<void*>(kIntroDirectorStop06), stop, sizeof(stop)) != 0) {
        Log("[Presentation] INTROD transition hook signature mismatch; clock/max fallback retained.\r\n");
        return;
    }
    if (!InstallAudioNativeEntry06({kIntroDirectorSelect06, select, sizeof(select),
            reinterpret_cast<void*>(&IntroDirectorSelect06), &gIntroDirectorSelectTrampoline06}) ||
        !InstallAudioNativeEntry06({kIntroDirectorStop06, stop, sizeof(stop),
            reinterpret_cast<void*>(&IntroDirectorStop06), &gIntroDirectorStopTrampoline06})) {
        Log("[Presentation] INTROD transition hook unavailable; clock/max fallback retained.\r\n");
        return;
    }
    gIntroBoundaryReady06 = true;
    Log("[Presentation] Director select/stop hooks installed: INTRO (9), special openings (1/3), END_GAME (6).\r\n");
}

void Install07DittyVolumeHooks06() {
    if (!gMatch07DittyVolume) return;
    // MOV EAX,[ESP+4]; TEST EAX,EAX: six complete independent bytes.
    constexpr uint8_t entry[] = {0x8B,0x44,0x24,0x04,0x85,0xC0};
    const bool chant = InstallAudioNativeEntry06({kChantVolumeNative06, entry, sizeof(entry),
        reinterpret_cast<void*>(&ChantVolume07Target06), &gChantVolumeTrampoline06});
    const bool arena = InstallAudioNativeEntry06({kArenaVolumeNative06, entry, sizeof(entry),
        reinterpret_cast<void*>(&ArenaVolume07Target06), &gArenaVolumeTrampoline06});
    char line[220] = {};
    sprintf_s(line, sizeof(line),
        "[EnhancedAudio] 07 shared ditty volume: Chant=%s Arena=%s target=848*setting; quieter native requests retained.\r\n",
        chant ? "hooked" : "unavailable", arena ? "hooked" : "unavailable");
    Log(line);
    constexpr uint8_t clock[] = {0xA1,0x6C,0x2C,0xCB,0x00};
    if (!gAudioClockTrampoline &&
        !InstallAudioNativeEntry06({kGameClock06, clock, sizeof(clock),
            reinterpret_cast<void*>(&AudioClock06Thunk), &gAudioClockTrampoline}))
        Log("[EnhancedAudio] 07 volume clock refresh unavailable; setters and per-request refresh retained.\r\n");
    Refresh07DittyVolumes06();
}

bool InstallStandaloneTimeoutRuntime06() {
    constexpr uint8_t kClockBytes[] = {0xA1, 0x6C, 0x2C, 0xCB, 0x00};
    constexpr uint8_t kUiBytes[] = {0x8B, 0x44, 0x24, 0x0C,
                                     0x81, 0xEC, 0x88, 0x01, 0x00, 0x00};
    if ((!gAudioClockTrampoline &&
         (!IsReadable(reinterpret_cast<void*>(kGameClock06), sizeof(kClockBytes)) ||
          std::memcmp(reinterpret_cast<void*>(kGameClock06), kClockBytes,
                    sizeof(kClockBytes)) != 0)) ||
        !IsReadable(reinterpret_cast<void*>(kSendUiEvent06), sizeof(kUiBytes)) ||
        std::memcmp(reinterpret_cast<void*>(kSendUiEvent06), kUiBytes,
                    sizeof(kUiBytes)) != 0) {
        Log("[EnhancedAudio] TIMEOUT native runtime signature mismatch; disabled.\r\n");
        return false;
    }
    // Install UI first. If its hook fails, no partial audio service is active.
    if (!InstallAudioNativeEntry06({kSendUiEvent06, kUiBytes, sizeof(kUiBytes),
             reinterpret_cast<void*>(&AudioUiEvent06Thunk), &gAudioUiTrampoline}))
        return false;
    if (!gAudioClockTrampoline && !InstallAudioNativeEntry06({kGameClock06, kClockBytes, sizeof(kClockBytes),
             reinterpret_cast<void*>(&AudioClock06Thunk), &gAudioClockTrampoline})) {
        // UI remains passthrough and doesn't attempt playback.
        return false;
    }
    return true;
}

// __fastcall preserves ECX=this, one stack arg on the original 06 CALL sites.
void* __fastcall TimeoutSubmitThunk(void* manager, void*, void* eventPayload) {
    uint32_t code = 0, argument = 0;
    const bool readable = IsReadable(eventPayload, 20);
    if (readable) {
        std::memcpy(&code, eventPayload, sizeof(code));
        std::memcpy(&argument, static_cast<const uint8_t*>(eventPayload) + 8,
                    sizeof(argument));
    }
    // Arm BEFORE calling the original: acceptance can happen synchronously.
    if (readable && code == kTimeoutEventCode06)
        OnTimeoutRequest(argument,
            reinterpret_cast<uintptr_t>(_ReturnAddress()) - 5);
    return reinterpret_cast<TimeoutSubmit06Fn>(kTimeoutSubmit06)(manager, eventPayload);
}

int NextDefenseHighSample() {
    AcquireSRWLockExclusive(&gDefenseBagLock);
    if (gDefenseHighNext >= gDefenseHighBag.size()) {
        for (size_t i = 0; i < gDefenseHighBag.size(); ++i)
            gDefenseHighBag[i] = 13 + static_cast<int>(i);
        // Fisher-Yates shuffle of all 19 IDs 13..31.
        for (size_t n = gDefenseHighBag.size(); n > 1; --n) {
            const size_t j = NextDefenseRandomLocked() % n;
            std::swap(gDefenseHighBag[n - 1], gDefenseHighBag[j]);
        }
        if (gDefenseHighBag[0] == gLastHigh)
            std::swap(gDefenseHighBag[0], gDefenseHighBag[1]);
        gDefenseHighNext = 0;
    }
    const int choice = gDefenseHighBag[gDefenseHighNext++];
    gLastHigh = choice;
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    return choice;
}

// Shuffle all available request IDs within a native seven-sample family.
// A family includes its semantic request (11/12/13) plus requests reaching
// the direct-selection branch (14..31). The semantic request can resolve to
// any sample in its own family, depending on the loaded ABK control values.
template <size_t N>
int NextFamilyRequest(std::array<int, N>& bag, size_t& next, int& last) {
    AcquireSRWLockExclusive(&gDefenseBagLock);
    if (next >= N) {
        for (size_t n = N; n > 1; --n) {
            const size_t j = NextDefenseRandomLocked() % n;
            std::swap(bag[n - 1], bag[j]);
        }
        if (N > 1 && bag[0] == last)
            std::swap(bag[0], bag[1]);
        next = 0;
    }
    const int result = bag[next++];
    last = result;
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    return result;
}

int Next07IntroRequest() {
    AcquireSRWLockExclusive(&gDefenseBagLock);
    if (gIntroNext >= gIntroBag.size()) {
        for (size_t n = gIntroBag.size(); n > 1; --n) {
            const size_t j = NextDefenseRandomLocked() % n;
            std::swap(gIntroBag[n - 1], gIntroBag[j]);
        }
        if (gIntroBag[0] == gIntroLast)
            std::swap(gIntroBag[0], gIntroBag[1]);
        gIntroNext = 0;
    }
    const int selected = gIntroBag[gIntroNext++];
    gIntroLast = selected;
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    return selected;
}

int MapDefenseRequest(int variant) {
    if (variant == 1 && PrepareAutomaticTeamBank06()) {
        AcquireSRWLockExclusive(&gDefenseBagLock);
        DynamicMusicBag& bag = gDefenseMode == 3 ? gDefenseTeamLowExpanded : gDefenseTeamLow;
        const int id = PickFromBagLocked(bag);
        ReleaseSRWLockExclusive(&gDefenseBagLock);
        if (id >= 0) return id;
    }
    if (gDefenseMode == 3) {
        if (variant == 1)
            return NextFamilyRequest(gLowRequests, gLowNext, gLastLowRequest);
        if (variant == 2)
            return NextFamilyRequest(gMediumRequests, gMediumNext, gLastMediumRequest);
        if (variant == 3)
            return NextFamilyRequest(gHighRequests, gHighNext, gLastHighRequest);
    }
    if (variant == 1) return 11;  // legacy v0.4 quiet family request
    if (variant == 2) return 12;  // user-verified medium chant
    if (variant == 3 && gDefenseMode == 2)
        return NextDefenseHighSample(); // 13..31: EXPERIMENTAL high pool
    return 13;                  // user-verified louder chant
}

// Preserve Live 06's own defense eligibility, timing, and handle management.
// The selector's 2 stack arguments are eventCode followed by variant.
// Store only the event-code-1 intensity while synchronously calling it.
// This lets the downstream C_Chant_Music hook recover variants 2 vs 3.
void* __fastcall DefenseSelectorThunk(void* state, void*,
                                     int eventCode, int variant) {
    if (gDefenseTls == TLS_OUT_OF_INDEXES)
        return reinterpret_cast<Selector06Fn>(kSelector06)(state, eventCode, variant);
    void* previous = TlsGetValue(gDefenseTls);
    if (eventCode == 1 && variant >= 1 && variant <= 3)
        TlsSetValue(gDefenseTls, reinterpret_cast<void*>(static_cast<uintptr_t>(variant)));
    else
        TlsSetValue(gDefenseTls, nullptr);
    void* result = reinterpret_cast<Selector06Fn>(kSelector06)(state, eventCode, variant);
    TlsSetValue(gDefenseTls, previous);
    return result;
}

// A setup failure must not submit 0..5 to the generic bank, whose records
// are inactive. Draw from the already validated generic category instead.
int GenericTeamFallback06(uintptr_t caller, int teamRequest) {
    if (caller == kDefenseChantDispatchCall06) {
        if (gDefenseMode == 3)
            return NextFamilyRequest(gLowRequests, gLowNext, gLastLowRequest);
        return 11;
    }
    AcquireSRWLockExclusive(&gDefenseBagLock);
    DynamicMusicBag& bag = (teamRequest == 0 || teamRequest == 3) ? gMusicHigh :
        (caller == kMusicAChantCall06 ? gMusicA : gMusicB);
    const int id = PickFromBagLocked(bag);
    ReleaseSRWLockExclusive(&gDefenseBagLock);
    // Validated defaults ensure these bags are nonempty in music mode 2.
    return id >= 0 ? id : (teamRequest == 0 || teamRequest == 3 ? 34 : 35);
}

void* __fastcall TraceChantRequest(void* eventData, void*, int requestedId) {
    const uintptr_t returnAddress =
        reinterpret_cast<uintptr_t>(_ReturnAddress());
    const uintptr_t callerSite = returnAddress - 5;
    if (QuietSpecialOpeningRequest06(eventData, callerSite, requestedId)) return nullptr;
    const bool playerIntro = gPlayerIntroMusicEnabled &&
        IsPlayerIntroRequest06(callerSite, requestedId);
    if (!playerIntro && callerSite == kNativePregameChantCall06 &&
        (requestedId == 29 || requestedId == 30) &&
        SelectPregameCue06(eventData, "native-opening"))
        return nullptr;
    // NBA Live 07 cuts existing music/defense during timeout presentation.
    // Our own timeout cue calls the native wrapper directly, outside this
    // hook, so only the ordinary game-originated ditty requests are muted.
    if (gTimeoutMode == 1 && gTimeoutBridgeReady) {
        const bool requestQuiet = InterlockedCompareExchange(&gTimeoutRequestQuietArmed, 0, 0) &&
            GetTickCount() - static_cast<DWORD>(InterlockedCompareExchange(
                &gTimeoutRequestQuietTick, 0, 0)) < kTimeoutUnacceptedQuietMs;
        if (requestQuiet || InterlockedCompareExchange(&gTimeoutPhase, 0, 0) != 0)
            return nullptr;
    }
    Refresh07DittyVolumes06();
    if (playerIntro) {
        if (ConsumeLateIntroRequest06(eventData)) return nullptr;
        if (SelectPlayerIntroMusic06(eventData, "native-rollcall-29")) return nullptr;
        const int request = PickPlayerIntroMusic06();
        if (request >= 0) {
            // Without hybrid scenes, retain native handle ownership/lifetime.
            char line[180] = {};
            sprintf_s(line, sizeof(line),
                "[Presentation] PLAYER_INTRO requested06=%d selected07=%d owner=native range=90-133.\r\n",
                requestedId, request);
            Log(line);
            void* playing = DispatchPlayerIntroMusic06(eventData, request);
            AcquireSRWLockExclusive(&gPregameLock);
            gNativePlayerIntroHandle06 = playing;
            ReleaseSRWLockExclusive(&gPregameLock);
            return playing;
        }
    }
    int forwardedId = Translate06Request(requestedId);
    // Only the original random-intro routine (not other long-form callers)
    // is upgraded to a 22-item shuffled 07 native intro playlist.
    if (gIntroMode == 1 && callerSite == kIntroRandomCall06 &&
        requestedId >= k06LongFormFirst && requestedId <= k06LongFormLast)
        forwardedId = Next07IntroRequest();
    if (gOffenseMode == 2 &&
        (callerSite == kMusicAChantCall06 || callerSite == kMusicBChantCall06)) {
        bool highPool = false;
        const int chosen = NextDynamicMusicRequest(callerSite, highPool);
        if (chosen >= 0) {
            forwardedId = chosen;
            const LONG count = InterlockedIncrement(&gMusicLogCount);
            if (count <= kMaxMusicLogEntries) {
                char line[220] = {};
                sprintf_s(line, sizeof(line),
                    "[EnhancedAudio] MUSIC seq=%ld native=%c selected07=%d "
                    "pool=%s original06=%d\r\n",
                    count, callerSite == kMusicAChantCall06 ? 'A' : 'B',
                    chosen, highPool ? "HIGH" :
                    (callerSite == kMusicAChantCall06 ? "A" : "B"), requestedId);
                Log(line);
            }
        }
    }
    const bool selectedDynamicMusic = gOffenseMode == 2 &&
        (callerSite == kMusicAChantCall06 || callerSite == kMusicBChantCall06);
    int defenseVariant = 0;
    // Only intercept the original selector's own event dispatch, never another
    // caller requesting 0..5 and never other situational / player / intro IDs.
    if (gDefenseMode != 0 &&
        gDefenseTls != TLS_OUT_OF_INDEXES &&
        returnAddress - 5 == kDefenseChantDispatchCall06 &&
        requestedId >= 0 && requestedId <= 5) {
        const uintptr_t tlsValue = reinterpret_cast<uintptr_t>(TlsGetValue(gDefenseTls));
        if (tlsValue >= 1 && tlsValue <= 3) {
            defenseVariant = static_cast<int>(tlsValue);
            forwardedId = MapDefenseRequest(defenseVariant);
            const LONG defenseSeq = InterlockedIncrement(&gDefenseLogCount);
            if (defenseSeq <= kMaxDefenseLogEntries) {
                char line[240] = {};
                sprintf_s(line, sizeof(line),
                    "[EnhancedAudio] DEFENSE seq=%ld variant=%d original=%d "
                    "forwarded=%d mode=%d\r\n",
                    defenseSeq, defenseVariant, requestedId,
                    forwardedId, gDefenseMode);
                Log(line);
            }
        }
    }
    // Live 06 semantic IDs 6..36 cannot be assumed to retain their meaning
    // in the 07 bank: notably 06 MVP=11 and Kobe=17 collide with 07
    // defense requests. Explicit per-ID user mappings take precedence.
    bool skipUnmappedChant = false;
    if (!selectedDynamicMusic && defenseVariant == 0 &&
        requestedId >= 6 && requestedId <= 36) {
        const int mapped = gManualChantMap[requestedId];
        if (mapped >= 0) forwardedId = mapped;
        else if (gUnmappedChantPolicy == 1) skipUnmappedChant = true;
    }
    const LONG sequence = InterlockedIncrement(&gChantLogCount);
    if (sequence <= kMaxChantLogEntries) {
        int normalizedId = forwardedId;
        if (normalizedId < 0) normalizedId = 0;
        if (normalizedId > 198) normalizedId = 198; // 06 wrapper clamp
        const char* slotStatus = "out-of-range";
        if (normalizedId >= 0 && normalizedId < 187) {
            switch (g07SampleTypes[normalizedId]) {
            case 0: slotStatus = normalizedId <= 5 ? "team-bank-request" : "inactive"; break;
            case 1: slotStatus = "one-shot"; break;
            case 2: slotStatus = "intro-loop"; break;
            default: slotStatus = "unknown-type"; break;
            }
        }
        char line[288] = {};
        sprintf_s(line, sizeof(line),
            "[EnhancedAudio] CHANT seq=%ld caller=%08lX requested=%d "
            "forwarded=%d clamped=%d 07slot=%s context=%p\r\n",
            sequence, static_cast<unsigned long>(returnAddress - 5),
            requestedId, forwardedId, normalizedId,
            skipUnmappedChant ? "skipped-unmapped" : slotStatus, eventData);
        Log(line);
    } else if (sequence == kMaxChantLogEntries + 1) {
        Log("[EnhancedAudio] CHANT trace limit reached; no more event lines.\r\n");
    }
    // A null handle is safer than sending an unverified 'silent' request,
    // because no 07 request ID is proven universally silent.
    if (skipUnmappedChant) {
        // Native callers allocated this 8-byte wrapper via 0x721FEB and
        // will store our return value as their handle. Nothing was submitted,
        // so release the wrapper via its matching allocator (0x722006), not
        // the playback cleanup path, which expects an initialized voice.
        if (eventData)
            reinterpret_cast<EventRelease06Fn>(kEventRelease06)(eventData);
        return nullptr;
    }
    return DispatchTeamGameplay06(eventData, forwardedId, callerSite);
}

// Verify every E8 rel32 call before patching anything; only expected native
// 06 instructions are touched. No detour/trampoline or altered bank file.
bool CheckCallsiteTarget(uintptr_t site, uintptr_t expectedTarget) {
    const void* address = reinterpret_cast<const void*>(site);
    if (!IsReadable(address, 5)) return false;
    const uint8_t* code = reinterpret_cast<const uint8_t*>(site);
    if (code[0] != 0xE8) return false;
    int32_t relative = 0;
    std::memcpy(&relative, code + 1, sizeof(relative));
    return static_cast<intptr_t>(site + 5) + relative ==
        static_cast<intptr_t>(expectedTarget);
}

bool CheckChantCallsite(uintptr_t site) {
    return CheckCallsiteTarget(site, kChantWrapper06);
}

bool RedirectChantCall(uintptr_t site, uintptr_t target) {
    const intptr_t displacement = static_cast<intptr_t>(target) -
        static_cast<intptr_t>(site + 5);
    if (displacement < (std::numeric_limits<int32_t>::min)() ||
        displacement > (std::numeric_limits<int32_t>::max)()) return false;
    uint8_t* destination = reinterpret_cast<uint8_t*>(site);
    DWORD originalProtect = 0;
    if (!VirtualProtect(destination, 5, PAGE_EXECUTE_READWRITE,
                        &originalProtect)) return false;
    const int32_t rel32 = static_cast<int32_t>(displacement);
    std::memcpy(destination + 1, &rel32, sizeof(rel32));
    FlushInstructionCache(GetCurrentProcess(), destination, 5);
    DWORD ignored = 0;
    VirtualProtect(destination, 5, originalProtect, &ignored);
    return true;
}

bool InstallIntroTransitionStart06() {
    if (gIntroTransitionStartReady06) return true;
    constexpr uint8_t broadcastEntry[] = {0x53,0x56,0x8B,0x31,0x85,0xF6};
    constexpr uint8_t dispatch[] = {
        0x8B,0x11,0x83,0xC0,0x04,0x50,0xFF,0x52,0x38,0xC2,0x08,0x00};
    uint8_t index = 0;
    uint32_t branch = 0;
    if (!IsReadable(reinterpret_cast<void*>(kNativeBroadcast06), sizeof(broadcastEntry)) ||
        std::memcmp(reinterpret_cast<void*>(kNativeBroadcast06), broadcastEntry,
            sizeof(broadcastEntry)) != 0 ||
        !ReadRouteField06(reinterpret_cast<void*>(0x0063D250),
            kTransitionStartEvent06 - 0x16A2, index) || index != 2 ||
        !ReadRouteField06(reinterpret_cast<void*>(0x0063D228), index * 4, branch) ||
        branch != 0x0063B542 ||
        !IsReadable(reinterpret_cast<void*>(branch), sizeof(dispatch)) ||
        std::memcmp(reinterpret_cast<void*>(branch), dispatch, sizeof(dispatch)) != 0) {
        Log("[Presentation] TransitionStart native event mapping mismatch; fallbacks retained.\r\n");
        return false;
    }
    for (uintptr_t site : kTransitionStartCalls06) {
        if (!CheckCallsiteTarget(site, kNativeBroadcast06)) {
            Log("[Presentation] TransitionStart broadcast CALL mismatch; fallbacks retained.\r\n");
            return false;
        }
    }
    size_t installed = 0;
    for (; installed < _countof(kTransitionStartCalls06); ++installed)
        if (!RedirectChantCall(kTransitionStartCalls06[installed],
            reinterpret_cast<uintptr_t>(&IntroTransitionStartBroadcast06))) break;
    if (installed != _countof(kTransitionStartCalls06)) {
        while (installed)
            RedirectChantCall(kTransitionStartCalls06[--installed], kNativeBroadcast06);
        Log("[Presentation] TransitionStart broadcast hook failed; restored CALLs.\r\n");
        return false;
    }
    gIntroTransitionStartReady06 = true;
    Log("[Presentation] Tipoff transition intro stop installed (3 verified native broadcasts, event=16DE, scripted=0, post-lineup only).\r\n");
    return true;
}

constexpr uintptr_t kStartDirectorScene06 = 0x0076EB50;
constexpr uintptr_t kStartDirectorSceneCall06 = 0x0076EDE8;
constexpr uintptr_t kDirectorSceneFinished06 = 0x0076E480;
constexpr uintptr_t kDirectorSceneFinishedCall06 = 0x006498DB;
// 0x76E280 chooses the alternate path when player+58 has bit 0x10 set.
// Otherwise it resolves a record through the player's +54 provider; a null
// record or null controller returns before the normal scene-init CALL.
constexpr uintptr_t kAlternateDirectorScene06 = 0x0076B460;
constexpr uintptr_t kAlternateDirectorSceneCall06 = 0x0076E2A6;
constexpr uintptr_t kNormalDirectorScene06 = 0x0076AF70;
constexpr uintptr_t kNormalDirectorSceneCall06 = 0x0076E443;

struct HuddleTrace06 {
    void* player = nullptr;
    DWORD startedAt = 0;
    unsigned bank = 0;
    unsigned checks = 0;
};

thread_local HuddleTrace06 gHuddleTrace06;

template <typename T>
bool ReadHuddleField06(const void* base, size_t offset, T& value) {
    if (!base) return false;
    const uintptr_t address = reinterpret_cast<uintptr_t>(base);
    if (address > (std::numeric_limits<uintptr_t>::max)() - offset ||
        !IsReadable(reinterpret_cast<const void*>(address + offset), sizeof(value)))
        return false;
    std::memcpy(&value, reinterpret_cast<const void*>(address + offset),
                sizeof(value));
    return true;
}

void LogHuddleState06(const char* phase, void* player) {
    void* routing = nullptr;
    void* provider = nullptr;
    void* controller = nullptr;
    uint8_t flags = 0;
    uint8_t state = 0;
    const bool routingValid = ReadHuddleField06(player, 0x58, routing);
    const bool flagsValid = routingValid && routing &&
        ReadHuddleField06(routing, 0x10, flags);
    const bool providerValid = ReadHuddleField06(player, 0x54, provider);
    const bool controllerValid = ReadHuddleField06(player, 0x38, controller);
    const bool stateValid = ReadHuddleField06(player, 0x51, state);
    char line[320] = {};
    sprintf_s(line, sizeof(line),
        "[Presentation] HUDDLE STATE %s player=%p route=%s flags=%s%02X "
        "provider=%s controller0=%s state51=%s%02X path=%s.\r\n",
        phase, player, routingValid ? (routing ? "present" : "null") : "unreadable",
        flagsValid ? "" : "?", flagsValid ? flags : 0,
        providerValid ? (provider ? "present" : "null") : "unreadable",
        controllerValid ? (controller ? "present" : "null") : "unreadable",
        stateValid ? "" : "?", stateValid ? state : 0,
        flagsValid && (flags & 0x10) ? "alternate" : "normal-or-unknown");
    Log(line);
}

void LogHuddleTrace06(const char* action, const HuddleTrace06& trace,
                      int value) {
    char line[200] = {};
    sprintf_s(line, sizeof(line),
        "[Presentation] HUDDLE %s bank=%u result=%d elapsedMs=%lu checks=%u.\r\n",
        action, trace.bank, value,
        static_cast<unsigned long>(GetTickCount() - trace.startedAt), trace.checks);
    Log(line);
}

int __fastcall TraceStartDirectorScene06(void* player, void*, const uint8_t* record) {
    uint16_t bank = 0;
    if (IsReadable(record, 6))
        std::memcpy(&bank, record + 4, sizeof(bank));

    auto& trace = gHuddleTrace06;
    if (trace.player == player) {
        LogHuddleTrace06("NEXT_RECORD", trace, bank);
        trace = {};
    }
    if (gLineupSceneProfileSelected &&
        (bank == kLineupPlayNowBank06 || bank == kLineupPlayoffBank06))
        trace = {player, GetTickCount(), bank, 0};

    // Stock 06 TIMOUT has one bank-45 BENCH_LOOP record; 07's corresponding
    // record is bank 46 and carries a time-zero audio command (01/0E).
    // Arm from actual record start, never from animation asset loading.
    if (gTimeoutBridgeReady && gTimeoutSceneSync && bank != 45 &&
        gTimeoutSceneLatch.Leave(reinterpret_cast<uintptr_t>(player))) {
        InterlockedExchange(&gTimeoutPresentationEndRequested, 1);
        NativeTimeoutTick06(gTimeoutLastObservedClock, true);
    }

    if (trace.player == player)
        LogHuddleState06("BEFORE", player);
    using StartSceneFn = int (__thiscall*)(void*, const uint8_t*);
    const int duration = reinterpret_cast<StartSceneFn>(kStartDirectorScene06)(player, record);
    if (gLineupSceneProfileSelected &&
        (bank == kLineupPlayNowBank06 || bank == kLineupPlayoffBank06)) {
        LogHuddleState06("AFTER", player);
        LogHuddleTrace06("START duration", trace, duration);
    }
    if (gTimeoutBridgeReady && gTimeoutSceneSync && bank == 45 && duration > 0) {
        gTimeoutSceneLatch.Enter(GetTickCount(), reinterpret_cast<uintptr_t>(player));
        Log("[EnhancedAudio] TIMEOUT animation started bank=45.\r\n");
        // Read native counters here too. This covers an entry callback before
        // the next game-clock poll without requiring a controller-side guess.
        NativeTimeoutTick06(gTimeoutLastObservedClock, true);
    }
    void* director = nullptr;
    if (ReadRouteField06(reinterpret_cast<void*>(kCurrentScriptDirector06), 0, director))
        presentation06::Scene(reinterpret_cast<uintptr_t>(director),
            IsIntroDirector06(director, true), IsOutroDirector06(director, true),
            gLineupSceneProfileSelected, bank, duration);
    StartSpecialOpeningScene06(director, bank, duration);
    StartOutroScene06(bank, duration);
    return duration;
}

int __fastcall TraceAlternateDirectorScene06(void* controller, void*,
                                             void* sceneRecord) {
    using AlternateFn = int (__thiscall*)(void*, void*);
    const int duration =
        reinterpret_cast<AlternateFn>(kAlternateDirectorScene06)(
            controller, sceneRecord);
    if (gHuddleTrace06.player) {
        char line[160] = {};
        sprintf_s(line, sizeof(line),
            "[Presentation] HUDDLE ALTERNATE controller=%s record=%s "
            "duration=%d.\r\n",
            controller ? "present" : "null",
            sceneRecord ? "present" : "null", duration);
        Log(line);
    }
    return duration;
}

int __fastcall TraceNormalDirectorScene06(void* controller, void*,
                                          void* sceneRecord) {
    using NormalFn = int (__thiscall*)(void*, void*);
    const int duration =
        reinterpret_cast<NormalFn>(kNormalDirectorScene06)(
            controller, sceneRecord);
    if (gHuddleTrace06.player) {
        char line[160] = {};
        sprintf_s(line, sizeof(line),
            "[Presentation] HUDDLE NORMAL controller=%s record=%s "
            "duration=%d.\r\n",
            controller ? "present" : "null",
            sceneRecord ? "present" : "null", duration);
        Log(line);
    }
    return duration;
}

int __fastcall TraceDirectorSceneFinished06(void* player, void*) {
    using SceneFinishedFn = int (__thiscall*)(void*);
    const int finished = reinterpret_cast<SceneFinishedFn>(kDirectorSceneFinished06)(player);
    if (finished && gTimeoutBridgeReady && gTimeoutSceneSync &&
        gTimeoutSceneLatch.Leave(reinterpret_cast<uintptr_t>(player))) {
        InterlockedExchange(&gTimeoutPresentationEndRequested, 1);
        NativeTimeoutTick06(gTimeoutLastObservedClock, true);
    }
    auto& trace = gHuddleTrace06;
    if (trace.player == player) {
        ++trace.checks;
        if (trace.checks == 1)
            LogHuddleTrace06("FIRST_CHECK finished", trace, finished);
        if (finished) {
            LogHuddleTrace06("ADVANCE finished", trace, finished);
            trace = {};
        }
    }
    return finished;
}

void InstallHuddleTrace06() {
    if (!gLineupSceneProfileSelected) return;
    if (!CheckCallsiteTarget(kStartDirectorSceneCall06, kStartDirectorScene06) ||
        !CheckCallsiteTarget(kDirectorSceneFinishedCall06, kDirectorSceneFinished06) ||
        !CheckCallsiteTarget(kAlternateDirectorSceneCall06, kAlternateDirectorScene06) ||
        !CheckCallsiteTarget(kNormalDirectorSceneCall06, kNormalDirectorScene06) ||
        !RedirectChantCall(kStartDirectorSceneCall06,
            reinterpret_cast<uintptr_t>(&TraceStartDirectorScene06))) {
        Log("[Presentation] HUDDLE trace unavailable.\r\n");
        return;
    }
    if (!RedirectChantCall(kDirectorSceneFinishedCall06,
            reinterpret_cast<uintptr_t>(&TraceDirectorSceneFinished06))) {
        RedirectChantCall(kStartDirectorSceneCall06, kStartDirectorScene06);
        Log("[Presentation] HUDDLE trace unavailable.\r\n");
        return;
    }
    if (!RedirectChantCall(kAlternateDirectorSceneCall06,
            reinterpret_cast<uintptr_t>(&TraceAlternateDirectorScene06))) {
        RedirectChantCall(kDirectorSceneFinishedCall06, kDirectorSceneFinished06);
        RedirectChantCall(kStartDirectorSceneCall06, kStartDirectorScene06);
        Log("[Presentation] HUDDLE trace unavailable.\r\n");
        return;
    }
    if (!RedirectChantCall(kNormalDirectorSceneCall06,
            reinterpret_cast<uintptr_t>(&TraceNormalDirectorScene06))) {
        RedirectChantCall(kAlternateDirectorSceneCall06, kAlternateDirectorScene06);
        RedirectChantCall(kDirectorSceneFinishedCall06, kDirectorSceneFinished06);
        RedirectChantCall(kStartDirectorSceneCall06, kStartDirectorScene06);
        Log("[Presentation] HUDDLE trace unavailable.\r\n");
        return;
    }
    Log("[Presentation] HUDDLE normal/alternate trace installed.\r\n");
    gDirectorStartHookReady = true;
    gDirectorFinishedHookReady = true;
}

bool InstallTimeoutSceneHooks06() {
    const bool hadStart = gDirectorStartHookReady;
    if ((!hadStart && !CheckCallsiteTarget(kStartDirectorSceneCall06, kStartDirectorScene06)) ||
        (!gDirectorFinishedHookReady &&
         !CheckCallsiteTarget(kDirectorSceneFinishedCall06, kDirectorSceneFinished06)))
        return false;
    if (!hadStart && !RedirectChantCall(kStartDirectorSceneCall06,
            reinterpret_cast<uintptr_t>(&TraceStartDirectorScene06))) return false;
    if (!gDirectorFinishedHookReady && !RedirectChantCall(kDirectorSceneFinishedCall06,
            reinterpret_cast<uintptr_t>(&TraceDirectorSceneFinished06))) {
        if (!hadStart) RedirectChantCall(kStartDirectorSceneCall06, kStartDirectorScene06);
        return false;
    }
    gDirectorStartHookReady = gDirectorFinishedHookReady = true;
    gTimeoutSceneHookReady = true;
    Log("[EnhancedAudio] TIMEOUT native animation start/end hooks installed.\r\n");
    return true;
}

bool InstallPregameAudio06() {
    if (!gHybridScenesSelected) return false;
    for (int id = kFirst07PregameRequest; id <= kLast07PregameRequest; ++id)
        if (g07SampleTypes[id] != 1) return false;
    if (gPostseasonOpeningEnabled06) {
        for (int id = 165; id <= 167; ++id)
            if (g07SampleTypes[id] != 1) {
                gPostseasonOpeningEnabled06 = false;
                Log("[Presentation] Postseason opening records 165-167 unavailable; regular cues retained.\r\n");
                break;
            }
    }
    for (uintptr_t site : kAnimBankPairCalls06)
        if (!CheckCallsiteTarget(site, kAnimBankPair06)) {
            Log("[Presentation] PREGAME animation CALL signature mismatch.\r\n");
            return false;
        }
    constexpr uint8_t clockBytes[] = {0xA1, 0x6C, 0x2C, 0xCB, 0x00};
    if (!gAudioClockTrampoline &&
        !InstallAudioNativeEntry06({kGameClock06, clockBytes, sizeof(clockBytes),
            reinterpret_cast<void*>(&AudioClock06Thunk), &gAudioClockTrampoline})) {
        Log("[Presentation] PREGAME game clock hook unavailable.\r\n");
        return false;
    }
    size_t installed = 0;
    for (; installed < _countof(kAnimBankPairCalls06); ++installed)
        if (!RedirectChantCall(kAnimBankPairCalls06[installed],
                reinterpret_cast<uintptr_t>(&PregameAnimBankPair06)))
            break;
    if (installed != _countof(kAnimBankPairCalls06)) {
        while (installed != 0)
            RedirectChantCall(kAnimBankPairCalls06[--installed], kAnimBankPair06);
        Log("[Presentation] PREGAME animation CALL patch failed.\r\n");
        return false;
    }
    if (!CheckCallsiteTarget(kIntroAsfPlaybackCall06, kPlayAsf06) ||
        !RedirectChantCall(kIntroAsfPlaybackCall06,
            reinterpret_cast<uintptr_t>(&IntroAsfPlayback06))) {
        Log("[Presentation] PREGAME ASF CALL hook unavailable.\r\n");
    }
    gPregameHookReady = true;
    Log(gPostseasonOpeningEnabled06 ?
        "[Presentation] PREGAME cue hook installed: regular 171-179, custom playoffs/Finals 165-167.\r\n" :
        "[Presentation] PREGAME cue hook installed (07 requests 171-179).\r\n");
    return true;
}

bool InstallTimeoutVolumeHook() {
    // Legacy v1.3 sample-ID matching is experimental and opt-in only.
    if (gTimeoutVolumeMethod != 2 || gTimeoutVolumePercent == 100)
        return false;
    if (!CheckCallsiteTarget(kBankSamplePlayCall06, kBankSamplePlay06)) {
        Log("[EnhancedAudio] TIMEOUT VOLUME: native bank callsite mismatch; "
            "native level retained.\r\n");
        return false;
    }
    if (!RedirectChantCall(kBankSamplePlayCall06,
            reinterpret_cast<uintptr_t>(&TimeoutBankSamplePlay06))) {
        Log("[EnhancedAudio] TIMEOUT VOLUME: bank callback patch failed; "
            "native level retained.\r\n");
        return false;
    }
    gTimeoutVolumeHookReady = true;
    return true;
}

bool InstallTimeoutVoiceObserver() {
    if (!CheckCallsiteTarget(kAemsVoiceCreateCall06, kAemsVoiceCreate06)) {
        Log("[EnhancedAudio] TIMEOUT native voice creator signature mismatch; "
            "observer disabled.\r\n");
        return false;
    }
    if (!RedirectChantCall(kAemsVoiceCreateCall06,
            reinterpret_cast<uintptr_t>(&TimeoutAemsVoiceCreate06)))
        return false;
    gTimeoutVoiceObserverReady = true;
    return true;
}

bool InstallTimeoutOwnedHelperObserver06() {
    // Complete independent prologue, no relative instructions to relocate.
    constexpr uint8_t expected[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18};
    if (!InstallAudioNativeEntry06({kSampleHelper06, expected, sizeof(expected),
            reinterpret_cast<void*>(&TimeoutOwnedSampleHelper06), &gSampleHelperTrampoline})) {
        Log("[EnhancedAudio] TIMEOUT owner helper observer unavailable; listener counts still observed.\r\n");
        return false;
    }
    Log("[EnhancedAudio] TIMEOUT event-owner helper observer installed.\r\n");
    return true;
}

void ValidateTimeoutInstanceRelease06() {
    constexpr uint8_t destroy[] = {0x53,0x56,0x8B,0x74,0x24,0x0C,0x33,0xDB};
    constexpr uint8_t mark[] = {0xC7,0x40,0x0C,0x01,0x00,0x00,0x00};
    gTimeoutInstanceReleaseReady06 =
        IsReadable(reinterpret_cast<void*>(0x00727642), sizeof(destroy)) &&
        std::memcmp(reinterpret_cast<void*>(0x00727642), destroy, sizeof(destroy)) == 0 &&
        IsReadable(reinterpret_cast<void*>(0x00728956), sizeof(mark)) &&
        std::memcmp(reinterpret_cast<void*>(0x00728956), mark, sizeof(mark)) == 0 &&
        CheckCallsiteTarget(0x0072895D, 0x00727642);
    Log(gTimeoutInstanceReleaseReady06 ?
        "[EnhancedAudio] TIMEOUT occupied-instance native teardown verified.\r\n" :
        "[EnhancedAudio] TIMEOUT native teardown signature mismatch; instance release disabled.\r\n");
}

bool InstallTimeoutDispatchHooks() {
    if (gTimeoutDispatchHookReady) return true;
    if (!CheckCallsiteTarget(kAemsSubmitInitial06, kAemsSubmit06) ||
        !CheckCallsiteTarget(kAemsSubmitRetry06, kAemsSubmit06)) {
        Log("[EnhancedAudio] TIMEOUT dispatcher signature mismatch; "
            "status cannot be verified.\r\n");
        return false;
    }
    const uintptr_t target = reinterpret_cast<uintptr_t>(&TimeoutAemsSubmit06);
    if (!RedirectChantCall(kAemsSubmitInitial06, target)) return false;
    if (!RedirectChantCall(kAemsSubmitRetry06, target)) {
        RedirectChantCall(kAemsSubmitInitial06, kAemsSubmit06);
        return false;
    }
    gTimeoutDispatchHookReady = true;
    return true;
}

bool InstallOutroAudio06() {
    if (!gOutroEnabled06) return false;
    if (gOutroHooksReady06) return true;
    for (int id = 180; id <= 183; ++id) {
        if (g07SampleTypes[id] != 1) {
            Log("[Presentation] OUTRO 07 bank records 180-183 unverified; disabled.\r\n");
            return false;
        }
    }
    constexpr uint8_t reference[] = {0xA1,0x3C,0x1D,0xCB,0x00,0xC3};
    constexpr uint8_t difference[] = {
        0x8B,0x44,0x24,0x04,0x85,0xC0,0x8B,0x0D,0x74,0x2C,0xCB,0x00,0x56,0x75,0x32};
    constexpr uint8_t score[] = {
        0x8B,0x44,0x24,0x04,0x8B,0x84,0x81,0x9C,0x01,0x00,0x00,0xC2,0x04,0x00};
    if (!gIntroBoundaryReady06 ||
        !IsReadable(reinterpret_cast<void*>(kReferenceScoreSide06), sizeof(reference)) ||
        std::memcmp(reinterpret_cast<void*>(kReferenceScoreSide06), reference, sizeof(reference)) != 0 ||
        !IsReadable(reinterpret_cast<void*>(kScoreDifference06), sizeof(difference)) ||
        std::memcmp(reinterpret_cast<void*>(kScoreDifference06), difference, sizeof(difference)) != 0 ||
        !IsReadable(reinterpret_cast<void*>(0x005E9E50), sizeof(score)) ||
        std::memcmp(reinterpret_cast<void*>(0x005E9E50), score, sizeof(score)) != 0 ||
        !CheckCallsiteTarget(0x0062E385, 0x005E9E50) ||
        !CheckCallsiteTarget(0x0062E398, 0x005E9E50) ||
        !CheckCallsiteTarget(0x0062E3B7, 0x005E9E50) ||
        !CheckCallsiteTarget(0x0062E3CA, 0x005E9E50)) {
        Log("[Presentation] OUTRO director/result signature mismatch; disabled.\r\n");
        return false;
    }
    if (!InstallTimeoutDispatchHooks()) return false;
    if (!gTimeoutInstanceReleaseReady06) ValidateTimeoutInstanceRelease06();
    if (!gTimeoutInstanceReleaseReady06) {
        Log("[Presentation] OUTRO native chant-instance teardown unavailable; disabled.\r\n");
        return false;
    }
    constexpr uint8_t clock[] = {0xA1,0x6C,0x2C,0xCB,0x00};
    if (!gAudioClockTrampoline &&
        !InstallAudioNativeEntry06({kGameClock06, clock, sizeof(clock),
            reinterpret_cast<void*>(&AudioClock06Thunk), &gAudioClockTrampoline})) {
        Log("[Presentation] OUTRO lifetime clock unavailable; disabled.\r\n");
        return false;
    }
    if (!gDirectorStartHookReady) {
        if (!CheckCallsiteTarget(kStartDirectorSceneCall06, kStartDirectorScene06) ||
            !RedirectChantCall(kStartDirectorSceneCall06,
                reinterpret_cast<uintptr_t>(&TraceStartDirectorScene06))) {
            Log("[Presentation] OUTRO scene-start CALL unverified; disabled.\r\n");
            return false;
        }
        gDirectorStartHookReady = true;
    }
    gOutroHooksReady06 = true;
    Log("[Presentation] OUTRO enabled: END_GAME director 6, native scene start, 07 result-selected cues 180-183, shared volume, director-exit stop.\r\n");
    return true;
}

bool InstallSpecialOpeningAudio06() {
    if (!gSpecialOpeningsEnabled06 || !gIntroBoundaryReady06) return false;
    for (int id = 184; id <= 186; ++id)
        if (g07SampleTypes[id] != 1) {
            Log("[Presentation] SPECIAL_INTRO records 184-186 unavailable; disabled.\r\n");
            return false;
        }
    if (!InstallTimeoutDispatchHooks()) return false;
    if (!gTimeoutInstanceReleaseReady06) ValidateTimeoutInstanceRelease06();
    if (!gTimeoutInstanceReleaseReady06) return false;
    constexpr uint8_t clock[] = {0xA1,0x6C,0x2C,0xCB,0x00};
    if (!gAudioClockTrampoline &&
        !InstallAudioNativeEntry06({kGameClock06, clock, sizeof(clock),
            reinterpret_cast<void*>(&AudioClock06Thunk), &gAudioClockTrampoline}))
        return false;
    if (!gDirectorStartHookReady) {
        if (!CheckCallsiteTarget(kStartDirectorSceneCall06, kStartDirectorScene06) ||
            !RedirectChantCall(kStartDirectorSceneCall06,
                reinterpret_cast<uintptr_t>(&TraceStartDirectorScene06))) return false;
        gDirectorStartHookReady = true;
    }
    gSpecialOpeningReady06 = true;
    Log("[Presentation] SPECIAL_INTRO enabled: All-Star/Rookie=184, dunk=185, three-point=186; scoped 06 scene start, shared volume, director-exit stop.\r\n");
    return true;
}

bool InstallChantTrace() {
    for (uintptr_t site : kChantCallsites) {
        if (!CheckChantCallsite(site)) {
            char line[192] = {};
            sprintf_s(line, sizeof(line),
                "[EnhancedAudio] Trace not installed: unexpected CALL at %08lX.\r\n",
                static_cast<unsigned long>(site));
            Log(line);
            return false;
        }
    }
    const uintptr_t hook = reinterpret_cast<uintptr_t>(&TraceChantRequest);
    size_t completed = 0;
    for (; completed < kChantCallsiteCount; ++completed) {
        if (!RedirectChantCall(kChantCallsites[completed], hook)) break;
    }
    if (completed != kChantCallsiteCount) {
        for (size_t i = 0; i < completed; ++i)
            RedirectChantCall(kChantCallsites[i], kChantWrapper06);
        Log("[EnhancedAudio] Trace installation failed; restored patched CALLs.\r\n");
        return false;
    }
    Log("[EnhancedAudio] C_Chant_Music trace installed: 12/12 direct CALLs.\r\n");
    Log("[EnhancedAudio] CHANT lines show 06 requested ID, forwarded ID and "
        "07 slot type; they do NOT identify actual sound content.\r\n");
    return true;
}

// Initialize the actual playback playlist independently from the legacy
// CallTimeout request trace.  v1.0 accidentally initialized this only inside
// InstallTimeoutHooks(), which runs exclusively in trace mode 2; playback
// mode 1 then always selected from an empty bag and returned silently.
bool InitializeTimeoutBag() {
    gTimeoutBag.ids.clear();
    gTimeoutBag.cursor = 0;
    gTimeoutBag.last = -1;
    for (int id : kTimeout07Ids) {
        if (g07SampleTypes[id] != 1) {
            Log("[EnhancedAudio] TIMEOUT 07 ABK record mismatch; disabled.\r\n");
            return false;
        }
    }
    if (gTimeoutPool != 7) {
        gTimeoutBag.ids.push_back(156);
        gTimeoutBag.ids.push_back(157);
    }
    if (gTimeoutPool != 6) {
        gTimeoutBag.ids.push_back(158);
        gTimeoutBag.ids.push_back(159);
    }
    gTimeoutBag.cursor = gTimeoutBag.ids.size();
    return !gTimeoutBag.ids.empty();
}

bool InstallTimeoutHooks() {
    for (uintptr_t site : kTimeoutSubmitSites) {
        if (!CheckCallsiteTarget(site, kTimeoutSubmit06)) {
            Log("[EnhancedAudio] TIMEOUT 06 callsite mismatch; disabled.\r\n");
            return false;
        }
    }
    const uintptr_t thunk = reinterpret_cast<uintptr_t>(&TimeoutSubmitThunk);
    size_t completed = 0;
    for (; completed < kTimeoutSubmitSiteCount; ++completed)
        if (!RedirectChantCall(kTimeoutSubmitSites[completed], thunk)) break;
    if (completed != kTimeoutSubmitSiteCount) {
        for (size_t i = 0; i < completed; ++i)
            RedirectChantCall(kTimeoutSubmitSites[i], kTimeoutSubmit06);
        Log("[EnhancedAudio] TIMEOUT patch failed; restored prior sites.\r\n");
        return false;
    }
    Log(gTimeoutMode == 1 ?
        "[EnhancedAudio] TIMEOUT request quieting installed (3 verified CALLs).\r\n" :
        "[EnhancedAudio] TIMEOUT request trace installed (mode 2).\r\n");
    return true;
}

bool InstallDefenseHooks(int mode) {
    if (mode < 1 || mode > 3) return false;
    for (uintptr_t site : kDefenseSelectorCalls) {
        if (!CheckCallsiteTarget(site, kSelector06)) {
            Log("[EnhancedAudio] Defense selector CALL mismatch; defense bridge disabled.\r\n");
            return false;
        }
    }
    for (int id = 11; id <= (mode >= 2 ? 31 : 13); ++id) {
        if (g07SampleTypes[id] != 1) {
            Log("[EnhancedAudio] Unexpected 07 defense sample type; bridge disabled.\r\n");
            return false;
        }
    }
    const DWORD tlsSlot = TlsAlloc();
    if (tlsSlot == TLS_OUT_OF_INDEXES) {
        Log("[EnhancedAudio] Unable to allocate defense TLS; bridge disabled.\r\n");
        return false;
    }
    gDefenseTls = tlsSlot;
    const uintptr_t hook = reinterpret_cast<uintptr_t>(&DefenseSelectorThunk);
    size_t completed = 0;
    for (; completed < kDefenseSelectorCallCount; ++completed) {
        if (!RedirectChantCall(kDefenseSelectorCalls[completed], hook)) break;
    }
    if (completed != kDefenseSelectorCallCount) {
        for (size_t i = 0; i < completed; ++i)
            RedirectChantCall(kDefenseSelectorCalls[i], kSelector06);
        TlsFree(gDefenseTls);
        gDefenseTls = TLS_OUT_OF_INDEXES;
        Log("[EnhancedAudio] Defense patch failed; original selector CALLs restored.\r\n");
        return false;
    }
    gDefenseMode = mode;
    if (mode == 1)
        Log("[EnhancedAudio] Defense bridge mode 1: native family requests 11/12/13.\r\n");
    else if (mode == 2)
        Log("[EnhancedAudio] Defense bridge mode 2: legacy v0.4 high shuffle 13..31.\r\n");
    else
        Log("[EnhancedAudio] Defense bridge mode 3: shuffled request families "
            "{11,14..17}/{12,18..24}/{13,25..31}; actual AST samples depend "
            "on 07 ABK routing and controls.\r\n");
    return true;
}

// Graphics need the scene publisher even with 07_DITTIES=0. These hooks
// publish IDs/visibility only; they never enable the audio player themselves.
void InstallLive07OverlayBridge06() {
    if (!live07features06::Read().overlays) return;
    InstallIntroTransitionHooks06();
    InstallIntroTransitionStart06();
    if (!gIntroBoundaryReady06) {
        Log("[Presentation] 07_OVERLAYS director hooks unavailable.\r\n");
        return;
    }
    if (!gDirectorStartHookReady) {
        if (!CheckCallsiteTarget(kStartDirectorSceneCall06, kStartDirectorScene06) ||
            !RedirectChantCall(kStartDirectorSceneCall06,
                reinterpret_cast<uintptr_t>(&TraceStartDirectorScene06))) {
            Log("[Presentation] 07_OVERLAYS scene publisher unavailable.\r\n");
            return;
        }
        gDirectorStartHookReady = true;
    }
    Log("[Presentation] 07_OVERLAYS scene publisher ready (audio independent).\r\n");
}
#endif

#include "TeamSoundTest06.h"

// Internal verified profile: the INI exposes feature switches only.
void ApplyLive07AudioDefaults06() {
    gMatch07DittyVolume = true;
    gPlayerIntroMusicEnabled = true;
    gStopIntroAtTipoff06 = true;
    gSpecialOpeningsEnabled06 = true;
    gPostseasonOpeningEnabled06 = true;
    gOutroEnabled06 = true;
    gOffenseMode = 2;
    gIntroMode = 0;
    gUnmappedChantPolicy = 1;
    gAutoSituationalMap = 1;
    gTimeoutMode = 1;
    gTimeoutPool = 0;
    gTimeoutVolumePercent = 100;
    gTimeoutVolumeMethod = 3;
    gTimeoutBankMatchMode = 1;
    gTimeoutSceneSync = 1;
    gTimeoutStopOriginal = 1;
    gTimeoutMinGapMs = 8000;
    gTimeoutDelayMs = 100;
    gTimeoutMaxCueMs = 20000;
    gPostseasonOpeningMusic.ids = {165, 166, 167};
    gPostseasonOpeningMusic.cursor = gPostseasonOpeningMusic.ids.size();
    gPostseasonOpeningMusic.last = -1;
}

} // namespace

void Initialize() {
    if (!live07features06::Read().ditties)
        return;
    if (!IsLive06()) {
        Log("[EnhancedAudio] 07_DITTIES=1 ignored: unsupported game/build.\r\n");
        return;
    }
    // The log is append-only: mark each launch to distinguish old failures.
    Log("[EnhancedAudio] --- v1.11.2 unmapped chant isolation + bounded hooks (new launch) ---\r\n");
    constexpr char alternateBank[] = ".\\audio\\aems\\x07tties.abk";
    constexpr char alternateStream[] = ".\\audio\\aems\\x07tties.ast";
    const bool useAlternatePair = HasAsset(alternateBank) && HasAsset(alternateStream);
    if (useAlternatePair) {
        AssetNamePair names(0x00B99C98, "xditties.abk", 0x00B99CA8, "xditties.ast");
        if (!names || !Validate07Bank(alternateBank, alternateStream)) return;
        names.Apply("x07tties.abk", "x07tties.ast");
        Log("[EnhancedAudio] Live 07 alternate ditty bank selected.\r\n");
    } else if (!Validate07Bank(".\\audio\\aems\\xditties.abk",
                               ".\\audio\\aems\\xditties.ast")) {
        return;
    }
    ApplyLive07AudioDefaults06();
    gPlayerIntroMusic.ids.clear();
    gPlayerIntroMusic.cursor = 0;
    gPlayerIntroMusic.last = -1;
    if (gPlayerIntroMusicEnabled) {
        for (int id = 90; id <= 133; ++id) {
            if (g07SampleTypes[id] != 1) {
                gPlayerIntroMusicEnabled = false;
                gPlayerIntroMusic.ids.clear();
                Log("[Presentation] PLAYER_INTRO playlist validation failed; replacement disabled.\r\n");
                break;
            }
            gPlayerIntroMusic.ids.push_back(id);
        }
        gPlayerIntroMusic.cursor = gPlayerIntroMusic.ids.size();
    }
    if (useAlternatePair)
        Log("[EnhancedAudio] TIMEOUT playback uses the validated x07tties ABK/AST pair.\r\n");
    // Native scene starts authorize playback; distinct accepted decrements
    // debounce timeouts without rejecting a new scene after a quick skip.
    gTimeoutGate.SetTiming(gTimeoutDelayMs, 0);
    gDefenseRng ^= GetTickCount();
    gManualChantMap.fill(-1);
    if (gAutoSituationalMap == 1) {
        const int verified[5] = {78, 79, 81, 82, 83};
        for (int i = 0; i < 5; ++i) {
            if (gManualChantMap[i + 6] == -1 &&
                g07SampleTypes[verified[i]] == 1)
                gManualChantMap[i + 6] = verified[i];
        }
        Log("[EnhancedAudio] User-verified situational mapping: "
            "06 6..10 -> 07 78/79/81/82/83.\r\n");
    }
    if (gOffenseMode == 2 && !InitDynamicMusic()) {
        Log("[EnhancedAudio] Dynamic music pool validation failed; no patches.\r\n");
        return;
    }
    if (!IsReadable(reinterpret_cast<void*>(kPoolA), kCountA * 4) ||
        !IsReadable(reinterpret_cast<void*>(kPoolB), kCountB * 4) ||
        std::memcmp(reinterpret_cast<const void*>(kPoolA), kOriginalA, sizeof(kOriginalA)) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(kPoolB), kOriginalB, sizeof(kOriginalB)) != 0) {
        Log("[EnhancedAudio] Original 06 pool signature mismatch; no patches applied.\r\n");
        return;
    }

    // Mode 2 hooks both native C_Chant_Music callsites and chooses from
    // independent launcher-owned playlists. Do not modify the 06 fixed
    // pool arrays in this mode: original engine still walks/shuffles them,
    // but its chosen IDs are replaced before playback.
    if (gOffenseMode != 2) {
        const uint32_t* offenseA =
            (gOffenseMode == 1) ? kNative07OffenseA : kExperimental07;
        const uint32_t* offenseB =
            (gOffenseMode == 1) ? kNative07OffenseB : kExperimental07 + kCountA;
        if (!WritePool(kPoolA, offenseA, kCountA)) {
            Log("[EnhancedAudio] Failed to write pool A.\r\n");
            return;
        }
        if (!WritePool(kPoolB, offenseB, kCountB)) {
            WritePool(kPoolA, kOriginalA, kCountA);
            Log("[EnhancedAudio] Failed to write pool B; pool A restored.\r\n");
            return;
        }
        if (gOffenseMode == 1)
            Log("[EnhancedAudio] Native 07 offense sources 0..2 installed "
                "in 06 fixed 32+35 slots (one repeat).\r\n");
        else
            Log("[EnhancedAudio] Legacy v0.5 experimental game-music "
                "pools installed: 32+35.\r\n");
    } else {
        Log("[EnhancedAudio] Dynamic music mode 2: original 06 pools remain "
            "unchanged; native 07 playlists A/B/HIGH selected at "
            "C_Chant_Music callsites.\r\n");
        char msg[180] = {};
        sprintf_s(msg, sizeof(msg),
            "[EnhancedAudio] Dynamic playlist sizes: A=%u B=%u HIGH=%u "
            "highChance=%d%%.\r\n",
            static_cast<unsigned>(gMusicA.ids.size()),
            static_cast<unsigned>(gMusicB.ids.size()),
            static_cast<unsigned>(gMusicHigh.ids.size()), gOffenseHighPercent);
        Log(msg);
    }
    if (gIntroMode == 1)
        Log("[EnhancedAudio] Experimental long-form shuffle: 22 07 loop-pair requests 134..155; NOT intro/outro event port.\r\n");
    else
        Log("[EnhancedAudio] Legacy intro translation: 06 184..197 -> 07 134..147.\r\n");
    if (gUnmappedChantPolicy == 1)
        Log("[EnhancedAudio] Unmapped 06 situational/player chants 6..36 "
            "skipped (null playback handle).\r\n");
    Log("[EnhancedAudio] 06 airball, missed-FT and cowbell equivalents are "
        "mapped automatically; 07 MVP/player-name "
        "equivalents remain unmapped.\r\n");
#if defined(_M_IX86)
    const bool chantHooksReady = InstallChantTrace();
    if (gOffenseMode == 2 && !chantHooksReady) {
        Log("[EnhancedAudio] Dynamic selector NOT installed: wrapper callsites "
            "unverified. Original 06 pool IDs remain active.\r\n");
        return;
    }
    Install07DittyVolumeHooks06();
    InstallIntroTransitionHooks06();
    InstallIntroTransitionStart06();
    if (chantHooksReady && gPlayerIntroMusicEnabled) {
        InstallTimeoutDispatchHooks();
        ValidateTimeoutInstanceRelease06();
        Log("[Presentation] PLAYER_INTRO native 06 roll-call request 29 -> shuffled 07 requests 90-133; scene-triggered playback disabled.\r\n");
    }
    // Mode 1 uses two dedicated validated native entry hooks to receive the
    // clock and frontend lifecycle directly. It never calls ShotClock.cpp.
    // Crucially the timeout playlist must be filled in playback mode 1, not
    // only in trace mode 2 (the v1.0 silent-timeout regression).
    if (gTimeoutMode == 1) {
        if (!InitializeTimeoutBag()) {
            Log("[EnhancedAudio] TIMEOUT v1.0.1: playlist initialization failed; "
                "playback disabled.\r\n");
        } else {
            // Independent gain hook failure must not disable the working
            // timeout player or disturb the gameplay/defense bridge.
            if (gTimeoutSceneSync && !InstallTimeoutSceneHooks06()) {
                Log("[EnhancedAudio] TIMEOUT animation hook signature mismatch; disabled.\r\n");
            } else if (!InstallStandaloneTimeoutRuntime06()) {
                Log("[EnhancedAudio] TIMEOUT standalone runtime hook failed; disabled.\r\n");
            } else {
                InstallTimeoutDispatchHooks();
                ValidateTimeoutInstanceRelease06();
                InstallTimeoutVoiceObserver();
                InstallTimeoutOwnedHelperObserver06();
                InstallTimeoutVolumeHook();
                gTimeoutBridgeReady = true;
                if (!InstallTimeoutHooks())
                    Log("[EnhancedAudio] TIMEOUT request quieting unavailable; acceptance/animation playback retained.\r\n");
                char msg[512] = {};
                sprintf_s(msg, sizeof(msg),
                    "[EnhancedAudio] TIMEOUT v1.7.1: standalone playback enabled; "
                    "playlist=%u pool=%d delay=%lu max=%lu volume=%d%% "
                    "volumeMode=%d voiceObserver=%s dispatchStatus=%s sceneSync=%d.\r\n",
                    static_cast<unsigned>(gTimeoutBag.ids.size()), gTimeoutPool,
                    static_cast<unsigned long>(gTimeoutDelayMs),
                    static_cast<unsigned long>(gTimeoutMaxCueMs),
                    gTimeoutVolumePercent, gTimeoutVolumeMethod,
                    gTimeoutVoiceObserverReady ? "yes" : "no",
                    gTimeoutDispatchHookReady ? "yes" : "no",
                    gTimeoutSceneSync);
                Log(msg);
            }
        }
    } else if (gTimeoutMode == 2 && !InstallTimeoutHooks()) {
        Log("[EnhancedAudio] Timeout request trace disabled; other audio unaffected.\r\n");
    }
    if (chantHooksReady) InstallPregameAudio06();
    if (chantHooksReady) InstallOutroAudio06();
    if (chantHooksReady) InstallSpecialOpeningAudio06();
    if (!gDirectorStartHookReady && gIntroBoundaryReady06 &&
        CheckCallsiteTarget(kStartDirectorSceneCall06, kStartDirectorScene06) &&
        RedirectChantCall(kStartDirectorSceneCall06, reinterpret_cast<uintptr_t>(&TraceStartDirectorScene06)))
        gDirectorStartHookReady = true;

    if (chantHooksReady) InstallTeamSoundTest06();
    if (chantHooksReady) InstallDefenseHooks(3);

#else
    Log("[EnhancedAudio] Chant/defense hooks require a 32-bit (x86) build.\r\n");
#endif
}

} // namespace enhanced_audio

void InitializeEnhancedAudio() {
    if (enhanced_audio::IsLive06()) {
        enhanced_audio::InitializeLive07Cutscenes();
#if defined(_M_IX86)
        enhanced_audio::InstallHuddleTrace06();
#endif
    }
    enhanced_audio::Initialize();
#if defined(_M_IX86)
    if (enhanced_audio::IsLive06())
        enhanced_audio::InstallLive07OverlayBridge06();
#endif
}
