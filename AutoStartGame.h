#pragma once

// NBA Live 2005 / 06 / 07 / 08 (1.0 NOCD) — optional Title -> game auto-start.
//
// main.ini:
//   [STARTUP]
//   AUTO_START_GAME=1
//   AUTO_START_DELAY_MS=0
//
// With AUTO_START_GAME=1, if present, the engine loads custom BIG files from:
//   <game root>\assets\autostart\06\screens~bootup~splash.big
//   <game root>\assets\autostart\06\screens~bootup~health.big
// It also accepts splash.big and health.big as aliases.
//
// With AUTO_START_GAME=0, all original BIG files are used and auto-start
// hooks are off. No BIG or EXE files are edited on disk.
//
// BOOT_STRAIGHT_TO_TITLE is obsolete/ignored; auto-start is the only switch.
// BOOT_SELECTOR_TRACE=1 remains available for diagnostics.
void InitializeAutoStartGame();

// NBA Live 08 uses the same INI controls and separate custom BIG assets in:
//   <game root>\assets\autostart\08\screens~bootup~splash.big
//   <game root>\assets\autostart\08\screens~bootup~health.big
// Live 08's autostart code is isolated in AutoStartGame.cpp; Live 06 is retained.

// NBA Live 07 uses assets\autostart\07 with the same two BIG filenames.
// NBA Live 07 hooks are independent of 06 and 08 and only install for
// the verified NBA Live 07 executable when AUTO_START_GAME=1.

// NBA Live 2005 (specific executable with entry point 0xCD8005):
//   <game root>\assets\autostart\05\screens~bootup~splash.big
//   <game root>\assets\autostart\05\screens~bootup~health.big
// Its file resolver uses a distinct argument ABI. The hook and Title APT
// signature are exclusive to Live 2005.
