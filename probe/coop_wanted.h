#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

// Whose crimes bring the stars, and whom the police go after. Before each player can have a wanted level of his own
// that has to be known, so this only watches and writes it down. No engine calls in here.
namespace coop_wanted {

inline constexpr std::uint64_t kBlameMs = 15000;   // This long ago it can still be the reason: somebody has to call it in.
inline constexpr std::uint64_t kNothingMs = 30000; // After that nobody cares any more.
inline constexpr std::uint64_t kNoteMs = 10000;

// What the police see and do at one moment.
struct View {
    int police = 0, onP1 = 0, onP2 = 0, onBoth = 0; // Those who fight only P1, only P2, or both.
    float nearP1 = -1, nearP2 = -1;                 // Meters to the nearest. Below zero: none.
    bool seesP1 = false, seesP2 = false;            // One of them has a clear line to him.
    bool looked = true; // The two above were asked at all.
    int sent = 0;      // Officers the mod itself has sent after P2 so far.
    bool held = false; // The mod held crimes back since the last look: P1 and P2 hit each other.
};

// What each did last, and when. Zero: never.
struct Acts {
    std::array<std::uint64_t, 2> shot{}, kill{};
    bool lately(std::size_t who, std::uint64_t now) const {
        const auto near = [now](std::uint64_t at) { return at && now - at <= kBlameMs; };
        return near(shot[who]) || near(kill[who]);
    }
    // 0 nobody, 1 P1, 2 P2, 3 both.
    std::size_t blame(std::uint64_t now) const { return (lately(0, now) ? 1u : 0u) + (lately(1, now) ? 2u : 0u); }
    std::string words(std::uint64_t now) const {
        const auto ago = [now](std::uint64_t at) { return at ? std::to_string((now - at) / 1000) + " s ago" : std::string("never"); };
        return "P1 shot " + ago(shot[0]) + ", killed " + ago(kill[0]) + "; P2 shot " + ago(shot[1]) + ", killed " + ago(kill[1]);
    }
};

class Watch {
public:
    Acts acts;
    std::array<int, 4> rises{}, silent{}; // How often stars came, and how often a kill brought nothing. By Acts::blame().

    void shot(std::size_t who, std::uint64_t now) { acts.shot[who] = now; }
    void killed(std::size_t who, bool police, std::uint64_t now) {
        acts.kill[who] = now;
        if (!pending_) pending_ = Pending{who, police, now};
        else if (pending_->who != who) pending_->mixed = true;
    }

    // Once in a while, with what is seen. A line for the log, or nothing. Below zero, the score is not known.
    std::string update(int level, int score, const View& v, float apart, std::uint64_t now) {
        const std::uint64_t passed = lastMs_ ? std::min<std::uint64_t>(now - lastMs_, 3000) : 0;
        lastMs_ = now;
        if (v.held) heldMs_ = now;
        if (v.looked) sight_[(v.seesP1 ? 1u : 0u) + (v.seesP2 ? 2u : 0u)] += passed;
        if (!level_) { // The first look. Stars from before say nothing.
            level_ = level, score_ = score, sinceMs_ = startMs_ = notedMs_ = now, most_ = level;
            return {};
        }
        std::string out;
        char text[200];
        const int before = *level_, scoreBefore = std::exchange(score_, score);
        const bool scoreUp = score > scoreBefore && scoreBefore >= 0;
        if (level != before) {
            if (!before) startMs_ = now, most_ = 0;
            most_ = std::max(most_, level);
            std::snprintf(text, sizeof(text), "%d -> %d stars after %d s (score %d). ", before, level, static_cast<int>((now - sinceMs_) / 1000), score);
            out = text;
            if (level > before) {
                const auto by = acts.blame(now);
                ++rises[by];
                out += acts.words(now) + ". So: " + kWho[by] + ". ";
            }
            out += around(v, apart);
            if (before) out += ". " + sight();
            if (!level) {
                std::snprintf(text, sizeof(text), ". Over after %d s, %d at most. Stars came after P1 alone %d, P2 alone %d, both %d, neither %d times", static_cast<int>((now - startMs_) / 1000), most_, rises[1], rises[2],
                              rises[3], rises[0]);
                out += text;
            }
            level_ = level, sinceMs_ = notedMs_ = now, sight_ = {};
        } else if (scoreUp) {
            std::snprintf(text, sizeof(text), "score %d -> %d at %d stars. ", scoreBefore, score, level);
            out = text + acts.words(now) + ". So: " + kWho[acts.blame(now)];
        } else if (level && now - notedMs_ >= kNoteMs) {
            notedMs_ = now;
            std::snprintf(text, sizeof(text), "%d stars for %d s (score %d). ", level, static_cast<int>((now - sinceMs_) / 1000), score);
            out = text + around(v, apart) + ". " + sight();
        }
        if (pending_) {
            if (level > before || scoreUp || pending_->mixed || before) { // It did bring something, or nobody could tell.
                pending_.reset();
            } else if (now - pending_->at >= kNothingMs) {
                ++silent[pending_->who + 1];
                std::snprintf(text, sizeof(text), "no star in the 30 s after P%d killed %s. ", static_cast<int>(pending_->who) + 1, pending_->police ? "a police officer" : "somebody");
                if (out.empty()) out = text + around(v, apart) + (heldMs_ && now - heldMs_ < kNothingMs + 2000 ? ". The mod held crimes back in that time" : "");
                pending_.reset();
            }
        }
        return out;
    }

private:
    struct Pending {
        std::size_t who;
        bool police;
        std::uint64_t at;
        bool mixed = false;
    };
    static constexpr std::array<const char*, 4> kWho{"neither", "P1", "P2", "both"};

    static std::string around(const View& v, float apart) {
        char text[200];
        std::snprintf(text, sizeof(text), "Police %d: %d fight P1, %d P2, %d both. Nearest to P1 %.0f m, to P2 %.0f m, players %.0f m apart", v.police, v.onP1, v.onP2, v.onBoth, v.nearP1, v.nearP2, apart);
        if (v.sent) return text + (", " + std::to_string(v.sent)) + " sent after P2 by the mod so far";
        return text;
    }
    std::string sight() const {
        char text[120];
        const auto s = [this](std::size_t i) { return static_cast<int>(sight_[i] / 1000); };
        std::snprintf(text, sizeof(text), "Clear line to P1 only %d s, P2 only %d s, both %d s, neither %d s", s(1), s(2), s(3), s(0));
        return text;
    }

    std::optional<int> level_;
    std::optional<Pending> pending_;
    std::array<std::uint64_t, 4> sight_{}; // Since the stars last changed.
    std::uint64_t lastMs_ = 0, sinceMs_ = 0, startMs_ = 0, notedMs_ = 0, heldMs_ = 0;
    int score_ = -1, most_ = 0;
};

} // namespace coop_wanted
