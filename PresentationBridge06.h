#pragma once
#include <Windows.h>
#include <cstdint>

// Header-only shared state: include in both translation units in the SAME ASI.
// Inline external linkage gives the two files one process-local instance.
// The producer copies only IDs; the render thread owns all UI payloads.
namespace presentation06 {
enum class Phase { Hidden, HomeStarting5, AwayStarting5, Outro };
struct State {
    unsigned revision = 0;
    uintptr_t director = 0;
    Phase phase = Phase::Hidden;
    unsigned bank = 0;
    DWORD startedAt = 0;
};
struct Shared {
    SRWLOCK lock = SRWLOCK_INIT;
    State state;
    bool outroShown = false;
};
inline Shared& GetShared() { static Shared shared; return shared; }
inline State Read() {
    auto& shared = GetShared();
    AcquireSRWLockShared(&shared.lock);
    const State copy = shared.state;
    ReleaseSRWLockShared(&shared.lock);
    return copy;
}
inline void Select(uintptr_t director) {
    auto& shared = GetShared();
    AcquireSRWLockExclusive(&shared.lock);
    ++shared.state.revision;
    shared.state.director = director;
    shared.state.phase = Phase::Hidden;
    shared.state.bank = 0;
    shared.outroShown = false;
    ReleaseSRWLockExclusive(&shared.lock);
}
inline void Hide(uintptr_t director = 0) {
    auto& shared = GetShared();
    AcquireSRWLockExclusive(&shared.lock);
    if (!director || shared.state.director == director) {
        ++shared.state.revision;
        shared.state.phase = Phase::Hidden;
        shared.state.director = 0;
    }
    ReleaseSRWLockExclusive(&shared.lock);
}
inline void Scene(uintptr_t director, bool intro, bool outro,
                  bool lineupProfile, unsigned bank, int duration) {
    if (!director || duration <= 0 || (!intro && !outro)) return;
    auto& shared = GetShared();
    AcquireSRWLockExclusive(&shared.lock);
    if (shared.state.director != director) {
        shared.state.director = director;
        shared.outroShown = false;
    }
    Phase phase = Phase::Hidden;
    if (intro && lineupProfile) {
        if (bank == 124) phase = Phase::HomeStarting5;
        if (bank == 125) phase = Phase::AwayStarting5;
    }
    if (outro) {
        const bool resultScene = bank == 47 || bank == 48 || bank == 49 ||
            bank == 50 || bank == 54;
        if (shared.outroShown || !resultScene) {
            ReleaseSRWLockExclusive(&shared.lock);
            return;
        }
        shared.outroShown = true;
        phase = Phase::Outro;
    }
    ++shared.state.revision;
    shared.state.phase = phase;
    shared.state.bank = bank;
    shared.state.startedAt = GetTickCount();
    ReleaseSRWLockExclusive(&shared.lock);
}
} // namespace presentation06
