#pragma once

#include <cmath>
#include <cstdint>

// P2's tackle: a leap that is steered at whoever runs away, the moment they touch, and both of them on the ground. P1 has
// one from the game. No engine calls in here: those are in update_tackle() (story_probe.cpp).
namespace coop_tackle {

struct Tackle {
    static constexpr float kFrom = 4.2f, kTouch = 1.35f, kNearly = 1.9f, kSpeed = 7.6f; // Metres, and metres a second.
    static constexpr std::uint64_t kLeapMs = 90, kMissMs = 720, kAgainMs = 1400, kDownMs = 550, kFreeMs = 900, kHelpMs = 2600;
    enum class Step { None, Flies, Hits, Misses, Lies, StuckDown, Done };

    std::uint64_t startedMs = 0, hitMs = 0;
    bool over = true, helped = false;
    float dx = 0.0f, dy = 0.0f; // Which way he flies, one metre long.

    bool ready(std::uint64_t now) const { return over && (!startedMs || now - startedMs >= kAgainMs); }
    bool running() const { return !over; }
    void start(float x, float y, std::uint64_t now) { *this = {now, 0, false, false, x, y}; }
    void stop() { over = true; }

    // `ox`, `oy`: from him to the other one. `lies`: the game has him on the ground.
    Step update(float ox, float oy, bool there, bool lies, std::uint64_t now) {
        if (over) return Step::None;
        const std::uint64_t since = now - startedMs;
        if (hitMs) {
            const std::uint64_t down = now - hitMs;
            if (down < kFreeMs || (lies && down < kHelpMs)) return Step::Lies;
            if (lies && !helped) return helped = true, Step::StuckDown;
            return over = true, Step::Done;
        }
        const float away = std::hypot(ox, oy);
        if (!there || !std::isfinite(away)) return over = true, Step::Misses;
        // Past him already? Then it was close enough or it was not.
        const bool past = ox * dx + oy * dy <= 0.0f;
        if (since >= kLeapMs && (away <= kTouch || ((past || since >= kMissMs) && away <= kNearly))) return hitMs = now, Step::Hits;
        if (past || since >= kMissMs) return over = true, Step::Misses;
        const float turn = 0.35f; // He steers a little, but nobody turns around in the air.
        dx += (ox / away - dx) * turn, dy += (oy / away - dy) * turn;
        const float length = std::hypot(dx, dy);
        if (length > 0.01f) dx /= length, dy /= length;
        return Step::Flies;
    }
    // Slower for the last bit, or he shoots past.
    static float speed(float away) { return away > 1.8f ? kSpeed : 5.0f; }
};

} // namespace coop_tackle
