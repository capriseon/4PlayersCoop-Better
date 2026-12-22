#pragma once

#include <cmath>
#include <cstdint>

// A parked car as a distraction: its alarm from a distance, or its engine from right beside it. Somebody comes to look.
// No engine calls in here: those are in coop_decoy.inl.
namespace coop_decoy {

class Decoy {
public:
    static constexpr float kBeside = 3.8f, kThrow = 32.0f, kHears = 45.0f; // Metres.
    static constexpr std::uint64_t kCheckMs = 350, kLastsMs = 14000, kAgainMs = 3000;
    static constexpr int kGiveUp = 3; // This many cars without an alarm, and it is not tried any more.
    enum class Do { Nothing, TryAlarm, CheckAlarm, StartEngine, AlarmOff, EngineOff };
    enum class State { Idle, Asked, Alarm, Engine };

    bool ready(std::uint64_t now) const { return state_ == State::Idle && (!endedMs_ || now - endedMs_ >= kAgainMs); }
    State state() const { return state_; }
    bool noise() const { return state_ == State::Alarm || state_ == State::Engine; }
    // Whether it is of any use to go for a car at that distance.
    bool can(float away, bool alarms, bool engines) const { return (alarms && failed_ < kGiveUp && away < kThrow) || (engines && away < kBeside); }

    Do press(float away, bool alarms, bool engines, std::uint64_t now) {
        if (!ready(now) || !can(away, alarms, engines)) return Do::Nothing;
        beside_ = away < kBeside && engines;
        sinceMs_ = now;
        if (alarms && failed_ < kGiveUp) return state_ = State::Asked, Do::TryAlarm;
        return state_ = State::Engine, Do::StartEngine;
    }
    // Asked for once, when `update` said CheckAlarm: does the game say it is on?
    Do heard(bool on, std::uint64_t now) {
        sinceMs_ = now;
        if (on) return failed_ = 0, state_ = State::Alarm, Do::Nothing;
        ++failed_;
        if (beside_) return state_ = State::Engine, Do::StartEngine;
        end(now);
        return Do::AlarmOff; // In case it does sound and the game only does not say so.
    }
    Do update(std::uint64_t now) {
        if (state_ == State::Asked && now - sinceMs_ >= kCheckMs) return Do::CheckAlarm;
        if (!noise() || now - sinceMs_ < kLastsMs) return Do::Nothing;
        const bool alarm = state_ == State::Alarm;
        end(now);
        return alarm ? Do::AlarmOff : Do::EngineOff;
    }
    void end(std::uint64_t now) { state_ = State::Idle, endedMs_ = now; }

private:
    State state_ = State::Idle;
    std::uint64_t sinceMs_ = 0, endedMs_ = 0;
    int failed_ = 0;
    bool beside_ = false;
};

// How far a car is from the middle of the picture, in metres at its own distance. Behind the eye: very far.
inline float off_middle(float dx, float dy, float dz, float fx, float fy, float fz) {
    const float ahead = dx * fx + dy * fy + dz * fz;
    if (ahead < 1.0f) return 1e9f;
    const float x = dx - fx * ahead, y = dy - fy * ahead, z = dz - fz * ahead;
    return std::sqrt(x * x + y * y + z * z);
}

} // namespace coop_decoy
