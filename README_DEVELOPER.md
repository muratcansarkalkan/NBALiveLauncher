# NBA Live Launcher: developer reference

> End-user installation and settings guide: see `README.md`.

A runtime-patching ASI plugin for the PC releases of **NBA Live 2005, 06, 07 and 08**. It loads into the game process, identifies the executable, and adds widescreen and high-resolution support, game-setup automation, a themeable broadcast-graphics system, anti-aliasing, audio and presentation features, stability fixes and diagnostics.

Nothing on disk is modified: no EXE edits and no BIG repacking. Every change is made in process memory. Every hook is **byte-validated** against the expected original instructions and **fails closed** (it does not install) if the bytes or runtime state do not match.

- Output: `NBALiveLauncher.asi` (32-bit Windows DLL, renamed)
- Language/toolchain: C++ (`stdcpplatest`), MSVC, toolset `v141_xp`, Win32/x86 only
- Configuration: `main.ini` in the game folder, plus JSON files under `assets\`
- License: MIT (see `LICENSE`)

> The earlier contents of this file (EnhancedAudio v1.7.1 patch notes) are preserved in `README_AUDIO_v1.7.1.md`.

---

## 1. Supported builds

The game is detected in `Main.cpp` by PE entry point plus a marker value in memory. Only these builds are recognized:

| Game | Entry point | Marker check |
| --- | --- | --- |
| NBA Live 2005 1.0 NOCD | `0xCD8005` | (entry point alone) |
| NBA Live 06 1.0 NOCD | `0x40109F` | float `1.3333334` at `0xBD832C` |
| NBA Live 07 1.1 NOCD | `0x40109F` | float `1.3333334` at `0xBBBC3C` |
| NBA Live 08 1.0 NOCD | `0x40109F` | float `1.3333334` at `0xC3DF84` |

Other executables are ignored. Several features are further restricted to a subset of games. See the matrix in section 4, which comes from reading the source rather than from testing every combination in-game.

---

## 2. Building

### Requirements

- Visual Studio with the **v141_xp** toolset (VS 2017 XP-targeting toolset) and the Windows SDK
- The **fifam-api** headers, supplied separately as `fifam-api.zip`. They provide `plugin-std.h` (`plugin::patch`, `CallMethod`, `RedirectCall`, `FM::GetEntryPoint`, ...) and the bundled `injector` headers.
- No other third-party libraries. JSON parsing is hand-written, and the D3D9 hook chain is internal (`D3D9HookChain.h`).

### Configure paths (required once)

`NBALiveLauncher.vcxproj` currently contains developer-machine paths. Change them before your first build:

| Setting | Current value | Change to |
| --- | --- | --- |
| `AdditionalIncludeDirectories` | `C:\CodingReturn\fifam-api\include\` | where you unpacked `fifam-api\include` |
| `OutDir` | `C:\Games\NBA Live 06\plugins\` | your plugin output folder |
| Post-build step | copies to `C:\Games\NBA LIVE 2005 / 07 / 08\plugins` | your game folders, or remove it |

### Build

```bat
build_all_launcher_only.bat            :: kills running nba2005/nbalive06/07/08.exe, then builds
py build_all_launcher_only.py --clean  :: clean build
py build_all_launcher_only.py --cpp NBALiveLauncher.sln --platform Win32
```

The script locates MSBuild through `vswhere`. Alternatively, open `NBALiveLauncher.sln` and build **Win32**.

### Install

Place the built `.asi` in the game's `plugins\` folder (the game must already load ASI plugins) and put a `main.ini` in the game root. Settings are read relative to the working directory (`.\main.ini`), so launch the game from its own folder.

---

## 3. Architecture

### Startup flow

`Main.cpp` constructs a global `NBALiveLauncher` object at load time. Its constructor runs the initializers in this order:

1. **Diagnostics first:** `InitializeDebugConsole`, `InitializeDebugLogging`
2. **Early, before the game starts:** `InitializeMemoryUpgrader`, `InstallExitWorkaround`, `InitializeCustomPaths`, `InitializeEnhancedAudio`, `InitializeCustomCamera`, `InitializeArenaLighting`, `InitializeAntiAliasing` (must precede D3D9 device creation)
3. **Per-game installers:** `NBAResolution0508()` selects `Install_LIVE2005/06/07/08()`, plus `transition::Initialize()` (currently called from the 06 branch only; see section 9)
4. **Gameplay fix:** `NBALiveTurnoverFix::Install()` (06 only)
5. **Features:** `EnableWindowed`, `InitializeShotClock` (the overlay and broadcast-graphics system), `InitializeStartupTeams`, `InitializeAutoStartGame`, `InitializeControllerSetup`, `InitializeDeviceNavigation`, `InitializeStadiumDornaConfig`, `InitializeJumbotronRuntime`, `InitializeJerseys`

### Patching conventions

- Hooks are `CALL rel32` redirects or 5-byte `JMP` detours. They replace complete, verified instruction runs, run the displaced instructions, then rejoin native code.
- Native engine functions and globals are addressed by hardcoded virtual addresses, with a separate address table per game (for example `ShotClockGames.cpp` and the per-game structs in `JumbotronRuntime.cpp`).
- D3D9 interception goes through `D3D9HookChain.h`. It keeps one original-function pointer per vtable and hook pair, so the launcher and a ReShade proxy can both hook the same device without recursion.
- A shared `PresentScope` and `ProbeScope` stop nested native `Present` calls from drawing the overlays twice.
- Anything that reads game memory under SEH keeps only POD locals across the `__try`.

### Rendering and overlay pipeline

`ShotClock.cpp` hooks D3D9 `Present` and owns the overlay frame:

```
game state (clock, score, fouls, stats events)
        │  native readers per game (ShotClockGames.cpp)
        ▼
 ShotClock.cpp  ──►  PopupTheme / ScoreboardConfig (JSON theme)
        │                    │
        │                    ▼
        │            ScoreboardRenderer  +  PopupFont (shared glyph atlas)
        ▼
  SportsTicker (drawn last, F7)  ──►  Present
```

Presentation state shared between the audio and graphics code lives in `PresentationBridge06.h` (header-only, one instance per process).

---

## 4. Module reference

"Games" below is what the source gates on. "Verified" means the code checks bytes before patching. It does not mean the feature was tested in-game.

| File(s) | What it does | Games |
| --- | --- | --- |
| `Main.cpp`, `Games.h`, `Resolutions.h` | Entry point, game detection, init order | all |
| `GameLive2005/06/07/08.cpp` | Per-game installers: resolution tables, widescreen perspective projection (real viewport aspect, vertical FOV preserved), expanded conical-frustum culling, high-res frontend and resolution slots, Display Settings menu | each |
| `ResolutionMenuStrings.h`, `AdjustWSUI.*`, `assets\05WSUI`, `assets\06WSUI` | Custom resolution list text; copies or removes widescreen frontend UI files | 05, 06 |
| `EnableWindowed.cpp` | `[DISPLAY] WINDOWED=1` forces windowed mode | all |
| `AntiAliasing.*` | D3D9 device hook: MSAA, SSAA (supersampling), screenshot redirection and format | 05–08 detected |
| `D3D9HookChain.h` | Shared, chain-safe vtable hooking | all |
| `ShotClock.*`, `ShotClockGames.*` | Overlay engine, native stat and clock readers, intro/Starting 5/outro/lineup/violation/foul/play-call/stat graphics, box-score CSV export (F6), theme hot reload (F5) | 05–08 |
| `ScoreboardConfig.*`, `ScoreboardRenderer.*`, `PopupTheme.*`, `PopupFont.*`, `StatOverlayTypes.h` | JSON theme model and Direct3D 9 renderer: layers, bindings, fonts, strokes and shadows, gradients, indicators | all overlay games |
| `SportsTicker.*` | Bottom-of-screen ticker fed from a text file; scroll or flip mode; F7 toggles (see `README_TICKER.md`) | overlay games |
| `GameSetup.*` | Startup Play Now automation: teams, jerseys, starting fives, arena, controller-independent game mode, forced playoff stage and series context, Practice setup | 05–08 |
| `AutoStartGame.*`, `AutoStartInternal.h` | Skips splash and health screens and starts straight into a game, using custom BIG files loaded in memory | 05–08 |
| `ControllerSetup.*` | Per-slot device and side assignment, `.kfg` / `.jfg` profile loading, player lock; synchronizes the games' native selected-profile state | 05, 06 (07/08 fields reserved) |
| `DeviceNavigation.*` | 06 frontend input: gate mode, existing-action remapping, input diagnostics. Configured by `DeviceNavigation.ini`, **not** `main.ini` | 06 |
| `StageSetup.*` | Per-stadium JSON (`dorna`, `camera`, `stadiumLighting`), custom camera `.mgd`, court/backboard/dorna asset paths, playoff variants, bench seating hooks | per source switch (06 bench) |
| `JumbotronRuntime.cpp` | Extended-channel init for the ScrollTextureDim (jumbotron / Dorna ad) runtime | 05–08 |
| `ArenaLighting.cpp` | Stadium material-colour brightness / contrast / saturation / gamma via the TextureStadium `SetRenderState(TEXTUREFACTOR)` call | 05 |
| `Jersey.cpp`, `Jersey*.h`, `JerseyLower05.inc`, `assets\jerseys.json` | Jersey compatibility: legacy numbers on 06/07/08, lower surnames (NOB) on 07/08 and per-jersey on 06, geometry-cache (`assets\JerseyCache`) | 06, 07, 08 |
| `EnhancedAudio.cpp`, `TeamSoundTest06*.h`, `TimeoutAcceptanceGate_v1.0.h`, `Live07Features06.h`, `PresentationBridge06.h` | "Live 07 in 06": 07 ditties and team chants, 07 intro/outro cutscenes and overlays, outro cue selection, timeout-triggered cues | 06 |
| `Transition.cpp` (v0.2) | Popup-owned transition archive: routes the game's `xtrans.viv` to `assets\popups\<THEME>\transition\xtrans.viv` when present, and can hide the native transition visual while keeping playback. See section 6a | 05, 06, 07, 08 (code supports all four) |
| `Gameplay.cpp` | Turnover-attribution fix for out-of-bounds events (hook at `0x004AC384`) | 06 (experimental) |
| `Live07CleanupFix.*` | Guards a stale-owner crash in the 07 cleanup path | 07 |
| `MemoryUpgrader.cpp` | Enlarges the game's fixed-page and RealMemory arenas (07: page arena 13.125 MiB, RealMemory 70 MiB, both doubled) and some temporary list capacities | 05–08 |
| `LoadingOptimization.*` | `FAST_FILE_WAIT`: replaces the filesystem completion-poll delay; no global `Sleep` / FPS / timer changes | 05–08 |
| `DebugConsole.*`, `GameStageInternal.h`, `PracticeSetupInternal.h` | Debug console, file/asset tracing, crash handling, loading profiler (06), shared game-stage helpers | all |
| `ExitWorkaround.*` | `ExitProcess` to `TerminateProcess` IAT hook and an Alt+F4 watcher (asks the game to close, then force-terminates after a timeout) | all |

---

## 5. Configuration: `main.ini`

Defaults are what the code uses when a key is missing. A value of `-1` generally means "leave the game's own choice". This reference was extracted from the source. Some modules read a few extra keys through helpers, so check the module when in doubt.

### `[DISPLAY]`

| Key | Default | Notes |
| --- | --- | --- |
| `RES_X`, `RES_Y` | 640, 480 | Target resolution; must be one of the per-game slots in `GameLive0x.cpp`. 05/06/07: 640×480, 800×600, 1024×768, 1280×720, 1280×1024, 1366×768, 1440×900, 1600×900, 1920×1080, 2560×1440. 08: 640×480, 800×600, 1024×768, 1280×720, 1280×1024, 1366×768, 1440×900, 1600×900, 1600×1200, 1680×1050, 1920×1080, 2560×1440, 3440×1440, 3840×1080 |
| `WINDOWED` | 0 | 1 = windowed |
| `ANTI_ALIASING` | 0 | 1 = MSAA |
| `MSAA_SAMPLES` | 4 | |
| `SUPERSAMPLING` | 0 | 1 = SSAA |
| `SUPERSAMPLE_SCALE` / `SUPERSAMPLE_PERCENT` | 2 / 0 | |
| `ANTI_ALIAS_DEBUGGING` | 0 | Writes `msaa_debug.log` |
| `KEEP_3D_CROWD_VISIBLE` | 1 | 06 |
| `CROWD_SPAN_PADDING` | 8 | 06 |
| `FORCE_BENCH_LOD_B`, `FORCE_PLAYER_LOD_B_FROM_C_D` | 0 | Jersey LOD forcing |

### `[SCREENSHOT]`

`DIRECTORY` (default: empty) and `FORMAT` (default `png`). Screenshot redirection is independent of anti-aliasing.

### `[BOOTUP]` and `[STARTUP]`

| Key | Default | Notes |
| --- | --- | --- |
| `[BOOTUP] INTRO` | 1 | |
| `AUTO_START_GAME` | unset | 1 = skip splash/health and auto-start. Looks for custom BIGs in `assets\autostart\<05\|06\|07\|08>\screens~bootup~splash.big` and `...health.big` (aliases `splash.big`, `health.big`) |
| `AUTO_START_DELAY_MS` | 750 | |
| `HOME_TEAMNUM`, `AWAY_TEAMNUM` | -1 | Team numbers for Play Now |
| `HOME_JERSEY_ID`, `AWAY_JERSEY_ID` | -1 | Later manual frontend jersey choices are preserved |
| `HOME_STARTING5`, `AWAY_STARTING5` | unset | Five positions chosen from EA's native 12-player lineup array |
| `ARENA_TEAMNUM` | -1 | Venue |
| `ARENA_FORCE` | 0 | Force the venue replacement |
| `ARENA_TRACE`, `STARTING5_TRACE`, `BOOT_SELECTOR_TRACE`, `AUTOSTART05_TRACE` | 0 | Diagnostics |

### `[GAME_MODE]`, `[PLAYOFF]`, `[PRACTICE]`

| Key | Default | Notes |
| --- | --- | --- |
| `[GAME_MODE] FORCE_MODE` | `OFF` | Forces native All-Star / Rookie Challenge mode for presentation testing |
| `[PLAYOFF] FORCE_STAGE` | `OFF` | Forces a postseason stage (Playoffs, semifinals, conference finals, Finals) |
| `FORCE_SERIES_LENGTH` | 7 | |
| `FORCE_SERIES_GAME` | 0 | |
| `FORCE_HOME_WINS`, `FORCE_AWAY_WINS` | -1 | Series score |
| `GLOBAL_GAME_MODE` | 0 | Promote all games to playoff game mode |
| `LOG_STATE` | 0 | Writes `logs\playoff_state.log` |
| `[PRACTICE] PROFILE_ENABLED`, `AUTO_SELECT_MODE`, `USE_KEYBOARD`, `KIND`, `PLAYER_DB_ID`, `JERSEY_ID` | 0 / 0 / 0 / -1 / -1 / -1 | Practice-mode setup |

### `[KEYBOARD]`, `[CONTROLLERS]`, `[CONTROLLER_n]`, `[JOYSTICK_n]`

- `[CONTROLLERS] ENABLED` (0), `USE_DOCUMENTS_CONFIGS` (1), `LOG_TO_FILE` (0)
- `[KEYBOARD] ENABLED` (0), `CONFIG`, `CONFIG_DEVICE_INDEX` (-1), `SIDE` (`UNCHANGED`), `PLAYER_LOCK` (-1)
- `[CONTROLLER_1..8]` and `[JOYSTICK_1..]` (read for each slot):
  - `ENABLED`, `DEVICE` (`AUTO`, `KEYBOARD` or `GAMEPAD`)
  - `SIDE` (`UNCHANGED`, `HOME`, `AWAY` or neutral)
  - `GAMEPAD_INDEX` (-1), `NATIVE_SLOT`, `CONFIG` (profile filename), `CONFIG_DEVICE_INDEX`
  - `PLAYER_LOCK` (-1 = EA default, modes 0–4)

### `[DEVICE_NAVIGATION]` (+ `DeviceNavigation.ini`)

`main.ini` only holds `LOG_TO_FILE` (0). The component itself, including `GATE_MODE` and the `[FE_BINDINGS]` remap table, is configured in **`DeviceNavigation.ini`**. Remaps are restricted to action tokens that already exist in the original frontend binding table.

### `[OVERLAY]`

| Key | Default | Notes |
| --- | --- | --- |
| `CUSTOM_OVERLAY` | 1 | |
| `CUSTOM_OVERLAY_NAME` | `TEST` | Theme folder name under `assets\popups\` |
| `DISABLE_TRANSITIONS` | 0 | 1 = hide transition visuals globally (playback retained). Read by `Transition.cpp` |

### `[AUDIO]`, `[PRESENTATION]`, `[AUDIO_07_MUSIC_POOLS]` (Live 06 only)

| Key | Default | Notes |
| --- | --- | --- |
| `[AUDIO] 07_DITTIES` | 0 | 07 ditties in 06 |
| `07_TEAMCHANTS` | 0 | Requires `07_DITTIES=1` |
| `07_TEAM_CHANTS`, `07_TEAM_SOUND_TEST` | 0 | Team-sound system and audition mode |
| `[PRESENTATION] 07_CUTSCENES`, `07_OVERLAYS` | 0 | |
| `[AUDIO_07_MUSIC_POOLS] B`, `HIGH` | empty | Optional music pool overrides |

`README_AUDIO_v1.7.1.md` mentions `[AUDIO] 07_OUTRO_MODE=1`, but no code in this source set reads a key by that name. Either it was renamed or the audio patch notes are out of step with the source, so it's worth reconciling.

### `[JERSEY]`

`JERSEY_LOG` (0), `JERSEY_LOWER_COORD_FIX` (1).

### `[LOADING]` and `[LOADING_PROFILE]`

| Key | Default |
| --- | --- |
| `[LOADING] FAST_FILE_WAIT` | 0 |
| `[LOADING] FILE_WAIT_LOG` | 0 |
| `[LOADING_PROFILE] ENABLED` | 0 |
| `AUTO_CAPTURE` | 1 |
| `AUTO_START` | 0 |
| `MAX_EVENTS` | 65536 |
| `MAX_SECONDS` | 120 |

The profiler (06) writes `logs\loading_06_*.csv` / `.log` and `logs\loading_profile_06_status.log`. It requires `[DEBUG] CONSOLE=0`. F9 starts or stops a capture when `AUTO_CAPTURE=0`. The CSV records native asset order and intercepted file API timings, not parse, decompress or GPU time.

### `[DEBUG]`

| Key | Default |
| --- | --- |
| `CONSOLE` | 0 |
| `CRASHES` | 1 |
| `FILES`, `FAILED_FILES`, `FILE_CALLERS`, `ASSET_FILES` | 1 |
| `ANIMBANK` | 0 |
| `BENCH_IDENTITY_LOG` | 0 |
| `LIVE07_CLEANUP_FIX` | 1 |

---

## 6. Assets and data files

All paths are relative to the game folder.

| Path | Used by |
| --- | --- |
| `assets\popups\<THEME>\scoreboard\scoreboard.json` and `\images\*` | Scoreboard layout and round art (`ecr1`, `wcr1`, `ecsf`, `wcsf`, `ecf`, `wcf`, `finals`, `playoffs`) |
| `assets\popups\<THEME>\{intro,starting5,outro,lineups,violation,stats,playcall}\...json` | Broadcast graphics: `intro.json`, `starting5\starting5(_both).json`, `outro\outro.json`, `lineups.json`, `violation\violation.json`, `stats\player.json` / `player_foul.json` / `team.json`, `playcall\playcall.json` |
| `assets\popups\<THEME>\{teams.json, teams\*.png, portraits\*.png, fonts\*}` | Team and player art and fonts |
| `assets\popups\<THEME>\ticker\{ticker.json, feed.txt}` | Ticker (see `README_TICKER.md`) |
| `assets\popups\<THEME>\transition\{xtrans.viv, transition.ini}` | Custom transition archive and per-theme enable switch (section 6a) |
| `assets\popups\<THEME>\.reload` | Touching this file triggers a theme hot reload |
| `assets\stadia\<id4>.json` | Per-stadium `dorna`, `camera`, `stadiumLighting` |
| `assets\stadia\<id>\{court,backboard,dorna}\` and `...\playoff\...` | Replacement stadium assets (home/away and playoff variants) |
| `assets\stadia\<id4>\bench.json` | Bench seating (see `README_BENCH.md`) |
| `assets\camera\*.mgd` | Custom camera data |
| `assets\jerseys.json` | Jersey compatibility switches: legacy `2005numbers` and `nobonlower` sets |
| `assets\JerseyCache\` | Generated jersey geometry cache |
| `assets\autostart\<05\|06\|07\|08>\` | Auto-start BIGs |
| `assets\05WSUI`, `assets\06WSUI` | Widescreen frontend UI files |
| `logs\` | Most diagnostics (`ArenaLighting.log`, `playoff_state.log`, loading captures, ...) |

Typical stadium JSON:

```json
{
  "dorna":  { "ad_count": 12, "period": 8.6, "transition_period": 0.6 },
  "camera": "assets/camera/boston_low.mgd",
  "stadiumLighting": { "brightness": 0.8, "contrast": 1.2, "saturation": 1.15, "gamma": 1.05 }
}
```

A missing file, section or key means EA defaults.

### 6a. Transitions (`Transition.cpp`)

Each theme can supply its own native transition archive:

- **Custom archive:** put a BIG-format `xtrans.viv` in `assets\popups\<THEME>\transition\`. If it is present and has a `BIGF` or `BIG4` header, the game loads it in place of its own `xtrans.viv`. Otherwise the game's default resolution is used.
- **Per-theme disable:** `transition\transition.ini` with `[TRANSITION] ENABLED=0` hides that theme's transition. The default is enabled.
- **Global disable:** `[OVERLAY] DISABLE_TRANSITIONS=1` hides transitions for every theme. `CUSTOM_OVERLAY=0` bypasses theme settings entirely.
- **Restart required:** the settings are frozen at startup. Changing the theme, archive or config needs a game restart, because the game's native caches persist.

How it works:

- *Archive routing* patches only the 4-byte operand of the game's physical-open `mov esi,[CreateFileA slot]`, pointing it at a launcher-owned function pointer. The EXE import table is untouched. The wrapper substitutes only read-only `OPEN_EXISTING` requests for a file named `xtrans.viv`. Everything else passes through, and a failed custom open retries the original path. Because the wrapper reads the original slot on every call, the `DebugConsole` file diagnostics stay in the chain.
- *Suppression* uses small per-game byte patches that keep native playback, timing, events and teardown.
- *Safety:* the executable is identified by PE timestamp, image size and entry RVA, and by byte guards around every patch site. A mismatch means nothing is patched.
- *Limits:* a malformed or version-incompatible archive can't be recovered by the open fallback, and assets that are already loaded stay loaded. Use archives built from game-version-compatible native assets.

### Overlay bindings

Every overlay frame receives playoff context, so these work in any presentation JSON:
`playoff.roundText`, `playoff.seriesText`, `playoff.active`, `playoff.stage`, `playoff.seriesGame`, `playoff.homeWins`, `playoff.awayWins`, `playoff.roundImage`, `playoff.seriesLeaderLogo`. See `PLAYOFF_SHARED_BINDINGS.md` and `PLAYOFF_SCOREBOARD_BINDINGS.md`.

Starting 5 supports first/last/full name, jersey number, position, portrait, team name/city, side, team colors and logo. Two-team stat graphics (Team Leaders) have separate left and right team logo bindings. See `CHANGELOG.md`.

Series text is intentionally blank for native playoff games, because the native series win counts are not yet trustworthy.

---

## 7. Hotkeys

| Key | Action |
| --- | --- |
| **F5** | Reload the overlay theme (also triggered by the `.reload` file) |
| **F6** | Export box score CSV (`boxscore*.csv`; 05, 06, 07 and 08) |
| **F7** | Show or hide the sports ticker |
| **F9** | Start/stop the loading profiler when `AUTO_CAPTURE=0` (06) |
| **Alt+F4** | Close, then force-terminate after a timeout |

---

## 8. Diagnostics

Logs are written under `logs\` or beside the EXE, depending on the module, and are generally off unless enabled in `main.ini`. Useful files: `msaa_debug.log`, `StadiumConfig.log`, `MemoryUpgrader.log`, `JumboRuntime.log`, `DeviceNavigation.log`, `turnover_watch_06.log`, `bench_identity_trace.log`, `ticker_image.log`, and the overlay payload logs (`overlay_payloads.log`, `presentation_payloads.log`, `stat_payloads.log`, `stat_catalog.log`, `score_events.log`).

When a hook does not install, the launcher logs the reason through `OutputDebugStringA` (for example `[NBALiveTurnoverFix] Not installed: check executable and original bytes.`). Run under DebugView or a debugger to see it.

---

## 9. Known limitations and notes

- Only the exact builds in section 1 are supported. A different EXE (retail, patched or cracked differently) will be skipped silently.
- `Gameplay.cpp` is 06-only and was validated against one executable (SHA-256 `4ea37d10...e9dc`).
- `Transition.cpp` identifies its four target executables by PE timestamp, image size and entry RVA plus byte guards. The SHA-256 values in its header are documentation, not runtime checks. It is meant to be called once at startup after `NBAResolution0508()`. It can restore the native code with `Shutdown()`, but this is only safe at a quiescent point and does not hot-switch loaded resources.
- `Main.cpp` currently calls `transition::Initialize()` only inside the 06 branch, but the v0.2 file is written for all four games. For 05, 07 and 08 to get transition support it needs to be called unconditionally. This is not changed here.
- Bench `positionOffset` and `yawOffset` are parsed but intentionally not applied (see `README_BENCH.md`).
- The ticker feed is ASCII-only while the shared font atlas supports ASCII glyphs.
- The launcher module must not be unloaded while the game runs. Some native structures retain pointers into it.
- `Main.cpp` deliberately calls `InitializeAntiAliasing()` and `InitializeCustomPaths()` twice: once early, before the game creates its device, and again after the per-game installers. Keep both. The D3D9 hook chain deduplicates repeated installs, but the second AA call re-truncates `msaa_debug.log`, so that log only reflects the later call.

## 10. Further reading

`CHANGELOG.md` · `README_AUDIO_v1.7.1.md` · `README_BENCH.md` · `README_TICKER.md` · `PLAYOFF_SHARED_BINDINGS.md` · `PLAYOFF_SCOREBOARD_BINDINGS.md`
