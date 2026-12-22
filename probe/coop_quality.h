#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

// The game's own picture settings that say how far away things keep their detail. With two players the game keeps
// measuring from one of them, so whatever is near the other turns plain too early. Where each setting lies in the
// game's block of settings is known from VODKA (larp-game, `settings.rs`, GPL-3.0).
namespace coop_quality {

inline constexpr std::size_t kBlock = 0x6F8;

struct Field {
    const char* name;
    std::uint32_t at;
    bool whole;   // A whole number, otherwise a float.
    float times;  // For floats: this much more than now, and at most `most`. For whole numbers `most` is the goal.
    float most;    // The game may keep what it was given for next time, so this also stops it from climbing.
    bool less = false; // Smaller is better.
};
// Only ones that the game takes at once. Those it wants a restart for stay as they are.
inline constexpr std::array<Field, 10> fields{{
    {"objects", 0x524, false, 1.40f, 2.0f},
    {"grass", 0x518, false, 1.25f, 2.0f},
    {"small things", 0x55c, false, 0.50f, 0.25f, true},
    {"textures of buildings", 0x538, false, 1.40f, 2.0f},
    {"textures of objects", 0x53c, false, 1.40f, 2.0f},
    {"textures of detailed models", 0x540, false, 1.50f, 2.0f},
    {"textures of lone detailed models", 0x544, false, 1.50f, 2.0f},
    {"detailed cars", 0x5dc, true, 0.0f, 8.0f},
    {"stand-ins far away", 0x5d0, true, 0.0f, 3.0f},
    {"trees", 0x5c8, true, 0.0f, 2.0f},
}};

inline float read(const std::uint8_t* block, const Field& f) {
    if (f.whole) {
        std::int32_t v;
        std::memcpy(&v, block + f.at, sizeof(v));
        return static_cast<float>(v);
    }
    float v;
    std::memcpy(&v, block + f.at, sizeof(v));
    return v;
}
inline void write(std::uint8_t* block, const Field& f, float value) {
    if (f.whole) {
        const auto v = static_cast<std::int32_t>(std::lround(value));
        std::memcpy(block + f.at, &v, sizeof(v));
    } else {
        std::memcpy(block + f.at, &value, sizeof(value));
    }
}
// What a setting should be instead of `now`. The same when it is good already, or when it is nothing like expected.
inline float better(const Field& f, float now) {
    if (!std::isfinite(now) || f.most <= 0.0f) return now;
    if (f.whole) return now >= 0.0f && now <= 16.0f ? std::max(now, f.most) : now;
    if (now <= 0.0f || now > 8.0f) return now;
    return f.less ? std::min(now, std::max(now * f.times, f.most)) : std::max(now, std::min(now * f.times, f.most));
}

} // namespace coop_quality
