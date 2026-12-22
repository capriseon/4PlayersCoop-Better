#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

// Where P2 hit somebody, and what comes of it. No engine calls.
namespace coop_hits {

struct Point { float x = 0.0f, y = 0.0f, z = 0.0f; };
enum class Part { None, Head, Chest, Belly, LeftArm, RightArm, LeftLeg, RightLeg };
inline constexpr std::array<const char*, 8> names{"nowhere", "head", "chest", "belly", "left arm", "right arm", "left leg", "right leg"};
inline bool leg(Part p) { return p == Part::LeftLeg || p == Part::RightLeg; }
inline bool arm(Part p) { return p == Part::LeftArm || p == Part::RightArm; }

inline constexpr std::array<const char*, 15> bones{
    "skel_head", "skel_spine3", "skel_pelvis",
    "skel_l_upperarm", "skel_l_forearm", "skel_l_hand", "skel_r_upperarm", "skel_r_forearm", "skel_r_hand",
    "skel_l_thigh", "skel_l_calf", "skel_l_foot", "skel_r_thigh", "skel_r_calf", "skel_r_foot"};
using Body = std::array<std::optional<Point>, bones.size()>;

struct Piece {
    int from, to;
    float thick;
    Part part;
};
inline constexpr std::array<Piece, 12> pieces{{
    {0, 0, 0.14f, Part::Head}, {1, 1, 0.20f, Part::Chest}, {1, 2, 0.17f, Part::Belly}, {2, 2, 0.16f, Part::Belly},
    {3, 4, 0.07f, Part::LeftArm}, {4, 5, 0.06f, Part::LeftArm}, {6, 7, 0.07f, Part::RightArm}, {7, 8, 0.06f, Part::RightArm},
    {9, 10, 0.09f, Part::LeftLeg}, {10, 11, 0.075f, Part::LeftLeg}, {12, 13, 0.09f, Part::RightLeg}, {13, 14, 0.075f, Part::RightLeg}}};

// How close a line comes to a stretch between two points, and how far along the line.
inline float closest(Point from, Point way, Point a, Point b, float& along) {
    const Point u{b.x - a.x, b.y - a.y, b.z - a.z}, w{from.x - a.x, from.y - a.y, from.z - a.z};
    const auto dot = [](Point p, Point q) { return p.x * q.x + p.y * q.y + p.z * q.z; };
    const float uu = dot(u, u), uw = dot(u, way), d = dot(u, w), e = dot(way, w); // `way` is one long.
    const float under = uu - uw * uw;
    float s = under > 1e-6f ? std::clamp((d - uw * e) / under, 0.0f, 1.0f) : 0.0f;
    along = std::max(0.0f, s * uw - e);
    if (uu > 1e-6f) s = std::clamp((d + along * uw) / uu, 0.0f, 1.0f);
    const Point gap{w.x + way.x * along - u.x * s, w.y + way.y * along - u.y * s, w.z + way.z * along - u.z * s};
    return std::sqrt(dot(gap, gap));
}

// The part a bullet along this line meets. `slack` makes up for the step between looking and the bullet flying.
inline Part struck(const Body& body, Point from, Point to, float slack = 0.07f) {
    Point way{to.x - from.x, to.y - from.y, to.z - from.z};
    const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    if (!(length > 0.01f)) return Part::None;
    way = {way.x / length, way.y / length, way.z / length};
    Part found = Part::None;
    float best = slack;
    for (const auto& p : pieces) {
        const auto &a = body[static_cast<std::size_t>(p.from)], &b = body[static_cast<std::size_t>(p.to)];
        if (!a || !b) continue;
        float along = 0.0f;
        // In parts of its thickness, so the middle of a thin arm wins over the edge of the chest behind it.
        const float off = closest(from, way, *a, *b, along) - p.thick;
        if (off < best) best = off, found = p.part;
    }
    return found;
}

// What a hit there does, on top of what the game takes off by itself.
struct Effect {
    int damage = 0;       // More of it.
    int down = 0;         // Milliseconds on the ground.
    bool limps = false, drops = false, clumsy = false;
    float push = 0.0f;    // Knocked back a little.
};
inline Effect effect(Part part, bool legAlready, bool heavy) {
    switch (part) {
        case Part::Head: return {400, 0, false, false, false, 0.0f};
        case Part::Chest: return {heavy ? 30 : 12, 0, false, false, false, heavy ? 2.4f : 0.9f};
        case Part::Belly: return {heavy ? 24 : 8, 0, false, false, false, heavy ? 2.0f : 0.7f};
        case Part::LeftArm:
        case Part::RightArm: return {0, 0, false, true, true, 0.0f};
        case Part::LeftLeg:
        case Part::RightLeg: return {0, legAlready ? 4200 : 1500, true, false, false, 0.0f};
        default: return {};
    }
}

} // namespace coop_hits
