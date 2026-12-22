#pragma once

#include "coop_crew.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <istream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Contracts: a place the two know, and a way to do it. What the place guards is theirs anyway, as in the game. Doing
// it the way the contract says adds a little money, a better grade and the next, harder one.
// No engine calls in here: those are in coop_contract.inl.
namespace coop_contract {

inline float apart(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

// Somewhere worth going: guards were seen there, or a job was done there.
struct Place {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int people = 0, goods = 0, cars = 0; // The most seen there at once: guards, things to carry off, parked cars.
    int jobs = 0;                        // Finished there.
    char best = 0;                       // The best grade there, or 0.
    std::int64_t left = 0;               // When they were last there, in seconds of the real clock, and
    int leftPeople = 0, leftGoods = 0;   // what was still there then.
    bool flat = false;                   // From the map: the height is not known.
};

class Places {
public:
    static constexpr std::size_t kMost = 24;
    static constexpr float kSame = 90.0f; // Closer together than this it is one place.

    Place* near(float x, float y, float reach = kSame) {
        Place* best = nullptr;
        for (auto& p : all_)
            if (apart(p.x, p.y, x, y) < reach && (!best || apart(p.x, p.y, x, y) < apart(best->x, best->y, x, y))) best = &p;
        return best;
    }
    // The place, and whether it is a new one.
    std::pair<Place*, bool> saw(float x, float y, float z, int people) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return {nullptr, false};
        auto* p = near(x, y);
        const bool fresh = !p;
        if (!p) {
            Place made;
            made.x = x, made.y = y, made.z = z;
            p = add(made);
        }
        p->people = std::max(p->people, people);
        return {p, fresh};
    }
    void did(float x, float y, float z, int people, char grade) {
        auto* p = saw(x, y, z, people).first;
        if (!p) return;
        ++p->jobs;
        if (rank(grade) > rank(p->best)) p->best = grade;
    }
    // Another place to go: not the one from last time, not where they stand already, and rather one of the nearer ones.
    std::optional<Place> pick(float x, float y, const std::optional<Place>& last, unsigned dice) const {
        std::vector<Place> fit;
        std::optional<Place> again;
        for (const auto& p : all_) {
            const bool same = last && apart(p.x, p.y, last->x, last->y) < kSame;
            if (same) again = p;
            else if (apart(p.x, p.y, x, y) > 150.0f) fit.push_back(p);
        }
        if (fit.empty()) return again;
        std::sort(fit.begin(), fit.end(), [&](const Place& a, const Place& b) { return apart(a.x, a.y, x, y) < apart(b.x, b.y, x, y); });
        return fit[dice % std::min<std::size_t>(fit.size(), 5)];
    }
    const std::vector<Place>& all() const { return all_; }
    Place* add(Place p) {
        if (all_.size() >= kMost) { // Out goes the first one that was only seen, or else the oldest.
            auto idle = std::find_if(all_.begin(), all_.end(), [](const Place& q) { return !q.jobs; });
            all_.erase(idle == all_.end() ? all_.begin() : idle);
        }
        all_.push_back(p);
        return &all_.back();
    }
    static int rank(char grade) { return grade == 'S' ? 5 : grade == 'A' ? 4 : grade == 'B' ? 3 : grade == 'C' ? 2 : grade == 'D' ? 1 : 0; }

private:
    std::vector<Place> all_;
};

// What the two remember about it from one evening to the next. Lines in the same file as the safe house.
struct Ledger {
    Places places;
    int done = 0, level = 1;      // Contracts finished, and how hard the next one is.
    int earned = 0, waiting = 0;  // Bonuses paid so far, and what still waits at home.
    int goods = 0;                // Things P2 carried home.
    std::array<int, 2> cars{};    // Cars brought home from such places, by who drove.

    void write(std::string& out) const {
        const auto line = [&](const char* format, auto... values) {
            char text[256];
            std::snprintf(text, sizeof(text), format, values...);
            out += text;
            out += '\n';
        };
        if (done || level > 1) line("contracts = %d %d", done, level);
        if (earned || waiting) line("bonus = %d %d", earned, waiting);
        if (goods || cars[0] || cars[1]) line("haul = %d %d %d", goods, cars[0], cars[1]);
        for (const auto& p : places.all())
            line("place = %.1f %.1f %.1f %d %d %d %d %c %lld %d %d", p.x, p.y, p.z, p.people, p.goods, p.cars, p.jobs, p.best ? p.best : '-', static_cast<long long>(p.left), p.leftPeople, p.leftGoods);
    }
    // True when the line was one of these. One that makes no sense is left out.
    bool read(const std::string& key, const std::string& value) {
        std::istringstream from(value);
        const auto count = [](int v, int most = 1000000) { return std::clamp(v, 0, most); };
        int a = 0, b = 0, c = 0;
        if (key == "contracts") {
            if (from >> a >> b) done = count(a), level = std::clamp(b, 1, 99);
        } else if (key == "bonus") {
            if (from >> a >> b) earned = count(a, 100000000), waiting = count(b, 20000);
        } else if (key == "haul") {
            if (from >> a >> b >> c) goods = count(a), cars = {count(b), count(c)};
        } else if (key == "place") {
            Place p;
            char best = 0;
            long long left = 0;
            const auto fine = [](float v) { return std::isfinite(v) && std::fabs(v) < 100000.0f; };
            if (from >> p.x >> p.y >> p.z >> p.people >> p.goods >> p.cars >> p.jobs >> best >> left >> p.leftPeople >> p.leftGoods && fine(p.x) && fine(p.y) && fine(p.z) &&
                places.all().size() < Places::kMost) {
                p.people = count(p.people, 60), p.goods = count(p.goods, 60), p.cars = count(p.cars, 30), p.jobs = count(p.jobs);
                p.leftPeople = count(p.leftPeople, 60), p.leftGoods = count(p.leftGoods, 60);
                p.best = Places::rank(best) ? best : char{0};
                p.left = std::max(left, 0LL);
                places.add(p);
            }
        } else {
            return false;
        }
        return true;
    }
};

enum class Aim { TakeOut, Goods, Car };

struct Contract {
    static constexpr float kThere = 130.0f, kGone = 300.0f; // Metres from the place: it counts there, and the try is over there.
    static constexpr float kIntact = 0.85f;                 // Of the car's condition when they took it.
    enum class State { On, Spoiled } state = State::On;     // Spoiled: this try is lost, get away first.
    enum class Why { None, Noticed, Others, Wrecked };
    Place at;
    Aim aim = Aim::TakeOut;
    int need = 2;        // Guards or things.
    bool unseen = false; // No guard goes for them. How that is done is up to them: a quiet gun is as good as a knife.
    bool share = false;  // Both of them take some out.
    bool clean = false;  // Nobody but the marked ones is hurt.
    bool intact = false; // The car.
    int bonus = 0, level = 1, misses = 0;
    // This try.
    int one = 0, two = 0; // Who took out how many.
    bool arrived = false, out = false;

    int each() const { return need >= 4 ? 2 : 1; }
    int down() const { return one + two; }
    std::string goal(bool hasHome) const {
        const std::string to = hasHome ? " home" : " out of there";
        std::string words;
        if (aim == Aim::TakeOut) words = "Take out " + std::to_string(need) + " guards";
        else if (aim == Aim::Goods) words = need == 1 ? "P2 carries something" + to : "P2 carries " + std::to_string(need) + " things" + to;
        else words = "Bring a car from there" + to;
        if (share) words += each() == 2 ? ", at least two each" : ", at least one each";
        if (unseen) words += ", unnoticed";
        if (clean) words += aim == Aim::TakeOut ? ", nobody else hurt" : ", nobody hurt";
        if (intact) words += ", in good shape";
        return words;
    }
    // Fewer people or things there than expected must not make it impossible.
    bool fits(int found) {
        const int most = std::clamp(found, aim == Aim::TakeOut ? 2 : 1, need);
        return std::exchange(need, most) != most;
    }
    void again() { one = two = 0, arrived = out = false, state = State::On; }
    void spoil() {
        again();
        state = State::Spoiled;
        ++misses;
    }
    // Everybody they marked there is down.
    void job(const coop_crew::Job::Result& r) {
        one += r.sides[0].kills;
        two += r.sides[1].kills + r.tied; // Only P2 ties people up.
    }
    bool taken_out() const { return down() >= need && (!share || (one >= each() && two >= each())); }
    // Something that cannot be made good any more.
    Why broken(bool noticed, int others) const {
        if (state != State::On || !arrived || out) return Why::None;
        if (unseen && noticed) return Why::Noticed;
        return clean && others > 0 ? Why::Others : Why::None;
    }
    static const char* words(Why w) {
        return w == Why::Noticed ? "They noticed you" : w == Why::Others ? "Somebody else got hurt" : w == Why::Wrecked ? "The car took too much" : "";
    }
};

// Harder with every one they finish. Only asks for what the place is known to have. Never more people or things than
// were seen there.
inline Contract make(const Place& at, int level, unsigned dice) {
    Contract c;
    c.at = at;
    c.level = std::max(level, 1);
    std::array<Aim, 3> can{Aim::TakeOut};
    std::size_t kinds = 1;
    if (at.goods > 0) can[kinds++] = Aim::Goods;
    if (at.cars > 0 && c.level >= 3) can[kinds++] = Aim::Car;
    c.aim = can[dice % kinds];
    dice /= 6;
    if (c.aim == Aim::TakeOut) c.need = std::clamp(2 + c.level / 2, 2, at.people ? std::clamp(at.people, 2, 8) : 8);
    else c.need = c.aim == Aim::Goods ? std::clamp(1 + c.level / 2, 1, std::clamp(at.goods, 1, 6)) : 1;
    // Getting things home is something by itself. Just taking people out is what they do anyway.
    int ways = c.level <= 3 ? 1 : c.level <= 6 ? 2 : 3;
    if (c.aim != Aim::TakeOut && c.level <= 2) ways = 0;
    std::vector<bool*> open{&c.unseen, &c.clean};
    if (c.aim == Aim::TakeOut) open.push_back(&c.share);
    if (c.aim == Aim::Car) open.push_back(&c.intact);
    if (c.aim == Aim::TakeOut && c.level == 1) open = {&c.share}; // The first one is about doing it together.
    int count = 0;
    for (; ways > 0 && !open.empty(); --ways, ++count) {
        const auto which = static_cast<std::ptrdiff_t>(dice % open.size());
        dice = dice / 3 + 7;
        *open[static_cast<std::size_t>(which)] = true;
        open.erase(open.begin() + which);
    }
    c.bonus = std::min(100 + 25 * std::min(c.level - 1, 10) + 75 * count, 600);
    return c;
}

// Ten points on the job's score for doing it the way the contract says.
inline void reward(coop_crew::Job::Result& r) {
    r.score = std::min(r.score + 10, 100);
    r.grade = coop_crew::Job::grade_for(r.score);
}

// A gathering of guards: the middle of the biggest group within reach of one of them, or nothing.
struct Spot {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int people = 0;
};
inline std::optional<Spot> gathering(const std::vector<Spot>& people, int least = 3, float reach = 35.0f) {
    Spot best;
    for (const auto& p : people) {
        Spot s;
        for (const auto& q : people)
            if (apart(p.x, p.y, q.x, q.y) < reach && std::fabs(p.z - q.z) < 15.0f) s.x += q.x, s.y += q.y, s.z += q.z, ++s.people;
        if (s.people > best.people) best = s;
    }
    if (best.people < least) return {};
    const auto n = static_cast<float>(best.people);
    best.x /= n, best.y /= n, best.z /= n;
    return best;
}

// How a guard takes one of the two: how long he had him in view, and whether he went for him. Tells whether guards
// treat P2 as an intruder like P1.
struct Look {
    std::uint64_t seenMs = 0, lastMs = 0;
    bool told = false, fights = false;
    enum class News { None, Attacks, Ignores };
    News update(bool sees, bool fighting, std::uint64_t now) {
        const std::uint64_t step = lastMs ? std::min<std::uint64_t>(now - lastMs, 1500) : 0;
        lastMs = now;
        if (sees) seenMs += step;
        if (fighting && !std::exchange(fights, true)) return told = true, News::Attacks;
        if (!fighting && seenMs >= 5000 && !std::exchange(told, true)) return News::Ignores;
        return News::None;
    }
};

struct Shown {
    bool on = false, home = false;
    std::string goal, pay; // Empty: no contract.
    int places = 0, level = 1;
    bool operator==(const Shown& o) const { return on == o.on && home == o.home && goal == o.goal && pay == o.pay && places == o.places && level == o.level; }
};
enum class Order { None, Get, Drop };

template <typename Page, typename Button>
void fill_page(Page& page, const Shown& v, const Button& button) {
    if (!v.on) {
        page.Section("Switched off on the Crew page");
        return;
    }
    if (v.goal.empty()) {
        page.Section("A place you know, and a way to do it. The haul is yours either way");
    } else {
        page.Section(v.goal);
        page.Section(v.pay);
    }
    button(page, v.goal.empty() ? "Get a contract" : "Another contract", Order::Get)
        .Hint("At P1's waypoint on the map, the place P2 marked, or a place you passed. Places with guards are remembered: " + std::to_string(v.places) + " so far");
    if (!v.goal.empty()) button(page, "Drop the contract", Order::Drop).Hint("Costs nothing");
}

} // namespace coop_contract
