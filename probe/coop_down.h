#pragma once

#include <algorithm>
#include <cstdint>

// Nobody dies at once while the other one is still up. Whoever has next to nothing left goes down, cannot be hurt and
// waits. The other one comes over and stands by him for a moment, and he gets up again. If nobody comes in time, that was
// it. No engine calls in here: those are in coop_down.inl.
namespace coop_down {

inline constexpr float kLow = 0.22f, kHigh = 0.5f, kReach = 2.2f; // Of his health when he falls and when he gets up; metres.
inline constexpr std::uint64_t kWaitMs = 30000, kHelpMs = 2500, kSafeMs = 2500, kAgainMs = 12000;

class Fall {
public:
    enum class Do { Nothing, Falls, Lies, GetsUp, Dies };
    // `health` is what is left of all of it, `mate` how far away the other one is, or below zero when he cannot help.
    Do update(float health, bool hurt, bool able, float mate, std::uint64_t now) {
        const std::uint64_t step = lastMs_ ? std::min<std::uint64_t>(now - lastMs_, 100) : 0;
        lastMs_ = now;
        if (!downMs_) {
            if (!able || mate < 0.0f || !(health > 0.0f) || health > kLow || !hurt || (upMs_ && now - upMs_ < kAgainMs)) return Do::Nothing;
            downMs_ = now, help_ = 0;
            return Do::Falls;
        }
        if (mate < 0.0f || now - downMs_ >= kWaitMs) return downMs_ = 0, upMs_ = now, Do::Dies;
        if (mate <= kReach) help_ += step;
        else help_ -= std::min<std::uint64_t>(help_, step * 2);
        if (help_ >= kHelpMs) return downMs_ = 0, upMs_ = now, Do::GetsUp;
        return Do::Lies;
    }
    void stop() { downMs_ = 0, help_ = 0; }
    bool down() const { return downMs_ != 0; }
    bool safe(std::uint64_t now) const { return upMs_ && now - upMs_ < kSafeMs; }
    int left(std::uint64_t now) const { return downMs_ ? static_cast<int>((kWaitMs - std::min(now - downMs_, kWaitMs) + 999) / 1000) : 0; }
    float helped() const { return std::min(1.0f, static_cast<float>(help_) / static_cast<float>(kHelpMs)); }

private:
    std::uint64_t downMs_ = 0, upMs_ = 0, lastMs_ = 0, help_ = 0;
};

} // namespace coop_down
