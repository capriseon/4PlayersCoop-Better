#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

// The game's own picture settings that say how far away things keep their detail. With two players the game keeps
// measuring from one of them, so whatever is near the other turns plain too early. Where each setting lies in the
// game's block of settings is known from VODKA (larp-game, `settings.rs`, GPL-3.0).
namespace coop_quality {

inline constexpr std::size_t kBlock = 0x6F8;

struct Field {
    const char* name;
    std::uint32_t at;
    bool whole;   // A whole number, otherwise a float.
    float times;  // For floats: this much more than now, and at most `most`. For whole numbers `most` is the goal.
    float most;    // The game may keep what it was given for next time, so this also stops it from climbing.
    bool less = false; // Smaller is better.
};
// Only ones that the game takes at once. Those it wants a restart for stay as they are.
inline constexpr std::array<Field, 10> fields{{
    {"objects", 0x524, false, 1.75f, 2.0f},
    {"grass", 0x518, false, 1.25f, 2.0f},
    {"small things", 0x55c, false, 0.50f, 0.25f, true},
    {"textures of buildings", 0x538, false, 1.60f, 2.0f},
    {"textures of objects", 0x53c, false, 1.60f, 2.0f},
    {"textures of detailed models", 0x540, false, 1.50f, 2.0f},
    {"textures of lone detailed models", 0x544, false, 1.50f, 2.0f},
    {"detailed cars", 0x5dc, true, 0.0f, 8.0f},
    {"stand-ins far away", 0x5d0, true, 0.0f, 3.0f},
    {"trees", 0x5c8, true, 0.0f, 2.0f},
}};

inline float read(const std::uint8_t* block, const Field& f) {
    if (f.whole) {
        std::int32_t v;
        std::memcpy(&v, block + f.at, sizeof(v));
        return static_cast<float>(v);
    }
    float v;
    std::memcpy(&v, block + f.at, sizeof(v));
    return v;
}
inline void write(std::uint8_t* block, const Field& f, float value) {
    if (f.whole) {
        const auto v = static_cast<std::int32_t>(std::lround(value));
        std::memcpy(block + f.at, &v, sizeof(v));
    } else {
        std::memcpy(block + f.at, &value, sizeof(value));
    }
}
// What a setting should be instead of `now`. The same when it is good already, or when it is nothing like expected.
inline float better(const Field& f, float now) {
    if (!std::isfinite(now) || f.most <= 0.0f) return now;
    if (f.whole) return now >= 0.0f && now <= 16.0f ? std::max(now, f.most) : now;
    if (now <= 0.0f || now > 8.0f) return now;
    return f.less ? std::min(now, std::max(now * f.times, f.most)) : std::max(now, std::min(now * f.times, f.most));
}

// Each player gets every other frame, so below about 40 a second it is a slideshow for both. Then the detail goes
// first, and comes back when there is room again. Only if that helped: when it did not, something else is slow and the
// detail stays.
class Afford {
public:
    static constexpr float kSpan = 5.0f, kSettle = 3.0f, kSlow = 38.0f, kFast = 54.0f, kHelps = 1.06f;
    bool on() const { return on_; }
    // From an earlier session: asked once is enough, because the whole street changes every time.
    bool known() const { return known_; }
    void know() { known_ = true; }

    // `wanted`: the player has it switched on. `there`: the game has it now. Says what it did with both frame rates.
    template <typename Say>
    void update(bool wanted, bool there, float dt, const Say& say) {
        if (!(dt > 0.0f) || dt > 0.5f) return; // Loading.
        if (!wanted) {
            const bool known = known_;
            *this = {};
            known_ = known;
            return;
        }
        rest_ = std::max(0.0f, rest_ - dt);
        if (there != on_) return; // Under way.
        if (settle_ > 0.0f) {
            settle_ -= dt;
            return;
        }
        time_ += dt, frames_ += 1.0f;
        if (time_ < kSpan) return;
        const float rate = frames_ / time_;
        time_ = frames_ = 0.0f;
        if (on_) {
            slow_ = rate < kSlow ? slow_ + 1 : 0;
            if (slow_ < 2 || rest_ > 0.0f || known_) return;
            before_ = rate, testing_ = true;
            turn(false);
            say("rests, too few frames", rate, rate);
        } else if (testing_) {
            testing_ = false;
            if (rate < before_ * kHelps) {
                known_ = true; // Asked once. Every time the detail goes and comes back the whole street changes.
                turn(true);
                say("is back, it was not what is slow", before_, rate);
            } else {
                say("stays off for now, that helped", before_, rate);
            }
        } else {
            fast_ = rate > kFast ? fast_ + 1 : 0;
            if (fast_ < 3) return;
            rest_ = wait_, wait_ = std::min(wait_ * 2.0f, 480.0f); // Not back and forth all the time.
            turn(true);
            say("is back, there is room", before_, rate);
        }
    }

private:
    void turn(bool on) { on_ = on, slow_ = fast_ = 0, settle_ = kSettle; }
    bool on_ = true, testing_ = false, known_ = false;
    int slow_ = 0, fast_ = 0;
    float time_ = 0.0f, frames_ = 0.0f, settle_ = 0.0f, rest_ = 0.0f, wait_ = 60.0f, before_ = 0.0f;
};

} // namespace coop_quality
