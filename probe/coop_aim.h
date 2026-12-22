#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

// P1's controller aim: how much the crosshair helps, and the vibration that goes with it.
namespace coop_aim {

enum class Assist { Light, Normal, Strong, Off };
inline constexpr char assist_setting[] = "p1_aim_assist";
inline constexpr char vibration_setting[] = "p1_vibration";
inline constexpr std::array<const char*, 4> labels{"Light", "Normal", "Strong", "Off"};
inline constexpr std::array<const char*, 4> keys{"light", "normal", "strong", "off"};

inline Assist parse(std::string_view value) {
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (value == keys[i]) return static_cast<Assist>(i);
    return Assist::Normal;
}

inline Assist next(Assist assist) { return static_cast<Assist>((static_cast<unsigned>(assist) + 1) % keys.size()); }

struct Pull {
    float radius;           // Reach around the crosshair, as a fraction of the screen height.
    float degrees;          // Reach to either side of the look direction.
    float snapDegrees;      // The same, for a moment after the trigger or a kill. 0: no snap.
    std::uint64_t holdMs;   // How long a target is kept after slipping out of reach.
};

inline Pull pull(Assist assist) {
    switch (assist) {
    case Assist::Light: return {0.07f, 5.0f, 0.0f, 0};
    case Assist::Strong: return {0.16f, 13.0f, 32.0f, 450};
    case Assist::Off: return {0.0f, 0.0f, 0.0f, 0};
    default: return {0.11f, 8.0f, 18.0f, 220};
    }
}

inline constexpr std::uint64_t kSnapMs = 300, kNextTargetMs = 600;
inline constexpr float kRestDegrees = 6.0f; // A camera that has not turned this far has not looked away.

inline float degrees_between(float ax, float ay, float bx, float by) {
    return std::fabs(std::atan2(ax * by - ay * bx, ax * bx + ay * by)) * 57.29578f;
}

// Decides how far to reach for a target, and when to let go of one.
struct Magnet {
    std::uint64_t snapUntilMs = 0, looseMs = 0;
    float restX = 0.0f, restY = 0.0f; // Look direction when the target was last in reach.

    void snap(std::uint64_t now, std::uint64_t duration) { snapUntilMs = now + duration; }
    bool snapping(std::uint64_t now) const { return now < snapUntilMs; }
    float reach(const Pull& pull, std::uint64_t now) const {
        return snapping(now) && pull.snapDegrees > pull.degrees ? pull.snapDegrees : pull.degrees;
    }
    void found(float lookX, float lookY) {
        looseMs = 0;
        restX = lookX;
        restY = lookY;
    }
    // Nobody is in reach. True to keep the current target, this many degrees off the look direction.
    bool keep(const Pull& pull, float lookX, float lookY, float offDegrees, std::uint64_t now) {
        if (pull.snapDegrees <= 0.0f || offDegrees > pull.snapDegrees + 8.0f) return false;
        if (degrees_between(restX, restY, lookX, lookY) < kRestDegrees) {
            looseMs = 0;
            return true;
        }
        if (!looseMs) looseMs = now;
        return now - looseMs < pull.holdMs;
    }
};

// The crosshair slides onto a target instead of jumping there.
struct Glide {
    float x = 0.0f, y = 0.0f;
    bool active = false;

    void reset() { active = false; }
    void update(float goalX, float goalY, float dt) {
        if (!active || !std::isfinite(x) || !std::isfinite(y)) {
            x = goalX;
            y = goalY;
            active = true;
            return;
        }
        const float step = 1.0f - std::exp(-24.0f * dt);
        x += (goalX - x) * step;
        y += (goalY - y) * step;
    }
};

struct Pulse {
    int durationMs, strength; // Strength is 0..255.
};

// One pulse per shot, hit and kill. The strongest event of a frame wins, and a kill is not cut short.
struct Vibration {
    std::uint64_t shotMs = 0, hitUntilMs = 0, killUntilMs = 0, busyUntilMs = 0;

    std::optional<Pulse> update(std::uint64_t shot, std::uint64_t hitUntil, std::uint64_t killUntil,
                                bool heavy, std::uint64_t now) {
        const bool fired = shot != shotMs, hit = hitUntil != hitUntilMs, kill = killUntil != killUntilMs;
        shotMs = shot;
        hitUntilMs = hitUntil;
        killUntilMs = killUntil;
        if (kill) {
            busyUntilMs = now + 180;
            return Pulse{180, 255};
        }
        if (now < busyUntilMs) return {};
        if (hit) {
            busyUntilMs = now + 50;
            return Pulse{70, 190};
        }
        if (fired) return heavy ? Pulse{130, 220} : Pulse{45, 110};
        return {};
    }
};

} // namespace coop_aim
