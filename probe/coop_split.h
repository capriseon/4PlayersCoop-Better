#pragma once

#include "coop_movers.h"
#include "coop_far.h"
#include "coop_lens.h"
#include "coop_screens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop_feel.h"
#include "coop_ride.h"
#include "coop_scene.h"

struct shvi_api;

// Experimental split screen. The game draws one view per frame, so P1's and P2's views take
// turns and the finished frames are put side by side as they are presented.
namespace coop_split {

enum class Mode { Off, Apart, Always };
inline constexpr char mode_setting[] = "split_screen";
inline constexpr std::array<const char*, 3> mode_labels{"Off", "When apart", "Always"};
inline constexpr std::array<const char*, 3> mode_keys{"off", "apart", "always"};

enum class Layout { Sides, Stacked, Whole };
inline constexpr char layout_setting[] = "split_layout";
inline constexpr std::array<const char*, 3> layout_labels{"Left and right", "Top and bottom", "Whole picture"};
inline constexpr std::array<const char*, 3> layout_keys{"sides", "stacked", "whole"};

inline constexpr char map_setting[] = "split_minimap";
inline constexpr char aim_setting[] = "split_auto_aim";
inline constexpr char car_setting[] = "split_same_car";
inline constexpr char hud_setting[] = "split_clean_hud";
inline constexpr char warp_setting[] = "stop_frame_warp";
inline constexpr char mouse_setting[] = "split_mouse_speed";
inline constexpr std::array<int, 6> mouse_speeds{50, 75, 100, 125, 150, 200}; // Percent.

template <typename E, std::size_t N>
E parse(std::string_view value, const std::array<const char*, N>& keys, E fallback) {
    for (std::size_t i = 0; i < N; ++i)
        if (value == keys[i]) return static_cast<E>(i);
    return fallback;
}
inline Mode parse_mode(std::string_view value) { return parse(value, mode_keys, Mode::Off); }
inline Layout parse_layout(std::string_view value) { return parse(value, layout_keys, Layout::Sides); }
template <typename E>
E next(E value) { return static_cast<E>((static_cast<unsigned>(value) + 1) % 3); }
inline int next_speed(int percent) {
    for (const int speed : mouse_speeds)
        if (speed > percent) return speed;
    return mouse_speeds.front();
}
inline int parse_speed(std::string_view value) {
    int out = 0;
    for (const char c : value) {
        if (c < '0' || c > '9' || out > 1000) return 100;
        out = out * 10 + (c - '0');
    }
    return out ? std::clamp(out, 10, 400) : 100;
}

// Fractions of the window or of a rendered frame.
struct Rect {
    float x, y, w, h;
};
struct Pane {
    Rect screen; // Where it goes in the window.
    Rect source; // The part of the frame it shows.

    float scale() const { return screen.w / source.w; }
    float map_x(float x) const { return screen.x + (x - source.x) * scale(); }
    float map_y(float y) const { return screen.y + (y - source.y) * scale(); }
};

// Eye 0 is P1, eye 1 is P2. Every pane keeps the picture's shape: nothing is stretched.
inline Pane pane(Layout layout, int eye) {
    const float half = eye ? 0.5f : 0.0f;
    switch (layout) {
        case Layout::Stacked: return {{0.0f, half, 1.0f, 0.5f}, {0.0f, 0.25f, 1.0f, 0.5f}};
        case Layout::Whole: return {{half, 0.25f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f, 1.0f}};
        default: return {{half, 0.0f, 0.5f, 1.0f}, {0.25f, 0.0f, 0.5f, 1.0f}};
    }
}

// How far split screen has opened after this many seconds, from 0 to 1. Fast first, then settling.
inline float slide(float seconds) {
    const float t = std::clamp(seconds / 0.45f, 0.0f, 1.0f);
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

// On the way in, P1's picture shrinks from the whole window and P2's comes in beside it.
inline Pane opening(Layout layout, int eye, float opened) {
    Pane out = pane(layout, eye);
    if (opened >= 1.0f) return out;
    const float left = 1.0f - opened;
    if (eye == 0) {
        const auto mix = [left](float& to, float from) { to += (from - to) * left; };
        mix(out.screen.x, 0.0f), mix(out.screen.y, 0.0f), mix(out.screen.w, 1.0f), mix(out.screen.h, 1.0f);
        mix(out.source.x, 0.0f), mix(out.source.y, 0.0f), mix(out.source.w, 1.0f), mix(out.source.h, 1.0f);
    } else if (layout == Layout::Stacked) {
        out.screen.y += left * 0.5f;
    } else {
        out.screen.x += left * 0.5f;
    }
    return out;
}

// The whole frame, made to fit in the player's place. For moments when the game's own UI fills the screen.
inline Pane whole_in(const Pane& place) {
    const float scale = std::min(place.screen.w, place.screen.h);
    return {{place.screen.x + (place.screen.w - scale) * 0.5f, place.screen.y + (place.screen.h - scale) * 0.5f, scale, scale},
            {0.0f, 0.0f, 1.0f, 1.0f}};
}

// Between the two, so the picture glides instead of jumping. 0 is the usual one, 1 the whole frame.
inline Pane towards_whole(const Pane& usual, float part) {
    if (!(part > 0.0f)) return usual;
    const Pane all = whole_in(usual);
    if (part >= 1.0f) return all;
    const float t = part * part * (3.0f - 2.0f * part);
    // One size for both directions, so nothing is stretched on the way.
    const float size = usual.scale() + (all.scale() - usual.scale()) * t;
    const float w = std::min(usual.screen.w, size), h = std::min(usual.screen.h, size);
    return {{usual.screen.x + (usual.screen.w - w) * 0.5f, usual.screen.y + (usual.screen.h - h) * 0.5f, w, h},
            {0.5f - w / size * 0.5f, 0.5f - h / size * 0.5f, w / size, h / size}};
}

// The minimap in the bottom-left corner of P1's frame, which the crop would cut away. Only the map itself.
inline std::optional<Pane> map_inset(Layout layout) {
    if (layout == Layout::Whole) return {};
    const Rect corner{0.0165f, 0.814f, 0.1575f, 0.170f};
    const float scale = layout == Layout::Stacked ? 0.75f : 1.0f;
    const Rect home = pane(layout, 0).screen;
    const float gap = 0.012f; // From the edges, in window heights.
    return Pane{{home.x + gap * 0.5625f, home.y + home.h - corner.h * scale - gap, corner.w * scale, corner.h * scale}, corner};
}

// Cropped panes lose width or height. Widen the lens a little to give some of it back.
inline float widening(Layout layout) { return layout == Layout::Sides ? 1.22f : 1.0f; }
inline constexpr float kDegrees = 57.2957795f;
inline float widen(float fovDegrees, float factor) {
    if (!(factor > 1.0f) || !std::isfinite(fovDegrees)) return fovDegrees;
    return std::min(2.0f * std::atan(std::tan(fovDegrees * 0.5f / kDegrees) * factor) * kDegrees, 88.0f);
}

struct Point3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// A camera, and the projection that goes with it.
struct View {
    Point3 position{}, right{1.0f, 0.0f, 0.0f}, forward{0.0f, 1.0f, 0.0f}, up{0.0f, 0.0f, 1.0f};
    float fov = 55.0f; // Vertical, in degrees.
    float aspect = 16.0f / 9.0f;

    static View from_angles(Point3 position, float yaw, float pitch, float fov, float aspect) {
        View out;
        const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw);
        out.position = position;
        out.right = {cy, sy, 0.0f};
        out.forward = {-sy * cp, cy * cp, sp};
        out.up = {sy * sp, -cy * sp, cp};
        out.fov = fov;
        out.aspect = aspect;
        return out;
    }

    // Leans the head to the right.
    void roll(float by) {
        if (by == 0.0f || !std::isfinite(by)) return;
        const float c = std::cos(by), s = std::sin(by);
        const Point3 r = right, u = up;
        right = {r.x * c - u.x * s, r.y * c - u.y * s, r.z * c - u.z * s};
        up = {u.x * c + r.x * s, u.y * c + r.y * s, u.z * c + r.z * s};
    }

    // Frame fractions of a world point in front of the camera. It may lie outside 0..1.
    bool project(Point3 at, float& x, float& y) const {
        const float dx = at.x - position.x, dy = at.y - position.y, dz = at.z - position.z;
        const float depth = dx * forward.x + dy * forward.y + dz * forward.z;
        if (!(depth > 0.05f)) return false;
        const float reach = depth * std::tan(fov * 0.5f / kDegrees);
        x = 0.5f + 0.5f * (dx * right.x + dy * right.y + dz * right.z) / (reach * aspect);
        y = 0.5f - 0.5f * (dx * up.x + dy * up.y + dz * up.z) / reach;
        return std::isfinite(x) && std::isfinite(y);
    }

    Point3 along(float distance) const {
        return {position.x + forward.x * distance, position.y + forward.y * distance, position.z + forward.z * distance};
    }
};

// P2's own third-person camera, turned with the mouse.
struct FollowCamera {
    static constexpr float kRadiansPerPixel = 0.0022f;
    static constexpr float kAimFov = 43.5f; // P1's own, measured next to each other.
    static constexpr float kMinPitch = -1.15f, kMaxPitch = 0.95f;

    float yaw = 0.0f, pitch = -0.12f;
    float distance = 0.0f, shoulder = 0.45f, fov = 55.0f, lift = 0.62f;
    float kickStays = 0.0f; // What of the shots is not taken back.
    static constexpr float kKick = 10.0f; // P1's camera is furthest up a tenth of a second after the shot, not at once.
    coop_feel::Spring kickUp, kickSide;
    // The lens, how far back, which side and how high. All of them springs with the same pull, so that going in to aim
    // starts softly and is one movement.
    coop_feel::Spring zoom, back, across, up;
    coop_feel::Extra extra;  // Flinching, shaking, recoil. Comes and goes on top of where he looks.
    bool sprinting = false;
    float speed = 0.0f; // Of the vehicle, in metres per second. Going fast widens the view.
    float idle = 0.0f; // Seconds since the mouse last moved.
    float slower = 1.0f; // The mouse, while aiming.
    float aimFov = kAimFov, aimDistance = 1.97f; // By weapon: a sniper rifle looks closer.
    float side = 1.0f;     // Which shoulder. -1 is the left one.
    float drop = 0.0f;     // Lower while crouching.
    float close = 0.0f;    // From 0 to 1 while he has somebody picked out with empty hands: nearer, with both in the picture.
    float normal = 55.0f;  // The lens when nothing special goes on.
    bool behind = false;   // Looks back while driving.
    // The vehicle: its length and height, and how far its roof is above whoever sits in it. An ordinary car.
    static constexpr float kCarLength = 4.6f, kCarHeight = 1.45f, kCarRoof = 0.75f;
    float length = kCarLength, height = kCarHeight, roof = kCarRoof;
    coop_ride::Room room; // How far back a wall lets it go.
    Point3 anchor{};
    bool placed = false;

    void start(float heading) {
        *this = {};
        yaw = heading;
    }

    void look(float pixelsX, float pixelsY, float speed, bool aiming, float dt) {
        idle = pixelsX != 0.0f || pixelsY != 0.0f ? 0.0f : idle + dt;
        // Closer views turn slower, so the crosshair feels the same on the screen.
        const float closer = std::tan(aimFov * 0.5f / kDegrees) / std::tan(kAimFov * 0.5f / kDegrees);
        slower += ((aiming ? 0.6f * std::min(closer, 1.0f) : 1.0f) - slower) * (1.0f - std::exp(-12.0f * std::clamp(dt, 0.0f, 0.1f))); // Along with the zoom.
        const float step = kRadiansPerPixel * speed * slower;
        yaw = std::remainder(yaw - pixelsX * step, 6.28318531f);
        pitch = std::clamp(pitch - pixelsY * step, kMinPitch, kMaxPitch);
    }

    // A shot pushes the view up and a little to the side. It comes most of the way back by itself.
    void kick(float degrees, float sideways) {
        kickUp.push(degrees * 0.85f * kKick * 2.7183f / kDegrees); // As far up as asked for.
        kickSide.push(sideways * kKick * 2.7183f / kDegrees);
        kickStays += degrees * 0.12f / kDegrees;
    }

    // While driving, swing back behind the vehicle once the mouse rests. It takes hold gently, holds on firmer the faster
    // the car is, and looks into a corner a little: a view that only ever catches up shows the road too late.
    // `turning` is how fast the car turns, in radians per second, left positive.
    static constexpr float kRest = 0.6f, kTakesHold = 0.7f, kIntoCorner = 0.24f, kMostInto = 0.30f;
    float turningSoft = 0.0f;
    void trail(float heading, bool moving, float dt, float turning = 0.0f) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        turningSoft += ((std::isfinite(turning) && std::fabs(turning) < 6.0f ? turning : 0.0f) - turningSoft) * (1.0f - std::exp(-5.0f * dt));
        if (!moving || idle < kRest) return;
        const float hold = std::clamp((idle - kRest) / kTakesHold, 0.0f, 1.0f), fast = std::clamp((speed - 4.0f) / 22.0f, 0.0f, 1.0f);
        const float ease = 1.0f - std::exp(-(2.2f + 2.6f * fast) * hold * hold * (3.0f - 2.0f * hold) * dt);
        const float want = heading + std::clamp(turningSoft * kIntoCorner * fast, -kMostInto, kMostInto);
        yaw = std::remainder(yaw + std::remainder(want - yaw, 6.28318531f) * ease, 6.28318531f);
        pitch += (-0.14f - pitch) * ease;
    }

    // `blocked(from, to)` gives the free fraction of a line, 1 when nothing is in the way.
    template <typename Blocked>
    View place(Point3 at, bool vehicle, bool aiming, float dt, float widening, float aspect, const Blocked& blocked) {
        // A truck needs more room than a car, or its roof is all there is to see.
        const float bigger = std::clamp((length - kCarLength) * 0.7f + (height - kCarHeight) * 1.8f, -1.6f, 7.0f);
        const float over = std::clamp(roof, 0.45f, 2.6f) - kCarRoof;
        const float wantDistance = vehicle ? (aiming ? 5.0f : 7.2f) + bigger : aiming ? aimDistance : 2.8f - 0.45f * close;
        const float wantShoulder = (vehicle ? (aiming ? 0.8f : 0.0f) : aiming ? 0.49f : 0.46f + 0.10f * close) * side;
        const float rush = vehicle && std::isfinite(speed) ? std::clamp((speed - 10.0f) * 0.4f, 0.0f, 14.0f) : 0.0f;
        const float wantFov = aiming ? (vehicle ? 50.0f : aimFov) : normal + rush + (sprinting && !vehicle ? 5.0f : 0.0f) - (vehicle ? 0.0f : 7.0f * close);
        const float pull = aiming ? (vehicle ? 10.0f : 11.0f) : close > 0.0f ? 6.0f : 8.2f; // As P1's does, going in and coming out.
        const float wantLift = vehicle ? (aiming ? 1.5f : 1.15f) + over : (aiming ? 0.52f : 0.62f) - drop; // Over the roof to aim.
        lift = placed ? up.step(wantLift, 11.0f, 1.0f, dt) : (up = {wantLift, 0.0f}).at;
        const Point3 target{at.x, at.y, at.z + lift};
        const float jump = std::hypot(target.x - anchor.x, target.y - anchor.y);
        if (!placed || jump > 12.0f) {
            anchor = target;
            distance = wantDistance;
            shoulder = wantShoulder;
            fov = wantFov;
            zoom = {wantFov, 0.0f}, back = {wantDistance, 0.0f}, across = {wantShoulder, 0.0f}, up = {wantLift, 0.0f};
            placed = true;
        }
        // Follow exactly along the ground. Only steps and kerbs are smoothed.
        anchor.x = target.x;
        anchor.y = target.y;
        anchor.z += (target.z - anchor.z) * (1.0f - std::exp(-16.0f * dt));
        shoulder = across.step(wantShoulder, pull, 1.0f, dt);
        fov = std::clamp(zoom.step(wantFov, pull, 1.0f, dt), 10.0f, 110.0f);
        const float reach = std::max(back.step(wantDistance, pull, 1.0f, dt), 0.35f);

        const float recover = 1.0f - std::exp(-11.0f * dt);
        pitch = std::clamp(pitch + kickStays * recover, kMinPitch, kMaxPitch); // Hold it down yourself.
        kickStays -= kickStays * recover;
        const float upwards = kickUp.step(0.0f, kKick, 1.0f, dt), sidewards = kickSide.step(0.0f, kKick, 1.0f, dt);
        View view = View::from_angles(anchor, yaw + sidewards + extra.yaw + (behind && vehicle && !aiming ? 3.14159265f : 0.0f), std::clamp(pitch + upwards + extra.pitch, kMinPitch, kMaxPitch),
                                      widen(std::clamp(fov + extra.lens, 10.0f, 110.0f), widening), aspect);
        const auto spot = [&](float back) {
            return Point3{anchor.x + view.right.x * (shoulder + extra.side) - view.forward.x * back,
                          anchor.y + view.right.y * (shoulder + extra.side) - view.forward.y * back,
                          anchor.z + view.right.z * (shoulder + extra.side) - view.forward.z * back + extra.up};
        };
        // Pull in at once when a wall is behind, and ease back out afterwards.
        const float free = std::clamp(blocked(anchor, spot(reach + 0.25f)), 0.0f, 1.0f);
        const bool moving = vehicle && speed > 4.0f;
        distance = room.update(reach, free, moving, dt);
        if (free < 1.0f && !moving) back = {distance, 0.0f};
        view.position = spot(distance + (free >= 1.0f ? std::min(extra.back, 0.2f) : 0.0f)); // Within what was just found free.
        view.roll(extra.roll);
        return view;
    }
};

// How much of the world fits across the whole picture, in degrees. 0 leaves it as the game has it.
inline constexpr char fov_setting[] = "split_fov";
inline constexpr std::array<const char*, 4> fov_keys{"game", "90", "100", "110"};
inline constexpr std::array<const char*, 4> fov_labels{"Game's own", "90", "100", "110"};
inline constexpr std::array<float, 4> fov_degrees{0.0f, 90.0f, 100.0f, 110.0f};
inline int parse_fov(std::string_view value) {
    for (std::size_t i = 0; i < fov_keys.size(); ++i)
        if (value == fov_keys[i]) return static_cast<int>(i);
    return 1;
}
// The same up and down, which is how the engine counts.
inline float upright(float across, float aspect) {
    return 2.0f * kDegrees * std::atan(std::tan(across * 0.5f / kDegrees) / std::max(aspect, 0.1f));
}

// How much wider than the game P1's lens should be. The game zooms in to aim: the closer it is, the less is added,
// so aiming stays close.
class P1Lens {
public:
    float update(float lens, bool zooming, float across, float aspect, float dt) {
        if (!(lens > 10.0f && lens < 120.0f)) return factor_;
        const auto tangent = [](float degrees) { return std::tan(degrees * 0.5f / kDegrees); };
        if (!zooming) normal_ = normal_ > 0.0f ? normal_ + (lens - normal_) * (1.0f - std::exp(-0.8f * dt)) : lens;
        const float normal = normal_ > 0.0f ? normal_ : lens;
        const float wider = across > 0.0f ? std::clamp(tangent(upright(across, aspect)) / tangent(normal), 1.0f, 1.8f) : 1.0f;
        const float open = std::clamp((tangent(lens) / tangent(normal) - 0.55f) / 0.45f, 0.0f, 1.0f);
        const float want = 1.0f + (wider - 1.0f) * open;
        factor_ += (want - factor_) * (1.0f - std::exp(-10.0f * dt));
        return factor_;
    }

private:
    float normal_ = 0.0f, factor_ = 1.0f;
};

// Splits when the two are clearly apart and joins again when they are clearly together.
struct ApartGate {
    static constexpr float kSplit = 24.0f, kJoin = 15.0f;
    bool apart = false;
    bool update(float distance) {
        if (std::isfinite(distance)) apart = distance > (apart ? kJoin : kSplit);
        return apart;
    }
};

inline constexpr int kThumbWidth = 32, kThumbHeight = 18;
using Thumb = std::array<std::uint8_t, kThumbWidth * kThumbHeight>;

inline float difference(const Thumb& a, const Thumb& b) {
    int sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) sum += std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
    return static_cast<float>(sum) / static_cast<float>(a.size());
}

// The game adapts to light with one pair of eyes for both players. With one indoors and the other in the
// sun, one picture is far too dark or far too bright. This bends them back a little, never all the way,
// and leaves everything alone while the two are alike.
class Evener {
public:
    static constexpr float kAlike = 1.7f, kDark = 0.26f, kBright = 0.56f;

    void sample(int eye, const Thumb& thumb) {
        int sum = 0;
        for (const auto v : thumb) sum += v;
        mean_[eye] = std::clamp(static_cast<float>(sum) / (255.0f * static_cast<float>(thumb.size())), 0.02f, 0.98f);
        seen_[eye] = true;
        if (!seen_[0] || !seen_[1]) return;
        const float mine = mean_[eye], theirs = mean_[1 - eye];
        const float apart = std::max(mine, theirs) / std::min(mine, theirs);
        float want = 1.0f;
        if (apart > kAlike) {
            const float goal = std::clamp(mine, kDark, kBright);
            const float part = std::min((apart - kAlike) / 1.0f, 1.0f);
            want = 1.0f + (std::clamp(std::log(goal) / std::log(mine), 0.70f, 1.45f) - 1.0f) * part;
        }
        curve_[eye] += (want - curve_[eye]) * 0.05f; // About a second.
    }
    float curve(int eye) const { return std::fabs(curve_[eye] - 1.0f) < 0.01f ? 1.0f : curve_[eye]; }

private:
    std::array<float, 2> mean_{}, curve_{1.0f, 1.0f};
    std::array<bool, 2> seen_{};
};

inline constexpr char sharp_setting[] = "split_sharpness";
inline constexpr std::array<const char*, 4> sharp_labels{"Off", "Soft", "Medium", "Strong"};
inline constexpr std::array<const char*, 4> sharp_keys{"off", "soft", "medium", "strong"};
inline constexpr std::array<float, 4> sharp_amounts{0.0f, 0.35f, 0.65f, 1.0f};
inline int parse_sharpness(std::string_view value) {
    for (std::size_t i = 0; i < sharp_keys.size(); ++i)
        if (value == sharp_keys[i]) return static_cast<int>(i);
    return 1;
}

// Tells which player a presented frame belongs to. Frames wait in the game's own queue, so
// the count of presents says "every other one", and tiny pictures of them say which.
class EyeTracker {
public:
    static constexpr int kSkip = 5;   // Frames that can still be in the queue when the views start taking turns.
    static constexpr int kLearn = 10; // Frames compared before anything is split.
    static constexpr int kVotes = 4;  // Frames in a row that must look like the other player's.
    static constexpr float kClear = 4.0f; // How much further off P2's frames have to be.

    // P1's view alone. Remembered as what P1 looks like.
    void settle(const Thumb& thumb) {
        known_[0] = thumb;
        have_[0] = true;
    }

    void begin(std::uint64_t present) {
        first_ = present;
        learned_ = false;
        have_[1] = false;
        even_ = odd_ = 0.0f;
        evenCount_ = oddCount_ = 0;
        votes_ = 0;
    }

    void sample(std::uint64_t present, const Thumb& thumb) {
        if (present < first_ + kSkip || !have_[0]) return;
        if (!learned_) {
            const float gap = difference(thumb, known_[0]);
            (present & 1 ? odd_ : even_) += gap;
            ++(present & 1 ? oddCount_ : evenCount_);
            if (present < first_ + kSkip + kLearn || !evenCount_ || !oddCount_) return;
            // P2 is shown a very different picture meanwhile, so P1's frames are the closer ones.
            const float evenGap = even_ / evenCount_, oddGap = odd_ / oddCount_;
            phase_ = evenGap <= oddGap ? 0 : 1;
            clear_ = std::fabs(evenGap - oddGap) > kClear;
            learned_ = true;
            learnedAt_ = present;
            return;
        }
        if (present < learnedAt_ + 8) return; // P2's real view needs a moment to arrive.
        const int own = eye(present), other = 1 - own;
        if (!held_ && have_[own] && have_[other]) {
            const float same = difference(thumb, known_[own]), swapped = difference(thumb, known_[other]);
            if (swapped + 3.0f < same * 0.6f) {
                if (++votes_ < kVotes) return;
                phase_ ^= 1;
                votes_ = 0;
                ++flips_;
                return;
            }
        }
        votes_ = 0;
        known_[own] = thumb;
        have_[own] = true;
    }

    // The player has seen the pictures the wrong way round.
    void swap() {
        phase_ ^= 1;
        votes_ = 0;
        std::swap(known_[0], known_[1]);
        std::swap(have_[0], have_[1]);
    }

    // Somebody else knows whose picture it is, so looks do not count.
    void hold(bool on) { held_ = on; }

    bool learned() const { return learned_; }
    bool clear() const { return clear_; } // The two views really looked different while learning.
    int eye(std::uint64_t present) const { return static_cast<int>((present + phase_) & 1); }
    int flips() const { return flips_; }

private:
    std::array<Thumb, 2> known_{};
    std::array<bool, 2> have_{};
    std::uint64_t first_ = 0, learnedAt_ = 0, phase_ = 0;
    float even_ = 0.0f, odd_ = 0.0f;
    int evenCount_ = 0, oddCount_ = 0, votes_ = 0, flips_ = 0;
    bool learned_ = false, clear_ = false, held_ = false;
};

// A second opinion on whose frame is whose. The upscaler knows whose camera it works for, though not how long the
// frame then waits before it is shown. That wait is the same all session, so it is learned while the pictures were
// told apart clearly, and later says when they are the wrong way round.
class EyeCheck {
public:
    static constexpr int kLearn = 90, kWindow = 45;

    void restart() { with_ = against_ = 0; }
    // The players put them right by hand: whatever is seen from now on is how it should be.
    void relearn() {
        restart();
        known_ = 0;
    }
    // `eye` is on screen, `scaled` is whom the upscaler last worked for, below 0 when that is not certain. True when
    // the pictures have to change places.
    bool update(int eye, int scaled, bool trusted) {
        if (scaled < 0 || eye < 0) return false;
        ++(eye == scaled ? with_ : against_);
        const int all = with_ + against_;
        if (!known_) {
            if (all < kLearn) return false;
            if (trusted && std::min(with_, against_) * 20 <= all) known_ = with_ > against_ ? 1 : -1;
            restart();
            return false;
        }
        if (all < kWindow) return false;
        const int wrong = known_ > 0 ? against_ : with_;
        restart();
        return wrong * 10 >= all * 9;
    }
    bool knows() const { return known_ != 0; }
    // The player on screen when the upscaler last worked for `scaled`, or -1.
    int who(int scaled) const { return !known_ || scaled < 0 ? -1 : known_ > 0 ? scaled : 1 - scaled; }

private:
    int with_ = 0, against_ = 0, known_ = 0;
};

// Frame generation and frame warp show extra frames that belong to neither player.
class PaceCheck {
public:
    enum class Result { Fine, ExtraFrames, MissingFrames };
    void reset() { *this = {}; }
    Result update(std::uint64_t built, std::uint64_t presented) {
        if (!started_) {
            started_ = true;
            built_ = built;
            presented_ = presented;
            return Result::Fine;
        }
        const auto shown = presented - presented_;
        if (shown < 90) return Result::Fine;
        const float ratio = static_cast<float>(built - built_) / static_cast<float>(shown);
        built_ = built;
        presented_ = presented;
        const Result now = ratio < 0.75f ? Result::ExtraFrames : ratio > 1.35f ? Result::MissingFrames : Result::Fine;
        const Result out = now == last_ ? now : Result::Fine; // Twice in a row: one hitch proves nothing.
        last_ = now;
        return out;
    }

private:
    std::uint64_t built_ = 0, presented_ = 0;
    bool started_ = false;
    Result last_ = Result::Fine;
};

struct Color {
    std::uint8_t r, g, b, a;
};
// Already placed in the window. Text is measured by its height.
struct Item {
    bool text = false;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    Color color{255, 255, 255, 255};
    std::string words;
    bool bold = false;
    int align = 0;
};

// Moves an item from a rendered frame into its pane. False when it falls outside.
inline bool into_pane(const Pane& pane, float& x, float& y, float& w, float& h) {
    x = pane.map_x(x);
    y = pane.map_y(y);
    w *= pane.scale();
    h *= pane.scale();
    const float left = std::max(x, pane.screen.x), top = std::max(y, pane.screen.y);
    const float right = std::min(x + w, pane.screen.x + pane.screen.w), bottom = std::min(y + h, pane.screen.y + pane.screen.h);
    if (right < left || bottom < top) return false;
    x = left;
    y = top;
    w = right - left;
    h = bottom - top;
    return true;
}

// ---- The engine and graphics side, in coop_split.cpp.

enum class Status { Idle, Starting, Live, Stopping, Failed };

struct FrameInput {
    View p2{};
    View decoy{}; // Shown to P2's frames while learning which frames are his.
    Layout layout = Layout::Sides;
    bool minimap = true;
    std::array<coop_feel::Look, 2> look{}; // What a fight does to each player's picture.
    bool p1Busy = false;  // P1 aims or fights: the camera's direction has to stay his.
    bool even = true;     // Even out the brightness of the two pictures.
    float sharpness = 0.0f;
    bool wholeP1 = false; // Show all of P1's frame, small, instead of the middle of it.
    bool holdP2 = false;  // P1 has the weapon wheel open: P2 keeps his last picture without it.
    float seconds = 0.0f; // How long the game says this frame is.
    float p1Dot = 0.0f;   // How far around the middle P1's crosshair is looked for in P2's picture, in pixels at 1080.
    std::vector<Item> overlay;
    std::vector<coop_movers::Mover> movers; // Who walks and drives near the two of them (coop_movers.h).
    float p1Lens = 1.0f;  // How much wider than the game P1's view is, on top of what the layout asks for.
};

using Log = void (*)(const char*);

// Installs the hooks the first time. False, with `why` set, when this game cannot be split.
bool Start(const void* api, Log log, std::string& why);
void Publish(FrameInput input);
bool DlssLoaded();
// Keeps VODKA's Frame Warp off, whatever settings.ini says. False while DLSS is not loaded yet.
bool StopFrameWarp(Log log, bool on);
// Gives each player a DLSS history of their own. Hooks DLSS the first time, once the split is live.
void Sharpen(bool on);
// Hair and detail in P2's frames by P2's camera instead of P1's.
void PlaceWorld(coop_scene::Mode mode);
// The objects near a place, the nearest first (coop_things.h). Only from the game's script thread. -1 until
// LearnObjects() has been told where a few of them are. `refs` takes two numbers for each.
struct SeenObject {
    const void* object = nullptr;
    std::uint64_t ref[2]{};
    Point3 at{};
};
bool LearnObjects(const std::vector<SeenObject>& seen, Log log);
int ObjectsNear(Point3 at, float from, float to, std::uint64_t* refs, int most);
// Reflections and bounced light start afresh in every frame instead of building on the other player's.
void OwnLighting(bool on);
// But not while each player has his own last frame to go on from (coop_steady_light.h).
void SteadyLight(bool on);
void OwnStore(bool on, bool apart); // The bounced light is kept for each of them. `apart` is only for the log.
// The part of a gunshot that the game leaves out for P2 (coop_boom.h). False where no sound can be opened.
bool GunPunch(coop_feel::Gun gun, float loud, float pan);
// The whole of a shot near P2, for when P1 is too far away for the game to play it (coop_ears.h).
bool ShotBesideP2(coop_feel::Gun gun, float loud, float pan, bool close);
// The game's ears stay with P1 instead of jumping between the two. What they go by is found out once, while `calm` holds:
// both apart and split screen running. `known` is what an earlier session found.
struct SoundNews {
    const char* toast = nullptr;
    const char* outcome = nullptr; // Once, when it is over.
    std::string found;             // To be kept in the settings.
};
SoundNews SteadySound(bool on, bool calm, const std::string& known);
// Where the game's code is loaded. 0 before the first split.
std::uintptr_t GameImage();
// Pieces of the game's code for the log (coop_code_notes.h), a few lines with every call. False once it is done.
bool NoteCode(Log log);
// Has the game's own scripts show how they report a crime or start a fight (coop_calls.h). Gives back how many of these
// calls are watched. NextCall() has one of them as a line for the log; the players as the game names them, four numbers each.
int WatchCalls();
bool NextCall(const std::uint32_t* p1, const std::uint32_t* p2, std::string& line);
// Notes for the log if the game goes down. Gives back the table to call the host through from then on.
const shvi_api* KeepNotes(const shvi_api* api);
void DropNotes();
void NotePeople(const void* p1, const void* p2); // So that a crash says whom it was about.
// Which of the game's own screens is up.
coop_screens::Screen GameScreen();
// Shadows, fog and whatever else the game builds up over time get a last frame per player.
void OwnPast(bool on);
// The players' pictures come in turns. Moves the one whose turn it is not on to where he is by now, so both halves
// change with every frame. `quick` goes by the newest camera of all, for both.
// Detail is chosen by the player whose frame is next (coop_far.h).
void FarDetail(coop_far::Way way);
// What the game decides once and keeps goes by whoever is closer (coop_same.h). A look at both ways goes to the log first.
void SameDetail(bool on);
void SmoothHalves(bool on, bool quick);
// The same with AMD's FSR 3 frame generation, once for each player. Better at the edges, and one frame later.
void FsrHalves(bool on);
bool HasFsrHalves(); // It has started. Until then the halves need the other way.
// DLSS 5 is never touched. It only works for whoever VODKA calls it as, and 5.2, which stood in between to give each
// player a memory of his own, had it refuse every picture from the first split one on.
void OwnLens(bool on); // Each half is drawn with the whole picture (coop_lens.h). Needs DLSS, and one above the other.
bool HasOwnLens();
void OwnHud(bool on);  // P1's HUD and map are left out of P2's frames.
void FsrThree(bool on); // 3x instead of 2x. It goes back by itself where that does not work out.
bool HasFsrThree();
// Things keep their detail further out, for both, while the screen is split.
void MoreDetail(bool on);
bool HasMoreDetail();
// People only P2 looks at are made ready for his frames too.
void SeeEveryone(bool on);
bool NextIsP2();
// For two seconds, writes down who reads the camera's place, for telling hair and sound apart. The result goes to the log.
bool WatchReaders();
void SwapPictures();
void Stop();
Status Current();
// Why it stopped itself. Empty when it did not.
std::string Failure();
// Drops the present callback. Hooks stay installed but pass everything through.
void Release();
// Must run before the plugin unloads.
void Shutdown();

} // namespace coop_split
