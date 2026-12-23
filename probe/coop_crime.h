#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

// What P2 does is nobody's doing to the game: he belongs to no player, so nobody calls the police because of him. So
// somebody who sees it runs, and one of them calls. P2 has until the end of the call to stop it. The police know what
// was seen and told, no more, and it decides how they come. The stars are P1's, as the game knows no others. No engine
// calls in here: those are in coop_crime.inl.
namespace coop_crime {

// From the least to the worst.
enum class Kind { Threat, Assault, Theft, Robbery, CarTheft, RunOver, Shots, Kill, Officer, Count };
inline constexpr std::size_t kKinds = static_cast<std::size_t>(Kind::Count);
struct About {
    const char* happened; // For the log.
    const char* charge;   // What he is wanted for.
    int stars;
    bool shoot; // The police do not talk any more.
};
inline constexpr std::array<About, kKinds> about{{
    {"a gun in somebody's face", "threatening someone with a gun", 1, false},
    {"somebody beaten", "assault", 1, false},
    {"goods taken", "theft", 1, false},
    {"somebody robbed", "armed robbery", 1, false},
    {"a car taken from its driver", "carjacking", 1, false},
    {"somebody run over", "hit and run", 1, false},
    {"shots", "shooting", 2, true},
    {"somebody killed", "murder", 2, true},
    {"an officer killed", "killing an officer", 3, true},
}};
constexpr const About& of(Kind k) { return about[static_cast<std::size_t>(k)]; }

using Set = std::uint32_t; // One bit for each kind.
constexpr Set bit(Kind k) { return 1u << static_cast<unsigned>(k); }
inline Kind worst(Set s) {
    Kind out = Kind::Threat;
    for (std::size_t i = 0; i < kKinds; ++i)
        if (s & (1u << i)) out = static_cast<Kind>(i);
    return out;
}
inline std::string words(Set s) {
    std::string out;
    for (std::size_t i = kKinds; i-- > 0;)
        if (s & (1u << i)) out += (out.empty() ? "" : ", ") + std::string(about[i].charge);
    return out;
}

class Reports {
public:
    static constexpr std::uint64_t kFreshMs = 6000, kEpisodeMs = 60000, kQuietMs = 45000, kCallMs = 9000;
    enum class Do { Nothing, HungUp, Told };

    // Loud: people hear it who do not see it.
    void crime(Kind kind, bool loud, std::uint64_t now) {
        if (lastMs_ && now - lastMs_ > kEpisodeMs && !told_ && !dueMs_) *this = {};
        const auto i = static_cast<std::size_t>(kind);
        lastMs_ = ms_[i] = now, loud_[i] = loud;
        ++count_[i];
    }
    // He still stands there with it.
    void keep(std::uint64_t now) {
        auto& ms = ms_[static_cast<std::size_t>(Kind::Threat)];
        if (ms && now - ms < kFreshMs) ms = lastMs_ = now;
    }
    // What happened a moment ago: all of it, or only what could be heard.
    Set fresh(std::uint64_t now, bool onlyLoud = false) const { return since(now, kFreshMs, onlyLoud); }
    Set since(std::uint64_t now, std::uint64_t ms, bool onlyLoud = false) const {
        Set out = 0;
        for (std::size_t i = 0; i < kKinds; ++i)
            if (ms_[i] && now - ms_[i] < ms && (!onlyLoud || loud_[i])) out |= 1u << i;
        return out;
    }
    // Whoever knows this much has something to tell the police: nobody is telling them yet, and it is news.
    bool open(Set known, std::uint64_t now) const {
        return known && !dueMs_ && now >= againMs_ && ((known & ~told_) || stars_of(known | told_) > stars_ || now - toldMs_ > kQuietMs);
    }
    void call(std::uint64_t lo, std::uint64_t hi, Set known, std::uint64_t now) { lo_ = lo, hi_ = hi, caller_ = known, dueMs_ = now + kCallMs; }
    // The one on the phone sees more of it.
    void sees(Set more) { if (dueMs_) caller_ |= more; }
    // An officer saw it himself, or somebody told: this they know now. Returns what is new to them.
    Set seen(Set known, std::uint64_t now) {
        const Set news = known & ~told_;
        told_ |= known, toldMs_ = now;
        stars_ = std::max(stars_, stars_of(known));
        return news;
    }
    bool calling() const { return dueMs_ != 0; }
    bool is(std::uint64_t lo, std::uint64_t hi) const { return dueMs_ && lo_ == lo && hi_ == hi; }

    Do update(bool canTalk, std::uint64_t now) {
        if (!dueMs_) return Do::Nothing;
        if (!canTalk) return dueMs_ = 0, againMs_ = now + 12000, Do::HungUp; // The next one needs a moment.
        if (now < dueMs_) return Do::Nothing;
        return dueMs_ = 0, Do::Told; // What he told is `caller()`.
    }
    void hang_up() { dueMs_ = 0; } // Without anybody being stopped.
    // The police know of something he did, and it is not over yet.
    Set known() const { return told_; }
    // Over and done with. Whoever is on the phone right now still is.
    void forget() {
        if (dueMs_) told_ = 0, stars_ = 0;
        else *this = {};
    }
    int stars() const { return stars_; } // For what they know.
    int stars_of(Set s) const {
        int out = 0;
        for (std::size_t i = 0; i < kKinds; ++i)
            if (s & (1u << i)) out = std::max(out, about[i].stars);
        const bool kill = s & bit(Kind::Kill), officer = s & bit(Kind::Officer);
        const int kills = (kill ? count(Kind::Kill) : 0) + (officer ? count(Kind::Officer) : 0);
        if (kills > 3) out = std::max(out, 3);
        if (officer && count(Kind::Officer) > 2) out = std::max(out, 4);
        return out;
    }
    int count(Kind k) const { return count_[static_cast<std::size_t>(k)]; }
    Set caller() const { return caller_; }
    std::uint64_t lo() const { return lo_; }
    std::uint64_t hi() const { return hi_; }

private:
    std::array<std::uint64_t, kKinds> ms_{};
    std::array<bool, kKinds> loud_{};
    std::array<int, kKinds> count_{};
    std::uint64_t lastMs_ = 0, dueMs_ = 0, toldMs_ = 0, againMs_ = 0, lo_ = 0, hi_ = 0;
    Set told_ = 0, caller_ = 0;
    int stars_ = 0;
};

// Whose stars they are. The game only knows P1's, and its police go for him whatever P2 did.
class Blame {
public:
    static constexpr std::uint64_t kNearMs = 20000;
    // `asked` is the level the mod asked for last, and when; `p1` that P1 shoots right now; `p2Ms` when P2 last did something.
    void update(int level, int asked, std::uint64_t askedMs, bool p1, std::uint64_t p2Ms, std::uint64_t now) {
        if (p1) p1Ms_ = now;
        const auto lately = [now](std::uint64_t at, std::uint64_t ms) { return at && now - at < ms; };
        const bool mine = lately(askedMs, 6000) && level <= asked;
        if (level > 0 && level_ == 0) p1_ = lately(p1Ms_, kNearMs) || (!mine && !lately(p2Ms, kNearMs));
        // More stars that nobody asked for, and P2 has done nothing: that was P1, without a gun.
        else if (level > level_ && !mine && !lately(p2Ms, 30000)) p1_ = true;
        if (level > 0 && p1) p1_ = true;
        if (level == 0) p1_ = false;
        level_ = level;
    }
    bool p1() const { return p1_; }

private:
    int level_ = 0;
    bool p1_ = false;
    std::uint64_t p1Ms_ = 0;
};

// How an officer takes P2. For something small he comes and looks for him, and keeps him there. He shoots when P2 did
// something bad, points a gun, runs, or still has it in his hand after a moment.
enum class Order { Come, Hold, Shoot };
inline constexpr float kHoldFrom = 11.0f;
inline Order order(bool bad, bool threatens, bool runs, bool armed, float away, std::uint64_t closeMs) {
    if (bad || threatens) return Order::Shoot;
    if (runs && away < 35.0f) return Order::Shoot;
    if (away > kHoldFrom) return Order::Come;
    return armed && closeMs > 4000 ? Order::Shoot : Order::Hold;
}

// An officer who is aimed by hand: how long until his next shot, how far off it goes, and what it takes. Six of them bring
// P2 down in about half a minute in the open, so there is time to get behind something.
inline constexpr int kShotHurts = 7;
inline constexpr std::uint64_t next_shot(int luck) { return 550u + static_cast<std::uint64_t>(luck % 900); }
inline constexpr float spread(float away) { return 0.30f + away * 0.028f; }

} // namespace coop_crime
