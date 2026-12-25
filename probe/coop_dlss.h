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
    float cut;       // The engine took the change of view for a cut, so its motion may be without the camera.
    float unused[2];
};
static_assert(sizeof(Constants) == 52 * 4);

inline Constants constants(const Eye& now, const Eye& same, const Eye& other, float width, float height,
                           float scaleX, float scaleY, float steps, bool cut = false) {
    Constants c{};
    c.sameFromNow = carry(now, same);
    c.otherFromNow = carry(now, other);
    c.sameFromOther = carry(other, same);
    const auto f = [](double v) { return static_cast<float>(v); };
    c.now[0] = f(now.sx), c.now[1] = f(now.sy), c.now[2] = f(now.a), c.now[3] = f(now.b);
    c.before[0] = f(same.sx), c.before[1] = f(same.sy), c.before[2] = f(other.sx), c.before[3] = f(other.sy);
    c.size[0] = width, c.size[1] = height;
    c.scale[0] = scaleX, c.scale[1] = scaleY;
    c.steps = steps;
    c.cut = cut ? 1.0f : 0.0f;
    return c;
}

// Both players' cameras in every frame that was built, also in the frames that drew the other one. That is what the
// frames in between are made from: where a player's camera is by now, although his last picture is one frame old.
class Cameras {
public:
    // `own`: the game was given the same player's last camera to measure from, instead of the other's.
    void add(std::uint64_t frame, const Eye& p1, const Eye& p2, bool own = false) { recent_[frame % recent_.size()] = {frame, {p1, p2}, own}; }
    bool own(std::uint64_t frame) const {
        const auto& f = recent_[frame % recent_.size()];
        return f.frame == frame && f.own;
    }
    void clear() { *this = {}; }
    const Eye* at(std::uint64_t frame, int player) const {
        const auto& f = recent_[frame % recent_.size()];
        return f.frame && f.frame == frame ? &f.eyes[player] : nullptr;
    }
    // Where a player looked from at the time of the other one's frame, going by his own frames before and after it. What
    // the game says about P1 during P2's frames is not to be used: his camera is a little off then (11 lines, in the clip
    // of 22 December), and his half jumped by that much. Nothing when his own last frame is not known.
    std::optional<Eye> passing(std::uint64_t frame, int player, bool* guessed = nullptr) const {
        const Eye* before = frame ? at(frame - 1, player) : nullptr;
        if (static_cast<int>(frame & 1) == player) before = at(frame, player);
        if (!before || static_cast<int>(frame & 1) == player) return before ? std::optional<Eye>(*before) : std::nullopt;
        const auto near_enough = [](const Eye& a, const Eye& b) { return a.distance_to(b) < 3.0 && a.facing(b) > 0.8 && a.sy > 0.0 && b.sy > 0.0; };
        if (const Eye* after = at(frame + 1, player)) return near_enough(*before, *after) ? blend(*before, *after, 0.5) : *before;
        if (guessed) *guessed = true;
        const Eye* earlier = frame > 3 ? at(frame - 3, player) : nullptr;
        return earlier && near_enough(*earlier, *before) ? blend(*earlier, *before, 1.5) : *before;
    }
    // `part` 0 is `a`, 1 is `b`, and more goes on the same way.
    static Eye blend(const Eye& a, const Eye& b, double part) {
        Eye e = b;
        const auto mix = [&](double p, double q) { return p + (q - p) * part; };
        for (int i = 0; i < 3; ++i) e.at[i] = mix(a.at[i], b.at[i]), e.right[i] = mix(a.right[i], b.right[i]), e.up[i] = mix(a.up[i], b.up[i]);
        e.sx = mix(a.sx, b.sx), e.sy = mix(a.sy, b.sy);
        const auto unit = [](double* v) {
            const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            for (int i = 0; i < 3; ++i) v[i] /= n > 1e-9 ? n : 1.0;
        };
        unit(e.right);
        const double lean = e.up[0] * e.right[0] + e.up[1] * e.right[1] + e.up[2] * e.right[2];
        for (int i = 0; i < 3; ++i) e.up[i] -= lean * e.right[i];
        unit(e.up);
        for (int i = 0; i < 3; ++i) e.back[i] = e.right[(i + 1) % 3] * e.up[(i + 2) % 3] - e.right[(i + 2) % 3] * e.up[(i + 1) % 3];
        return e;
    }
    // The frame that was drawn with this camera. A camera that stands still fits several: the one that is due wins.
    std::optional<std::uint64_t> find(int player, const Eye& drawn) {
        const auto fits = [&](const Frame& f) {
            return f.frame && static_cast<int>(f.frame & 1) == player && drawn.distance_to(f.eyes[player]) < 0.03 && drawn.facing(f.eyes[player]) > 0.99999;
        };
        const auto due = last_ + 1;
        const Frame* best = nullptr;
        for (const auto& f : recent_) {
            if (!fits(f)) continue;
            const auto off = [&](const Frame& x) { return x.frame > due ? x.frame - due : due - x.frame; };
            if (!best || off(f) < off(*best)) best = &f;
        }
        if (!best) return {};
        inOrder_ = best->frame == due ? inOrder_ + 1 : 0;
        return last_ = best->frame;
    }
    int in_order() const { return inOrder_; }

private:
    struct Frame {
        std::uint64_t frame = 0;
        std::array<Eye, 2> eyes{};
        bool own = false;
    };
    std::array<Frame, 16> recent_{};
    std::uint64_t last_ = 0;
    int inOrder_ = 0;
};

// How a player's last picture gets to the camera he has now.
struct Onward {
    Rows carry{};
    float lens[4]{};     // sx, sy of the picture, then of now.
    float used[2]{};     // The part of the kept motion that is in use, in pixels.
    float frames = 0.0f; // How many frames things have moved on since. 0: leave the picture alone.
};
// `drawn` is the camera the picture was really drawn with. `from` and `to` are what was noted for that frame and for the
// one to show, so whatever the engine does to a camera on the way cancels out.
inline std::optional<Onward> onward(const Eye& drawn, const Eye& from, const Eye& to, int frames) {
    if (frames < 1 || frames > 4 || from.distance_to(to) > 3.0 || from.facing(to) < 0.75 || !(from.sy > 0.0) || !(to.sy > 0.0)) return {};
    const double zoom = to.sy / from.sy;
    if (!(zoom > 0.7 && zoom < 1.4)) return {};
    Onward out;
    out.carry = carry(from, to);
    out.lens[0] = static_cast<float>(drawn.sx), out.lens[1] = static_cast<float>(drawn.sy);
    out.lens[2] = static_cast<float>(drawn.sx * zoom), out.lens[3] = static_cast<float>(drawn.sy * zoom);
    out.frames = static_cast<float>(frames);
    return out;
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

// The engine shows its frame's camera in more than one place, and not every place is right at the
// moment DLSS runs. The players take turns, so only a place where the players take turns as well is
// believed.
class Teller {
public:
    static constexpr std::size_t kSources = 3; // In order of trust.
    static constexpr int kWindow = 24;
    using Seen = std::array<std::optional<bool>, kSources>; // Shows P2. Nothing when it could not be read.

    // The source to go by for this frame.
    std::optional<std::size_t> choose(const Seen& seen) {
        for (std::size_t i = 0; i < kSources; ++i) {
            auto& r = record_[i];
            if (!seen[i]) {
                r = {};
                continue;
            }
            if (r.any) {
                r.turns = (r.turns << 1) | (r.last != *seen[i] ? 1u : 0u);
                r.count = std::min(r.count + 1, kWindow);
            }
            r.any = true;
            r.last = *seen[i];
        }
        for (std::size_t i = 0; i < kSources; ++i)
            if (seen[i] && believable(i)) return i;
        return {};
    }
    void clear() { *this = {}; }

private:
    struct Record {
        std::uint32_t turns = 0;
        int count = 0;
        bool any = false, last = false;
    };
    bool believable(std::size_t i) const {
        const auto& r = record_[i];
        if (r.count < 4) return true; // Too early to tell.
        int changes = 0;
        for (int n = 0; n < r.count; ++n) changes += r.turns >> n & 1;
        return changes * 4 >= r.count * 3; // A dropped frame now and then is fine.
    }
    std::array<Record, kSources> record_{};
};

// The camera Ray Reconstruction is told, as row vectors times a matrix.
inline std::optional<Eye> eye_of(const float (&view)[4][4], const float (&clip)[4][4], const Eye& depth) {
    Eye e = depth; // The planes are the same for both players.
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            if (!std::isfinite(view[r][c])) return {};
    for (int i = 0; i < 3; ++i) {
        e.right[i] = view[i][0];
        e.up[i] = view[i][1];
    }
    const auto dot = [](const double* p, const double* q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
    if (std::fabs(dot(e.right, e.right) - 1.0) > 0.02 || std::fabs(dot(e.up, e.up) - 1.0) > 0.02 ||
        std::fabs(dot(e.right, e.up)) > 0.02) return {};
    for (int i = 0; i < 3; ++i) e.back[i] = e.right[(i + 1) % 3] * e.up[(i + 2) % 3] - e.right[(i + 2) % 3] * e.up[(i + 1) % 3];
    const double facing = view[0][2] * e.back[0] + view[1][2] * e.back[1] + view[2][2] * e.back[2]; // Its third axis may point ahead.
    for (int i = 0; i < 3; ++i)
        e.at[i] = -(view[3][0] * e.right[i] + view[3][1] * e.up[i] + view[3][2] * (facing < 0.0 ? -1.0 : 1.0) * e.back[i]);
    if (std::isfinite(clip[0][0]) && std::isfinite(clip[1][1]) && clip[0][0] > 0.05f && clip[1][1] > 0.05f) {
        e.sx = clip[0][0];
        e.sy = clip[1][1];
    }
    return e;
}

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

// How long the last frames were. The two players' frames take turns and are not equally long, and what moves by itself
// goes further in a long one: taken for equal, a car jumps forwards and back in both halves, by a third of a metre at
// 100 km/h. In here everything is counted in the length of the frame it was measured in.
class Spans {
public:
    void note(std::uint64_t frame, float seconds) { at_[frame % at_.size()] = {frame, seconds}; }
    // The time from after `from` until the end of `to`, in lengths of the frame `unit`. Just the number of frames when it is not known.
    float between(std::uint64_t from, std::uint64_t to, std::uint64_t unit) const {
        const float plain = static_cast<float>(to - from), one = of(unit);
        if (to <= from || to - from > 8 || !(one > 0.0f)) return plain;
        float sum = 0.0f;
        for (auto f = from + 1; f <= to; ++f) {
            const float s = of(f);
            if (!(s > 0.0f)) return plain;
            sum += s;
        }
        return std::clamp(sum / one, plain * 0.4f, plain * 2.5f);
    }
    float seconds(std::uint64_t frame) const { return of(frame); } // 0 when it is not known.

private:
    float of(std::uint64_t frame) const {
        const auto& s = at_[frame % at_.size()];
        return s.frame == frame && s.seconds > 0.002f && s.seconds < 0.15f ? s.seconds : 0.0f;
    }
    struct Span { std::uint64_t frame = 0; float seconds = 0.0f; };
    std::array<Span, 32> at_{};
};

} // namespace coop_dlss
