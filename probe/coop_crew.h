#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Working as a crew: a score for a job done together, P2's bag, carrying people, roles, races and chaos.
// No engine calls in here. Those are in coop_crew.inl.
namespace coop_crew {

// What P2 is good at.
enum class Role { None, Ghost, Heavy, Sniper, Driver };
inline constexpr char role_setting[] = "p2_role";
inline constexpr std::array<const char*, 5> role_keys{"none", "ghost", "heavy", "sniper", "driver"};
inline constexpr std::array<const char*, 5> role_labels{"None", "Ghost", "Heavy", "Sniper", "Driver"};
inline Role next(Role r) { return static_cast<Role>((static_cast<int>(r) + 1) % 5); }
inline int most_health(Role r, int normal) {
    return r == Role::Heavy ? normal * 7 / 4 : r == Role::Ghost || r == Role::Sniper ? normal * 9 / 10 : normal;
}
inline float move_rate(Role r) { return r == Role::Ghost ? 1.10f : r == Role::Heavy ? 0.93f : 1.0f; }
inline float sight(Role r, float fov) { return r == Role::Sniper && fov < 45.0f ? fov * 0.70f : fov; }
inline int car_power(Role r, int power) { return r == Role::Driver ? std::min(power + 20, 60) : power; }

// How a job went: everybody the two marked, from the first mark to the last one down.
struct Job {
    struct Side {
        int kills = 0, quiet = 0, heads = 0, hurt = 0;
        int points() const { return kills * 2 + quiet + heads; }
    };
    std::array<Side, 2> sides{};
    int tied = 0;
    int bodies = 0, found = 0, hidden = 0; // Left behind, seen by a guard, and dragged out of sight.

    void down(int who, bool quiet, bool head) {
        if (who < 0 || who > 1) return;
        auto& s = sides[static_cast<std::size_t>(who)];
        ++s.kills;
        s.quiet += quiet;
        s.heads += head;
    }
    void lost(int who, int health) { sides[static_cast<std::size_t>(who)].hurt += std::max(health, 0); }

    struct Result {
        int score = 0;
        char grade = 'D';
        int carried = -1; // Who did clearly more, or -1.
        std::array<Side, 2> sides{};
        int tied = 0, seconds = 0;
        int bodies = 0, found = 0, hidden = 0;
        bool noticed = false;
    };
    static char grade_for(int score) { return score >= 92 ? 'S' : score >= 78 ? 'A' : score >= 60 ? 'B' : score >= 40 ? 'C' : 'D'; }
    Result finish(bool noticed, std::uint64_t tookMs) const {
        Result r;
        r.sides = sides, r.tied = tied, r.noticed = noticed;
        r.bodies = bodies, r.found = found, r.hidden = hidden;
        r.seconds = static_cast<int>(tookMs / 1000);
        const int kills = sides[0].kills + sides[1].kills, people = std::max(kills + tied, 1);
        const int quiet = sides[0].quiet + sides[1].quiet + tied, heads = sides[0].heads + sides[1].heads;
        float score = 100.0f;
        if (noticed) score -= 25.0f;
        score -= 25.0f * static_cast<float>(people - std::min(quiet, people)) / static_cast<float>(people);
        score -= std::min(20.0f, static_cast<float>(sides[0].hurt + sides[1].hurt) * 0.08f);
        // Half a minute each is a good pace. Planning is worth taking time for, so slow costs little.
        score -= std::clamp((static_cast<float>(r.seconds) / static_cast<float>(people) - 30.0f) * 0.4f, 0.0f, 15.0f);
        score += 5.0f * static_cast<float>(heads) / static_cast<float>(people);
        score += static_cast<float>(std::min(hidden * 3, 9) - std::min(found * 7, 21));
        r.score = std::clamp(static_cast<int>(std::lround(score)), 0, 100);
        r.grade = grade_for(r.score);
        const int a = sides[0].points(), b = sides[1].points();
        if (std::abs(a - b) >= 2) r.carried = b > a ? 1 : 0;
        return r;
    }
};

// Time slows down for a moment, then eases back.
struct SlowMoment {
    static constexpr std::uint64_t kEaseMs = 350, kAgainMs = 7000;
    std::uint64_t startedMs = 0, lengthMs = 0;
    float slow = 1.0f, now_ = 1.0f;

    bool start(float speed, std::uint64_t ms, std::uint64_t now) {
        if (startedMs && now - startedMs < kAgainMs) return false;
        startedMs = now, lengthMs = ms, slow = speed;
        return true;
    }
    // The speed of time to set, when it changes.
    std::optional<float> update(std::uint64_t now, float usual = 1.0f) {
        float want = usual;
        if (startedMs && now - startedMs < lengthMs + kEaseMs) {
            const auto t = now - startedMs;
            want = t < lengthMs ? std::min(slow, usual) : slow + (usual - slow) * static_cast<float>(t - lengthMs) / kEaseMs;
        }
        if (std::fabs(want - now_) < 0.02f && (want != usual || now_ == usual)) return {};
        now_ = want;
        return want;
    }
};

// What P2 carries for the two of them. Each thing goes to P1 once they stand together, and the game itself puts
// it with P1's belongings, so it can be sold like everything else he takes.
class Bag {
public:
    static constexpr std::size_t kMost = 15;
    static constexpr std::uint64_t kCheckMs = 400, kEachMs = 450, kWaitMs = 25000;
    enum class State { Taken, Carried, Offered };
    struct Item {
        std::uint64_t lo = 0, hi = 0;
        std::uint32_t model = 0;
        State state = State::Taken;
        std::uint64_t sinceMs = 0;
        int offers = 0;
        bool pickup = false; // Collected by walking over it.
        bool ours = false;   // Kept alive by the mod.
    };

    bool has(std::uint64_t lo, std::uint64_t hi) const {
        return std::any_of(items_.begin(), items_.end(), [&](const Item& i) { return i.lo == lo && i.hi == hi; });
    }
    bool full() const { return carried() >= kMost; }
    std::size_t carried() const {
        return static_cast<std::size_t>(std::count_if(items_.begin(), items_.end(), [](const Item& i) { return i.state != State::Offered; }));
    }
    std::size_t offered() const { return items_.size() - carried(); }
    void add(Item item, std::uint64_t now) {
        item.state = State::Taken;
        item.sinceMs = now;
        items_.push_back(item);
    }
    std::vector<Item>& items() { return items_; }

    // Both stand still together: is it time for the next thing?
    Item* next(bool together, std::uint64_t now) {
        if (!together) {
            togetherMs_ = 0;
            return nullptr;
        }
        if (!togetherMs_) togetherMs_ = now;
        if (now - togetherMs_ < 700 || now - lastMs_ < kEachMs || offered() >= 4) return nullptr;
        for (auto& i : items_) {
            if (i.state != State::Carried) continue;
            lastMs_ = now;
            i.state = State::Offered;
            i.sinceMs = now;
            ++i.offers;
            return &i;
        }
        return nullptr;
    }
    int delivered = 0;
    bool holdBack = false; // Until they are home.

private:
    std::vector<Item> items_;
    std::uint64_t togetherMs_ = 0, lastMs_ = 0;
};

// Kinds of things P1 was seen taking. P2 can take the same kinds afterwards.
class Learned {
public:
    bool knows(std::uint32_t model) const { return std::binary_search(models_.begin(), models_.end(), model); }
    bool learn(std::uint32_t model) {
        const auto it = std::lower_bound(models_.begin(), models_.end(), model);
        if (!model || models_.size() >= 400 || (it != models_.end() && *it == model)) return false;
        models_.insert(it, model);
        return true;
    }
    void forget(std::uint32_t model) {
        const auto it = std::lower_bound(models_.begin(), models_.end(), model);
        if (it != models_.end() && *it == model) models_.erase(it);
    }
    const std::vector<std::uint32_t>& models() const { return models_; }

private:
    std::vector<std::uint32_t> models_;
};

// A race to the marked place: 3-2-1-go with a mark further away starts one.
struct Race {
    static constexpr float kThere = 6.0f, kFar = 30.0f;
    static constexpr std::uint64_t kLongestMs = 600000;
    bool ready = false, running = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    std::uint64_t startedMs = 0;
    std::array<int, 2> wins{};

    void prepare(float px, float py, float pz) { ready = true, running = false, x = px, y = py, z = pz; }
    void go(std::uint64_t now) {
        if (!std::exchange(ready, false)) return;
        running = true;
        startedMs = now;
    }
    void cancel() { ready = running = false; }
    // Who got there, or -1.
    int update(float p1, float p2, std::uint64_t now) {
        if (!running) return -1;
        if (now - startedMs > kLongestMs) cancel();
        const bool one = p1 < kThere, two = p2 < kThere;
        if (!one && !two) return -1;
        running = false;
        const int who = one && two ? (p1 <= p2 ? 0 : 1) : one ? 0 : 1;
        ++wins[static_cast<std::size_t>(who)];
        return who;
    }
};

// Limps when badly hurt, until clearly better.
struct Limp {
    bool on = false;
    bool update(int health, int most) { // True when it changed.
        const bool want = health > 0 && most > 0 && health * 100 < most * (on ? 50 : 33);
        return std::exchange(on, want) != want;
    }
};

// Every now and then something happens to the whole world.
struct Chaos {
    enum class Event { None, LowGravity, SlowTime, Panic, JumpingCars, Storm, Fast };
    static constexpr std::array<const char*, 7> names{"", "Low gravity!", "Slow motion!", "Everybody panics!", "Jumping cars!", "Storm!", "Super speed!"};
    static constexpr std::uint64_t kEveryMs = 70000, kLastsMs = 22000;
    Event event = Event::None, last = Event::None;
    std::uint64_t nextMs = 0, untilMs = 0, pulseMs = 0;

    enum class Step { Nothing, Begin, End };
    Step update(bool on, unsigned dice, std::uint64_t now) {
        if (event != Event::None && (!on || now >= untilMs)) {
            last = std::exchange(event, Event::None);
            nextMs = now + kEveryMs;
            return Step::End;
        }
        if (!on) nextMs = 0;
        if (!on || event != Event::None) return Step::Nothing;
        if (!nextMs) nextMs = now + 15000;
        if (now < nextMs) return Step::Nothing;
        event = static_cast<Event>(1 + dice % 6);
        if (event == last) event = static_cast<Event>(1 + (dice + 1) % 6);
        untilMs = now + kLastsMs;
        pulseMs = 0;
        return Step::Begin;
    }
    bool pulse(std::uint64_t every, std::uint64_t now) {
        if (pulseMs && now - pulseMs < every) return false;
        pulseMs = now;
        return true;
    }
};

// People with their hands up stay only while somebody keeps an eye on them.
struct Watched {
    static constexpr std::uint64_t kNervousMs = 6000, kRunMs = 12000;
    std::uint64_t seenMs = 0;
    enum class Mood { Calm, Nervous, Runs };
    Mood update(bool seen, std::uint64_t now) {
        if (seen || !seenMs) seenMs = now;
        const auto alone = now - seenMs;
        return alone > kRunMs ? Mood::Runs : alone > kNervousMs ? Mood::Nervous : Mood::Calm;
    }
};
// (dx, dy) from the watcher, who looks along the unit vector (fx, fy).
inline bool in_view(float dx, float dy, float fx, float fy, float reach) {
    const float d = std::hypot(dx, dy);
    return d < 2.5f || (d < reach && (dx * fx + dy * fy) > d * 0.5f);
}

} // namespace coop_crew
