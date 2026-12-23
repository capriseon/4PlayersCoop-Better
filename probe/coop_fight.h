#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

// A keyboard player in a fight with his hands: stepping aside and keeping his guard up. No engine calls.
namespace coop_fight {

// A quick step, away from whoever is close or the way the keys point.
struct Dodge {
    static constexpr std::uint64_t kStepMs = 300, kSafeMs = 520, kAgainMs = 800;
    std::uint64_t startedMs = 0;
    float dx = 0.0f, dy = 0.0f;

    bool ready(std::uint64_t now) const { return !startedMs || now - startedMs >= kAgainMs; }
    void start(float x, float y, std::uint64_t now) { *this = {now, x, y}; }
    bool stepping(std::uint64_t now) const { return startedMs && now - startedMs < kStepMs; }
    bool safe(std::uint64_t now) const { return startedMs && now - startedMs < kSafeMs; }
    // Meters per second. Quick at first, then he catches himself. About 1.2 m in all.
    float speed(std::uint64_t now) const {
        return stepping(now) ? 5.6f - 3.2f * static_cast<float>(now - startedMs) / static_cast<float>(kStepMs) : 0.0f;
    }
};

// How much of the health a hit took comes back.
constexpr int given_back(int lost, bool dodged, bool guarded, bool parried = false) {
    // More than this is no punch.
    if (lost <= 0 || lost > 60) return 0;
    return dodged || parried ? lost : guarded ? (lost * 3 + 3) / 4 : 0;
}
// His arms up for only a moment when the hit comes: it is turned away, and the other one stumbles.
inline constexpr std::uint64_t kParryMs = 420;
constexpr bool parries(bool guards, std::uint64_t sinceMs, std::uint64_t now) { return guards && sinceMs && now - sinceMs <= kParryMs; }

// One click, one punch. The game's own mind throws them, and once it has started it goes on until somebody is down; it
// also hits back when he is hit. This says when it has to stop.
struct Leash {
    static constexpr std::uint64_t kLongestMs = 750;  // Of a punch, once it shows.
    static constexpr std::uint64_t kAgainMs = 230;    // Between two orders to stop.
    std::uint64_t calledMs = 0, sinceMs = 0;
    int calls = 0;

    // The punch he asked for is over. `swings`: the game shows one right now.
    static bool punch_over(std::uint64_t clickMs, std::uint64_t shownMs, bool swings, std::uint64_t now) {
        if (now - clickMs < 260) return false;
        return shownMs ? now - shownMs >= kLongestMs || (!swings && now - shownMs >= 200) : now - clickMs >= 1300;
    }
    // Nobody asked for a fight, and he is in one. True when he has to be told to stop, now.
    bool call(bool fights, std::uint64_t now) {
        if (!fights) return false;
        if (!calls) sinceMs = now;
        if (calls && now - calledMs < kAgainMs) return false;
        ++calls;
        calledMs = now;
        return true;
    }
    // Once he has been quiet for a moment: how long it took, for the log.
    bool settled(bool fights, std::uint64_t now) const { return calls && !fights && now - calledMs > 400; }
};

// Which of the game's melee flags somebody has, as they change. For the log: it tells what a swing, a block and a
// dodge of the game's own look like.
class FlagWatch {
public:
    static constexpr int kFlags = 31;
    // `active(flag)` asks the game. True when something changed.
    template <typename Active>
    bool look(const Active& active, std::uint64_t now) {
        std::uint32_t mask = 0;
        for (int i = 0; i < kFlags; ++i)
            if (active(1 << i)) mask |= 1u << i;
        if (mask == mask_) return false;
        before_ = mask_;
        lasted_ = sinceMs_ ? now - sinceMs_ : 0;
        mask_ = mask;
        sinceMs_ = now;
        return true;
    }
    std::uint32_t mask() const { return mask_; }
    std::uint32_t before() const { return before_; }
    std::uint64_t lasted() const { return lasted_; }

private:
    std::uint32_t mask_ = 0, before_ = 0;
    std::uint64_t sinceMs_ = 0, lasted_ = 0;
};

} // namespace coop_fight
