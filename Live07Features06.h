#pragma once
#include <Windows.h>

// The public Live 07-in-06 feature switches. Playback/mixer implementation
// choices are built into EnhancedAudio.cpp, not individual INI settings.
namespace live07features06 {
struct Options {
    bool ditties = false;
    bool teamChants = false;
    bool cutscenes = false;
    bool overlays = false;
};
inline Options Read() {
    Options options;
    options.ditties = GetPrivateProfileIntA("AUDIO", "07_DITTIES", 0, ".\\main.ini") == 1;
    options.teamChants = options.ditties &&
        GetPrivateProfileIntA("AUDIO", "07_TEAMCHANTS", 0, ".\\main.ini") == 1;
    options.cutscenes = GetPrivateProfileIntA("PRESENTATION", "07_CUTSCENES", 0, ".\\main.ini") == 1;
    options.overlays = GetPrivateProfileIntA("PRESENTATION", "07_OVERLAYS", 0, ".\\main.ini") == 1;
    return options;
}
} // namespace live07features06
