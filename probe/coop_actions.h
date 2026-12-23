#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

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

// The game keeps the world solid and moving around P1. Far from him a teammate stops dead unless the
// mod asks for the ground around that teammate as well.
struct FarAway {
    static constexpr float kFar = 30.0f, kNear = 22.0f, kPull = 120.0f; // Metres. Pull: when T works from inside a car.
    bool far = false;
    std::uint64_t stuckSinceMs = 0, askedMs = 0, wokenMs = 0;
    int logged = 0; // The last 100 m that went into the log.

    // From 30 m on the game lets people and cars around P2 fall asleep (seen on 23 December), a car even sooner.
    bool update(float distance, bool drives = false) {
        if (!std::isfinite(distance)) return far;
        far = distance > (far ? kNear : kFar) * (drives ? 0.5f : 1.0f);
        if (!far) *this = {};
        return far;
    }
    bool ask(std::uint64_t now) {
        if (askedMs && now - askedMs < 100) return false;
        askedMs = now;
        return true;
    }
    // Wants to go but does not move. Returns for how long, in milliseconds.
    std::uint64_t stuck(bool wants, float speed, std::uint64_t now) {
        if (!wants || !(speed < 0.4f)) {
            stuckSinceMs = 0;
            return 0;
        }
        if (!stuckSinceMs) stuckSinceMs = now;
        return now - stuckSinceMs;
    }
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

// Standing on something that moves, like a train. Places in the world slide away underneath, so whatever is
// aimed at or walked to has to be told ahead of time.
struct Carried {
    float x = 0.0f, y = 0.0f, z = 0.0f;    // Last position.
    float vx = 0.0f, vy = 0.0f, vz = 0.0f; // Metres per second.
    bool known = false;

    void update(float px, float py, float pz, float dt) {
        const float dx = px - x, dy = py - y, dz = pz - z;
        x = px, y = py, z = pz;
        if (!std::exchange(known, true) || !(dt > 0.001f) || dt > 0.25f || !(std::hypot(dx, dy) < 2.0f + 95.0f * dt)) {
            vx = vy = vz = 0.0f; // Just met, or put somewhere else.
            return;
        }
        const float ease = 1.0f - std::exp(-12.0f * dt);
        vx += (dx / dt - vx) * ease, vy += (dy / dt - vy) * ease, vz += (dz / dt - vz) * ease;
    }
    float speed() const { return std::hypot(vx, vy); }
    // Nobody walks this fast with a gun up, or runs this fast without.
    bool riding(bool aiming) const { return speed() > (aiming ? 3.6f : 9.5f); }
    // How much of the next step to add to a camera. Nothing at walking speeds.
    float share() const { return std::clamp((speed() - 6.0f) / 4.0f, 0.0f, 1.0f); }
};

// Back to P1. Moving a character from the script can wait forever for his own tasks to end, and the game with
// it. So he gets a walking order that is overdue from the start: the game itself puts him at the end of it.
struct Rejoin {
    static constexpr std::uint64_t kLeaveMs = 1500, kArriveMs = 900;
    static constexpr float kThere = 6.0f;
    enum class State { Idle, Leaving, Moving } state = State::Idle;
    enum class Step { Wait, Leave, Move, Done, Failed };
    std::uint64_t sinceMs = 0;
    int tries = 0;

    bool active() const { return state != State::Idle; }
    void start() { *this = {State::Leaving, 0, 0}; }
    Step update(bool riding, float distance, std::uint64_t now) {
        if (state == State::Leaving) {
            if (!sinceMs) sinceMs = now;
            if (riding) {
                if (now - sinceMs > kLeaveMs) return finish(Step::Failed);
                return tries++ ? Step::Wait : Step::Leave;
            }
            state = State::Moving;
            sinceMs = now;
            tries = 1;
            return Step::Move;
        }
        if (distance < kThere) return finish(Step::Done);
        if (now - sinceMs < kArriveMs) return Step::Wait;
        if (tries >= 3) return finish(Step::Failed);
        ++tries;
        sinceMs = now;
        return Step::Move;
    }

private:
    Step finish(Step step) {
        *this = {};
        return step;
    }
};

// Sitting down where the game has a place for it, or on the ground.
struct Sit {
    enum class State { Up, Trying, Ground, Down } state = State::Up;
    static constexpr std::uint64_t kSeatMs = 5000, kGroundMs = 2500;
    std::uint64_t sinceMs = 0;

    enum class Step { Nothing, TryGround, Failed, Settled };
    void start(std::uint64_t now) { state = State::Trying, sinceMs = now; }
    void stop() { state = State::Up; }
    bool active() const { return state != State::Up; }
    Step update(bool seated, std::uint64_t now) {
        if (state != State::Trying && state != State::Ground) return Step::Nothing;
        if (seated && now - sinceMs > 400) {
            state = State::Down;
            return Step::Settled;
        }
        if (now - sinceMs < (state == State::Trying ? kSeatMs : kGroundMs)) return Step::Nothing;
        if (state == State::Trying) {
            state = State::Ground;
            sinceMs = now;
            return Step::TryGround;
        }
        state = State::Up;
        return Step::Failed;
    }
};

// Exercises on the spot, next to a P1 who is lifting. The names are the ones earlier games used, so each is tried
// for a moment and skipped if nothing happens.
struct Workout {
    static constexpr std::array<const char*, 5> names{"WORLD_HUMAN_PUSH_UPS", "WORLD_HUMAN_SIT_UPS", "WORLD_HUMAN_MUSCLE_FREE_WEIGHTS",
                                                      "WORLD_HUMAN_YOGA", "WORLD_HUMAN_MUSCLE_FLEX"};
    static constexpr std::uint64_t kTryMs = 1800;
    enum class State { Off, Trying, Going } state = State::Off;
    std::size_t at = 0;
    int tried = 0;
    bool worked = false, none = false; // None of them exist here.
    std::uint64_t sinceMs = 0;

    enum class Step { Nothing, Next, Failed, Going };
    const char* name() const { return names[at]; }
    bool active() const { return state != State::Off; }
    void start(std::uint64_t now) { state = State::Trying, tried = 0, sinceMs = now; }
    void stop() {
        if (state == State::Going) at = (at + 1) % names.size();
        state = State::Off;
    }
    Step update(bool busy, std::uint64_t now) {
        if (state != State::Trying) return Step::Nothing;
        if (busy && now - sinceMs > 400) {
            state = State::Going;
            worked = true;
            return Step::Going;
        }
        if (now - sinceMs < kTryMs) return Step::Nothing;
        at = (at + 1) % names.size();
        sinceMs = now;
        if (++tried < static_cast<int>(names.size())) return Step::Next;
        state = State::Off;
        none = !worked;
        return Step::Failed;
    }
};

} // namespace coop_actions
