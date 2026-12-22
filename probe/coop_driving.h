#pragma once

#include <algorithm>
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
    float update(float input, float speed, float slide, float base, bool handbrake, float dt) {
        dt = std::clamp(dt, 0.001f, 0.1f);
        const float want = std::clamp(-input, -1.0f, 1.0f), fast = std::clamp((std::fabs(speed) - 8.0f) / 30.0f, 0.0f, 1.0f);
        const bool back = std::fabs(want) < std::fabs(turned_) || want * turned_ < 0.0f;
        const float seconds = back ? 0.15f : 0.26f + 0.16f * fast; // From straight to all the way, or back.
        const float step = dt / seconds;
        turned_ = std::clamp(want, turned_ - step, turned_ + step);
        float most = most_angle(speed, base);
        if (handbrake) most = std::min(most + 0.12f, 0.62f);
        float angle = turned_ * most;
        // The tail steps out: look where the car goes. Less so when the player steers into the slide on purpose.
        if (speed > 6.0f && std::fabs(slide) > 0.07f && std::fabs(slide) < 1.3f) {
            const float beyond = std::copysign(std::fabs(slide) - 0.07f, slide);
            angle += beyond * (want * slide < 0.0f ? 0.25f : 0.65f);
        }
        return std::clamp(angle, -0.62f, 0.62f);
    }

private:
    float turned_ = 0.0f; // -1..1, left positive.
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
