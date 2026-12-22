#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// What a gunfight feels like for P2. The game gives P1 a camera that flinches, shakes and zooms, and a picture that
// blurs and loses its colour. P2's camera is the mod's own, so all of that has to be made here. No engine calls:
// story_probe.cpp says what happened, and this says how the camera and the picture take it.
namespace coop_feel {

// Pulled towards a goal, and may swing past it a little.
struct Spring {
    float at = 0.0f, speed = 0.0f;

    void push(float by) { speed += by; }
    float step(float goal, float stiff, float damping, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        for (int left = std::max(1, static_cast<int>(std::ceil(dt / 0.004f))), i = left; i > 0; --i) {
            const float h = dt / static_cast<float>(left);
            speed += ((goal - at) * stiff * stiff - 2.0f * damping * stiff * speed) * h;
            at += speed * h;
        }
        if (!std::isfinite(at) || !std::isfinite(speed)) at = goal, speed = 0.0f;
        return at;
    }
};

enum class Gun { Pistol, Smg, Rifle, Shotgun, Sniper, Heavy };
struct Recoil {
    float up, side, roll; // Degrees.
    float lens;           // Degrees the lens opens for a moment.
    float shake;          // 0 to 1.
    float back;           // Metres the camera is pushed back.
};
constexpr Recoil recoil(Gun g) {
    switch (g) {
        case Gun::Pistol: return {0.95f, 0.30f, 0.45f, 0.9f, 0.10f, 0.030f};
        case Gun::Smg: return {0.36f, 0.20f, 0.30f, 0.5f, 0.09f, 0.016f};
        case Gun::Shotgun: return {2.60f, 0.70f, 1.30f, 2.6f, 0.36f, 0.090f};
        case Gun::Sniper: return {3.00f, 0.60f, 1.00f, 3.0f, 0.34f, 0.100f};
        case Gun::Heavy: return {0.55f, 0.34f, 0.50f, 0.8f, 0.17f, 0.030f};
        default: return {0.50f, 0.24f, 0.40f, 0.7f, 0.12f, 0.024f};
    }
}

// Where a hit came from, seen by the camera. `right` and `ahead` are a direction along the ground.
struct From {
    float right = 0.0f, ahead = 0.0f;
    bool known = false;
};
// What the camera does on top of where it looks.
struct Extra {
    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f; // Radians.
    float lens = 0.0f;                           // Degrees.
    float back = 0.0f, up = 0.0f, side = 0.0f;   // Metres.
};
// What happens to the picture, all from 0 to 1.
struct Look {
    float grey = 0.0f;  // Colour drains away.
    float punch = 0.0f; // Blurs and splits its colours towards the edges.
    float dark = 0.0f;  // Dark edges.
    std::array<float, 4> hurt{}; // Red from the left, right, top and bottom.
};

struct Now {
    bool aiming = false, riding = false, sprinting = false, moving = false, crouching = false, down = false;
    float health = 1.0f; // 0 to 1.
};

class Fight {
public:
    static constexpr float kLow = 0.38f; // Below this part of his health it starts to show.

    // Which way the gun kicked is left to chance: `luck` from -1 to 1.
    Recoil shot(Gun gun, bool crouching, float luck) {
        const auto r = recoil(gun);
        const float less = crouching ? 0.75f : 1.0f;
        roll_.push(r.roll * luck * 34.0f * less);
        lens_.push(r.lens * 40.0f);
        back_.push(r.back * 60.0f);
        trouble(r.shake * less);
        bloom_ = std::min(1.0f, bloom_ + r.up * 0.22f + 0.05f);
        return {r.up * less, r.side * luck * less, r.roll, r.lens, r.shake, r.back};
    }
    // `part` is how much of all his health it took.
    void hit(float part, From from) {
        const float hard = std::clamp(0.35f + part * 4.5f, 0.35f, 1.0f);
        // The head goes away from the shot: from the front it goes back, from the right it goes left.
        const float right = from.known ? from.right : (flips_++ & 1 ? 0.6f : -0.6f), ahead = from.known ? from.ahead : 0.5f;
        pitch_.push((0.35f + 0.65f * ahead) * hard * 52.0f);
        yaw_.push(right * hard * 40.0f);
        roll_.push(right * hard * 62.0f + (from.known && std::fabs(right) < 0.3f ? (flips_++ & 1 ? 14.0f : -14.0f) * hard : 0.0f));
        lens_.push(-hard * 46.0f);
        trouble(0.45f * hard);
        punch_ = std::max(punch_, 0.45f + 0.45f * hard);
        bloom_ = std::min(1.0f, bloom_ + 0.5f * hard);
        const float red = 0.45f + 0.55f * hard;
        const auto add = [&](std::size_t side, float much) { hurt_[side] = std::min(1.0f, std::max(hurt_[side], red * std::clamp(much, 0.0f, 1.0f))); };
        if (from.known) {
            add(0, 0.18f - from.right), add(1, 0.18f + from.right), add(2, 0.18f + from.ahead), add(3, 0.18f - from.ahead);
        } else {
            for (std::size_t i = 0; i < 4; ++i) add(i, 0.7f);
        }
    }
    // Bullets that strike close by.
    void near_miss(float luck) {
        roll_.push(luck * 9.0f);
        trouble(0.12f);
        punch_ = std::max(punch_, 0.28f);
        bloom_ = std::min(1.0f, bloom_ + 0.12f);
    }
    void blast(float away, float reach) {
        const float hard = std::clamp(1.0f - away / std::max(reach, 1.0f), 0.0f, 1.0f);
        trouble(hard * 0.95f);
        punch_ = std::max(punch_, hard);
        pitch_.push(hard * 30.0f);
    }
    // Back on the ground after falling at `speed` metres per second.
    void land(float speed) {
        const float hard = std::clamp((speed - 2.5f) / 9.0f, 0.0f, 1.0f);
        if (hard <= 0.0f) return;
        up_.push(-hard * 3.4f);
        pitch_.push(-hard * 26.0f);
        trouble(hard * 0.4f);
    }

    Extra update(const Now& now, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        time_ = std::fmod(time_ + dt, 1000.0f);
        const float yaw = yaw_.step(0, 15.0f, 0.62f, dt), pitch = pitch_.step(0, 15.0f, 0.62f, dt), roll = roll_.step(0, 13.0f, 0.55f, dt);
        Extra out;
        out.lens = std::clamp(lens_.step(0, 17.0f, 0.85f, dt), -5.0f, 5.0f);
        out.back = std::clamp(back_.step(0, 18.0f, 0.9f, dt), -0.1f, 0.2f);
        out.up = std::clamp(up_.step(0, 12.0f, 0.7f, dt), -0.28f, 0.1f);
        trauma_ = std::max(0.0f, trauma_ - dt * 1.35f);
        const float shake = trauma_ * trauma_;
        const auto noise = [&](float rate, float seed) { // Smooth, and never quite the same.
            const float t = time_ * rate + seed;
            return 0.5f * std::sin(t) + 0.3f * std::sin(t * 2.13f + 1.3f) + 0.2f * std::sin(t * 4.71f + 0.7f);
        };
        float yawDegrees = yaw + shake * 1.9f * noise(31.0f, 0.0f), pitchDegrees = pitch + shake * 1.7f * noise(29.0f, 11.0f),
              rollDegrees = roll + shake * 2.6f * noise(23.0f, 5.0f);
        // Nobody holds a gun perfectly still, and less so when hurt.
        const float want = now.aiming && !now.riding ? (now.crouching ? 0.45f : 1.0f) * (now.moving ? 1.5f : 1.0f) * (now.health < kLow ? 1.9f : 1.0f) : 0.0f;
        sway_ += (want - sway_) * (1.0f - std::exp(-4.0f * dt));
        yawDegrees += sway_ * 0.085f * noise(1.7f, 3.0f);
        pitchDegrees += sway_ * 0.075f * noise(1.3f, 7.0f);
        // Heavy steps while sprinting.
        const float run = now.sprinting && !now.riding && !now.aiming ? 1.0f : 0.0f;
        run_ += (run - run_) * (1.0f - std::exp(-5.0f * dt));
        rollDegrees += run_ * 0.28f * std::sin(time_ * 9.4f);
        out.up += run_ * 0.010f * std::sin(time_ * 18.8f);
        constexpr float degrees = 57.2957795f;
        out.yaw = std::clamp(yawDegrees, -7.0f, 7.0f) / degrees;
        out.pitch = std::clamp(pitchDegrees, -7.0f, 7.0f) / degrees;
        out.roll = std::clamp(rollDegrees, -6.0f, 6.0f) / degrees;

        // The picture.
        const float health = std::clamp(now.health, 0.0f, 1.0f);
        const float worse = now.down ? 1.0f : health < kLow ? 1.0f - health / kLow : 0.0f;
        low_ += (worse - low_) * (1.0f - std::exp(-(worse > low_ ? 5.0f : 1.6f) * dt));
        aim_ += ((now.aiming && !now.riding ? 1.0f : 0.0f) - aim_) * (1.0f - std::exp(-9.0f * dt));
        punch_ = std::max(0.0f, punch_ - dt * 3.2f);
        bloom_ = std::max(0.0f, bloom_ - dt * 2.4f);
        beat_ = std::fmod(beat_ + dt * (1.05f + low_ * 0.75f), 1.0f);
        const auto thump = [&](float from) { const float t = beat_ - from; return t > 0.0f && t < 0.22f ? std::sin(t / 0.22f * 3.14159265f) : 0.0f; };
        const float heart = low_ > 0.02f ? std::max(thump(0.0f), 0.7f * thump(0.24f)) : 0.0f;
        for (auto& h : hurt_) h = std::max(0.0f, h - dt * 1.15f);
        look_.grey = std::clamp(low_ * 0.72f, 0.0f, 0.9f);
        look_.punch = std::clamp(punch_ + low_ * (0.10f + 0.16f * heart), 0.0f, 1.0f);
        look_.dark = std::clamp(aim_ * 0.22f + low_ * (0.34f + 0.26f * heart), 0.0f, 0.8f);
        for (std::size_t i = 0; i < 4; ++i) look_.hurt[i] = std::clamp(hurt_[i] + low_ * (0.14f + 0.16f * heart), 0.0f, 1.0f);
        return out;
    }
    const Look& look() const { return look_; }
    // How far the crosshair opens, 0 to 1.
    float bloom() const { return bloom_; }

private:
    void trouble(float much) { trauma_ = std::min(1.0f, trauma_ + much); }

    Spring yaw_, pitch_, roll_, lens_, back_, up_; // Degrees and metres.
    float trauma_ = 0.0f, sway_ = 0.0f, run_ = 0.0f, time_ = 0.0f, low_ = 0.0f, aim_ = 0.0f, punch_ = 0.0f, bloom_ = 0.0f, beat_ = 0.0f;
    std::array<float, 4> hurt_{};
    unsigned flips_ = 0;
    Look look_{};
};

// When somebody who guards a place has had enough of P2.
struct Patience {
    enum class Act { None, Watch, Attack };
    static constexpr float kClose = 5.0f, kNear = 11.0f;

    float full = 0.0f; // 1: he goes for him.
    bool watching = false;

    // `sees`: P2 is in front of him with nothing in between. `gun`: in P2's hands. `pointed`: at him.
    Act update(float away, bool sees, bool gun, bool pointed, bool crouched, float dt) {
        float rate = -0.10f;
        if (sees && pointed) rate = away < kNear ? 2.2f : 1.1f;
        else if (sees && gun) rate = away < kClose ? 0.42f : away < kNear ? 0.20f : 0.06f;
        else if (pointed && away < 2.0f) rate = 0.7f; // He feels it.
        if (rate > 0.0f && crouched && !pointed) rate *= 0.55f;
        full = std::clamp(full + rate * std::clamp(dt, 0.0f, 0.5f), 0.0f, 1.0f);
        if (full >= 1.0f) return Act::Attack;
        if (full >= 0.35f && !watching) return watching = true, Act::Watch;
        if (full < 0.10f) watching = false;
        return Act::None;
    }
};

} // namespace coop_feel
