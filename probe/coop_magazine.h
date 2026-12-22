#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// What is left in the magazine of a teammate's gun. The game tells how much one holds, but not how much is in it,
// so the shots are counted here and the game's own reload is started when it is needed. No engine calls.
namespace coop_magazine {

// About as long as the animation, for when the game does not say when it is over.
enum class Kind { Pistol, Smg, Rifle, Heavy, Shotgun, Sniper, Other };
constexpr std::uint64_t reload_ms(Kind k) {
    switch (k) {
        case Kind::Pistol: return 1500;
        case Kind::Smg: return 1900;
        case Kind::Rifle: return 2200;
        case Kind::Heavy: return 3600;
        case Kind::Shotgun: return 2600;
        case Kind::Sniper: return 2600;
        default: return 1800;
    }
}

class Magazine {
public:
    static constexpr std::uint64_t kAskAgainMs = 350, kNextWayMs = 450, kShortestMs = 600, kLongerMs = 2500, kTaskMs = 1400;
    enum class Step { None, Begun, Look, Done }; // Look: the game does not play it, so the next way is due.
    // How the game is asked to show it. On his own: it is told to reload and does. Aimed: it only does so with the gun
    // up. Asked: as a task of its own, which he has to stand still for.
    enum Way { OnHisOwn, Aimed, Asked };

    // The gun in his hands. Every gun remembers its own magazine. One that holds a single round, or that the game
    // knows no size for, is left to the game.
    void hold(std::uint32_t weapon, int capacity) {
        if (weapon == weapon_ && capacity == capacity_) return;
        if (weapon != weapon_) stop();
        weapon_ = weapon;
        capacity_ = capacity;
    }
    void forget() { *this = {}; }

    std::uint32_t weapon() const { return weapon_; }
    bool counts(std::uint32_t weapon) const { return weapon && weapon == weapon_ && capacity_ > 1; }
    int capacity() const { return capacity_; }
    // `total` is everything he has for this gun, or below 0 when it never runs out.
    int left(int total = -1) const {
        const int inside = std::max(0, capacity_ - used());
        return total >= 0 ? std::min(inside, total) : inside;
    }
    bool empty() const { return counts(weapon_) && left() == 0; }
    bool low() const { return capacity_ > 3 && left() * 4 <= capacity_; }

    void fired() {
        if (counts(weapon_)) slot() = std::min(used() + 1, capacity_);
    }
    void did_not_fire() {
        if (counts(weapon_)) slot() = std::max(used() - 1, 0);
    }

    bool start(std::uint64_t now, std::uint64_t length, int total = -1, int way = OnHisOwn) {
        if (!counts(weapon_) || running_ || !used() || (total >= 0 && total <= left(total))) return false;
        running_ = true;
        seen_ = false;
        way_ = way;
        sinceMs_ = wayMs_ = now;
        lengthMs_ = length;
        return true;
    }
    void stop() { running_ = false; }
    bool reloading() const { return running_; }
    bool shown() const { return running_ && seen_; } // The game plays it.
    int way() const { return running_ ? way_ : OnHisOwn; }
    float part(std::uint64_t now) const {
        return running_ && lengthMs_ ? std::clamp(static_cast<float>(now - sinceMs_) / static_cast<float>(lengthMs_), 0.0f, 1.0f) : 0.0f;
    }

    // `busy`: the game shows him reloading.
    Step update(bool busy, std::uint64_t length, std::uint64_t now) {
        if (!counts(weapon_)) return Step::None;
        if (!running_) {
            if (!busy || !start(now, length)) return Step::None; // The game reloads by itself.
            seen_ = true;
            return Step::Begun;
        }
        seen_ |= busy;
        const auto spent = now - sinceMs_;
        const bool over = seen_ ? (!busy && spent >= kShortestMs) || spent >= lengthMs_ + kLongerMs : spent >= lengthMs_;
        if (over) {
            slot() = 0;
            running_ = false;
            return Step::Done;
        }
        if (!seen_ && way_ < Asked && now - wayMs_ >= (way_ == OnHisOwn ? kAskAgainMs : kNextWayMs)) {
            ++way_;
            wayMs_ = now;
            if (way_ == Asked) lengthMs_ = std::max(lengthMs_, now - sinceMs_ + kTaskMs); // A task of its own takes its time.
            return Step::Look;
        }
        return Step::None;
    }

private:
    struct Gun {
        std::uint32_t weapon;
        int used;
    };
    int used() const {
        for (const auto& g : guns_)
            if (g.weapon == weapon_) return g.used;
        return 0;
    }
    int& slot() {
        for (auto& g : guns_)
            if (g.weapon == weapon_) return g.used;
        guns_.push_back({weapon_, 0});
        return guns_.back().used;
    }
    std::vector<Gun> guns_;
    std::uint32_t weapon_ = 0;
    int capacity_ = 0;
    bool running_ = false, seen_ = false;
    int way_ = OnHisOwn;
    std::uint64_t wayMs_ = 0, sinceMs_ = 0, lengthMs_ = 0;
};

// Sprinting into a door. Something is a door when it stands upright, is as tall as a person, as wide as one at
// least and thin.
struct Size { float x, y, z; };
inline bool door_like(Size s) {
    const float wide = std::max(s.x, s.y), thin = std::min(s.x, s.y);
    return s.z > 1.7f && s.z < 3.6f && wide > 0.55f && wide < 2.2f && thin < 0.45f && thin * 2.0f < wide;
}

// F twice while getting out: be quick, and leave the engine running.
class QuickExit {
public:
    static constexpr std::uint64_t kTwiceMs = 450, kLastsMs = 5000;
    void first(std::uint64_t now) { *this = {}, firstMs_ = now; }
    // True when this press is the second one.
    bool second(std::uint64_t now) {
        if (!firstMs_ || running_ || now - firstMs_ > kTwiceMs) return false;
        return running_ = true;
    }
    bool running(std::uint64_t now) const { return running_ && now - firstMs_ < kLastsMs; }
    void done() { *this = {}; }

private:
    std::uint64_t firstMs_ = 0;
    bool running_ = false;
};

} // namespace coop_magazine
