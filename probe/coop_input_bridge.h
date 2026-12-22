#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace coop_input {

enum class Route : std::uint32_t { Legacy, Keyboard, Muted, Controller1 };

struct Snapshot {
    std::uint32_t connected = 0;
    struct Pad {
        std::uint64_t buttonsAndSticks = 0;
        std::uint32_t look = 0;
    } pads[4];
};

class Bridge {
public:
    bool Read(Snapshot& snapshot);
    void SetRoute(Route route) const;
    void SetCameraRoute(Route route) const;
    void SetPassengerCombat(bool active) const;

private:
    void* page_ = nullptr;
};

std::filesystem::path PreferencesPath();
bool SavePreferences(const std::filesystem::path& path, const std::string& contents);
bool GameHasFocus();

// Cursor position inside the focused game window, 0..1 on each axis.
struct Cursor {
    float x = 0.0f, y = 0.0f, aspect = 1.0f;
};
std::optional<Cursor> ReadCursor();
// Keep the cursor in the game window, so a click cannot land on another one.
void ConfineCursor(bool confine);

// Mouse movement in pixels since the last call, for turning a camera. Holds the cursor in the
// middle of the window. Nothing while the game is not in front.
struct MouseLook {
    float x = 0.0f, y = 0.0f, aspect = 16.0f / 9.0f;
};
MouseLook TakeMouseLook();
void ReleaseMouseLook();

// While captured, wheel notches go to the keyboard player and not to P1's controls.
void CaptureWheel(bool capture);
// Whole notches since the last call. Positive is away from the user.
int TakeWheel();
// Must run before the plugin unloads.
void ReleaseMouse();

} // namespace coop_input
