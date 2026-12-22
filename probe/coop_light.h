#pragma once

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

// The game builds reflections and bounced light up over several frames. In split screen the frame before is the other
// player's, so that light smears and flickers as soon as the two look at different things. VODKA's authors found
// the places in this build of the game where each frame can be made to start afresh (larp-game, `denoiser_histories`,
// GPL-3.0); Ray Reconstruction, which has a history per player here, does the smoothing. Unlike there, this is
// switched while the game runs, so every change is one instruction for one instruction and lands in a single write.
namespace coop_light {

struct Patch {
    std::uintptr_t rva;
    std::size_t size;
    std::array<std::uint8_t, 6> before, after;
};
inline constexpr std::array<Patch, 4> patches{{
    {0x358e470, 6, {0x8b, 0x0d, 0xd6, 0xfa, 0x5b, 0x03}, {0xc7, 0xc1, 0x01, 0x00, 0x00, 0x00}}, // Reflections: one frame of history.
    {0x358e486, 6, {0x8b, 0x35, 0xc4, 0xfa, 0x5b, 0x03}, {0xc7, 0xc6, 0x01, 0x00, 0x00, 0x00}},
    {0x022af09, 6, {0x0f, 0x84, 0x03, 0x01, 0x00, 0x00}, {0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00}}, // Reflections: a new view each frame.
    {0x022a3e9, 3, {0x0f, 0x44, 0xd1}, {0x0f, 0x1f, 0x00}},                                     // Bounced light: the same.
}};
// All bytes of a change have to lie in one 16-byte block for that.
constexpr bool in_one_block() {
    for (const auto& p : patches)
        if ((p.rva & 15) + p.size > 16) return false;
    return true;
}
static_assert(in_one_block());

struct alignas(16) Block { std::uint64_t half[2]; };

inline bool swap_block(void* at, Block want, Block& seen) {
#if defined(_MSC_VER)
    return _InterlockedCompareExchange128(static_cast<volatile long long*>(at), static_cast<long long>(want.half[1]), static_cast<long long>(want.half[0]),
                                          reinterpret_cast<long long*>(seen.half)) != 0;
#else
    bool done;
    __asm__ __volatile__("lock cmpxchg16b %1" : "=@ccz"(done), "+m"(*static_cast<Block*>(at)), "+a"(seen.half[0]), "+d"(seen.half[1])
                         : "b"(want.half[0]), "c"(want.half[1]) : "memory");
    return done;
#endif
}

inline bool has(std::uintptr_t at, const std::array<std::uint8_t, 6>& bytes, std::size_t size) {
    return !std::memcmp(reinterpret_cast<const void*>(at), bytes.data(), size);
}

inline bool write(std::uintptr_t at, const std::array<std::uint8_t, 6>& bytes, std::size_t size) {
    const auto start = at & ~std::uintptr_t{15};
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(start), 16, PAGE_EXECUTE_READWRITE, &old)) return false;
    Block seen{};
    std::memcpy(&seen, reinterpret_cast<const void*>(start), sizeof(seen));
    bool done = false;
    for (int tries = 0; tries < 8 && !done; ++tries) {
        Block want = seen;
        std::memcpy(reinterpret_cast<std::uint8_t*>(&want) + (at - start), bytes.data(), size);
        done = swap_block(reinterpret_cast<void*>(start), want, seen);
    }
    DWORD unused = 0;
    VirtualProtect(reinterpret_cast<void*>(start), 16, old, &unused);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(start), 16);
    return done;
}

enum class Result { Done, Already, Different, Refused };

// All four or none.
inline Result set(std::uintptr_t image, bool on) {
    const auto from = [on](const Patch& p) -> const auto& { return on ? p.before : p.after; };
    const auto to = [on](const Patch& p) -> const auto& { return on ? p.after : p.before; };
    if (std::all_of(patches.begin(), patches.end(), [&](const Patch& p) { return has(image + p.rva, to(p), p.size); })) return Result::Already;
    if (!std::all_of(patches.begin(), patches.end(), [&](const Patch& p) { return has(image + p.rva, from(p), p.size); })) return Result::Different;
    for (std::size_t i = 0; i < patches.size(); ++i) {
        if (write(image + patches[i].rva, to(patches[i]), patches[i].size)) continue;
        while (i--) write(image + patches[i].rva, from(patches[i]), patches[i].size);
        return Result::Refused;
    }
    return Result::Done;
}

} // namespace coop_light
