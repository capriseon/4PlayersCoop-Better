#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// Where P2's arms and gun point, against where he shoots. No engine calls in here.
namespace coop_gun_pose {

struct V {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline V minus(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float length(V a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float degrees_apart(V a, V b) {
    const float la = length(a), lb = length(b);
    if (!(la > 0.01f) || !(lb > 0.01f)) return 0.0f;
    const V cross{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    return std::atan2(length(cross), a.x * b.x + a.y * b.y + a.z * b.z) * 57.29578f;
}
inline float pitch(V a) { return std::atan2(a.z, std::hypot(a.x, a.y)) * 57.29578f; }

// The order to aim holds a place in the world. It is given again once that place is off by an angle, however far away it
// is. A metre was the measure before: nothing at 25 m, and 14 degrees at 4 m. While the mouse moves, a small difference
// waits, because each order starts the pose a little. Once it rests, the last bit is made good.
struct Settle {
    static constexpr float kMoves = 2.2f, kRests = 0.45f; // Degrees.
    static constexpr float kRaising = 9.0f;               // While the gun comes up, or he is hit, only what matters.
    static constexpr std::uint64_t kStillMs = 170, kRaiseMs = 320, kHurtMs = 260;
    V last{};
    std::uint64_t movedMs = 0, raisedMs = 0, hurtMs = 0;
    bool known = false;

    void raises(std::uint64_t ms) { raisedMs = ms; }
    void hurt(std::uint64_t ms) { hurtMs = ms; }
    bool raising(std::uint64_t ms) const { return raisedMs && ms - raisedMs < kRaiseMs; }

    // `told`: the place in the last order, `now`: where he aims, both from his shoulders.
    bool again(V told, V wants, std::uint64_t ms) {
        if (!known || degrees_apart(last, wants) > 0.25f) known = true, last = wants, movedMs = ms;
        const float off = degrees_apart(told, wants);
        if (raising(ms) || (hurtMs && ms - hurtMs < kHurtMs)) return off > kRaising;
        return off > kMoves || (off > kRests && ms - movedMs >= kStillMs);
    }
};

// Measures how much too low or too high his gun points when he stands and aims, and gives the order that much higher.
// A gun whose shape says nothing sensible, or that does not follow, is left alone.
struct Level {
    static constexpr float kMost = 6.0f, kGood = 0.7f, kSane = 14.0f;
    static constexpr int kSamples = 12;
    std::uint32_t weapon = 0;
    float lift = 0.0f; // Degrees.
    float sum = 0.0f, squares = 0.0f, before = 0.0f;
    int count = 0, tries = 0;
    bool done = false;

    void take(std::uint32_t gun) {
        if (gun != weapon) *this = {}, weapon = gun;
    }
    void unsettled() { sum = squares = 0.0f, count = 0; }
    // `gun` is the way its barrel points, `line` from its muzzle to what he aims at. True when `lift` changed.
    bool sample(V gun, V line) {
        if (done) return false;
        const float low = pitch(line) - pitch(gun);
        const float side = degrees_apart({gun.x, gun.y, 0.0f}, {line.x, line.y, 0.0f});
        if (!std::isfinite(low) || std::fabs(low) > kSane || side > 20.0f) {
            unsettled();
            return false;
        }
        sum += low, squares += low * low;
        if (++count < kSamples) return false;
        const float mean = sum / static_cast<float>(count), spread = std::sqrt(std::max(0.0f, squares / static_cast<float>(count) - mean * mean));
        unsettled();
        if (spread > 1.5f) return false; // Still swinging.
        if (tries && std::fabs(mean) > std::fabs(before) * 0.8f && std::fabs(before) > kGood) {
            lift = 0.0f, done = true; // It does not follow.
            return true;
        }
        if (std::fabs(mean) <= kGood || tries >= 3) {
            done = true;
            return false;
        }
        before = mean, ++tries;
        const float was = lift;
        lift = std::clamp(lift + mean * 0.8f, -kMost, kMost);
        return lift != was;
    }
};

// Each order holds until the next one, an eighth of a second or so later. Told where the mouse will be halfway through,
// the gun is a little ahead and then a little behind instead of always behind. Seen from his shoulders.
struct Lead {
    static constexpr float kAheadS = 0.055f, kMost = 5.0f, kFrom = 25.0f; // Seconds, degrees, degrees per second.
    float yaw = 0.0f, up = 0.0f, yawRate = 0.0f, upRate = 0.0f;
    std::uint64_t ms = 0;

    void update(V wants, std::uint64_t now) {
        const float y = std::atan2(wants.y, wants.x) * 57.29578f, p = pitch(wants);
        const std::uint64_t since = now - ms;
        if (!ms || since > 250) yawRate = upRate = 0.0f;
        else if (since) {
            const float s = static_cast<float>(since) * 0.001f, k = 1.0f - std::exp(-s * 18.0f);
            yawRate += (std::remainder(y - yaw, 360.0f) / s - yawRate) * k;
            upRate += ((p - up) / s - upRate) * k;
        }
        if (since || !ms) yaw = y, up = p, ms = now;
    }
    V ahead(V wants) const {
        const float speed = std::hypot(yawRate, upRate);
        if (!(speed > kFrom)) return wants;
        const float most = std::min(kAheadS, kMost / speed), far = length(wants);
        const float y = (yaw + yawRate * most) / 57.29578f, p = std::clamp((up + upRate * most) / 57.29578f, -1.4f, 1.4f);
        return {std::cos(p) * std::cos(y) * far, std::cos(p) * std::sin(y) * far, std::sin(p) * far};
    }
};

// Which way his feet and hips point while the gun is up. He was put exactly there every tick, and turned 640 degrees in
// a second where P1 does 170: the game had nothing left to turn. Now the arms go first. Standing, the hips follow once
// it is too much for the arms, and go all the way. Walking, they are always on their way.
struct Hips {
    static constexpr float kArms = 22.0f, kThere = 3.0f, kMostRate = 420.0f; // Degrees, and degrees per second.
    bool turning = false;

    // `off`: how far the aim is to the left of where he faces, in degrees. Gives back how far to turn him now.
    float update(float off, bool walks, bool shoots, float dt) {
        const float size = std::fabs(off);
        if (!std::isfinite(off) || !(dt > 0.0f)) return 0.0f;
        if (size > (walks || shoots ? kThere * 2.0f : kArms)) turning = true;
        if (size < kThere) turning = false;
        if (!turning) return 0.0f;
        const float step = off * (1.0f - std::exp(-dt * (shoots ? 16.0f : 10.0f))), most = kMostRate * dt * (size > 100.0f ? 2.0f : 1.0f);
        return std::clamp(step, -most, most);
    }
};

// When the way he walks with the gun up has to be told again. The place he was sent to is a few metres off, and as long
// as it lies ahead there is nothing to say: every order starts his steps over.
inline bool walks_on(float toX, float toY, float dirX, float dirY) {
    const float away = std::hypot(toX, toY);
    if (!(away > 1.3f)) return false;
    return (toX * dirX + toY * dirY) / away > 0.985f; // Ten degrees.
}

// How often his pose is interrupted, for the log.
struct Orders {
    enum Kind { Aim, Walk, Stand, Clear, Combat, Weapon, kKinds };
    std::array<int, kKinds> n{};
    float aiming = 0.0f, afoot = 0.0f; // Seconds.
    void add(Kind k) { ++n[k]; }
    std::string words() const {
        char line[220];
        const float a = std::max(aiming, 0.1f), w = std::max(afoot, 0.1f);
        std::snprintf(line, sizeof(line), "in %.0f s on foot, %.0f of them with the gun up: %.1f orders to aim a second (%d), %.2f to walk (%d), %d to stand, %d to drop everything, %d to fight, %d for guns", afoot, aiming,
                      static_cast<float>(n[Aim]) / a, n[Aim], static_cast<float>(n[Walk]) / w, n[Walk], n[Stand], n[Clear], n[Combat], n[Weapon]);
        return line;
    }
};

// The same place, seen from `from`, so many degrees higher.
inline V raised(V from, V at, float degrees) {
    if (degrees == 0.0f) return at;
    const float flat = std::hypot(at.x - from.x, at.y - from.y), was = std::atan2(at.z - from.z, flat);
    if (!(flat > 0.3f)) return at;
    const float to = std::clamp(was + degrees / 57.29578f, -1.3f, 1.3f);
    return {at.x, at.y, from.z + std::tan(to) * flat};
}

// The side of a model that is its barrel: the one that lies closest to where he aims.
inline V barrel(V forward, V right, V line) {
    V best = forward;
    float least = 1e9f;
    for (const V v : {forward, V{-forward.x, -forward.y, -forward.z}, right, V{-right.x, -right.y, -right.z}})
        if (const float off = degrees_apart(v, line); off < least) least = off, best = v;
    return best;
}

// His head goes with the eyes of whoever plays him, as far as a neck turns.
struct Look {
    bool on = false;
    // `side`: degrees between his chest and where he looks.
    bool update(float side) { return on = std::fabs(side) < (on ? 88.0f : 78.0f); }
};

} // namespace coop_gun_pose
