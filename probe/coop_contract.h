#pragma once

#include "coop_crew.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Jobs with a place, a goal and a price. No engine calls in here: those are in coop_house.inl.
namespace coop_contract {

// Somewhere worth going back to: a job was done there, or a group of armed people was seen.
struct Place {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int people = 0;  // The most seen there at once. 0: nobody looked.
    int jobs = 0;    // Finished there.
    char best = 0;   // The best grade there, or 0.
    bool flat = false; // From the map: the height is not known.
};
inline float apart(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

// The places the two know. The file keeps them.
class Places {
public:
    static constexpr std::size_t kMost = 24;
    static constexpr float kSame = 90.0f; // Closer together than this it is one place.

    Place* near(float x, float y) {
        Place* best = nullptr;
        for (auto& p : all_)
            if (apart(p.x, p.y, x, y) < kSame && (!best || apart(p.x, p.y, x, y) < apart(best->x, best->y, x, y))) best = &p;
        return best;
    }
    // True when it is worth saving.
    bool saw(float x, float y, float z, int people) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || people < 1) return false;
        if (auto* p = near(x, y)) {
            if (people <= p->people) return false;
            p->people = people;
            return true;
        }
        add({x, y, z, people, 0, 0, false});
        return true;
    }
    void did(float x, float y, float z, int people, char grade) {
        auto* p = near(x, y);
        if (!p) p = add({x, y, z, people, 0, 0, false});
        p->people = std::max(p->people, people);
        ++p->jobs;
        if (!p->best || better(grade, p->best)) p->best = grade;
    }
    // Another place to go: not the one from last time, not where they stand already, and rather one of the nearer ones.
    std::optional<Place> pick(float x, float y, const std::optional<Place>& last, unsigned dice) const {
        std::vector<Place> fit;
        for (const auto& p : all_)
            if (apart(p.x, p.y, x, y) > 150.0f && !(last && apart(p.x, p.y, last->x, last->y) < kSame)) fit.push_back(p);
        if (fit.empty() && last && !all_.empty() && std::any_of(all_.begin(), all_.end(), [&](const Place& p) { return apart(p.x, p.y, last->x, last->y) < kSame; }))
            return last;
        if (fit.empty()) return {};
        std::sort(fit.begin(), fit.end(), [&](const Place& a, const Place& b) { return apart(a.x, a.y, x, y) < apart(b.x, b.y, x, y); });
        return fit[dice % std::min<std::size_t>(fit.size(), 5)];
    }
    const std::vector<Place>& all() const { return all_; }
    Place* add(Place p) {
        if (all_.size() >= kMost) // Out goes the first one that was only seen, or else the oldest.
            all_.erase([&] {
                const auto idle = std::find_if(all_.begin(), all_.end(), [](const Place& q) { return !q.jobs; });
                return idle == all_.end() ? all_.begin() : idle;
            }());
        all_.push_back(p);
        return &all_.back();
    }
    static int rank(char grade) { return grade == 'S' ? 5 : grade == 'A' ? 4 : grade == 'B' ? 3 : grade == 'C' ? 2 : grade == 'D' ? 1 : 0; }
    static bool better(char a, char b) { return rank(a) > rank(b); }

private:
    std::vector<Place> all_;
};

struct Contract {
    static constexpr float kThere = 130.0f, kGone = 300.0f; // Metres from the place: a job counts, and the try is over.
    enum class State { Ready, Spoiled } state = State::Ready; // Spoiled: this try is lost, get away first.
    Place at;
    int need = 3;       // How many have to go down or be tied up.
    bool share = false; // Both of them have to do some of it.
    bool unseen = false;
    bool clean = false; // Nobody gets badly hurt.
    int within = 0;     // Seconds, or 0.
    int pay = 0;
    int level = 1;
    int misses = 0;
    // This try.
    int done = 0, one = 0, two = 0, hurt = 0, seconds = 0;
    bool arrived = false;
    static constexpr int kHurt = 60;

    std::string goal() const {
        std::string words = std::to_string(need) + " down";
        if (unseen) words += ", unseen";
        if (share) words += ", both of you";
        if (clean) words += ", without getting hurt";
        if (within) {
            char time[24];
            std::snprintf(time, sizeof(time), ", in %d:%02d", within / 60, within % 60);
            words += time;
        }
        return words;
    }
    // Fewer people there than expected must not make it impossible.
    bool fits(int people) {
        const int most = std::clamp(people, 2, need);
        return std::exchange(need, most) != most;
    }
    void again() { done = one = two = hurt = seconds = 0, arrived = false, state = State::Ready; }
    void spoil() {
        again();
        state = State::Spoiled;
        ++misses;
        pay = std::max(100, pay * 4 / 5 / 10 * 10);
    }

    // Alone: enough are down, but one of the two has not done anything yet. That can still change.
    enum class Verdict { More, Alone, Done, Seen, Hurt, Slow };
    Verdict add(const coop_crew::Job::Result& r) {
        one += r.sides[0].kills;
        two += r.sides[1].kills + r.tied; // Only P2 ties people up.
        done = one + two;
        hurt += r.sides[0].hurt + r.sides[1].hurt;
        seconds += r.seconds;
        if (unseen && r.noticed) return Verdict::Seen;
        if (clean && hurt > kHurt) return Verdict::Hurt;
        if (within && seconds > within) return Verdict::Slow;
        if (done < need) return Verdict::More;
        return share && (!one || !two) ? Verdict::Alone : Verdict::Done;
    }
    static const char* why(Verdict v) {
        switch (v) {
            case Verdict::Seen: return "They noticed you";
            case Verdict::Hurt: return "You got shot up";
            case Verdict::Slow: return "Too slow";
            default: return "";
        }
    }
};

// Harder and better paid with every one they finish. Never more people than were seen there.
inline Contract make(const Place& at, int level, unsigned dice) {
    Contract c;
    c.at = at;
    c.level = std::max(level, 1);
    c.need = std::min(2 + (c.level + 1) / 2, 8);
    if (at.people) c.need = std::clamp(c.need, 2, std::max(at.people, 2));
    int extras = c.level <= 1 ? 0 : c.level <= 3 ? 1 : c.level <= 6 ? 2 : 3;
    const int conditions = extras;
    for (unsigned turn = dice; extras > 0; turn = turn * 7 + 5) {
        // The order of the four is by dice, and one that is already in goes on to the next.
        for (unsigned step = 0; step < 4; ++step) {
            const unsigned kind = (turn / 3 + step) % 4;
            if (kind == 0 && !c.unseen) c.unseen = true;
            else if (kind == 1 && !c.share) c.share = true;
            else if (kind == 2 && !c.clean) c.clean = true;
            else if (kind == 3 && !c.within) c.within = 60 + 30 * c.need;
            else continue;
            break;
        }
        --extras;
    }
    const float pay = (140.0f + 90.0f * static_cast<float>(c.need)) * (1.0f + 0.35f * static_cast<float>(conditions)) * (1.0f + 0.08f * static_cast<float>(std::min(c.level - 1, 10)));
    c.pay = std::min(static_cast<int>(pay / 10.0f) * 10, 4000);
    return c;
}

} // namespace coop_contract
