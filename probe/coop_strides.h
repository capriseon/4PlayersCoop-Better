#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

// Tells from a foot whether somebody's pose goes on in every frame. The game's own answer was "yes" for two days while
// his legs stuttered. No engine calls in here: those are in coop_walk.inl.
namespace coop_strides {

class Watch {
public:
    // The foot against the body, how fast he goes, and whose frame has just been drawn (0 is P1's, 1 is P2's).
    // `helped`: somebody moved him along by hand in that frame.
    void sample(float x, float y, float z, float speed, int whose, bool helped, float dt) {
        const float step = std::sqrt((x - x_) * (x - x_) + (y - y_) * (y - y_) + (z - z_) * (z - z_));
        x_ = x, y_ = y, z_ = z;
        if (!std::exchange(known_, true) || !(speed > 1.2f) || !std::isfinite(step) || step > 1.5f || !(dt > 0.001f)) return;
        auto& s = sides_[whose & 1];
        const bool still = step < 0.0004f;
        ++frames, stood += still;
        if (!helped) s.still += ((still ? 1.0f : 0.0f) - s.still) * 0.08f, s.count = std::min(s.count + 1, 1000);
        // How far the foot swings for each metre he covers. Twice as much with help means twice as fast: worse than before.
        auto& pace = helping_ ? with_ : without_;
        pace.way += step, pace.road += speed * dt;
    }
    // Whether the frame about to be drawn would leave him standing in his pose.
    bool stands(int whose) const { return sides_[whose & 1].count >= 15 && sides_[whose & 1].still > 0.4f; }
    void helping(bool on) { helping_ = on; }
    // Somebody whose foot does not swing at all, on a cart or a moving stair, says nothing about it.
    bool too_fast() const { return with_.road > 6.0f && without_.road > 6.0f && without_.way / without_.road > 0.25f && with_.way / with_.road > 1.6f * without_.way / without_.road; }
    float pace(bool helped) const { const auto& p = helped ? with_ : without_; return p.road > 0.5f ? p.way / p.road : 0.0f; }
    int frames = 0, stood = 0;

private:
    struct Side { float still = 0.0f; int count = 0; };
    struct Pace { float way = 0.0f, road = 0.0f; };
    std::array<Side, 2> sides_{};
    Pace with_, without_;
    float x_ = 0.0f, y_ = 0.0f, z_ = 0.0f;
    bool known_ = false, helping_ = false;
};

} // namespace coop_strides
