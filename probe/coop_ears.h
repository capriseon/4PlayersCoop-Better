#pragma once
// Sound for two. Two things:
//
// 1. The game listens where its camera is. In split screen that place is P2's in every other frame (coop_scene.h), so the
// game's ears jump to and fro about fifteen times a second, and the further apart you are the worse it sounds. Somewhere in
// the game one of the copies of that place, or one of the callers that ask for it, belongs to the sound. Which one cannot
// be read from the outside. So it is measured: when the ears jump, what comes out of the speakers changes in step with the
// frames. Dither tells how much it does, and Search holds copies back until it stops.
//
// 2. With the ears back at P1, nothing around P2 is heard once he is far away. Shots near him are then played by the mod.
//
// No engine calls and nothing of Windows in here: coop_split_ears.inl listens, coop_ears.inl knows who shoots.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace coop_ears {

// How loud a few milliseconds were, how far to one side and how bright.
struct Block {
    double ms = 0.0; // When it was heard, on the same clock as the frames.
    float level = 0.0f, side = 0.0f, bright = 0.0f; // Logarithms.
    bool silent = true;
};
inline constexpr std::size_t kBlock = 240; // 5 ms at 48 kHz.

// Turns samples into blocks. Nothing of the sound itself is kept.
class Meter {
public:
    // `channels` numbers for every moment, of which the first two are left and right.
    template <typename Out>
    void feed(const float* in, std::size_t frames, int channels, double ms, double rate, const Out& out) {
        for (std::size_t i = 0; i < frames; ++i) {
            const float l = in ? in[i * static_cast<std::size_t>(channels)] : 0.0f, r = in && channels > 1 ? in[i * static_cast<std::size_t>(channels) + 1] : l;
            left_ += l * l, right_ += r * r;
            const float d = (l + r) - last_;
            last_ = l + r;
            edge_ += d * d;
            if (++count_ < kBlock) continue;
            Block b;
            b.ms = ms + static_cast<double>(i) * 1000.0 / rate;
            const double all = left_ + right_;
            b.silent = all < kBlock * 1e-7;
            b.level = static_cast<float>(std::log(all + 1e-9));
            b.side = static_cast<float>(std::log((left_ + 1e-6 * all + 1e-9) / (right_ + 1e-6 * all + 1e-9)));
            b.bright = static_cast<float>(std::log((edge_ + 1e-9) / (all + 1e-9)));
            left_ = right_ = edge_ = 0.0, count_ = 0;
            out(b);
        }
    }

private:
    double left_ = 0.0, right_ = 0.0, edge_ = 0.0;
    float last_ = 0.0f;
    std::size_t count_ = 0;
};

// How much the sound changes in step with whose frame it is, from 0 to 1. What it is late by is not known, so all of
// that is tried. Without any such change it gives about 0.1.
struct Turn { double ms; bool p2; }; // From here on the game holds that player's place.
struct Dither {
    static constexpr double kNoise = 0.10;

    static double measure(const std::vector<Block>& blocks, const std::vector<Turn>& turns) {
        if (blocks.size() < 300 || turns.size() < 30) return -1.0;
        const auto silent = std::count_if(blocks.begin(), blocks.end(), [](const Block& b) { return b.silent; });
        if (static_cast<std::size_t>(silent) * 4 > blocks.size()) return -1.0;
        const double usual = (turns.back().ms - turns.front().ms) / static_cast<double>(turns.size() - 1), step = (blocks.back().ms - blocks.front().ms) / static_cast<double>(blocks.size() - 1);
        if (!(usual > 3.0) || usual > 120.0 || !(step > 0.5)) return -1.0;
        // Only what is as quick as the turns: slower things are the world.
        const auto wide = static_cast<std::size_t>(std::max(2.0, std::round(usual / step)));
        std::array<std::vector<float>, 3> tracks;
        for (std::size_t t = 0; t < tracks.size(); ++t) {
            auto& to = tracks[t];
            to.assign(blocks.size(), 0.0f);
            const auto get = [&](std::size_t i) { return t == 0 ? blocks[i].level : t == 1 ? blocks[i].side : blocks[i].bright; };
            double sum = 0.0;
            std::vector<double> until(blocks.size() + 1, 0.0);
            for (std::size_t i = 0; i < blocks.size(); ++i) until[i + 1] = sum += get(i);
            for (std::size_t i = wide; i + wide < blocks.size(); ++i)
                to[i] = static_cast<float>(get(i) - (until[i + wide + 1] - until[i - wide]) / static_cast<double>(2 * wide + 1));
            // A shot in between must not count for more than everything else.
            std::vector<float> sizes(to.size());
            std::transform(to.begin(), to.end(), sizes.begin(), [](float v) { return std::fabs(v); });
            std::nth_element(sizes.begin(), sizes.begin() + static_cast<std::ptrdiff_t>(sizes.size() / 2), sizes.end());
            const float most = std::max(sizes[sizes.size() / 2] * 3.0f, 1e-6f);
            for (auto& v : to) v = std::clamp(v, -most, most);
        }
        double best = 0.0;
        for (double late = 0.0; late < 2.0 * usual; late += usual / 8.0) {
            std::array<double, 3> with{}, all{};
            double marks = 0.0;
            std::size_t turn = 0;
            for (std::size_t i = wide; i + wide < blocks.size(); ++i) {
                const double when = blocks[i].ms - late;
                while (turn + 1 < turns.size() && turns[turn + 1].ms <= when) ++turn;
                if (when < turns.front().ms || when > turns.back().ms) continue;
                const double sign = turns[turn].p2 ? 1.0 : -1.0;
                marks += 1.0;
                for (std::size_t t = 0; t < 3; ++t) with[t] += sign * tracks[t][i], all[t] += static_cast<double>(tracks[t][i]) * tracks[t][i];
            }
            if (marks < 200.0) continue;
            double sum = 0.0;
            for (std::size_t t = 0; t < 3; ++t) {
                const double r = all[t] > 0.0 ? with[t] / std::sqrt(all[t] * marks) : 0.0;
                sum += r * r;
            }
            best = std::max(best, std::sqrt(sum / 3.0) * 1.7320508 / 1.4142136);
        }
        return std::min(best, 1.0);
    }
};

// Which copies and callers have to keep P1's place so that the sound stays put. Halves what is left with every step.
class Search {
public:
    enum class Step { Before, Everything, AllButOne, First, Second, SureOn, SureOff, Found, Nothing };
    explicit Search(std::size_t many = 0) { start(many); }
    void start(std::size_t many) {
        *this = Search(0, 0);
        left_.resize(many);
        for (std::size_t i = 0; i < many; ++i) left_[i] = i;
        all_ = left_;
        if (!many) step_ = Step::Nothing, why_ = "there is nothing to hold back";
    }
    bool over() const { return step_ == Step::Found || step_ == Step::Nothing; }
    bool found() const { return step_ == Step::Found; }
    Step step() const { return step_; }
    const char* why() const { return why_; }
    double before() const { return before_; }
    // What keeps P1's place during the next measurement, and whether the main place itself does, too.
    std::vector<std::size_t> held() const {
        switch (step_) {
            case Step::Everything: case Step::AllButOne: return all_;
            case Step::First: return half(false);
            case Step::Second: return half(true);
            case Step::SureOff: case Step::Found: return left_;
            default: return {};
        }
    }
    bool main_held() const { return step_ == Step::Everything; }
    // Below zero: nothing was heard, and it is measured again.
    void feed(double score) {
        if (over()) return;
        if (++windows_ > kMost) return give_up("it took too long");
        if (score < 0.0) return;
        const bool quiet = score < (before_ + Dither::kNoise) * 0.5;
        switch (step_) {
            case Step::Before:
                sum_ += score, ++times_;
                if (times_ < 2) return;
                before_ = sum_ / times_;
                if (before_ > kHeard) return go(Step::Everything);
                if (times_ >= 4) give_up("the sound does not jump, or not enough to hear it");
                return;
            case Step::Everything: return quiet ? go(Step::AllButOne) : once_more() ? void() : give_up("something else makes it jump");
            case Step::AllButOne: return quiet ? go(Step::First) : once_more() ? void() : give_up("the sound reads the main place itself");
            case Step::First: return quiet ? keep(false) : go(Step::Second, false);
            case Step::Second:
                if (quiet) return keep(true);
                if (once_more()) return go(Step::First, false);
                // More than one of them. A few are as good as one.
                return left_.size() <= 12 ? go(Step::SureOn) : give_up("it is more than one place");
            case Step::SureOn: return score > (before_ + Dither::kNoise) * 0.5 ? go(Step::SureOff) : again();
            case Step::SureOff: return quiet ? go(Step::Found) : again();
            default: return;
        }
    }

private:
    static constexpr double kHeard = 0.20;
    static constexpr int kMost = 60;
    Search(int, int) {}
    std::vector<std::size_t> half(bool second) const {
        const auto middle = left_.begin() + static_cast<std::ptrdiff_t>((left_.size() + 1) / 2);
        return second ? std::vector<std::size_t>(middle, left_.end()) : std::vector<std::size_t>(left_.begin(), middle);
    }
    void go(Step to, bool fresh = true) {
        step_ = to;
        if (fresh) repeats_ = 0;
        if (to == Step::First && left_.size() == 1) step_ = Step::SureOn;
    }
    void keep(bool second) {
        left_ = half(second);
        go(Step::First);
    }
    bool once_more() { return repeats_++ < 1; }
    void again() {
        if (restarts_++) return give_up("what was found does not hold");
        left_ = all_;
        go(Step::First);
    }
    void give_up(const char* why) { step_ = Step::Nothing, why_ = why; }

    std::vector<std::size_t> left_, all_;
    Step step_ = Step::Before;
    const char* why_ = "";
    double before_ = 0.0, sum_ = 0.0;
    int times_ = 0, windows_ = 0, repeats_ = 0, restarts_ = 0;
};
inline const char* name(Search::Step s) {
    constexpr const char* names[]{"as it was", "everything held", "all but the main place", "first half", "second half", "as it was, to be sure", "held, to be sure", "found", "nothing"};
    return names[static_cast<std::size_t>(s)];
}

// What was found, for coop.ini: "p" and "c" with where it is in the game's image.
struct Holder {
    std::uint32_t rva;
    bool caller;
    bool operator==(const Holder& o) const { return rva == o.rva && caller == o.caller; }
};
inline constexpr char setting[] = "sound_holds";
inline std::string words(const std::vector<Holder>& list) {
    std::string out;
    for (const auto& h : list) {
        char one[16];
        std::snprintf(one, sizeof(one), "%s%c%X", out.empty() ? "" : " ", h.caller ? 'c' : 'p', h.rva);
        out += one;
    }
    return out;
}
inline std::vector<Holder> parse(const std::string& text) {
    std::vector<Holder> out;
    for (std::size_t i = 0; i < text.size() && out.size() < 12;) {
        const char c = text[i++];
        if (c != 'p' && c != 'c') continue;
        char* end = nullptr;
        const auto value = std::strtoul(text.c_str() + i, &end, 16);
        const auto next = static_cast<std::size_t>(end - text.c_str());
        if (next > i && value) out.push_back({static_cast<std::uint32_t>(value), c == 'c'});
        i = std::max(next, i);
    }
    return out;
}

// How much of what happens at P2's is up to the mod. Close to P1 the game plays it itself.
inline float left_out(float metres) {
    const float t = std::isfinite(metres) ? std::clamp((metres - 35.0f) / 65.0f, 0.0f, 1.0f) : 0.0f;
    return t * t * (3.0f - 2.0f * t);
}
struct Heard {
    float loud, pan;
    bool close; // With the crack of it. From further off only the low end is left.
};
// A shot `dx`, `dy` away from P2, whose camera has `rx`, `ry` on its right.
inline Heard heard(float dx, float dy, float rx, float ry, float fromP1) {
    const float away = std::hypot(dx, dy);
    if (!std::isfinite(away) || away > 90.0f) return {0.0f, 0.0f, false};
    const float side = away > 0.5f ? (dx * rx + dy * ry) / away : 0.0f;
    return {left_out(fromP1) * 0.75f / (1.0f + std::pow(away / 16.0f, 1.3f)), side * 0.75f * std::min(away / 4.0f, 1.0f), away < 28.0f};
}

} // namespace coop_ears
