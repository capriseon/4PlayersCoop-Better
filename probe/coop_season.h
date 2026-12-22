#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

// One long head to head out of everything that has a winner anyway. No engine calls in here.
namespace coop_season {

// All of it so far, as the book has it: P1 and P2.
struct Totals {
    std::array<int, 2> carried{}, races{}, tracks{}, cars{};
};

struct Season {
    static constexpr int kGoal = 15;
    static constexpr int kCarried = 2, kRace = 1, kTrack = 2, kCar = 1; // Points.
    int number = 1;
    std::array<int, 2> points{}, won{};

    struct News {
        std::array<int, 2> gained{};
        int winner = -1;
        std::array<int, 2> final{};
        bool any() const { return gained[0] || gained[1]; }
    };
    // What is new since the last time counts. The first time only looks.
    News update(const Totals& t, bool on) {
        News news;
        const auto before = std::exchange(seen_, t);
        if (!before || !on) return news;
        for (std::size_t i = 0; i < 2; ++i) {
            const auto more = [i](const std::array<int, 2>& now, const std::array<int, 2>& then) { return std::max(now[i] - then[i], 0); };
            news.gained[i] = kCarried * more(t.carried, before->carried) + kRace * more(t.races, before->races) + kTrack * more(t.tracks, before->tracks) + kCar * more(t.cars, before->cars);
            points[i] += news.gained[i];
        }
        if (std::max(points[0], points[1]) < kGoal || points[0] == points[1]) return news; // Even at the end: the next point decides.
        news.winner = points[1] > points[0] ? 1 : 0;
        news.final = points;
        ++won[static_cast<std::size_t>(news.winner)];
        ++number;
        points = {};
        return news;
    }

    void write(std::string& out) const {
        if (number == 1 && !points[0] && !points[1]) return;
        char text[96];
        std::snprintf(text, sizeof(text), "season = %d %d %d %d %d\n", number, points[0], points[1], won[0], won[1]);
        out += text;
    }
    bool read(const std::string& key, const std::string& value) {
        if (key != "season") return false;
        std::istringstream from(value);
        int n = 0, a = 0, b = 0, c = 0, d = 0;
        if (from >> n >> a >> b >> c >> d) {
            number = std::clamp(n, 1, 100000);
            points = {std::clamp(a, 0, kGoal + 10), std::clamp(b, 0, kGoal + 10)};
            won = {std::clamp(c, 0, 100000), std::clamp(d, 0, 100000)};
        }
        return true;
    }
    std::string score() const {
        char text[64];
        std::snprintf(text, sizeof(text), "P1  %d : %d  P2", points[0], points[1]);
        return text;
    }

private:
    std::optional<Totals> seen_;
};

inline std::string words(const Season& s, const Season::News& n) {
    char text[96];
    if (n.winner >= 0) std::snprintf(text, sizeof(text), "P%d wins season %d, %d : %d. P%d drives!", n.winner + 1, s.number - 1, n.final[0], n.final[1], 2 - n.winner);
    else if (n.gained[0] && n.gained[1]) std::snprintf(text, sizeof(text), "+%d for P1, +%d for P2. Season: %d : %d", n.gained[0], n.gained[1], s.points[0], s.points[1]);
    else std::snprintf(text, sizeof(text), "+%d for P%d. Season: %d : %d", n.gained[0] + n.gained[1], n.gained[0] ? 1 : 2, s.points[0], s.points[1]);
    return text;
}

} // namespace coop_season
