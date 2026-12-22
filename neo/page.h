#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

// The page through which VODKA and the co-op plugin exchange controllers (coop_input_bridge.cpp). In the co-op build of
// VODKA the host keeps it. Here this add-on does, for one controller: P1's.
namespace neo {

inline constexpr std::uintptr_t kPageAddress = 0x5A52434F0000ull;
inline constexpr std::uint32_t kMagic = 0x504F4F43;

struct Page {
    std::atomic<std::uint32_t> magic, version, route, sequence, connected;
    struct Pad {
        std::atomic<std::uint64_t> buttonsAndSticks;
        std::atomic<std::uint32_t> look;
    } pads[4];
    std::atomic<std::uint32_t> cameraRoute, passengerCombat;
};
static_assert(sizeof(Page) == 96 && offsetof(Page, pads) == 24 && offsetof(Page, cameraRoute) == 88 && offsetof(Page, passengerCombat) == 92);

// GameInputGamepadState, as the game reads it.
struct Pad {
    std::uint32_t buttons = 0;
    float leftTrigger = 0, rightTrigger = 0, leftX = 0, leftY = 0, rightX = 0, rightY = 0;
};
static_assert(sizeof(Pad) == 28);
enum : std::uint32_t { kMenu = 1, kView = 2, kA = 4, kB = 8, kX = 0x10, kY = 0x20, kUp = 0x40, kDown = 0x80, kLeft = 0x100, kRight = 0x200, kLeftShoulder = 0x400, kRightShoulder = 0x800, kLeftStick = 0x1000, kRightStick = 0x2000 };

// What the plugin asks for: who plays P1.
enum Route : std::uint32_t { kNobodySaid = 0, kKeyboard = 1, kMuted = 2, kController1 = 3 };

inline void pack(const Pad& pad, std::uint64_t& buttonsAndSticks, std::uint32_t& look) {
    const auto stick = [](float v) { return static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f))); };
    const auto trigger = [](float v) { return static_cast<std::uint64_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    buttonsAndSticks = (pad.buttons & 0xFFFFu) | trigger(pad.leftTrigger) << 16 | trigger(pad.rightTrigger) << 24 |
        static_cast<std::uint64_t>(stick(pad.leftX)) << 32 | static_cast<std::uint64_t>(stick(pad.leftY)) << 48;
    look = stick(pad.rightX) | static_cast<std::uint32_t>(stick(pad.rightY)) << 16;
}

struct Wants {
    std::uint32_t route = kNobodySaid, camera = kNobodySaid;
    bool passengerCombat = false, menu = false, redirect = false;
    float mouseX = 0, mouseY = 0; // For a car that the keyboard player steers.
    bool lookBack = false;
};
struct Boarding {
    bool held = false, consumed = false;
};

// Changes what the controller says into what the game may see of it. True when P1 asked to get in as a passenger.
inline bool shape(Pad& pad, const Wants& w, Boarding& b) {
    if (w.route != kNobodySaid && w.route != kController1) pad = {};
    if (w.passengerCombat) pad.leftTrigger = pad.rightTrigger = 0.0f;
    if (w.camera != kNobodySaid && !w.menu && w.camera != kController1) {
        pad.buttons &= ~kRightStick;
        pad.rightX = pad.rightY = 0.0f;
        if (w.camera == kKeyboard) {
            pad.rightX = w.mouseX, pad.rightY = w.mouseY;
            if (w.lookBack) pad.buttons |= kRightStick;
        }
    }
    const bool down = pad.buttons & kY, pressed = down && !b.held;
    b.held = down;
    b.consumed = down && (b.consumed || w.redirect); // P1 may sit already: the rest of the press must not get him out again.
    if (b.consumed) pad.buttons &= ~kY;
    if (w.menu) pad.buttons &= ~(kA | kB | kUp | kDown | kLeft | kRight | kLeftShoulder | kRightShoulder);
    return w.redirect && pressed;
}

} // namespace neo
