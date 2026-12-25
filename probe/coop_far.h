#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

// Whose place the game goes by when it decides how much detail something gets.
//
// People, cars and things pick their detail between two frames, by where the camera was last. With two players in turns
// that is always the other one: the detail for P1's frame is chosen by P2's place and the other way round. Side by side
// nobody notices. Sixty metres apart both of them lose their faces in their own half.
//
// Nearly all of the game asks one small function for that place (4F2B0E0, called from over 300 places). In that stretch the
// ones that are about detail are told where the next player is, and everybody else what the game has. Hair, for one, is
// still being placed for the frame before by then. Which callers it takes only shows in the game, so there are ways to try.
namespace coop_far {

enum class Way { First, Second, Third, Off, Count };
inline constexpr char setting[] = "far_detail";
inline constexpr std::array<const char*, 4> labels{"Way 1", "Way 2", "Way 3", "Off"};
inline constexpr std::array<const char*, 4> keys{"1", "2", "3", "off"};
inline Way parse(std::string_view value) {
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (value == keys[i]) return static_cast<Way>(i);
    return Way::First;
}
inline Way next(Way way) { return static_cast<Way>((static_cast<unsigned>(way) + 1) % static_cast<unsigned>(Way::Count)); }

// Where the answer goes back to. 2: the game's own "what is everything measured from", which the rest of its detail and
// what it loads go by. 1: works out a distance and compares it with something. 0: anything else. 35A38C8 works out a
// distance as well, but while a frame is being drawn (it goes on in the drawing thread's own list, 7 to 20 ms after the
// build, as hair does), and then the game's own place is the right one.
struct Site { std::uint32_t back; std::uint8_t kind; };
inline constexpr std::uint32_t kGetter = 0x4F2B0E0, kGetterRead = 0x4F2B0E8, kFocusBack = 0x4EC37D9, kFocus = 0x4EC37C0;
inline constexpr std::array<Site, 306> sites{{
    {0x576C4, 0}, {0x6E028, 0}, {0x73803, 0}, {0xF7DBA, 0}, {0x11DAD3, 0}, {0x16D111, 0}, {0x1DAA28, 0}, {0x1DAE55, 0}, {0x1DB003, 0}, {0x1E6C44, 0},
    {0x2266CA, 0}, {0x229BEA, 0}, {0x229D34, 0}, {0x22AE23, 0}, {0x22C1BD, 0}, {0x22C254, 0}, {0x2894B5, 0}, {0x2EBC42, 1}, {0x2EE88E, 1}, {0x301BDA, 0},
    {0x31621D, 1}, {0x31695D, 0}, {0x3170ED, 0}, {0x321AD1, 0}, {0x331BB2, 0}, {0x343522, 1}, {0x34354D, 1}, {0x3A811E, 0}, {0x3A941D, 0}, {0x3FC5B6, 1},
    {0x410776, 0}, {0x43486C, 1}, {0x45E7EC, 0}, {0x47BD5D, 0}, {0x47FBED, 1}, {0x496C7F, 0}, {0x498924, 0}, {0x4B3E29, 1}, {0x4DB3FA, 0}, {0x5DCCA9, 0},
    {0x5DD91A, 0}, {0x5DEF87, 0}, {0x63870D, 0}, {0x65121C, 0}, {0x654CEC, 0}, {0x654D6F, 0}, {0x67D0E0, 0}, {0x686907, 0}, {0x687E0D, 0}, {0x6CDD64, 0},
    {0x770085, 0}, {0x7709D8, 0}, {0x7A8470, 0}, {0x7CC99D, 0}, {0x7CC9E2, 0}, {0x7E97AD, 1}, {0x7EC277, 1}, {0x868230, 0}, {0x8ED7DC, 1}, {0x9364B8, 0},
    {0x9364EE, 0}, {0x97A5C3, 0}, {0x9A6DEE, 0}, {0x9AD329, 0}, {0x9DE64C, 0}, {0xA9A0D9, 1}, {0xB0CB7D, 0}, {0xB169B8, 0}, {0xB25E92, 0}, {0xB306CD, 0},
    {0xB30765, 1}, {0xB43CB4, 0}, {0xBB2343, 0}, {0xBDEBB3, 1}, {0xBE28D6, 0}, {0xBF7C60, 1}, {0xC180D1, 1}, {0xC86635, 1}, {0xCFB2CA, 1}, {0xD582FF, 0},
    {0xD807E9, 0}, {0xD8F7D6, 0}, {0xDA7325, 1}, {0xDBD8D0, 0}, {0xDBF8EC, 0}, {0xDC565D, 1}, {0xE089D7, 0}, {0xE093A3, 1}, {0xE093DF, 1}, {0xE09640, 0},
    {0xE4B2B3, 0}, {0xE606F9, 0}, {0xE9CD9D, 0}, {0xE9D315, 1}, {0xE9D3C1, 1}, {0xEA1041, 0}, {0xEE13BE, 0}, {0xF1F666, 0}, {0xF2BFEB, 1}, {0xF37B9D, 0},
    {0xF37D99, 1}, {0xF387E9, 1}, {0xF3915B, 0}, {0xF3A470, 0}, {0xF5AA7F, 1}, {0xF5AC40, 0}, {0xF6CB3B, 0}, {0xF6D2AA, 0}, {0xF6D2C2, 0}, {0xF6DAE8, 0},
    {0xF70EA0, 0}, {0xF7464A, 0}, {0xF747C6, 0}, {0xFD62B7, 0}, {0xFE8570, 1}, {0x10A4A69, 0}, {0x10A4AA4, 0}, {0x10A4AEF, 0}, {0x10A4B42, 0},
    {0x10A4B90, 0}, {0x10A4D72, 0}, {0x10AC574, 0}, {0x10E0CE9, 0}, {0x10F2759, 1}, {0x1113407, 0}, {0x1184583, 0}, {0x13372F4, 0}, {0x1337312, 0},
    {0x1337354, 0}, {0x134730A, 1}, {0x13E8AFB, 1}, {0x154C001, 0}, {0x16490AE, 0}, {0x16CD0F8, 0}, {0x178DAEF, 0}, {0x179056D, 0}, {0x179C1B7, 0},
    {0x17A9E97, 1}, {0x185967E, 0}, {0x186F451, 1}, {0x186F4BF, 0}, {0x18B3443, 0}, {0x18D78A4, 0}, {0x1A74601, 0}, {0x1B502A6, 0}, {0x1BC4944, 0},
    {0x1D4ED35, 0}, {0x1EB74B0, 1}, {0x1F7CAF5, 0}, {0x200E14C, 0}, {0x2015623, 0}, {0x2015CA0, 0}, {0x202418D, 1}, {0x202EAB7, 0}, {0x202EC31, 0},
    {0x2063C90, 1}, {0x2090B40, 1}, {0x2090D53, 1}, {0x20DC2A9, 0}, {0x2229A61, 0}, {0x22C63AE, 0}, {0x2370F79, 0}, {0x25F67DE, 0}, {0x2601B10, 0},
    {0x2602613, 0}, {0x2602AF6, 0}, {0x265B2CA, 0}, {0x265B4D5, 1}, {0x27614C6, 1}, {0x280023A, 0}, {0x2806271, 1}, {0x28065BC, 0}, {0x280DC0E, 0},
    {0x28104BF, 0}, {0x28104CC, 0}, {0x28119A2, 1}, {0x28146BD, 0}, {0x28150F0, 0}, {0x28E0516, 0}, {0x294401C, 0}, {0x2B37E09, 0}, {0x2D78993, 1},
    {0x2D93359, 0}, {0x2D93369, 0}, {0x2E22B85, 0}, {0x2F370A3, 0}, {0x2F372C1, 0}, {0x2F37427, 0}, {0x2F37AC6, 0}, {0x2F37CD8, 0}, {0x2F4CEEA, 1},
    {0x30743F8, 1}, {0x318A15D, 0}, {0x31AED3E, 1}, {0x31F75E6, 0}, {0x3230517, 0}, {0x325F33D, 0}, {0x32700E5, 1}, {0x32A8240, 0}, {0x32AAC60, 0},
    {0x335BAC8, 0}, {0x335E7F2, 1}, {0x336007D, 0}, {0x33638E4, 0}, {0x3387729, 0}, {0x3387879, 0}, {0x35200CD, 1}, {0x359E890, 0}, {0x35A38C8, 0},
    {0x35B6BFE, 0}, {0x35B6CCE, 0}, {0x35C7604, 0}, {0x35C7635, 0}, {0x36AA6EE, 0}, {0x36E5C84, 0}, {0x36E5DB2, 0}, {0x374C497, 1}, {0x374C669, 1},
    {0x374C680, 1}, {0x3848AA8, 0}, {0x3848E10, 1}, {0x3895B66, 1}, {0x38D94B2, 0}, {0x39F7D5A, 1}, {0x39F80DA, 1}, {0x39FA43A, 1}, {0x39FBFD7, 0},
    {0x3AC5633, 1}, {0x3AD6319, 0}, {0x3ADCA81, 0}, {0x3B66297, 0}, {0x3B667E0, 0}, {0x3B9D7F0, 1}, {0x40F3EAA, 1}, {0x40F3F95, 1}, {0x40F4097, 1},
    {0x40F4181, 0}, {0x40F4B59, 1}, {0x40F4C9C, 1}, {0x40F4E25, 0}, {0x40F4F34, 0}, {0x40F5048, 0}, {0x416FEE2, 0}, {0x426FC62, 0}, {0x4A25120, 0},
    {0x4AB2C4B, 0}, {0x4AB2C5C, 0}, {0x4B191FD, 1}, {0x4CFC7F8, 0}, {0x4DA925A, 0}, {0x4E67427, 0}, {0x4E6744C, 1}, {0x4E67B72, 0}, {0x4E934B7, 0},
    {0x4EC37D9, 2}, {0x4EDB011, 0}, {0x4EE761D, 0}, {0x4EEB051, 0}, {0x4F2ADB0, 0}, {0x4F57318, 0}, {0x4F929CB, 0}, {0x4F92BD0, 0}, {0x4F93F2E, 0},
    {0x4FA7334, 0}, {0x4FB4C89, 0}, {0x4FF5289, 0}, {0x4FF57D5, 0}, {0x4FF5917, 0}, {0x4FF5E66, 1}, {0x5000709, 0}, {0x50EB3A0, 1}, {0x5129711, 1},
    {0x51A6BE8, 0}, {0x51A6C91, 0}, {0x51D3473, 0}, {0x51F9FDC, 1}, {0x51FCC98, 0}, {0x524722C, 1}, {0x5247258, 1}, {0x5252DF2, 0}, {0x526CC55, 0},
    {0x52A973B, 0}, {0x52EE817, 0}, {0x52F58BF, 1}, {0x5361D32, 1}, {0x5384023, 1}, {0x53DF66D, 0}, {0x545A875, 0}, {0x546F768, 0}, {0x54786AE, 0},
    {0x547885A, 0}, {0x548AE69, 0}, {0x54D78B0, 1}, {0x54FFD71, 0}, {0x550C898, 0}, {0x557356D, 0}, {0x5575265, 0}, {0x5584966, 1}, {0x558DC09, 0},
    {0x558DC19, 0}, {0x56B30CF, 0}, {0x56D08F5, 0}, {0x571A0ED, 0}, {0x594754C, 0}, {0x5B58CA5, 0}, {0x5C96718, 1},
}};
constexpr bool goes_by_next(Way way, std::uint8_t kind) {
    return way == Way::First ? kind == 2 : way == Way::Second ? kind >= 1 : way == Way::Third;
}

// One look tells whether a place is in the list: every one of them has a slot of its own.
struct Table {
    static constexpr std::uint32_t kBits = 14, kSlots = 1u << kBits;
    static constexpr std::uint32_t slot(std::uint32_t back, std::uint32_t factor) { return back * factor >> (32 - kBits); }
    // An odd number that gives every place its own slot, 0 when none was found.
    static std::uint32_t factor() {
        std::vector<std::uint8_t> used(kSlots);
        std::uint32_t f = 0x9E3779B1u;
        for (int tries = 0; tries < 4000; ++tries, f = (f * 1664525u + 1013904223u) | 1u) {
            std::fill(used.begin(), used.end(), std::uint8_t{0});
            bool good = true;
            for (const auto& s : sites)
                if (used[slot(s.back, f)]++) {
                    good = false;
                    break;
                }
            if (good) return f;
        }
        return 0;
    }
    static std::vector<std::uint32_t> fill(Way way, std::uint32_t factor) {
        std::vector<std::uint32_t> out(kSlots);
        for (const auto& s : sites)
            if (goes_by_next(way, s.kind)) out[slot(s.back, factor)] = s.back;
        return out;
    }
};

} // namespace coop_far
