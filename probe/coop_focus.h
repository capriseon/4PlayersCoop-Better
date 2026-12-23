#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

// Right mouse with empty hands: P2 picks somebody out, as P1 does. The camera comes round to him, P2 looks at him, hits go
// his way, and he can be greeted or insulted. No engine calls in here: those are in coop_focus.inl.
namespace coop_focus {

inline float wrap(float a) { return std::remainder(a, 6.28318531f); }

struct Seen {
    int id = 0;
    float side = 0.0f; // Radians off the middle of the picture, right is positive.
    float away = 0.0f;
    bool foe = false;  // Already after P2.
};

inline constexpr float kReach = 11.0f, kKeep = 15.0f, kWide = 0.62f;

// Who is meant: the one closest to the middle, somebody close rather than somebody far, whoever is after him first.
inline std::optional<int> pick(const std::vector<Seen>& all, int not_ = 0) {
    std::optional<int> best;
    float least = 1e9f;
    for (const auto& s : all) {
        const float wide = s.foe ? kWide * 1.7f : s.away < 3.0f ? kWide * 1.4f : kWide;
        if (s.id == not_ || s.away > kReach || std::fabs(s.side) > wide) continue;
        const float cost = std::fabs(s.side) + s.away * 0.035f - (s.foe ? 0.35f : 0.0f);
        if (cost < least) least = cost, best = s.id;
    }
    return best;
}
// The next one to that side after a flick of the mouse.
inline std::optional<int> beside(const std::vector<Seen>& all, int now, bool right) {
    const auto me = std::find_if(all.begin(), all.end(), [&](const Seen& s) { return s.id == now; });
    const float from = me == all.end() ? 0.0f : me->side;
    std::optional<int> best;
    float least = 1e9f;
    for (const auto& s : all) {
        const float gap = right ? s.side - from : from - s.side;
        if (s.id == now || s.away > kReach || gap < 0.03f || gap > 1.5f) continue;
        if (gap + s.away * 0.03f < least) least = gap + s.away * 0.03f, best = s.id;
    }
    return best;
}

// A quick pull at the mouse. Slow ones only look around a little.
class Flick {
public:
    int update(float pixels, float dt) {
        if (rest_ > 0.0f) return rest_ -= dt, sum_ = 0.0f, 0;
        sum_ = sum_ * std::exp(-9.0f * std::clamp(dt, 0.0f, 0.1f)) + pixels;
        if (std::fabs(sum_) < 130.0f) return 0;
        const int way = sum_ > 0.0f ? 1 : -1;
        rest_ = 0.35f, sum_ = 0.0f;
        return way;
    }

private:
    float sum_ = 0.0f, rest_ = 0.0f;
};

// Brings the view round to somebody: it starts softly, slows down before it is there, and gives way to the mouse.
class Steer {
public:
    void start() { hold_ = 0.0f; }
    void update(float& yaw, float& pitch, float wantYaw, float wantPitch, bool mouse, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        hold_ += ((mouse ? 0.35f : 1.0f) - hold_) * (1.0f - std::exp(-5.0f * dt));
        const float ease = 1.0f - std::exp(-6.5f * hold_ * dt);
        yaw = wrap(yaw + wrap(wantYaw - yaw) * ease);
        pitch += (wantPitch - pitch) * ease;
    }

private:
    float hold_ = 0.0f;
};

// How somebody takes it. Everybody is a little different, and stays that way.
enum class Word { Greet, Insult, Calm, Provoke };
enum class Act { None, Nods, Shrugs, Curses, Leaves, Runs, Fights, Settles };
class Mood {
public:
    explicit Mood(unsigned seed = 0) : temper_(static_cast<int>(seed % 100)) {}
    bool angry() const { return anger_ >= 2; }
    // After a while it is forgotten.
    void update(std::uint64_t now) {
        if (anger_ > 0 && now - lastMs_ > 25000) --anger_, lastMs_ = now;
    }
    Act hear(Word word, std::uint64_t now) {
        lastMs_ = now;
        const bool timid = temper_ < 35, hot = temper_ >= 75;
        switch (word) {
            case Word::Greet: return anger_ ? Act::Shrugs : timid || !hot ? Act::Nods : Act::Shrugs;
            case Word::Insult:
                anger_ = std::min(anger_ + (hot ? 2 : 1), 3);
                if (timid) return anger_ >= 2 ? Act::Runs : Act::Leaves;
                return Act::Curses;
            case Word::Provoke:
                anger_ = 3;
                return timid ? Act::Runs : Act::Fights;
            case Word::Calm:
                anger_ = std::max(anger_ - (hot ? 1 : 2), 0);
                return anger_ >= 2 ? Act::Curses : anger_ == 1 ? Act::Leaves : Act::Settles;
        }
        return Act::None;
    }
    void anger() { anger_ = std::max(anger_, 2); }

private:
    int temper_, anger_ = 0;
    std::uint64_t lastMs_ = 0;
};

} // namespace coop_focus
