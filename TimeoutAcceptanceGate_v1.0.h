#pragma once
// NBA Live 06 accepted-timeout detector using engine-owned timeout counters.
// Portable and side-effect-free: request hooks and NCAA/console ABI not needed.
#include <cstdint>

namespace timeout_acceptance {
// Correlate an accepted timeout with the native BENCH_LOOP scene. Either
// callback may arrive first. A scene can start one cue only; another native
// decrement and another scene are required for another cue.
class SceneLatch {
public:
    void Accept(uint32_t now) {
        acceptedAt_ = now;
        armed_ = true;
        playingOwner_ = 0; // a late old-scene exit cannot cancel a new timeout
    }
    void Enter(uint32_t now, uintptr_t owner) {
        enteredAt_ = now;
        enteredOwner_ = owner;
        ++serial_;
    }
    bool TryStart(uint32_t now) {
        if (!armed_ || !enteredOwner_ || serial_ == consumed_ ||
            now - acceptedAt_ > 10000u || now - enteredAt_ > 1000u)
            return false;
        armed_ = false;
        consumed_ = serial_;
        playingOwner_ = enteredOwner_;
        return true;
    }
    bool Leave(uintptr_t owner) {
        if (enteredOwner_ == owner) enteredOwner_ = 0;
        return owner && playingOwner_ == owner;
    }
    uintptr_t PlayingOwner() const { return playingOwner_; }
    void Stop() {
        armed_ = false;
        enteredOwner_ = playingOwner_ = 0;
    }
private:
    uint32_t acceptedAt_ = 0, enteredAt_ = 0;
    uint32_t serial_ = 0, consumed_ = 0;
    uintptr_t enteredOwner_ = 0, playingOwner_ = 0;
    bool armed_ = false;
};

struct Decision {
    enum Kind { None, Accepted, Play } kind = None;
    int side = -1;              // 0 home, 1 away
    uint32_t ageMs = 0;         // Time since count decreased
};

class Gate {
public:
    void SetTiming(uint32_t delayMs, uint32_t minGapMs) {
        delayMs_ = delayMs;
        minGapMs_ = minGapMs;
    }
    // On timeout presentation exit, discard pending playback, but preserve
    // the last observed native counts. Otherwise a quick subsequent timeout
    // can decrement between reset and reinitialization and be missed entirely.
    // A changed team identity or invalid native state still causes Reset().
    void CancelPending() {
        pending_ = false;
        havePlayed_ = false; // new scene may start immediately after skip
    }
    Decision Frame(uint32_t now, int home, int away, int homeTeam, int awayTeam) {
        Decision result;
        if (!Valid(home, away) || homeTeam <= 0 || awayTeam <= 0 || homeTeam == awayTeam) {
            // The current gameplay context is gone or not yet initialized.
            Reset();
            return result;
        }
        if (!initialized_ || homeTeam_ != homeTeam || awayTeam_ != awayTeam) {
            Reset();
            homeTeam_ = homeTeam;
            awayTeam_ = awayTeam;
            lastHome_ = home;
            lastAway_ = away;
            initialized_ = true;
            return result;
        }
        // Counts themselves are authoritative: permit a new decrement on the
        // opposite team even inside the same-side anti-spam window. This
        // prevents rapid side-switched timeouts from being silently dropped.
        const bool homeDrop = lastHome_ - home == 1 && lastAway_ == away;
        const bool awayDrop = lastAway_ - away == 1 && lastHome_ == home;
        const bool dropped = homeDrop || awayDrop;
        const int newSide = homeDrop ? 0 : (awayDrop ? 1 : -1);
        const bool differentSide = dropped && newSide != acceptedSide_;
        if (pending_) {
            if (home > acceptedHome_ || away > acceptedAway_) {
                pending_ = false; // quarter/mode reset
            } else if (differentSide && stableFrames_ >= 2) {
                // Supersede the pending cue, still requiring stable team IDs.
                acceptedAt_ = now;
                acceptedHome_ = home;
                acceptedAway_ = away;
                acceptedSide_ = newSide;
                framesSinceAccepted_ = 0;
                result.kind = Decision::Accepted;
                result.side = newSide;
            } else if (++framesSinceAccepted_ >= 2 && now - acceptedAt_ >= delayMs_) {
                pending_ = false;
                lastPlayedAt_ = now;
                havePlayed_ = true;
                result.kind = Decision::Play;
                result.side = acceptedSide_;
                result.ageMs = now - acceptedAt_;
            }
        } else if (stableFrames_ >= 2 && dropped &&
                   (!havePlayed_ || now - lastPlayedAt_ >= minGapMs_ || differentSide)) {
            pending_ = true;
            acceptedAt_ = now;
            acceptedHome_ = home;
            acceptedAway_ = away;
            acceptedSide_ = newSide;
            framesSinceAccepted_ = 0;
            result.kind = Decision::Accepted;
            result.side = newSide;
        }
        lastHome_ = home;
        lastAway_ = away;
        if (stableFrames_ < 3) ++stableFrames_;
        return result;
    }
private:
    static bool Valid(int home, int away) {
        return home >= 0 && home <= 20 && away >= 0 && away <= 20;
    }
    void Reset() {
        initialized_ = false;
        pending_ = false;
        stableFrames_ = 0;
        acceptedSide_ = -1;
        havePlayed_ = false;
    }
    bool initialized_ = false, pending_ = false, havePlayed_ = false;
    int homeTeam_ = -1, awayTeam_ = -1;
    int lastHome_ = -1, lastAway_ = -1;
    int acceptedHome_ = -1, acceptedAway_ = -1;
    int acceptedSide_ = -1;
    uint32_t acceptedAt_ = 0, lastPlayedAt_ = 0;
    uint32_t delayMs_ = 450, minGapMs_ = 8000;
    unsigned framesSinceAccepted_ = 0, stableFrames_ = 0;
};
} // namespace timeout_acceptance
