#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// Steering with two keys. A key is all or nothing, so the wheel has to do what a hand would: turn in over a moment,
// never further than the tires can follow at this speed, and catch the car when its tail steps out. No engine calls.
namespace coop_driving {

inline float wheelbase(float length) { return std::clamp((length > 0.5f ? length : 4.6f) * 0.6f, 1.2f, 6.0f); }

// The most the front wheels turn, in radians. Further than the grip allows only scrubs the tires or tips a tall car over.
inline float most_angle(float speed, float base) {
    constexpr float kLock = 0.62f, kGrip = 9.8f, kSlip = 0.07f;
    const float v = std::max(std::fabs(speed), 0.1f);
    return std::min(kLock, base * kGrip / (v * v) + kSlip);
}

class Wheel {
public:
    void reset() { *this = {}; }

    // `input` is -1 for left and 1 for right. `slide` is where the car moves compared to its nose, in radians, left
    // positive. The answer is the angle of the front wheels, left positive.
    // `turning` is how fast the car turned lately, in radians per second, left positive, if that is known.
    float update(float input, float speed, float slide, float base, bool handbrake, float dt, float turning = NAN) {
        dt = std::clamp(dt, 0.001f, 0.1f);
        const float want = std::clamp(-input, -1.0f, 1.0f), fast = std::clamp((std::fabs(speed) - 8.0f) / 30.0f, 0.0f, 1.0f);
        const bool back = std::fabs(want) < std::fabs(turned_) || want * turned_ < 0.0f;
        const float seconds = back ? 0.15f : 0.26f + 0.16f * fast; // From straight to all the way, or back.
        const float step = dt / seconds;
        turned_ = std::clamp(want, turned_ - step, turned_ + step);
        float most = most_angle(speed, base);
        if (handbrake) most = std::min(most + 0.12f, 0.62f);
        learn(speed, slide, base, handbrake, dt, turning, most);
        const float now = more_[slot(speed)];
        applied_ += std::clamp(now - applied_, -1.2f * dt, 1.2f * dt);
        float angle = turned_ * most * applied_;
        // The tail steps out: look where the car goes. Less so when the player steers into the slide on purpose.
        if (speed > 6.0f && std::fabs(slide) > 0.07f && std::fabs(slide) < 1.3f) {
            const float beyond = std::copysign(std::fabs(slide) - 0.07f, slide);
            angle += beyond * (want * slide < 0.0f ? 0.25f : 0.65f);
        }
        return std::clamp(angle, -kFurthest, kFurthest);
    }
    float more(float speed) const { return more_[slot(speed)]; }

private:
    static constexpr float kFurthest = 0.9f, kMost = 1.7f;
    static std::size_t slot(float speed) { return speed < 9.0f ? 0 : speed < 17.0f ? 1 : speed < 28.0f ? 2 : 3; }
    // P2's car turned a third to a half as fast as its wheels should make it (23 December), without sliding: the game takes
    // part of the angle back. With the key held and the car in line, the rest is asked for on top, a little at a time.
    void learn(float speed, float slide, float base, bool handbrake, float dt, float turning, float most) {
        const bool full = std::fabs(turned_) > 0.97f;
        held_ = full && !handbrake ? held_ + dt : 0.0f;
        if (held_ < 0.45f || !std::isfinite(turning) || speed < 3.0f) return;
        auto& more = more_[slot(speed)];
        if (std::fabs(slide) > 0.13f) { // At the end of the grip more angle only slides more.
            more = std::max(1.0f, more - 0.8f * dt);
            return;
        }
        const float ratio = std::clamp(turning * (turned_ < 0.0f ? -1.0f : 1.0f) * base / (speed * std::tan(most)), 0.0f, 2.0f);
        more = std::clamp(more + std::clamp(0.92f - ratio, -0.5f, 0.5f) * 1.4f * dt, 1.0f, kMost);
    }

    float turned_ = 0.0f; // -1..1, left positive.
    float held_ = 0.0f, applied_ = 1.0f;
    std::array<float, 4> more_{1.0f, 1.0f, 1.0f, 1.0f};
};

// The pedal is down and nothing happens. First the engine, then the car itself, then a push.
class Stall {
public:
    enum class Do { Nothing, Engine, Wake, Push };
    Do update(bool pedal, float speed, std::uint64_t now) {
        if (!pedal || !(speed < 0.5f)) {
            if (sinceMs_ && speed >= 0.5f && did_) wentMs_ = now;
            sinceMs_ = 0, did_ = 0;
            return Do::Nothing;
        }
        if (!sinceMs_) sinceMs_ = now;
        const auto spent = now - sinceMs_;
        const int due = spent < 250 ? 0 : spent < 900 ? 1 : spent < 1600 ? 2 : 3 + static_cast<int>((spent - 1600) / 800);
        if (due <= did_) return Do::Nothing;
        did_ = due;
        return due == 1 ? Do::Engine : due == 2 ? Do::Wake : Do::Push;
    }
    std::uint64_t spent(std::uint64_t now) const { return sinceMs_ ? now - sinceMs_ : 0; }
    bool went(std::uint64_t now) { return wentMs_ == now && (wentMs_ = 0, true); }

private:
    std::uint64_t sinceMs_ = 0, wentMs_ = 0;
    int did_ = 0;
};

// How well a car goes, the same for both players: the fastest it turned for half a second in a row at each speed, and
// how long it takes to get going. For the log.
class CarStudy {
public:
    void sample(float speed, float heading, float dt, bool sameCar) {
        if (!(dt > 0.001f) || dt > 0.2f || !std::isfinite(speed) || !std::isfinite(heading) || !sameCar || !known_) {
            known_ = sameCar && std::isfinite(heading), heading_ = heading, spent_ = turned_ = 0.0f, from_ = -1.0f;
            return;
        }
        driven_ += dt;
        const float step = std::remainder(heading - heading_, 6.2831853f);
        heading_ = heading;
        spent_ += dt, turned_ += step;
        if (spent_ >= 0.5f) {
            auto& s = slots_[speed < 9.0f ? 0 : speed < 17.0f ? 1 : speed < 28.0f ? 2 : 3];
            const float rate = std::fabs(turned_) / spent_;
            if (speed > 3.0f && rate < 6.0f && rate > s.most) s.most = rate, s.speed = speed;
            spent_ = turned_ = 0.0f;
        }
        if (speed < 1.0f) from_ = 0.0f;
        else if (from_ >= 0.0f && (from_ += dt) > 12.0f) from_ = -1.0f;
        if (from_ > 0.0f && speed > 13.9f) best_ = best_ > 0.0f ? std::min(best_, from_) : from_, from_ = -1.0f;
        fastest_ = std::max(fastest_, speed);
    }
    float driven() const { return driven_; }
    std::string words() const {
        constexpr float kDegrees = 57.29578f;
        char part[96];
        std::snprintf(part, sizeof(part), "%.0f s, at most %.0f km/h, to 50 km/h in %.1f s", driven_, fastest_ * 3.6f, best_);
        std::string out = part;
        for (const auto& s : slots_) {
            if (!(s.most > 0.0f)) continue;
            std::snprintf(part, sizeof(part), ", turns up to %.0f deg/s at %.0f km/h", s.most * kDegrees, s.speed * 3.6f);
            out += part;
        }
        return out;
    }

private:
    struct Slot { float most = 0, speed = 0; } slots_[4]{};
    bool known_ = false;
    float heading_ = 0, spent_ = 0, turned_ = 0, from_ = -1, best_ = 0, fastest_ = 0, driven_ = 0;
};

// What the car makes of it, for the log.
class SteerStudy {
public:
    void sample(float speed, float angle, float turning, float slide, float base) { // Turning in radians per second, left positive.
        if (!(speed > 3.0f) || !(std::fabs(angle) > 0.03f) || !std::isfinite(turning)) return;
        auto& s = slots_[speed < 9.0f ? 0 : speed < 17.0f ? 1 : speed < 28.0f ? 2 : 3];
        const float side = angle < 0.0f ? -1.0f : 1.0f;
        ++s.count;
        s.speed += speed;
        s.angle += std::fabs(angle);
        s.asked += speed * std::tan(std::fabs(angle)) / base;
        s.turned += turning * side;
        s.slide = std::max(s.slide, std::fabs(slide));
    }
    bool any() const {
        for (const auto& s : slots_)
            if (s.count >= 8) return true;
        return false;
    }
    std::string words() const {
        std::string out;
        constexpr float kDegrees = 57.29578f;
        for (const auto& s : slots_) {
            if (s.count < 8) continue;
            const float n = static_cast<float>(s.count);
            char part[128];
            std::snprintf(part, sizeof(part), "%s%.0f km/h: wheels %.0f deg ask for %.0f deg/s, it turns %.0f, slides up to %.0f", out.empty() ? "" : "; ", s.speed / n * 3.6f,
                          s.angle / n * kDegrees, s.asked / n * kDegrees, s.turned / n * kDegrees, s.slide * kDegrees);
            out += part;
        }
        return out;
    }

private:
    struct Slot {
        int count = 0;
        float speed = 0, angle = 0, asked = 0, turned = 0, slide = 0;
    } slots_[4]{};
};

} // namespace coop_driving
