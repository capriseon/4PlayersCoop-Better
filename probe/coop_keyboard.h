#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

// Keyboard and mouse decisions for P2-P4. No engine or Win32 calls in here, so
// every rule can be checked by coop_regression without the game.
namespace coop_keyboard {

inline constexpr char mouse_aim_setting[] = "mouse_aim";

// Every action has a default key and a "key_..." line in coop.ini. Two actions may share a
// key when they never apply at the same time, like cover and previous target.
enum class Action {
    Forward, Back, Left, Right, Sprint, Walk, Jump, Cover, Aim, Fire, LockAim, LockFire,
    PreviousTarget, NextTarget, Interact, Vehicle, NextWeapon, LastWeapon, Reload, Crouch, Mark, Talk, Insult, CatchUp, Help, LookAround, Eat, Team, Whistle, Shoulder, Lights, Sit, Grab, Count
};

struct Binding {
    const char* setting;
    const char* label;
    int key;
};

inline constexpr std::array<Binding, static_cast<std::size_t>(Action::Count)> defaults{{
    {"key_forward", "Move forward", 'W'}, {"key_back", "Move back", 'S'},
    {"key_left", "Move left", 'A'}, {"key_right", "Move right", 'D'},
    {"key_sprint", "Sprint (also while aiming)", 0x10}, {"key_walk", "Walk slowly", 0xA4},
    {"key_jump", "Jump / climb", 0x20}, {"key_cover", "Take or leave cover", 'Q'},
    {"key_aim", "Aim at the cursor", 0x02}, {"key_fire", "Fire / punch", 0x01},
    {"key_lock_aim", "Aim with auto-lock", 'C'}, {"key_lock_fire", "Fire with auto-lock", 'G'},
    {"key_previous_target", "Previous target (aiming)", 'Q'}, {"key_next_target", "Next target (aiming)", 'E'},
    {"key_interact", "Pick up / hold to get up", 'E'}, {"key_vehicle", "Enter / exit vehicle", 'F'},
    {"key_next_weapon", "Next weapon (or wheel)", 0x09}, {"key_last_weapon", "Last weapon", 'X'},
    {"key_reload", "Reload", 'R'}, {"key_crouch", "Crouch (or tap Ctrl)", 'Z'},
    {"key_mark", "Mark an enemy or a place", 0x04},
    {"key_talk", "Talk (aiming: hands up!)", 'V'}, {"key_insult", "Insult (aiming: hands up!)", 'B'},
    {"key_catch_up", "Hold: catch up with P1", 'T'},
    {"key_help", "Hold: show this list", 'H'},
    {"key_look_around", "Look around (sprinting) / back (car)", 0xA4}, {"key_eat", "Eat something", 'N'},
    {"key_team", "3-2-1-go. Aiming: fire with P1", 'Y'}, {"key_whistle", "Whistle someone over", 'J'},
    {"key_shoulder", "Camera on the other shoulder", 'K'}, {"key_lights", "Car lights off / on", 'L'},
    {"key_sit", "Sit down", 'U'}, {"key_grab", "Drag a body, shield. Hold: tie up", 0x14},
}};

struct NamedKey {
    const char* name;
    int key;
};

inline constexpr NamedKey named_keys[]{
    {"space", 0x20}, {"shift", 0x10}, {"alt", 0xA4}, {"tab", 0x09}, {"capslock", 0x14}, {"enter", 0x0D},
    {"mouse1", 0x01}, {"mouse2", 0x02}, {"mouse3", 0x04}, {"mouse4", 0x05}, {"mouse5", 0x06},
    {"up", 0x26}, {"down", 0x28}, {"left", 0x25}, {"right", 0x27},
    {"comma", 0xBC}, {"period", 0xBE}, {"slash", 0xBF}, {"semicolon", 0xBA}, {"minus", 0xBD}, {"equals", 0xBB},
};

// Zero means the name is not a key that can be used. Ctrl and the number row are taken.
inline int parse_key(std::string_view name) {
    std::string lower(name);
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    if (lower.size() == 1 && lower[0] >= 'a' && lower[0] <= 'z') return lower[0] - 'a' + 'A';
    for (const auto& named : named_keys) {
        if (lower == named.name) return named.key;
    }
    return 0;
}

inline std::string key_name(int key) {
    if (key >= 'A' && key <= 'Z') return std::string(1, static_cast<char>(key));
    if (key == 0x01) return "Left mouse";
    if (key == 0x02) return "Right mouse";
    for (const auto& named : named_keys) {
        if (named.key != key) continue;
        std::string name = named.name;
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
        return name;
    }
    return "?";
}

struct Bindings {
    std::array<int, static_cast<std::size_t>(Action::Count)> keys{};

    Bindings() {
        for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = defaults[i].key;
    }
    int operator[](Action action) const { return keys[static_cast<std::size_t>(action)]; }

    // Returns false for an unknown key name, and keeps the default.
    bool set(std::size_t action, std::string_view name) {
        const int key = parse_key(name);
        if (key) keys[action] = key;
        return key != 0;
    }
};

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
    std::uint64_t stuck(std::uint64_t now) const { return blockedSinceMs ? now - blockedSinceMs : 0; }
};

// Running on the spot although nothing can be seen in the way: the rest of a broken window, a door frame, a kerb.
// The player's own character slips past those, others get stuck. A few short pushes, then a rest.
struct Squeeze {
    static constexpr std::uint64_t kStuckMs = 700, kPushMs = 260, kPauseMs = 450, kRestMs = 5000;
    static constexpr int kTries = 3;
    std::uint64_t untilMs = 0, nextMs = 0;
    int tries = 0;

    // `open`: the way ahead is free at every height that was looked at.
    bool start(std::uint64_t stuckMs, bool open, std::uint64_t now) {
        if (stuckMs < kStuckMs || !open || now < nextMs) return false;
        untilMs = now + kPushMs;
        if (++tries >= kTries) tries = 0, nextMs = now + kRestMs;
        else nextMs = now + kPauseMs;
        return true;
    }
    bool pushing(std::uint64_t now) const { return now < untilMs; }
};

struct Cover {
    bool active = false, peeking = false;
    bool verified = false, manual = false; // The engine took cover, or the character just crouches there.
    float startDistance = 0.0f;
    Point into{};      // Unit direction from the character to the wall.
    std::uint64_t enteredMs = 0, awaySinceMs = 0;
    // Along the wall, crouched. The game's own cover does not go anywhere, so it rests meanwhile.
    bool sliding = false, slid = false, atEdge = false;
    Point slide{};             // Which way he goes.
    int lean = 0;              // Out to the side to shoot, while he aims: -1 left, 1 right.
    std::uint64_t restMs = 0, probeMs = 0, leanMs = 0;

    // To the right of somebody who faces the wall.
    Point side() const { return {into.y, -into.x}; }
    // Keys that point along the wall: -1 to the left, 1 to the right.
    int along(Point move) const {
        const float length = std::hypot(move.x, move.y);
        if (length < 0.15f) return 0;
        const float part = (move.x * side().x + move.y * side().y) / length;
        return part > 0.62f ? 1 : part < -0.62f ? -1 : 0;
    }

    void enter(Point wall, std::uint64_t now) {
        *this = {};
        active = true;
        into = wall;
        enteredMs = now;
    }

    // Keys away from the wall leave it.
    bool wants_out(Point move, std::uint64_t now) {
        const float length = std::hypot(move.x, move.y);
        if (length < 0.15f || (move.x * into.x + move.y * into.y) / length > -0.45f) {
            awaySinceMs = 0;
            return false;
        }
        if (!awaySinceMs) awaySinceMs = now;
        return now - awaySinceMs >= 150 && now - enteredMs >= 400;
    }
};

// The first and the last steps. P1 is on his way a fifth of a second after the stick moves, and stands after half a
// metre. A character with an order to walk took twice as long for the one and three times as far for the other. This
// says how fast he should go in those moments; at any other time he is left alone.
struct Footwork {
    static constexpr std::uint64_t kStartMs = 320, kStopMs = 520;
    std::uint64_t startMs = 0, stopMs = 0;
    float speed0 = 0.0f, dx = 0.0f, dy = 0.0f;

    void starts(std::uint64_t now) { startMs = now, stopMs = 0; }
    // `vx`, `vy`: how he moves right now.
    void stops(float vx, float vy, std::uint64_t now) {
        startMs = 0;
        const float v = std::hypot(vx, vy);
        if (!(v > 0.9f) || v > 9.0f) return;
        stopMs = now, speed0 = v, dx = vx / v, dy = vy / v;
    }
    void forget() { *this = {}; }
    // Metres per second to help him along with, 0 for nothing. `now_` is how fast he is, `most` how fast he may be.
    float start(float is, float most, std::uint64_t now) {
        if (!startMs) return 0.0f;
        const auto t = now - startMs;
        if (t >= kStartMs) return startMs = 0, 0.0f;
        const float want = std::min(0.8f + 5.0f * static_cast<float>(t) / 1000.0f, most);
        return is < want ? want : 0.0f;
    }
    // At most this fast. Negative: he may do as he likes.
    float stop(float is, std::uint64_t now) {
        if (!stopMs) return -1.0f;
        const auto t = now - stopMs;
        if (t >= kStopMs) return stopMs = 0, -1.0f;
        const float want = speed0 * std::exp(-static_cast<float>(t) / 145.0f);
        return is > want + 0.15f ? want : -1.0f;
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

// Watches the health of whoever was just shot at.
struct HitMarker {
    static constexpr std::uint64_t kHitMs = 160, kKillMs = 450;

    std::uint64_t target[2]{};
    int health = -1;
    std::uint64_t hitUntilMs = 0, killUntilMs = 0;

    bool tracking() const { return health > 0; }

    void aim_at(std::uint64_t lo, std::uint64_t hi, int current) {
        if (target[0] == lo && target[1] == hi && health >= 0) return;
        target[0] = lo;
        target[1] = hi;
        health = current;
    }
    // Damage only counts while shots are in the air.
    void sample(int current, bool dead, bool shooting, std::uint64_t now) {
        if (health > 0 && shooting) {
            if (dead || current <= 0) killUntilMs = now + kKillMs;
            else if (current < health) hitUntilMs = now + kHitMs;
        }
        health = dead ? 0 : current;
    }
};

// A deliberate hold, once per press.
struct HoldKey {
    std::uint64_t sinceMs = 0;
    bool done = false;

    enum class Step { Idle, Started, Holding, Completed };

    Step update(bool down, std::uint64_t now, std::uint64_t holdMs) {
        if (!down) {
            *this = {};
            return Step::Idle;
        }
        if (done) return Step::Idle;
        if (!sinceMs) {
            sinceMs = now;
            return Step::Started;
        }
        if (now - sinceMs < holdMs) return Step::Holding;
        done = true;
        return Step::Completed;
    }
};

// Which walking task this game build obeys. A direct task goes exactly where the keys point.
// The path task always works, but takes its own route around things. Direct tasks are tried
// first, and one that does not move the character is dropped for the rest of the session.
struct WalkTrial {
    enum class Mode { Relative, Path };

    // The path task is the one known to walk properly in the game.
    Mode mode = Mode::Path;
    // A start from standing, with a turn in it, takes a moment. On 22 December half a second was not enough, and he
    // walked by the path task for the rest of the evening.
    static constexpr std::uint64_t kPatienceMs = 900, kAgainMs = 12000;
    bool proven = false, fallback = false, judged = false;
    Point from{}, direction{};
    std::uint64_t sinceMs = 0, againMs = 0; // When the direct task gets another try.
    int dropped = 0;

    Mode current() const { return fallback ? Mode::Path : mode; }
    void stop() { sinceMs = 0; fallback = judged = false; }

    // True when the walking task has to be issued again because the mode changed.
    bool update(Point position, Point heading, std::uint64_t now) {
        if (mode == Mode::Path) {
            if (!dropped || dropped > 4 || now < againMs) return false;
            mode = Mode::Relative;
            sinceMs = 0;
        }
        if (!sinceMs || heading.x * direction.x + heading.y * direction.y < 0.97f) {
            const bool changed = fallback;
            fallback = judged = false;
            restart(position, heading, now);
            return changed;
        }
        if ((proven && !fallback) || judged) return false;
        const float dx = position.x - from.x, dy = position.y - from.y;
        const float forward = dx * direction.x + dy * direction.y;
        const bool straight = forward > 0.6f && std::fabs(dx * direction.y - dy * direction.x) < forward * 0.35f;
        if (!fallback) {
            if (straight) {
                proven = true;
            } else if (now - sinceMs >= kPatienceMs) {
                fallback = true;
                restart(position, heading, now);
                return true;
            }
            return false;
        }
        // The way was clear after all, so the direct task was at fault. If the path
        // task gets nowhere either, it was a wall and proves nothing.
        if (straight) {
            mode = Mode::Path;
            judged = true;
            ++dropped;
            againMs = now + kAgainMs;
        }
        return false;
    }

private:
    void restart(Point position, Point heading, std::uint64_t now) {
        from = position;
        direction = heading;
        sinceMs = now;
    }
};

// Stops the path task from walking somewhere the keys do not point.
// Notices a walking task that moves the character by jumping instead of walking.
struct WarpGuard {
    Point last{};
    std::uint64_t sampledMs = 0;

    void reset() { sampledMs = 0; }

    // True when the distance since the last call is further than anyone can run.
    bool update(Point position, std::uint64_t now) {
        const auto elapsed = now - sampledMs;
        const bool usable = sampledMs && elapsed <= 250;
        const float moved = std::hypot(position.x - last.x, position.y - last.y);
        const bool jumped = usable && moved > 1.0f + 0.012f * static_cast<float>(elapsed);
        if (!jumped) {
            last = position;
            sampledMs = now;
        }
        return jumped;
    }
};

struct DetourGuard {
    Point last{}, direction{};
    std::uint64_t turnedMs = 0, sampledMs = 0, holdUntilMs = 0;
    int wrong = 0;

    void reset() { *this = {}; }

    bool update(Point position, Point heading, std::uint64_t now) {
        if (!turnedMs || heading.x * direction.x + heading.y * direction.y < 0.9f) {
            *this = {};
            last = position;
            direction = heading;
            turnedMs = sampledMs = now;
            return false;
        }
        if (now < holdUntilMs) return true;
        if (now - sampledMs < 120) return false;
        const float dx = position.x - last.x, dy = position.y - last.y;
        const float moved = std::hypot(dx, dy);
        const bool settled = now - turnedMs >= 500; // Turning around takes a moment.
        if (settled && moved > 0.12f && (dx * heading.x + dy * heading.y) / moved < 0.55f) ++wrong;
        else if (moved > 0.12f) wrong = 0;
        last = position;
        sampledMs = now;
        if (wrong < 2) return false;
        wrong = 0;
        turnedMs = now; // Allow another try after the pause.
        holdUntilMs = now + 1200;
        return true;
    }
};

// Tries ways to crouch until the character's head actually comes down.
struct Crouch {
    enum class Method { MotionState, MotionTask, Duck, None };
    static constexpr float kDrop = 0.18f;

    // Remembered for the session.
    Method method = Method::MotionState;
    bool proven = false;
    // Current request.
    bool on = false;
    float standing = 0.0f;
    std::uint64_t triedMs = 0, nextMs = 0;

    void set(bool crouch, float headHeight, std::uint64_t now) {
        if (crouch == on || (crouch && method == Method::None)) return;
        on = crouch;
        triedMs = now;
        nextMs = 0;
        if (crouch) standing = headHeight > 0.5f ? headHeight : 0.72f;
    }
    bool lowered(float headHeight) const { return headHeight != 0.0f && standing - headHeight >= kDrop; }

    // Returns the method to apply this tick, or None.
    Method update(float headHeight, bool moving, std::uint64_t now) {
        if (!on || method == Method::None) return Method::None;
        if (lowered(headHeight)) {
            proven = true;
            return Method::None;
        }
        // Without a head position there is nothing to judge by, so stay with the first way.
        if (!proven && headHeight != 0.0f && now - triedMs >= 900) {
            method = static_cast<Method>(static_cast<int>(method) + 1);
            triedMs = now;
            nextMs = 0;
            if (method == Method::None) {
                on = false;
                return method;
            }
        }
        if (now < nextMs) return Method::None;
        if (moving && method != Method::MotionState) return Method::None; // These two replace walking.
        nextMs = now + 250;
        return method;
    }
};

} // namespace coop_keyboard
