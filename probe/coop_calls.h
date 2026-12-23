#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Some of the game's functions take one block of memory with everything in it: who hits whom and how, who did which crime.
// Nothing says what is where in it. But the game's own scripts call them all the time (P1's crimes, people who fight), so
// a few of those blocks go to the log as they are, next to who P1 and P2 were. That is enough to fill one in for P2 later.
namespace coop_calls {

struct Watched {
    const char* name;
    std::uint64_t hash;
    std::uintptr_t entry, inner; // What the scripts call, and what gets the block.
    std::size_t bytes;
};
inline constexpr std::array<Watched, 5> watched{{
    {"REPORT_CRIME", 0xF787567009FC7988ull, 0x3E8F370, 0x3E99BC0, 0xE0},
    {"TASK_MELEE", 0x4C72E4F5B7D3662Full, 0x44C7610, 0x44E1560, 0xA0},
    {"TASK_GRAPPLE", 0x310515848865D005ull, 0x44C67F0, 0x44E5030, 0xA0},
    {"TASK_PUT_PED_DIRECTLY_INTO_MELEE", 0x789001C6E3932EB5ull, 0x44C7DD0, 0x44DFC50, 0xA0},
    {"_CREATE_SHOCKING_EVENT", 0xC465D7B835ECEA3Cull, 0x3C06CA0, 0x3C35620, 0xA0},
}};

// Whether the entry is the one that was read on 23 December: it knows its own name, takes the block out of the arguments
// and goes on to `inner`.
inline bool is_it(const std::uint8_t* code, std::size_t size, const Watched& w) {
    bool named = false, goes = false;
    for (std::size_t i = 0; i < size; ++i) {
        if (i + 8 <= size && !std::memcmp(code + i, &w.hash, 8)) named = true;
        // mov rcx,[rax] / call
        if (i + 8 <= size && code[i] == 0x48 && code[i + 1] == 0x8B && code[i + 2] == 0x08 && code[i + 3] == 0xE8) {
            std::int32_t jump;
            std::memcpy(&jump, code + i + 4, 4);
            if (w.entry + i + 8 + static_cast<std::intptr_t>(jump) == w.inner) goes = true;
        }
    }
    return named && goes;
}

struct Seen {
    std::array<std::uint32_t, 0x38> words{};
    int which = -1, nth = 0;
    std::size_t bytes = 0; // As much of it as could be read.
};
using Id = std::array<std::uint32_t, 4>; // How the game names somebody, in four numbers.

// Where in the block somebody is named. -1: nowhere.
inline int place_of(const Seen& s, const Id& who) {
    if (!(who[0] | who[1] | who[2] | who[3])) return -1;
    for (std::size_t i = 0; i + 4 <= s.bytes / 4; ++i)
        if (!std::memcmp(&s.words[i], who.data(), 16)) return static_cast<int>(i * 4);
    return -1;
}

// One line: numbers by place, without the empty ones. What looks like a sensible fraction is written as one.
inline std::string words(const Seen& s, const Id& p1, const Id& p2) {
    char piece[64];
    std::snprintf(piece, sizeof(piece), "call %s %d, %zu bytes", watched[static_cast<std::size_t>(s.which)].name, s.nth, s.bytes);
    std::string line = piece;
    const int one = place_of(s, p1), two = place_of(s, p2);
    if (one >= 0) std::snprintf(piece, sizeof(piece), ", P1 at %X", one), line += piece;
    if (two >= 0) std::snprintf(piece, sizeof(piece), ", P2 at %X", two), line += piece;
    line += ':';
    for (std::size_t i = 0; i < s.bytes / 4; ++i) {
        const auto v = s.words[i];
        if (!v) continue;
        float f;
        std::memcpy(&f, &v, 4);
        const float size = f < 0 ? -f : f;
        if (size >= 0.001f && size < 20000.0f) std::snprintf(piece, sizeof(piece), " %X=%.3f", static_cast<unsigned>(i * 4), f);
        else std::snprintf(piece, sizeof(piece), " %X=%X", static_cast<unsigned>(i * 4), v);
        line += piece;
    }
    return line;
}

} // namespace coop_calls
