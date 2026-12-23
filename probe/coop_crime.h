#pragma once

#include <algorithm>
#include <cstdint>

// What P2 does is nobody's doing to the game: he belongs to no player, so nobody calls the police because of him. So
// somebody who sees it runs, and one of them calls. P2 has until the end of the call to stop it. The stars are P1's, as
// the game knows no others. No engine calls in here: those are in coop_crime.inl.
namespace coop_crime {

enum class Kind { Threat, Theft, Shots, Kill };
inline constexpr const char* names[]{"a gun in somebody's face", "a stolen car", "shots", "somebody killed"};

class Reports {
public:
    static constexpr std::uint64_t kFreshMs = 6000, kEpisodeMs = 60000, kQuietMs = 45000, kCallMs = 9000;
    enum class Do { Nothing, HungUp, Told };

    void crime(Kind kind, std::uint64_t now) {
        if (lastMs_ && now - lastMs_ > kEpisodeMs) stars_ = kills_ = told_ = 0;
        lastMs_ = now, last_ = kind;
        kills_ += kind == Kind::Kill;
        stars_ = std::max(stars_, kind == Kind::Kill ? (kills_ > 3 ? 3 : 2) : 1);
    }
    void keep(std::uint64_t now) {
        if (last_ == Kind::Threat && fresh(now)) lastMs_ = now;
    }
    bool fresh(std::uint64_t now) const { return lastMs_ && now - lastMs_ < kFreshMs; }
    bool lately(std::uint64_t now) const { return lastMs_ && now - lastMs_ < 2 * kEpisodeMs; }
    // Somebody new may call: nobody does yet, and there is something the police do not know.
    bool open(std::uint64_t now) const { return fresh(now) && !dueMs_ && now >= againMs_ && (stars_ > told_ || now - toldMs_ > kQuietMs); }
    void call(std::uint64_t lo, std::uint64_t hi, std::uint64_t now) { lo_ = lo, hi_ = hi, dueMs_ = now + kCallMs; }
    // An officer saw it himself: nobody has to call.
    void seen(std::uint64_t now) { dueMs_ = 0, told_ = stars_, toldMs_ = now; }
    bool calling() const { return dueMs_ != 0; }
    bool is(std::uint64_t lo, std::uint64_t hi) const { return dueMs_ && lo_ == lo && hi_ == hi; }
    std::uint64_t left(std::uint64_t now) const { return dueMs_ > now ? dueMs_ - now : 0; }

    Do update(bool canTalk, std::uint64_t now) {
        if (!dueMs_) return Do::Nothing;
        if (!canTalk) return dueMs_ = 0, againMs_ = now + 12000, Do::HungUp; // The next one needs a moment.
        if (now < dueMs_) return Do::Nothing;
        return seen(now), Do::Told;
    }
    // The police know of something he did, and it is not over yet.
    bool known() const { return told_ > 0; }
    void forget() {
        if (!dueMs_ && told_) *this = {};
    }
    int stars() const { return stars_; }
    Kind last() const { return last_; }
    std::uint64_t lo() const { return lo_; }
    std::uint64_t hi() const { return hi_; }

private:
    std::uint64_t lastMs_ = 0, dueMs_ = 0, toldMs_ = 0, againMs_ = 0, lo_ = 0, hi_ = 0;
    int stars_ = 0, kills_ = 0, told_ = 0;
    Kind last_ = Kind::Threat;
};

} // namespace coop_crime
