#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Things a keyboard player does besides walking and shooting. The engine calls are in story_probe.cpp.
namespace coop_actions {

inline constexpr char holdup_setting[] = "p2_holdups";
inline constexpr char tackle_setting[] = "p2_tackles";

// Every new walking order makes the engine set off again, a little slower. While somebody keeps running
// this makes up for it, so looking around does not cost any speed.
struct SteadyPace {
    float top = 0.0f, rate = 1.0f;

    // The move rate to use, 1 when nothing is lost.
    float update(float speed, bool running, float dt) {
        if (!running || !std::isfinite(speed)) {
            *this = {};
            return 1.0f;
        }
        top = std::max(speed, top - 0.6f * dt); // Forgets slowly: a hill or a wall is no reason to rush.
        const float want = top > 2.0f && speed < top * 0.88f ? std::min(top / std::max(speed, 0.5f), 1.30f) : 1.0f;
        rate += (want - rate) * (1.0f - std::exp(-14.0f * dt));
        return rate < 1.01f ? 1.0f : rate;
    }
};

// While running, a new order only when it is worth one.
inline bool refresh_run(float turn, std::uint64_t sinceMs) {
    return turn > 0.9f || (sinceMs >= 80 && turn > 0.16f) || (sinceMs >= 160 && turn > 0.06f) || sinceMs >= 340;
}

// Hold a key to look around without running somewhere else. The view swings back afterwards.
struct FreeLook {
    bool active = false, returning = false;
    float yaw = 0.0f, pitch = 0.0f;

    void update(bool held, bool aiming, float& cameraYaw, float& cameraPitch, float dt) {
        if (aiming) { // Aiming goes where the player looks now.
            *this = {};
            return;
        }
        if (held && !active) *this = {true, false, cameraYaw, cameraPitch};
        if (!active) return;
        returning = !held;
        if (!returning) return;
        const float ease = 1.0f - std::exp(-13.0f * dt), left = std::remainder(yaw - cameraYaw, 6.28318531f);
        cameraYaw = std::remainder(cameraYaw + left * ease, 6.28318531f);
        cameraPitch += (pitch - cameraPitch) * ease;
        if (std::fabs(left) < 0.03f) active = returning = false;
    }
    float heading(float cameraYaw) const { return active ? yaw : cameraYaw; }
};

// A running dive at somebody.
struct Tackle {
    static constexpr std::uint64_t kReachMs = 180, kMissMs = 640, kDoneMs = 850, kAgainMs = 1600;
    std::uint64_t startedMs = 0;
    bool settled = false; // Hit or missed.
    float dx = 0.0f, dy = 0.0f;

    bool ready(std::uint64_t now) const { return !startedMs || now - startedMs >= kAgainMs; }
    bool running(std::uint64_t now) const { return startedMs && now - startedMs < kDoneMs; }
};

// Food in the pocket. Two to begin with.
struct Snacks {
    static constexpr int kMost = 5;
    static constexpr std::uint64_t kAgainMs = 8000, kShareMs = 20000;
    int left = 2;
    std::uint64_t ateMs = 0, sharedMs = 0;

    void add(int count) { left = std::clamp(left + count, 0, kMost); }
    bool can_eat(std::uint64_t now) const { return left > 0 && (!ateMs || now - ateMs >= kAgainMs); }
    bool can_share(std::uint64_t now) const { return !sharedMs || now - sharedMs >= kShareMs; }
};
// Half of the full health back.
inline int healed(int health, int most) { return std::min(most, health + std::max(1, most / 2)); }
inline bool hungry(int health, int most) { return health > 0 && most > 0 && health * 100 < most * 85; }

} // namespace coop_actions
