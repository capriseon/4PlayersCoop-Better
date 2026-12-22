#pragma once

#include <array>
#include <cstdint>
#include <utility>

// Through the doors together: whoever stands at a door while 3-2-1 runs has it fly open on GO.
// No engine calls in here: those are in coop_breach.inl.
namespace coop_breach {

class Breach {
public:
    static constexpr std::uint64_t kLookMs = 100, kTurnedMs = 450;
    static constexpr float kReach = 1.9f, kPush = 11.0f;
    enum class Say { Nothing, OneDoor, BothDoors };

    // Worth looking for doors again?
    bool looks(bool running, std::uint64_t now) {
        if (!running) {
            *this = {};
            return false;
        }
        if (went_ || (lookedMs_ && now - lookedMs_ < kLookMs)) return false;
        lookedMs_ = now;
        return true;
    }
    // Who is at a door right now. Says so when that is news.
    Say at(std::array<bool, 2> doors) {
        doors_ = doors;
        const int count = doors[0] + doors[1];
        if (count <= said_) return Say::Nothing;
        said_ = count;
        return count == 2 ? Say::BothDoors : Say::OneDoor;
    }
    // On GO, once: whose doors.
    std::array<bool, 2> go() {
        if (std::exchange(went_, true)) return {};
        return doors_;
    }
    bool ready() const { return !went_ && (doors_[0] || doors_[1]); }

private:
    std::array<bool, 2> doors_{};
    int said_ = 0;
    bool went_ = false;
    std::uint64_t lookedMs_ = 0;
};

// A door that did not turn is locked, or not the kind that turns.
inline bool gave_way(float degrees) { return degrees > 12.0f || degrees < -12.0f; }

} // namespace coop_breach
