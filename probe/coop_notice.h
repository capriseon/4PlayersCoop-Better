#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// What people make of P2 when he does not even have his gun up: he runs into them, follows them, stands around with
// a rifle, blocks the road. No engine calls in here: those are in coop_notice.inl.
namespace coop_notice {

enum class Act { None, Stumble, Complain, WalkOff, LookBack, Look };
inline constexpr const char* act_names[]{"nothing", "stumbles", "complains", "walks off", "looks back", "looks at him"};

// One person next to P2, as it is right now.
struct Around {
    float away = 99.0f;    // Metres to P2.
    float toward = 0.0f;   // How much P2 heads for this person. 1: straight at him.
    float speed = 0.0f;    // P2's, metres per second.
    float own = 0.0f;      // The person's.
    float facing = 0.0f;   // How much the person looks at P2. 1: right at him, below 0: P2 is behind him.
    bool touching = false; // The two bodies touch.
    bool gun = false;      // P2 has a gun in his hands, without pointing it.
    bool body = false;     // Somebody P2 brought down lies in plain view.
    bool busy = false;     // Sits, leans, works. Must not be pulled out of that.
};

struct Person {
    static constexpr std::uint64_t kLookBackMs = 5000, kEnoughMs = 10000, kGunMs = 900, kLookMs = 900;
    std::uint64_t lo = 0, hi = 0, lastMs = 0, bumpedMs = 0, actedMs = 0, looksMs = 0;
    std::uint64_t followMs = 0, gunMs = 0, nearMs = 0; // For how long so far.
    bool lookedBack = false;

    // One in four does not mind a gun much.
    std::uint64_t nerve() const { return (lo >> 4) % 4 == 0 ? kGunMs * 4 : kGunMs; }

    Act next(const Around& a, std::uint64_t now) {
        const std::uint64_t step = lastMs ? std::min<std::uint64_t>(now - lastMs, 500) : 0;
        lastMs = now;
        const bool close = a.touching || a.away < 0.85f;
        if (close && a.toward > 0.4f && a.speed > 1.0f && (!bumpedMs || now - bumpedMs > 5000)) {
            bumpedMs = actedMs = now;
            return a.speed > 4.2f && !a.busy ? Act::Stumble : Act::Complain;
        }
        const auto count = [&](std::uint64_t& total, bool on) { total = on ? total + step : total - std::min(total, step); };
        count(gunMs, (a.gun || a.body) && a.facing > 0.5f && a.away < 9.0f);
        // Right behind somebody who walks, and walking as well.
        count(followMs, a.away > 0.8f && a.away < 5.0f && a.facing < -0.4f && a.own > 0.6f && a.speed > 0.6f && a.toward > 0.5f);
        count(nearMs, a.away < 2.6f && a.facing > -0.2f && a.own < 0.3f && a.speed < 2.5f);
        if (!followMs) lookedBack = false;
        if (a.busy || (actedMs && now - actedMs < 3500)) return Act::None;
        const auto act = [&](Act what) {
            actedMs = now;
            return what;
        };
        if (gunMs >= nerve()) return gunMs = 0, act(Act::WalkOff);
        if (followMs >= kEnoughMs) return followMs = 0, act(Act::WalkOff);
        if (followMs >= kLookBackMs && !lookedBack) return lookedBack = true, act(Act::LookBack);
        if (nearMs >= kLookMs && a.facing < 0.8f && (!looksMs || now - looksMs > 25000)) return looksMs = now, act(Act::Look);
        return Act::None;
    }
};

// A car and P2: `ahead` and `side` are where he is from it, in metres.
struct Driver {
    std::uint64_t lo = 0, hi = 0, lastMs = 0, brakedMs = 0, blockedMs = 0, cursedMs = 0;
    enum class Act { None, Brake, Curse };

    static bool will_hit(float ahead, float side, float speed) { return speed > 2.5f && ahead > 1.0f && std::fabs(side) < 1.6f && ahead < 4.0f + speed * 1.5f; }
    Act next(float ahead, float side, float speed, std::uint64_t now) {
        lastMs = now;
        if (will_hit(ahead, side, speed) && (!brakedMs || now - brakedMs > 1200)) return brakedMs = now, Act::Brake;
        const bool blocked = speed < 0.6f && ahead > 0.5f && ahead < 7.0f && std::fabs(side) < 1.8f;
        if (!blocked) blockedMs = 0;
        else if (!blockedMs) blockedMs = now;
        if (blockedMs && now - blockedMs > 2500 && (!cursedMs || now - cursedMs > 9000)) return cursedMs = now, Act::Curse;
        return Act::None;
    }
};

// The police get a moment to act by themselves first.
struct Crime {
    static constexpr std::uint64_t kWaitMs = 2500, kFreshMs = 9000;
    std::uint64_t atMs = 0;
    void done(std::uint64_t now) {
        if (!atMs || now - atMs > kFreshMs) atMs = now;
    }
    bool due(std::uint64_t now) const { return atMs && now - atMs >= kWaitMs && now - atMs < kFreshMs; }
};

} // namespace coop_notice
