#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Race tracks: a row of gates marked on a drive, with the best time of each player.
// No engine calls in here: those are in coop_track.inl.
namespace coop_track {

struct Gate {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline float apart(const Gate& a, float x, float y) { return std::hypot(a.x - x, a.y - y); }

struct Track {
    static constexpr std::size_t kLeast = 3, kMost = 10;
    static constexpr float kApart = 25.0f; // Metres between two gates.
    std::vector<Gate> gates;
    std::array<int, 2> best{}; // Milliseconds. 0: never finished.

    bool add(float x, float y, float z) {
        if (gates.size() >= kMost || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
        if (!gates.empty() && apart(gates.back(), x, y) < kApart) return false;
        gates.push_back({x, y, z});
        return true;
    }
    float length() const {
        float all = 0.0f;
        for (std::size_t i = 1; i < gates.size(); ++i) all += apart(gates[i], gates[i - 1].x, gates[i - 1].y);
        return all;
    }
};

// Where the next gate is as the camera looks. Nothing goes on the map: every session with a blip of the mod's went down.
inline std::string way(float right, float ahead) {
    char text[48];
    const float far = std::hypot(right, ahead);
    const char* side = ahead >= std::fabs(right) ? "ahead" : -ahead > std::fabs(right) ? "behind you" : right > 0 ? "to the right" : "to the left";
    std::snprintf(text, sizeof(text), "%.0f m %s", far, side);
    return text;
}

inline std::string clock(int ms) {
    char words[24];
    std::snprintf(words, sizeof(words), "%d:%02d.%d", ms / 60000, ms / 1000 % 60, ms / 100 % 10);
    return words;
}

// Kept in the same file as the safe house.
struct Library {
    static constexpr std::size_t kMost = 6;
    std::vector<Track> tracks;
    std::array<int, 2> wins{};

    void write(std::string& out) const {
        char text[96];
        if (wins[0] || wins[1]) {
            std::snprintf(text, sizeof(text), "track_wins = %d %d\n", wins[0], wins[1]);
            out += text;
        }
        for (const auto& t : tracks) {
            std::snprintf(text, sizeof(text), "track = %d %d %zu", t.best[0], t.best[1], t.gates.size());
            out += text;
            for (const auto& g : t.gates) {
                std::snprintf(text, sizeof(text), " %.1f %.1f %.1f", g.x, g.y, g.z);
                out += text;
            }
            out += '\n';
        }
    }
    bool read(const std::string& key, const std::string& value) {
        std::istringstream from(value);
        const auto time = [](int v) { return std::clamp(v, 0, 3600000); };
        if (key == "track_wins") {
            int a = 0, b = 0;
            if (from >> a >> b) wins = {std::clamp(a, 0, 1000000), std::clamp(b, 0, 1000000)};
            return true;
        }
        if (key != "track") return false;
        Track t;
        std::size_t count = 0;
        if (tracks.size() >= kMost || !(from >> t.best[0] >> t.best[1] >> count) || count > Track::kMost) return true;
        t.best = {time(t.best[0]), time(t.best[1])};
        for (Gate g; t.gates.size() < count && from >> g.x >> g.y >> g.z;)
            if (!(std::fabs(g.x) < 100000.0f && std::fabs(g.y) < 100000.0f && std::fabs(g.z) < 100000.0f) || !t.add(g.x, g.y, g.z)) return true;
        if (t.gates.size() == count && count >= Track::kLeast) tracks.push_back(std::move(t));
        return true;
    }
};

// One race. Somebody who is at the start on GO takes part. Alone it is a race against the clock.
class Run {
public:
    static constexpr float kThrough = 16.0f, kHigh = 12.0f, kStart = 35.0f; // Metres.
    static constexpr std::uint64_t kLongestMs = 1200000, kWaitMs = 60000;   // For the second one, once the first is there.
    enum class State { Off, Ready, Running } state = State::Off;
    Track track;
    std::array<std::size_t, 2> next{};
    std::array<int, 2> took{}; // Milliseconds, once there.
    std::array<bool, 2> in{};

    void choose(Track t) { *this = {}, track = std::move(t), state = State::Ready; }
    void stop() { state = State::Off; }
    bool at_start(float x, float y, float z) const {
        return state == State::Ready && !track.gates.empty() && apart(track.gates[0], x, y) < kStart && std::fabs(track.gates[0].z - z) < kHigh * 2.0f;
    }
    bool go(std::array<bool, 2> there, std::uint64_t now) {
        if (state != State::Ready || (!there[0] && !there[1])) return false;
        in = there, next = {1, 1}, took = {};
        startedMs_ = now, firstMs_ = 0;
        state = State::Running;
        return true;
    }
    int time(std::uint64_t now) const { return state == State::Running ? static_cast<int>(now - startedMs_) : 0; }

    struct News {
        std::array<bool, 2> gate{}, there{}; // Went through one, and through the last one.
        bool over = false;
        int winner = -1;                     // Only when both took part.
        std::array<bool, 2> best{};          // A new best time.
    };
    News update(const std::array<Gate, 2>& at, std::uint64_t now) {
        News news;
        if (state != State::Running) return news;
        for (std::size_t i = 0; i < 2; ++i) {
            if (!in[i] || took[i] || !std::isfinite(at[i].x) || !std::isfinite(at[i].y) || !std::isfinite(at[i].z)) continue;
            const auto& g = track.gates[next[i]];
            if (apart(g, at[i].x, at[i].y) > kThrough || std::fabs(g.z - at[i].z) > kHigh) continue;
            news.gate[i] = true;
            if (++next[i] < track.gates.size()) continue;
            news.there[i] = true;
            took[i] = std::max(1, static_cast<int>(now - startedMs_));
            if (!firstMs_) firstMs_ = now;
            if (!track.best[i] || took[i] < track.best[i]) track.best[i] = took[i], news.best[i] = true;
        }
        const bool all = (!in[0] || took[0]) && (!in[1] || took[1]);
        if (!all && !(firstMs_ && now - firstMs_ > kWaitMs) && now - startedMs_ < kLongestMs) return news;
        news.over = true;
        if (in[0] && in[1] && (took[0] || took[1])) news.winner = !took[1] || (took[0] && took[0] <= took[1]) ? 0 : 1;
        state = State::Off;
        return news;
    }

private:
    std::uint64_t startedMs_ = 0, firstMs_ = 0;
};

enum class Order { None, New, Save, Discard, Stop, Race, Delete };
inline constexpr std::size_t kPerTrack = 10; // An order for a track is order + kPerTrack * (its number + 1).

struct Shown {
    bool on = false, recording = false, racing = false;
    std::size_t gates = 0;
    std::vector<std::pair<std::string, std::string>> tracks; // What it is, and the best times.
    bool operator==(const Shown& o) const { return on == o.on && recording == o.recording && racing == o.racing && gates == o.gates && tracks == o.tracks; }
};
inline std::string describe(const Track& t, std::size_t number) {
    char words[80];
    std::snprintf(words, sizeof(words), "Track %zu: %zu gates, %.1f km", number + 1, t.gates.size(), t.length() / 1000.0f);
    return words;
}
inline std::string best_times(const Track& t) {
    return "P1 " + (t.best[0] ? clock(t.best[0]) : std::string("-")) + "  P2 " + (t.best[1] ? clock(t.best[1]) : std::string("-"));
}

} // namespace coop_track
