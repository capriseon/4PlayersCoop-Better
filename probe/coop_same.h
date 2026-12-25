#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

// One detail for both players, for whatever the game decides once and keeps.
//
// Between two frames the game goes over its people, cars and things and writes down how much detail each one gets: a level
// from 0 to 4 by how far the camera is. It is kept with the thing, once, not per picture. With two cameras in turns the
// distance is another one in every frame, so a level that hangs between the two of them is written anew every time. That is
// worse than it sounds. What a level needs is loaded in the background, and asking for another one first calls off what is
// on its way (CFB250), so it never gets there. A fade of four seconds starts over (2090B20). And one that is only looked at
// every two seconds gets whoever's turn it is (4B3D50).
//
// Telling them who is next (coop_far.h) does not help, that is still another one every time. So these few are asked about
// both and told whoever is closer to the thing. Then the level is the better one of the two, and it stays.
// Taken from the game's code as the mod noted it down on 23 December. Only ones that keep what they decide.
namespace coop_same {

// Where the thing's own place is at that moment: in memory one of these points to, or in the last one itself.
enum class In : std::uint8_t { Rbx, Rbp, Rsi, Rdi, R12, R13, R14, R15, Xmm6 };
struct Asks {
    std::uint32_t back;   // Where the answer goes back to.
    std::uint64_t next;   // The game's code from there on, so that nothing is told to a game that is built differently.
    In in;
    std::uint8_t offset;
    bool packed;          // As the game packs a place, otherwise three plain numbers.
    std::uint16_t level;  // Where rsi's thing keeps what was decided the last time. 0: not known.
    std::uint8_t bits;    // Which of it counts.
};
inline constexpr std::array<Asks, 19> asks{{
    {0x31F75E6, 0x7C8D4C704328F8C5ull, In::Rbx, 0x70, true, 0x42EE, 0xFF},  // Somebody's level. The game acts on every change.
    {0xCFB2CA, 0x57F0C5062878C1C4ull, In::Rdi, 0x70, true, 0x37C, 0xFF},    // A level that has to be loaded.
    {0x4B3E29, 0x0328F8C53F28F8C5ull, In::Rdi, 0, false, 0x230, 0xFF},      // A level that is looked at every two seconds.
    {0x52F58BF, 0x78C1C4372878C1C4ull, In::R15, 0, false, 0x35, 0xFF},      // How often something is made anew: 400, 1600 or 3600 ms.
    {0x43486C, 0xC957F0C50728F8C5ull, In::Rdi, 0, false, 0xEB0, 0x02},      // On when near, called off when not.
    {0x2090B40, 0xC957F0C5075CC8C5ull, In::Xmm6, 0, false, 0x30, 0x03},     // In, there, out or gone, over four seconds each.
    {0x31AED3E, 0x57F0C5062878C1C4ull, In::Rbx, 0, false, 0, 0},            // A strength that goes to where it should be bit by bit.
    {0x47FBED, 0xC957F0C50328F8C5ull, In::Rbx, 0, false, 0x1F80, 0x01},     // Made when near, taken away when not.
    {0x2063C90, 0x548D4840244C8D48ull, In::Xmm6, 0, true, 0xB8, 0xFF},      // 2, 8 or 24 by how far it is.
    {0x4CFC7F8, 0xE8FF31D231D98948ull, In::Xmm6, 0, true, 0x7C, 0x01},      // Near or not.
    {0x2D78993, 0x748D4C704728F8C5ull, In::Rdi, 0x70, true, 0x17, 0x01},    // Near or not.
    {0x9364B8, 0xF657C8C50328F8C5ull, In::Rdi, 0x70, true, 0, 0},           // Who comes first when not everybody can have it.
    {0x9364EE, 0x1879E2C4035CC0C5ull, In::Rdi, 0x70, true, 0, 0},
    {0x16D111, 0xC957F0C50728F8C5ull, In::Rsi, 0, false, 0, 0},             // Keeps the distance itself.
    {0xFE8570, 0xC957F0C50728F8C5ull, In::Rsi, 0, false, 0, 0},             // 0 to 3 by size and distance.
    {0x524722C, 0x4C8D48704628F8C5ull, In::Rsi, 0x70, true, 0, 0},          // What a person has on him that shows (3400A00):
    {0x5247258, 0x4C8D48704628F8C5ull, In::Rsi, 0x70, true, 0, 0},          // four questions with the answers kept in his flags.
    {0x31621D, 0x57F0C5072878C1C4ull, In::R14, 0, false, 0, 0},
    {0x51D3473, 0xF0C500452878C1C4ull, In::R12, 0, false, 0, 0},
}};

// One look tells whether it is one of these.
struct Table {
    static constexpr std::uint32_t kBits = 7, kSlots = 1u << kBits;
    static constexpr std::uint32_t slot(std::uint32_t back, std::uint32_t factor) { return back * factor >> (32 - kBits); }
    static std::uint32_t factor() {
        std::uint32_t f = 0x9E3779B1u;
        for (int tries = 0; tries < 20000; ++tries, f = (f * 1664525u + 1013904223u) | 1u) {
            std::array<bool, kSlots> used{};
            bool good = true;
            for (const auto& a : asks) good = good && !std::exchange(used[slot(a.back, f)], true);
            if (good) return f;
        }
        return 0;
    }
};

struct Spot { float at[3]; };
inline float away(const Spot& a, const Spot& b) {
    const float x = a.at[0] - b.at[0], y = a.at[1] - b.at[1], z = a.at[2] - b.at[2];
    return x * x + y * y + z * z;
}
// Who is closer to it: 0 or 1. -1 when that cannot be a place.
inline int closer(const Spot& thing, const std::array<Spot, 2>& eyes) {
    const float one = away(thing, eyes[0]), two = away(thing, eyes[1]);
    if (!(one < 1e12f) || !(two < 1e12f)) return -1;
    return two < one ? 1 : 0;
}

// Levels that go from one to another and straight back, which is what taking turns does to them. Somebody who walks by
// changes them once. A few hundred things at a time are remembered, by several threads, and losing one does not matter.
class Swings {
public:
    // The level a thing has now. True when it had the same one two looks ago and another one in between.
    bool look(std::uintptr_t thing, std::uint32_t which, std::uint8_t level) {
        const auto key = (static_cast<std::uint64_t>(thing) ^ static_cast<std::uint64_t>(which) << 20) * 0x9E3779B97F4A7C15ull;
        auto& place = seen_[key >> 54];
        const auto old = place.load(std::memory_order_relaxed);
        const auto mine = key & ~std::uint64_t{0xFFFFFF};
        if ((old & ~std::uint64_t{0xFFFFFF}) != mine) {
            place.store(mine | level, std::memory_order_relaxed); // Looks at it for the first time.
            return false;
        }
        const auto last = static_cast<std::uint8_t>(old), before = static_cast<std::uint8_t>(old >> 8);
        const bool knowsBoth = old >> 16 & 1;
        place.store(mine | std::uint64_t{1} << 16 | static_cast<std::uint64_t>(last) << 8 | level, std::memory_order_relaxed);
        return knowsBoth && level == before && level != last;
    }
    void clear() {
        for (auto& s : seen_) s.store(0, std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<std::uint64_t>, 1024> seen_{};
};

// How much of somebody is worked out, 0 to 4, goes by one more thing than the distance: whether the picture that is being
// made shows him (31F77A6). Whoever only one player sees then goes back and forth between the best and the worst in every
// frame: his steps, his clothes and his face are worked out every now and then only (46BEA0, 46C760, 4251E0). So for that
// question he is shown when either of the two sees him.
struct Look { float at[3]{}, ahead[3]{}; };
inline bool sees(const Look& eye, const Spot& thing) {
    const float to[3]{thing.at[0] - eye.at[0], thing.at[1] - eye.at[1], thing.at[2] - eye.at[2]};
    const float away = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    // A little more than the picture is wide, so that nobody changes at its edge.
    return away < 3.0f || to[0] * eye.ahead[0] + to[1] * eye.ahead[1] + to[2] * eye.ahead[2] > 0.5f * away;
}
// The better one of the last two answers about somebody, for what else may go by the picture of the moment.
class Levels {
public:
    std::uint8_t better(std::uintptr_t who, std::uint8_t level, std::uint32_t frame) {
        auto& place = kept_[who * 0x9E3779B97F4A7C15ull >> 54];
        const auto old = place.load(std::memory_order_relaxed), mine = (static_cast<std::uint64_t>(who) >> 4) << 20;
        place.store(mine | (frame & 0xFFF) << 8 | level, std::memory_order_relaxed);
        if (old >> 20 != mine >> 20) return level;
        const auto age = (frame - static_cast<std::uint32_t>(old >> 8)) & 0xFFF;
        return age <= 3 ? std::min(level, static_cast<std::uint8_t>(old)) : level;
    }

private:
    std::array<std::atomic<std::uint64_t>, 1024> kept_{};
};

// Counted for a while with the two apart, for the log. How the game does it by itself is known since 25 December
// (335 levels back and forth in four seconds), so that is no longer looked at first.
class Compare {
public:
    static constexpr float kApart = 25.0f, kBefore = 4.0f, kAfter = 12.0f;
    enum class Say { Nothing, Before, After };
    bool holds_back() const { return false; }
    // Every frame. `apart` is how far the two cameras are from each other.
    Say update(float apart, float dt) {
        apart_ = apart > kApart;
        if (stage_ > 1 || !apart_ || !(dt > 0.0f) || dt > 0.5f) return Say::Nothing;
        time_ += dt;
        if (time_ < (stage_ ? kAfter : kBefore)) return Say::Nothing;
        time_ = 0.0f;
        return stage_++ ? Say::After : Say::Before;
    }

private:
    int stage_ = 1;
    float time_ = 0.0f;
    bool apart_ = false;
};

} // namespace coop_same
