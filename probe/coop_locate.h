#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

// Finding teammates: edge-of-screen tags, map blips and the see-through outline.
namespace coop_locate {

enum class Tags { Off, OffScreen, Always };
inline constexpr char tags_setting[] = "teammate_tags";
inline constexpr char blips_setting[] = "teammate_blips";
// The mod never puts anything on the game's map. It does work, but every session in which it did went down: a moment
// later asking for the blip trips inside the game, the next one trips in its list of blips, and half a minute after
// that a script of the game's own finds the list broken (VODKA 0.7.3 on 21 December, 0.9.0 on 22 December).
inline constexpr bool kBlips = false;
inline constexpr char xray_setting[] = "teammate_xray";
inline constexpr std::array<const char*, 3> labels{"Off", "Off screen", "Always"};
inline constexpr std::array<const char*, 3> keys{"off", "offscreen", "always"};

inline Tags parse(std::string_view value) {
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (value == keys[i]) return static_cast<Tags>(i);
    return Tags::OffScreen;
}

inline Tags next(Tags tags) { return static_cast<Tags>((static_cast<unsigned>(tags) + 1) % keys.size()); }

struct Spot {
    float x, y;
};

// Where the edge tag goes for a teammate this far right and forward of the view.
inline Spot edge_spot(float right, float forward) {
    const float reach = std::max(std::fabs(right), std::fabs(forward));
    if (!(reach > 0.001f)) return {0.5f, 0.92f};
    return {0.5f + right / reach * 0.455f, 0.5f - forward / reach * 0.42f};
}

// Bones and the limbs between them, for the outline.
inline constexpr std::array<const char*, 15> bones{
    "skel_head", "skel_spine3", "skel_pelvis",
    "skel_l_upperarm", "skel_l_forearm", "skel_l_hand", "skel_r_upperarm", "skel_r_forearm", "skel_r_hand",
    "skel_l_thigh", "skel_l_calf", "skel_l_foot", "skel_r_thigh", "skel_r_calf", "skel_r_foot"};

struct Limb {
    int from, to;
};
inline constexpr std::array<Limb, 14> limbs{{
    {0, 1}, {1, 2}, {1, 3}, {3, 4}, {4, 5}, {1, 6}, {6, 7}, {7, 8},
    {2, 9}, {9, 10}, {10, 11}, {2, 12}, {12, 13}, {13, 14}}};

} // namespace coop_locate
