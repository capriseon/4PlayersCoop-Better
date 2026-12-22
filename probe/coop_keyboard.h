#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

// Keyboard and mouse decisions for P2-P4. No engine or Win32 calls in here, so
// every rule can be checked by coop_regression without the game.
namespace coop_keyboard {

inline constexpr char mouse_aim_setting[] = "mouse_aim";

// Number row. Pressing a slot again steps through the weapons inside it.
enum class WeaponSlot { None, Unarmed, Pistol, Smg, Shotgun, Rifle, Sniper, Heavy, Melee, Thrown };

inline const char* slot_name(WeaponSlot slot) {
    constexpr std::array names{"weapon", "unarmed", "pistol", "SMG", "shotgun", "rifle",
                               "sniper", "heavy weapon", "melee weapon", "throwable"};
    return names[static_cast<std::size_t>(slot)];
}

struct Point {
    float x = 0.0f, y = 0.0f;
};

// Screen position of the character, and of points a short step to camera right
// and camera forward of it on the ground.
struct GroundProjection {
    Point origin, right, forward;
};

// Ground direction from the character to the cursor, as {right, forward}.
// A straight line on the ground is a straight line on screen, so the slope at
// the character is exact however far away the cursor is.
inline std::optional<Point> ground_direction(const GroundProjection& p, Point cursor, float aspect) {
    const Point r{p.right.x - p.origin.x, p.right.y - p.origin.y};
    const Point f{p.forward.x - p.origin.x, p.forward.y - p.origin.y};
    const Point d{cursor.x - p.origin.x, cursor.y - p.origin.y};
    if (!(std::hypot(d.x * aspect, d.y) > 0.025f)) return {}; // Pointing at the character itself.
    const float det = r.x * f.y - r.y * f.x;
    if (!std::isfinite(det) || std::fabs(det) < 1e-9f) return {};
    const Point out{(d.x * f.y - d.y * f.x) / det, (r.x * d.y - r.y * d.x) / det};
    const float length = std::hypot(out.x, out.y);
    if (!std::isfinite(length) || length < 1e-6f) return {};
    return Point{out.x / length, out.y / length};
}

// After Q/E picks a target, keep it until the mouse really moves.
struct ManualTarget {
    bool active = false;
    Point at{};

    void hold(Point cursor) {
        active = true;
        at = cursor;
    }
    bool holds(Point cursor, float aspect) {
        if (active && std::hypot((cursor.x - at.x) * aspect, cursor.y - at.y) > 0.03f) active = false;
        return active;
    }
};

// Movement tasks must not be reissued during a jump or a climb: they replace it.
struct Traversal {
    enum class Move { None, Jump, Climb };
    enum class Step { Idle, Hold, JumpInstead, Finished };

    Move move = Move::None;
    std::uint64_t startedMs = 0;
    bool seen = false;

    void start(Move next, std::uint64_t now) {
        move = next;
        startedMs = now;
        seen = false;
    }

    Step update(bool engineActive, std::uint64_t now) {
        if (move == Move::None) return Step::Idle;
        const auto elapsed = now - startedMs;
        const bool climb = move == Move::Climb;
        seen |= engineActive;
        if (engineActive && elapsed < (climb ? 6000u : 3000u)) return Step::Hold;
        if (climb && !seen) {
            if (elapsed < 300) return Step::Hold;
            move = Move::None;
            return Step::JumpInstead; // Nothing climbable here.
        }
        if (elapsed < 350) return Step::Hold;
        move = Move::None;
        return Step::Finished;
    }
};

// Movement is held but the character is not getting anywhere.
struct PushDetector {
    Point last{};
    std::uint64_t sampledMs = 0, blockedSinceMs = 0;

    void reset() { *this = {}; }

    void update(Point position, Point direction, std::uint64_t now) {
        const auto elapsed = now - sampledMs;
        if (!sampledMs || elapsed > 400) { // First sample, or movement was interrupted.
            last = position;
            sampledMs = now;
            blockedSinceMs = 0;
            return;
        }
        if (elapsed < 100) return;
        const float progress = (position.x - last.x) * direction.x + (position.y - last.y) * direction.y;
        if (progress * 1000.0f / static_cast<float>(elapsed) >= 0.5f) blockedSinceMs = 0;
        else if (!blockedSinceMs) blockedSinceMs = sampledMs;
        last = position;
        sampledMs = now;
    }

    bool blocked(std::uint64_t now) const { return blockedSinceMs && now - blockedSinceMs >= 300; }
};

struct Cover {
    bool active = false, peeking = false;
    Point into{};      // Unit direction from the character to the wall.
    std::uint64_t enteredMs = 0, awaySinceMs = 0;

    void enter(Point wall, std::uint64_t now) {
        *this = {};
        active = true;
        into = wall;
        enteredMs = now;
    }

    // Holding a key toward the wall stays in cover. Any other direction leaves it.
    bool wants_out(Point move, std::uint64_t now) {
        const float length = std::hypot(move.x, move.y);
        if (length < 0.15f || (move.x * into.x + move.y * into.y) / length > 0.5f) {
            awaySinceMs = 0;
            return false;
        }
        if (!awaySinceMs) awaySinceMs = now;
        return now - awaySinceMs >= 150 && now - enteredMs >= 400;
    }
};

// Sprinting is a gait the engine picks. If it keeps jogging, speed up the jog.
struct SprintBoost {
    std::uint64_t sinceMs = 0;
    bool active = false;

    // Returns the move rate to apply, if one is needed this tick.
    std::optional<float> update(bool sprinting, bool engineSprints, std::uint64_t now) {
        if (!sprinting) {
            const bool restore = active;
            *this = {};
            return restore ? std::optional<float>{1.0f} : std::nullopt;
        }
        if (!sinceMs) sinceMs = now;
        if (engineSprints && !active) sinceMs = now;
        if (now - sinceMs >= 900) active = true;
        return active ? std::optional<float>{1.3f} : std::nullopt;
    }
};

} // namespace coop_keyboard
