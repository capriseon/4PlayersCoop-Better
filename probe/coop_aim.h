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

// P2's bullets. His gun goes off a frame or two after the click, and the picture he aimed by was a little old already. So
// of 21 bullets fired with somebody right under the crosshair only 2 reached him by themselves. This keeps them on him:
// no further off than his body is wide, and ahead of him by as far as he walks meanwhile.
struct Point3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
inline constexpr float kFlightS = 0.065f;   // From the click to the bullet, as measured.
inline constexpr float kHalfBody = 0.11f, kHalfHead = 0.05f;

// `at` is what the crosshair points at, `body` the middle of him, `speed` how he moves.
inline Point3 on_body(Point3 at, Point3 body, Point3 speed) {
    const float height = std::clamp(at.z - body.z, -0.85f, 0.72f), most = height > 0.52f ? kHalfHead : kHalfBody;
    const float ox = at.x - body.x, oy = at.y - body.y, off = std::hypot(ox, oy), part = off > most ? most / off : 1.0f;
    if (!std::isfinite(off) || off > 1.2f) return at; // Not him after all.
    const float fast = std::hypot(speed.x, speed.y), lead = fast > 0.4f && fast < 12.0f ? kFlightS : 0.0f;
    return {body.x + ox * part + speed.x * lead, body.y + oy * part + speed.y * lead, body.z + height};
}
// How far the line from `eye` along `way` (of length 1) passes by `at`, and how far along it that is.
struct Pass { float by = 1e9f, along = -1.0f; };
inline Pass passes(Point3 eye, Point3 way, Point3 at) {
    const float x = at.x - eye.x, y = at.y - eye.y, z = at.z - eye.z, along = x * way.x + y * way.y + z * way.z;
    const float dx = x - way.x * along, dy = y - way.y * along, dz = z - way.z * along;
    return {std::sqrt(dx * dx + dy * dy + dz * dz), along};
}
// How far it passes by somebody who stands at `body`, up and down along him.
inline Pass passes_body(Point3 eye, Point3 way, Point3 body) {
    Pass best;
    for (int i = 0; i <= 8; ++i)
        if (const auto p = passes(eye, way, {body.x, body.y, body.z - 0.85f + 0.19f * static_cast<float>(i)}); p.by < best.by) best = p;
    return best;
}
// How somebody moves, from where he was.
struct Track {
    std::uint64_t lo = 0, hi = 0, ms = 0;
    Point3 at{}, speed{};
    void update(std::uint64_t a, std::uint64_t b, Point3 now, std::uint64_t t) {
        const float dt = static_cast<float>(t - ms) / 1000.0f;
        if (a != lo || b != hi || !(dt < 0.4f)) {
            *this = {a, b, t, now, {}};
            return;
        }
        if (dt < 0.005f) return;
        const float ease = 1.0f - std::exp(-14.0f * dt);
        speed.x += ((now.x - at.x) / dt - speed.x) * ease, speed.y += ((now.y - at.y) / dt - speed.y) * ease, speed.z = 0.0f;
        at = now, ms = t;
    }
};

} // namespace coop_aim
