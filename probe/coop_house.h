#pragma once

#include "coop_contract.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// A place of their own. No engine calls in here: those are in coop_house.inl.
namespace coop_house {

// What the menu can ask for.
enum class Order { None, Settle, Forget, Board, Dark, Morning, Contract, Drop };

struct Spot {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// Everything that is remembered from one evening to the next. A small text file next to coop.ini, one thing per line.
struct Book {
    static constexpr std::size_t kGuns = 12;
    std::optional<Spot> home;
    std::vector<std::uint32_t> guns; // P2's.
    std::string look;                // The story character P2 plays, by name. Empty: the usual one.
    int jobs = 0, unseen = 0;
    char best = 0;
    struct {
        char grade = 0;
        int score = 0, seconds = 0, people = 0;
        bool noticed = false;
    } last;
    std::array<int, 2> carried{}, races{};
    int earned = 0, waiting = 0; // Paid so far, and what lies at home.
    int contracts = 0, level = 1;
    coop_contract::Places places;

    std::string write() const {
        std::string out = "# What the co-op mod remembers: the safe house, P2's guns, how the jobs went and the places you know.\n";
        const auto line = [&](const char* format, auto... values) {
            char text[256];
            std::snprintf(text, sizeof(text), format, values...);
            out += text;
            out += '\n';
        };
        if (home) line("home = %.2f %.2f %.2f", home->x, home->y, home->z);
        if (!guns.empty()) {
            out += "guns =";
            for (const auto gun : guns) {
                char hex[16];
                std::snprintf(hex, sizeof(hex), " %08X", static_cast<unsigned>(gun));
                out += hex;
            }
            out += '\n';
        }
        if (!look.empty()) out += "look = " + look + '\n';
        if (jobs) line("jobs = %d %d %c", jobs, unseen, best ? best : '-');
        if (last.grade) line("last = %c %d %d %d %d", last.grade, last.score, last.seconds, last.people, last.noticed ? 1 : 0);
        if (carried[0] || carried[1]) line("carried = %d %d", carried[0], carried[1]);
        if (races[0] || races[1]) line("races = %d %d", races[0], races[1]);
        if (earned || waiting) line("money = %d %d", earned, waiting);
        if (contracts || level > 1) line("contracts = %d %d", contracts, level);
        for (const auto& p : places.all()) line("place = %.1f %.1f %.1f %d %d %c", p.x, p.y, p.z, p.people, p.jobs, p.best ? p.best : '-');
        return out;
    }

    // A line that makes no sense is left out, the others still count.
    static Book read(std::istream& in) {
        Book b;
        const auto fine = [](float v) { return std::isfinite(v) && std::fabs(v) < 100000.0f; };
        const auto count = [](int v) { return std::clamp(v, 0, 10000000); };
        const auto grade = [](char c) { return coop_contract::Places::rank(c) ? c : char{0}; };
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto equals = line.find(" = ");
            if (line.empty() || line[0] == '#' || equals == std::string::npos) continue;
            const std::string key = line.substr(0, equals), value = line.substr(equals + 3);
            std::istringstream from(value);
            if (key == "home") {
                Spot s;
                if (from >> s.x >> s.y >> s.z && fine(s.x) && fine(s.y) && fine(s.z)) b.home = s;
            } else if (key == "guns") {
                for (std::string hex; from >> hex && b.guns.size() < kGuns;)
                    if (const auto gun = static_cast<std::uint32_t>(std::strtoul(hex.c_str(), nullptr, 16))) b.keep_gun(gun);
            } else if (key == "look") {
                b.look = value.substr(0, 48);
            } else if (key == "jobs") {
                int jobs = 0, unseen = 0;
                char best = 0;
                if (from >> jobs >> unseen >> best) b.jobs = count(jobs), b.unseen = std::min(count(unseen), b.jobs), b.best = grade(best);
            } else if (key == "last") {
                char g = 0;
                int score = 0, seconds = 0, people = 0, noticed = 0;
                if (from >> g >> score >> seconds >> people >> noticed && grade(g)) b.last = {g, std::clamp(score, 0, 100), count(seconds), count(people), noticed != 0};
            } else if (key == "carried" || key == "races" || key == "money" || key == "contracts") {
                int one = 0, two = 0;
                if (!(from >> one >> two)) continue;
                one = count(one), two = count(two);
                if (key == "carried") b.carried = {one, two};
                else if (key == "races") b.races = {one, two};
                else if (key == "money") b.earned = one, b.waiting = std::min(two, 100000);
                else b.contracts = one, b.level = std::clamp(two, 1, 99);
            } else if (key == "place") {
                coop_contract::Place p;
                char best = 0;
                if (from >> p.x >> p.y >> p.z >> p.people >> p.jobs >> best && fine(p.x) && fine(p.y) && fine(p.z) && b.places.all().size() < coop_contract::Places::kMost) {
                    p.people = std::clamp(p.people, 0, 40), p.jobs = count(p.jobs), p.best = grade(best);
                    b.places.add(p);
                }
            }
        }
        return b;
    }
    bool keep_gun(std::uint32_t gun) {
        if (!gun || guns.size() >= kGuns || std::find(guns.begin(), guns.end(), gun) != guns.end()) return false;
        guns.push_back(gun);
        return true;
    }
    void job(const coop_crew::Job::Result& r) {
        ++jobs;
        unseen += !r.noticed;
        if (!best || coop_contract::Places::better(r.grade, best)) best = r.grade;
        last = {r.grade, r.score, r.seconds, r.sides[0].kills + r.sides[1].kills + r.tied, r.noticed};
    }
};

// Both of them at home, on foot. Coming in takes a moment, and stepping out for a second is not leaving.
struct Visit {
    static constexpr float kRoom = 9.0f, kYard = 22.0f, kHigh = 5.0f; // Metres. Height keeps the flat upstairs from being home as well.
    static constexpr std::uint64_t kSettleMs = 1200, kLeaveMs = 1500;
    bool home = false;
    std::uint64_t sinceMs = 0, turnMs = 0;
    enum class News { None, Arrived, Left };

    static bool within(const Spot& s, float x, float y, float z, float reach) {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::hypot(x - s.x, y - s.y) < reach && std::fabs(z - s.z) < kHigh;
    }
    // `inside`: both within the room. `about`: both still in the yard.
    News update(bool inside, bool about, std::uint64_t now) {
        const bool turning = home ? !about : inside;
        if (!turning) {
            turnMs = 0;
            return News::None;
        }
        if (!turnMs) turnMs = now;
        if (now - turnMs < (home ? kLeaveMs : kSettleMs)) return News::None;
        home = !home;
        sinceMs = now;
        turnMs = 0;
        return home ? News::Arrived : News::Left;
    }
};

// The police give up when both stay at home and nobody is after them. More stars take longer.
struct LieLow {
    static constexpr std::uint64_t kStarMs = 15000;
    std::uint64_t sinceMs = 0;
    int stars = 0;

    static std::uint64_t needs(int stars) { return kStarMs * static_cast<std::uint64_t>(std::clamp(stars, 1, 5)); }
    // True once: now they are gone.
    bool update(bool home, int wanted, bool chased, std::uint64_t now) {
        if (!home || wanted <= 0 || chased || wanted > stars) sinceMs = 0;
        stars = wanted;
        if (!home || wanted <= 0 || chased) return false;
        if (!sinceMs) sinceMs = now;
        if (now - sinceMs < needs(wanted)) return false;
        sinceMs = 0;
        return true;
    }
    int left(std::uint64_t now) const { return sinceMs ? static_cast<int>((needs(stars) - std::min(needs(stars), now - sinceMs) + 999) / 1000) : 0; }
};

// Some health at a time, for as long as they are at home.
inline std::optional<int> rested(int health, int most) {
    if (health <= 0 || most <= 0 || health >= most) return {};
    return std::min(most, health + std::max(1, most / 12));
}

// Black for a moment while the clock is put forward.
struct Nap {
    static constexpr std::uint64_t kCloseMs = 900, kDarkMs = 1100, kOpenMs = 1200;
    std::uint64_t startedMs = 0;
    int hour = 0;
    bool set = false;

    void start(int to, std::uint64_t now) { startedMs = now, hour = to, set = false; }
    bool running(std::uint64_t now) const { return startedMs && now - startedMs < kCloseMs + kDarkMs + kOpenMs; }
    float dark(std::uint64_t now) const {
        if (!running(now)) return 0.0f;
        const auto t = now - startedMs;
        if (t < kCloseMs) return static_cast<float>(t) / kCloseMs;
        if (t < kCloseMs + kDarkMs) return 1.0f;
        return 1.0f - static_cast<float>(t - kCloseMs - kDarkMs) / kOpenMs;
    }
    // True once, when nothing can be seen.
    bool due(std::uint64_t now) { return running(now) && now - startedMs >= kCloseMs + 200 && !std::exchange(set, true); }
};
inline constexpr int kDarkHour = 22, kMorningHour = 7;

inline std::string money(int dollars) {
    std::string digits = std::to_string(std::max(dollars, 0));
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) digits.insert(static_cast<std::size_t>(at), ",");
    return "$" + digits;
}
// "340 m" or "2.1 km", in steps, so that it does not change with every step they take.
inline std::string distance(float metres) {
    char words[24];
    if (metres < 1000.0f) std::snprintf(words, sizeof(words), "%d m", static_cast<int>(metres / 10.0f + 0.5f) * 10);
    else std::snprintf(words, sizeof(words), "%.1f km", metres / 1000.0f);
    return words;
}

// What the menu shows. Only changes when something really did, because the menu is built anew then.
struct Shown {
    bool house = false, contracts = false; // Switched on.
    bool settled = false, home = false;
    std::string waiting; // Money at home.
    std::string goal, pay, where;
    int places = 0;
    bool operator==(const Shown& o) const {
        return house == o.house && contracts == o.contracts && settled == o.settled && home == o.home && waiting == o.waiting &&
               goal == o.goal && pay == o.pay && where == o.where && places == o.places;
    }
};

// The page in the menu. `button(page, label, order)` adds a row.
template <typename Page, typename Button>
void fill_page(Page& page, const Shown& v, const Button& button) {
    if (!v.waiting.empty()) page.Section(v.waiting + " waits for you at home");
    if (v.house) {
        button(page, v.settled ? "Move the safe house here" : "Make this our safe house", Order::Settle)
            .Hint("Stand together on foot, where you want it. It gets a blip, and it is there again next time");
        if (v.settled) {
            button(page, "Show the board", Order::Board).Hint("Your jobs, the money, and who carried. It also comes up when you get home");
            button(page, "Wait until it is dark", Order::Dark).Hint("At home together, with nobody after you. Puts the clock at 22:00");
            button(page, "Wait until morning", Order::Morning).Hint("At home together, with nobody after you. Puts the clock at 7:00");
        }
    } else {
        page.Section("The safe house is switched off on the Crew page");
    }
    if (v.contracts) {
        if (!v.goal.empty()) {
            page.Section("Contract: " + v.goal);
            page.Section(v.pay + "  |  " + v.where);
        }
        button(page, v.goal.empty() ? "Get a contract" : "Another contract", Order::Contract)
            .Hint("At P1's waypoint on the map, at the place P2 marked, or at a place you know. You know " + std::to_string(v.places) + (v.places == 1 ? " place" : " places"));
        if (!v.goal.empty()) button(page, "Drop the contract", Order::Drop).Hint("Costs nothing");
    } else {
        page.Section("Contracts are switched off on the Crew page");
    }
    if (v.house && v.settled) button(page, "Give up the safe house", Order::Forget).Hint("Your jobs, money and P2's guns stay in the book");
}

} // namespace coop_house
