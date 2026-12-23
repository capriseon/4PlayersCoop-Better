#pragma once

#include <algorithm>
#include <cstdint>

// Nobody dies at once while the other one is still up. Whoever the next hit would kill goes down, cannot be hurt and
// waits. The other one comes over and stands by him for a moment, and he gets up again. If nobody comes in time, that was
// it. No engine calls in here: those are in coop_down.inl.
namespace coop_down {

inline constexpr float kLow = 0.22f, kMost = 0.50f, kHigh = 0.5f; // Of his health: when he falls at the latest, at the earliest, and what he gets up with.
inline constexpr float kReach = 3.6f, kFar = 120.0f;              // Metres. From further off nobody makes it in time.
inline constexpr std::uint64_t kWaitMs = 30000, kHelpMs = 2500, kSafeMs = 2500, kAgainMs = 12000, kRecentMs = 3000;

class Fall {
public:
    enum class Do { Nothing, Falls, Lies, GetsUp, Dies };

    // To be asked in every tick. `health` is what is left of all of it, `loss` what went since the last tick. A quarter at
    // a time never shows as "nearly dead", so it counts what the hits of the last moments took: one more, and he is gone.
    bool nearly_dead(float health, float loss, std::uint64_t now) {
        if (hitMs_ && now - hitMs_ > kRecentMs) worst_ = 0.0f;
        if (loss > 0.0f) worst_ = std::max(worst_, loss), hitMs_ = now;
        return !down_ && loss > 0.0f && health > 0.0f && health <= std::clamp(worst_ + 0.04f, kLow, kMost) && ready(now);
    }
    // Not twice in a row: whoever goes straight back into the fire is not saved again.
    bool ready(std::uint64_t now) const { return !upMs_ || now - upMs_ >= kAgainMs; }
    void fall() { down_ = true, lay_ = help_ = 0; }
    // `mate` is how far away the other one is, or below zero when he cannot help any more.
    Do update(float mate, std::uint64_t stepMs, std::uint64_t now) {
        if (!down_) return Do::Nothing;
        lay_ += stepMs;
        if (mate < 0.0f || lay_ >= kWaitMs) return down_ = false, upMs_ = now, Do::Dies;
        if (mate <= kReach) help_ += stepMs;
        else help_ -= std::min(help_, stepMs * 2);
        if (help_ >= kHelpMs) return down_ = false, upMs_ = now, Do::GetsUp;
        return Do::Lies;
    }
    void stop() { down_ = false, lay_ = help_ = 0; }
    bool down() const { return down_; }
    bool safe(std::uint64_t now) const { return upMs_ && now - upMs_ < kSafeMs; }
    int left() const { return down_ ? static_cast<int>((kWaitMs - std::min(lay_, kWaitMs) + 999) / 1000) : 0; }
    float waited() const { return std::min(1.0f, static_cast<float>(lay_) / static_cast<float>(kWaitMs)); }
    float helped() const { return std::min(1.0f, static_cast<float>(help_) / static_cast<float>(kHelpMs)); }

private:
    bool down_ = false;
    std::uint64_t upMs_ = 0, hitMs_ = 0, lay_ = 0, help_ = 0;
    float worst_ = 0.0f;
};

} // namespace coop_down
