#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "coop_feel.h"

// P1's camera goes along with his steps and is never quite still in his hands. P2's glided behind him like on rails.
// How much P1's moves is measured while he plays, for each way of going about, and P2's then does the same.
// No engine calls in here.
namespace coop_sway {

enum class Gait { Stand, Walk, Run, Sprint, AimStand, AimWalk, Count };
inline constexpr std::array<const char*, 6> names{"stands", "walks", "runs", "sprints", "aims", "aims and walks"};
inline Gait gait(float speed, bool aiming) {
    if (aiming) return speed > 0.4f ? Gait::AimWalk : Gait::AimStand;
    return speed < 0.4f ? Gait::Stand : speed < 2.3f ? Gait::Walk : speed < 5.2f ? Gait::Run : Gait::Sprint;
}

// How far to each side of the middle: metres up and sideways, degrees.
struct Sway { float up = 0, side = 0, yaw = 0, pitch = 0, roll = 0; };
// Until P1 has shown it. Walking is what his log of 23 December says: the camera itself moves, up and to the side, and it
// hardly turns. The others follow from that.
inline constexpr std::array<Sway, 6> kUsual{{
    {0.003f, 0.003f, 0.02f, 0.02f, 0.02f}, {0.031f, 0.044f, 0.03f, 0.03f, 0.03f}, {0.040f, 0.050f, 0.05f, 0.05f, 0.06f},
    {0.050f, 0.055f, 0.08f, 0.09f, 0.14f}, {0.004f, 0.005f, 0.03f, 0.03f, 0.03f}, {0.018f, 0.026f, 0.04f, 0.04f, 0.05f}}};

class Learner {
public:
    static constexpr int kEnough = 60;
    // Where P1's camera is, seen from him, and which way it looks. `calm`: nobody turns it by hand, and nothing hits him.
    void sample(Gait how, Sway now, bool calm, float dt) {
        const std::array<float, 5> v{now.up, now.side, now.yaw, now.pitch, now.roll};
        if (!calm || how != how_ || !(dt > 0.001f) || dt > 0.12f) {
            how_ = how, since_ = 0.0f, slow_ = v;
            return;
        }
        since_ += dt;
        const float ease = 1.0f - std::exp(-dt / 0.35f);
        std::array<float, 5> off{};
        for (std::size_t i = 0; i < 5; ++i) {
            float gap = v[i] - slow_[i];
            if (i >= 2) gap = std::remainder(gap, 360.0f);
            slow_[i] += gap * ease;
            off[i] = gap * (1.0f - ease);
        }
        if (since_ < 0.8f) return; // It has to settle first.
        if (std::fabs(off[0]) > 0.12f || std::fabs(off[1]) > 0.12f || std::fabs(off[2]) > 1.5f || std::fabs(off[3]) > 1.5f || std::fabs(off[4]) > 1.5f) {
            since_ = 0.0f, slow_ = v; // Pushed by a wall, or it jumped.
            return;
        }
        auto& s = seen_[static_cast<std::size_t>(how)];
        ++s.count;
        for (std::size_t i = 0; i < 5; ++i) s.sum[i] += off[i] * off[i];
        if (s.count >= 4000) {
            s.count /= 2;
            for (auto& x : s.sum) x *= 0.5f;
        }
    }
    int count(Gait how) const { return seen_[static_cast<std::size_t>(how)].count; }
    Sway measured(Gait how) const {
        const auto& s = seen_[static_cast<std::size_t>(how)];
        const auto wide = [&](std::size_t i) { return s.count ? std::sqrt(2.0f * s.sum[i] / static_cast<float>(s.count)) : 0.0f; };
        return {wide(0), wide(1), wide(2), wide(3), wide(4)};
    }
    // What P2's gets.
    Sway of(Gait how) const {
        const Sway usual = kUsual[static_cast<std::size_t>(how)];
        if (count(how) < kEnough) return usual;
        const Sway is = measured(how);
        const auto within = [](float a, float b) { return std::clamp(a, b * 0.35f, b * 3.0f); };
        return {within(is.up, usual.up), within(is.side, usual.side), within(is.yaw, usual.yaw), within(is.pitch, usual.pitch), within(is.roll, usual.roll)};
    }
    std::string words() const {
        std::string out;
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto how = static_cast<Gait>(i);
            if (count(how) < 30) continue;
            const auto s = measured(how);
            char part[128];
            std::snprintf(part, sizeof(part), "%s%s (%d): %.0f mm up, %.0f sideways, %.2f deg turning, %.2f nodding, %.2f leaning", out.empty() ? "" : "; ", names[i], count(how), s.up * 1000.0f, s.side * 1000.0f, s.yaw, s.pitch, s.roll);
            out += part;
        }
        return out;
    }

private:
    struct Seen { int count = 0; std::array<float, 5> sum{}; };
    std::array<Seen, 6> seen_{};
    std::array<float, 5> slow_{};
    Gait how_ = Gait::Count;
    float since_ = 0.0f;
};

class Walker {
public:
    void add(coop_feel::Extra& to, const Sway& want, float speed, bool riding, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        const float ease = 1.0f - std::exp(-4.5f * dt);
        const Sway goal = riding ? Sway{} : want;
        now_.up += (goal.up - now_.up) * ease, now_.side += (goal.side - now_.side) * ease, now_.yaw += (goal.yaw - now_.yaw) * ease;
        now_.pitch += (goal.pitch - now_.pitch) * ease, now_.roll += (goal.roll - now_.roll) * ease;
        going_ += ((speed > 0.4f ? 1.0f : 0.0f) - going_) * ease;
        // Two steps make a stride: up and down with each step, to the side and back with a stride.
        stride_ = std::fmod(stride_ + dt * (0.6f + 0.175f * std::min(speed, 8.0f)) * 6.2831853f, 6.2831853f);
        slow_ = std::fmod(slow_ + dt, 1000.0f);
        const float step = std::sin(stride_ * 2.0f), side = std::sin(stride_ + 0.6f);
        // Standing it is breath and hands, slow and never quite the same.
        const auto idle = [&](float rate, float seed) { return 0.6f * std::sin(slow_ * rate + seed) + 0.4f * std::sin(slow_ * rate * 1.83f + seed * 2.1f); };
        const auto mix = [&](float moving, float still) { return moving * going_ + still * (1.0f - going_); };
        constexpr float degrees = 57.2957795f;
        to.up += now_.up * mix(step, idle(1.5f, 0.0f));
        to.side += now_.side * mix(side, idle(0.9f, 2.0f));
        to.yaw += now_.yaw / degrees * mix(0.8f * std::sin(stride_ + 1.9f) + 0.2f * idle(2.3f, 1.0f), idle(1.1f, 4.0f));
        to.pitch += now_.pitch / degrees * mix(0.8f * std::sin(stride_ * 2.0f + 1.1f) + 0.2f * idle(1.9f, 3.0f), idle(1.3f, 5.0f));
        to.roll += now_.roll / degrees * mix(side, idle(0.7f, 6.0f));
    }

private:
    Sway now_{};
    float stride_ = 0.0f, slow_ = 0.0f, going_ = 0.0f;
};

} // namespace coop_sway
