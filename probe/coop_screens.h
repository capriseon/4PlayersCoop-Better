#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Which of the game's own screens is up. The places are the ones VODKA goes by for its menu mouse (mouselook.rs,
// `menu_or_paused`), for this build of the game, read only.
namespace coop_screens {

enum class Screen { World, Menu, Shop }; // Menu: the pause menu, the map, the main menu, or the game is paused.

inline constexpr std::array<std::uint64_t, 4> kPaused{0x09848c01, 0x0abbe2e0, 0x0abbe2e1, 0x07446278}; // Front end, player, menu, system.
inline constexpr std::uint64_t kHud = 0x0999abd8, kShown = 0x04df8430;
inline constexpr std::uint32_t kPauseMenu = 0x01c46ad2, kShopMenu = 0x4ce02008;

// `read(address, to, bytes)` copies memory and says whether it could.
template <class Read>
Screen look(std::uint64_t base, Read&& read) {
    for (const auto at : kPaused) {
        std::uint8_t on = 0;
        if (read(base + at, &on, 1) && on) return Screen::Menu;
    }
    const auto fine = [](std::uint64_t at) { return at >= 0x10000 && (at >> 47) == 0 && (at & 3) == 0; };
    std::uint64_t hud = 0, entries = 0;
    std::uint16_t count = 0;
    if (!read(base + kHud, &hud, 8) || !fine(hud) || !read(hud + 0x20, &entries, 8) || !read(hud + 0x28, &count, 2) ||
        !fine(entries) || !count || count > 4096) return Screen::World;
    // The parts of the display are sorted by name.
    const auto shows = [&](std::uint32_t name) {
        std::uint32_t low = 0, high = count;
        while (low < high) {
            const auto middle = low + (high - low) / 2;
            std::uint32_t here = 0;
            if (!read(entries + middle * 16, &here, 4)) return false;
            if (here < name) low = middle + 1;
            else if (here > name) high = middle;
            else {
                std::uint64_t part = 0, type = 0, judge = 0;
                std::uint8_t state = 0;
                std::uint16_t hidden = 0;
                std::uint32_t flags = 0;
                if (!read(entries + middle * 16 + 8, &part, 8) || !fine(part) || !read(part, &type, 8) || !fine(type) ||
                    !read(type + 0x28, &judge, 8) || judge != base + kShown || !read(part + 0x3a, &state, 1) || state != 2 ||
                    !read(part + 0x38, &hidden, 2) || hidden || !read(part + 0x34, &flags, 4)) return false;
                return (flags & 2) != 0 || (flags & 1) == 0;
            }
        }
        return false;
    };
    if (shows(kPauseMenu)) return Screen::Menu;
    return shows(kShopMenu) ? Screen::Shop : Screen::World;
}

} // namespace coop_screens
