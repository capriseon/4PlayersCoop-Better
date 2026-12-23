#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// Keeps the camera still behind a vehicle. No engine calls in here.
namespace coop_ride {

struct Vec { float x = 0.0f, y = 0.0f, z = 0.0f; };

// Where the vehicle will be when the picture is drawn. Scripts run before everything moves, so it is one step further,
// and that step is as long as this frame is. The last step was as long as the last frame: the two players' frames take
// turns and are not equally long, so a speed worked out from the last step and this frame's length swings to and fro, and
// the camera with it. The engine knows the speed itself. Which frame a step belongs to is measured while driving.
class Steps {
public:
    void sample(Vec at, Vec velocity, float dt, bool same) {
        const bool good = same && known_ && dt > 0.002f && dt < 0.2f && last_ > 0.002f;
        if (good) {
            const float dx = at.x - at_.x, dy = at.y - at_.y, vx = (velocity.x + velocity_.x) * 0.5f, vy = (velocity.y + velocity_.y) * 0.5f;
            const float speed = std::hypot(vx, vy), moved = std::hypot(dx, dy);
            if (speed > 8.0f && moved < speed * 0.4f + 1.0f && std::fabs(dt - last_) > 0.0015f) {
                const float along = (dx * vx + dy * vy) / speed;
                before_ += std::fabs(along - speed * last_), within_ += std::fabs(along - speed * dt);
                if (++count_ >= 4000) before_ *= 0.5f, within_ *= 0.5f, count_ /= 2;
            }
        }
        known_ = same && std::isfinite(at.x + at.y + at.z + velocity.x + velocity.y + velocity.z);
        at_ = at, velocity_ = velocity, last_ = dt;
    }
    // The step still to come before the picture is drawn, in frames: one, unless the vehicle has already made it.
    float ahead() const { return count_ >= 60 && within_ < before_ * 0.5f ? 0.0f : 1.0f; }
    int count() const { return count_; }
    float before() const { return count_ ? before_ / static_cast<float>(count_) : 0.0f; }
    float within() const { return count_ ? within_ / static_cast<float>(count_) : 0.0f; }

private:
    Vec at_{}, velocity_{};
    float last_ = 0.0f, before_ = 0.0f, within_ = 0.0f;
    int count_ = 0;
    bool known_ = false;
};

// Whoever sits in it is moved along after it, and bounces. The camera follows the vehicle, from about where he sits.
class Seat {
public:
    Vec update(Vec him, Vec vehicle, float dt, bool same) {
        const Vec now{him.x - vehicle.x, him.y - vehicle.y, him.z - vehicle.z};
        if (!same || !known_) off_ = now, known_ = true, shake_ = 0.0f;
        const float ease = 1.0f - std::exp(-5.0f * std::clamp(dt, 0.0f, 0.1f));
        const float away = std::hypot(now.x - off_.x, now.y - off_.y);
        shake_ += (away - shake_) * 0.05f, most_ = std::max(most_ * 0.999f, away);
        off_.x += (now.x - off_.x) * ease, off_.y += (now.y - off_.y) * ease, off_.z += (now.z - off_.z) * ease;
        return {vehicle.x + off_.x, vehicle.y + off_.y, vehicle.z + off_.z};
    }
    void leave() { known_ = false; }
    float shake() const { return shake_; }
    float most() const { return most_; }

private:
    Vec off_{};
    float shake_ = 0.0f, most_ = 0.0f;
    bool known_ = false;
};

// How far back the camera may go. On foot a wall counts at once. In a moving vehicle a post, a sign or the top of a hill
// is gone again before anybody minds: only what stays in the way brings the camera closer, and not with a jerk.
class Room {
public:
    static constexpr float kMinds = 0.12f;
    float update(float wanted, float free, bool moving, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        const float most = free >= 1.0f ? wanted : std::clamp((wanted + 0.25f) * free - 0.25f, 0.35f, wanted);
        if (!moving) return blocked_ = 0.0f, quiet_ = false, now_ = most;
        if (!quiet_) quiet_ = true, now_ = std::min(now_ > 0.0f ? now_ : wanted, wanted);
        if (free < 1.0f) {
            if (blocked_ <= 0.0f) ++times_;
            blocked_ += dt;
        } else blocked_ = 0.0f;
        if (blocked_ >= kMinds) ++held_;
        const float goal = blocked_ >= kMinds ? most : wanted;
        now_ += (goal - now_) * (1.0f - std::exp(-(goal < now_ ? 12.0f : 3.0f) * dt));
        return now_;
    }
    int times() const { return times_; }
    int held() const { return held_; }

private:
    float blocked_ = 0.0f, now_ = 0.0f;
    bool quiet_ = false;
    int times_ = 0, held_ = 0;
};

} // namespace coop_ride
