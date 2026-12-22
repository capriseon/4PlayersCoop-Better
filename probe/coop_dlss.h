#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

// Split screen and DLSS. DLSS builds each picture from the one before, which in split screen shows
// the other player's view. So each player gets a history of their own, and motion that is measured
// against their own previous picture. The graphics side is coop_split_dlss.inl.
namespace coop_dlss {

inline constexpr char setting[] = "split_dlss";

// The camera of a rendered frame, as the engine keeps it: rows right, up, back and position.
struct Camera {
    float rows[4][4];
    float nearPlane, farPlane, fovDegrees, aspect;
};

// Camera space has x to the right, y up and z behind.
struct Eye {
    double right[3], up[3], back[3], at[3];
    double sx, sy;   // Lens: 1 / tan of half the view, across and upwards.
    double a, b;     // Stored depth is b / distance - a: 1 at the near plane and 0 at the far one.

    static std::optional<Eye> from(const Camera& c) {
        Eye e{};
        double* rows[4]{e.right, e.up, e.back, e.at};
        for (int r = 0; r < 4; ++r) {
            for (int i = 0; i < 3; ++i) {
                if (!std::isfinite(c.rows[r][i])) return {};
                rows[r][i] = c.rows[r][i];
            }
        }
        const auto dot = [](const double* p, const double* q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
        for (int r = 0; r < 3; ++r) {
            if (std::fabs(dot(rows[r], rows[r]) - 1.0) > 0.02 || std::fabs(dot(rows[r], rows[(r + 1) % 3])) > 0.02) return {};
        }
        const double least = std::min(c.nearPlane, c.farPlane), most = std::max(c.nearPlane, c.farPlane);
        const double half = c.fovDegrees * 0.5 / 57.29577951308232;
        if (!(least > 0.0) || !(most > least) || !std::isfinite(most) || !(half > 0.01 && half < 1.5) ||
            !(c.aspect > 0.1f && c.aspect < 10.0f)) return {};
        e.sy = 1.0 / std::tan(half);
        e.sx = e.sy / c.aspect;
        e.a = least / (most - least);
        e.b = least * most / (most - least);
        return e;
    }

    double distance_to(const Eye& o) const {
        return std::sqrt((at[0] - o.at[0]) * (at[0] - o.at[0]) + (at[1] - o.at[1]) * (at[1] - o.at[1]) +
                         (at[2] - o.at[2]) * (at[2] - o.at[2]));
    }
    double facing(const Eye& o) const { return back[0] * o.back[0] + back[1] * o.back[1] + back[2] * o.back[2]; }
};

using Rows = std::array<std::array<float, 4>, 3>;

// Takes a point in one camera's space to another's.
inline Rows carry(const Eye& from, const Eye& to) {
    const double* source[3]{from.right, from.up, from.back};
    const double* target[3]{to.right, to.up, to.back};
    Rows out{};
    for (int r = 0; r < 3; ++r) {
        double shift = 0.0;
        for (int c = 0; c < 3; ++c) {
            double turn = 0.0;
            for (int i = 0; i < 3; ++i) turn += source[c][i] * target[r][i];
            out[r][c] = static_cast<float>(turn);
            shift += (from.at[c] - to.at[c]) * target[r][c];
        }
        out[r][3] = static_cast<float>(shift);
    }
    return out;
}

// What the motion shader gets, in this order.
struct Constants {
    Rows sameFromNow, otherFromNow, sameFromOther;
    float now[4];    // sx, sy, a, b
    float before[4]; // sx, sy of this player's last picture, then of the frame just before.
    float size[2], scale[2];
    float steps;     // How many frames back this player's last picture is.
    float unused[3];
};
static_assert(sizeof(Constants) == 52 * 4);

inline Constants constants(const Eye& now, const Eye& same, const Eye& other, float width, float height,
                           float scaleX, float scaleY, int steps) {
    Constants c{};
    c.sameFromNow = carry(now, same);
    c.otherFromNow = carry(now, other);
    c.sameFromOther = carry(other, same);
    const auto f = [](double v) { return static_cast<float>(v); };
    c.now[0] = f(now.sx), c.now[1] = f(now.sy), c.now[2] = f(now.a), c.now[3] = f(now.b);
    c.before[0] = f(same.sx), c.before[1] = f(same.sy), c.before[2] = f(other.sx), c.before[3] = f(other.sy);
    c.size[0] = width, c.size[1] = height;
    c.scale[0] = scaleX, c.scale[1] = scaleY;
    c.steps = static_cast<float>(steps);
    return c;
}

// Which player's camera a frame was drawn with.
class Views {
public:
    void add(const Eye& p2) { recent_[count_++ % recent_.size()] = p2; }
    void clear() { count_ = 0; }
    bool any() const { return count_ != 0; }
    bool is_p2(const Eye& frame) const {
        const auto held = std::min(count_, recent_.size());
        return std::any_of(recent_.begin(), recent_.begin() + static_cast<std::ptrdiff_t>(held), [&](const Eye& p2) {
            return frame.distance_to(p2) < 0.05 && frame.facing(p2) > 0.9999;
        });
    }

private:
    std::array<Eye, 8> recent_{};
    std::size_t count_ = 0;
};

// Follows both players' pictures from frame to frame.
class History {
public:
    struct Step {
        bool reset = true;   // Nothing to build on: a new view, a cut or a pause.
        Eye same{}, other{};
        int steps = 1;
    };
    void clear() { *this = {}; }

    Step advance(int player, const Eye& now) {
        ++frame_;
        Step out;
        auto& mine = last_[player];
        const auto age = frame_ - mine.frame;
        if (mine.frame && last_frame_ && age <= 6 && now.distance_to(mine.eye) < 6.0 && now.facing(mine.eye) > 0.2) {
            out = {false, mine.eye, *last_frame_, static_cast<int>(age)};
        }
        mine = {now, frame_};
        last_frame_ = now;
        return out;
    }

private:
    struct Seen {
        Eye eye{};
        std::uint64_t frame = 0;
    };
    std::array<Seen, 2> last_{};
    std::optional<Eye> last_frame_;
    std::uint64_t frame_ = 0;
};

} // namespace coop_dlss
