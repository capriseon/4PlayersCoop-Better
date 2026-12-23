#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Three pictures for each of a player's instead of two. The game draws the two players in turn, so with 2x both halves
// change once per frame of the game. With 3x two more pictures go up between two frames of the game, and each of the three
// moves one half on by a third of the way:
//
//   the game's frame, P1's   P1: a third of the way    P2: two thirds, still
//   a third of it later      P1: the same              P2: his real one
//   two thirds later         P1: two thirds            P2: the same
//   the game's next, P2's    P1: the same              P2: a third of the way
//
// What is in here decides when they are sent and whether it is worth it. It knows nothing of Windows or of the game.
namespace coop_triple {

enum class Part { Early, Late, Real }; // A third of the way to his new picture, two thirds, and the new one itself.

// `tick` 0 is the game's own frame, 1 and 2 are the ones after it. Told outright instead of counted, so one that is left
// out puts nothing in disorder.
inline constexpr Part part(int tick, bool mine) {
    if (mine) return tick >= 2 ? Part::Late : Part::Early;
    return tick >= 1 ? Part::Real : Part::Late;
}

// When to send them. The card takes everything in the order it was sent, so a picture sent a third of the way through may
// come out much later, behind a lot of the next frame. How far through they really came out is measured, and this moves
// the moments until it is a third and two thirds.
class Pacer {
public:
    // Both as a part of the time between two frames of the game, both between 0 and 1.
    void learn(float first, float second) {
        if (!(first >= 0.0f && second >= first && second <= 1.0f)) return;
        send_[0] = std::clamp(send_[0] + (1.0f / 3.0f - first) * 0.12f, 0.03f, 0.60f);
        send_[1] = std::clamp(send_[1] + (2.0f / 3.0f - second) * 0.12f, send_[0] + 0.08f, 0.90f);
        const float widest = std::max({first, second - first, 1.0f - second});
        widest_ = count_ ? widest_ + (widest - widest_) * std::max(0.02f, 1.0f / static_cast<float>(count_ + 1)) : widest;
        if (count_ < 100000) ++count_;
    }
    float send(int tick) const { return send_[tick >= 2 ? 1 : 0]; }
    // The longest that nothing new came, as a part of a frame of the game. 0.33 is perfect, and 1 is no better than 2x.
    float widest() const { return widest_; }
    int count() const { return count_; }
    void recount() { count_ = 0, widest_ = 0.0f; }

private:
    std::array<float, 2> send_{1.0f / 3.0f, 2.0f / 3.0f};
    float widest_ = 0.0f;
    int count_ = 0;
};

// Is it worth it here? It is turned on and off a few times, and the game's own frames are timed both ways. Pictures that
// come out in a bunch, that hold the game up or that hardly ever find room are worse than 2x.
class Judge {
public:
    enum class Answer { Asking, Yes, Slower, Uneven, NoRoom };
    static constexpr int kSettle = 12, kFrames = 80, kRounds = 3, kWatch = 900;
    static constexpr float kMostCost = 1.09f, kMostUneven = 0.70f, kLeastSent = 0.60f;

    bool on() const { return answer_ == Answer::Yes || (answer_ == Answer::Asking && (step_ & 1)); }
    Answer answer() const { return answer_; }
    float cost() const { return cost_; }
    float sent() const { return sent_; }

    // One frame of the game. `ms` since the one before, `went` how many of the last two in between were sent.
    // True when there is a new answer.
    bool frame(float ms, int went, const Pacer& pacer) {
        if (!(ms > 1.0f && ms < 150.0f) || (answer_ != Answer::Asking && answer_ != Answer::Yes)) return false; // Loading, or decided.
        if (answer_ == Answer::Yes) {
            watchedWent_ += went;
            if (++watched_ < kWatch) return false;
            sent_ = static_cast<float>(watchedWent_) / static_cast<float>(watched_ * 2);
            watched_ = watchedWent_ = 0;
            const auto now = look(pacer);
            if (now == Answer::Yes) return false;
            answer_ = now;
            return true;
        }
        if (++at_ <= kSettle) return false;
        auto& mine = sum_[step_ & 1];
        // The odd hitch says nothing about this.
        const float mean = mine.count ? mine.ms / static_cast<float>(mine.count) : ms;
        if (ms < mean * 2.5f || mine.count < 5) mine.ms += ms, ++mine.count;
        if (step_ & 1) wentAll_ += went, ++wentOf_;
        if (at_ < kSettle + kFrames) return false;
        at_ = 0;
        if (++step_ < kRounds * 2) return false;
        const float without = sum_[0].ms / static_cast<float>(std::max(sum_[0].count, 1)), with = sum_[1].ms / static_cast<float>(std::max(sum_[1].count, 1));
        cost_ = without > 0.0f ? with / without : 1.0f;
        sent_ = wentOf_ ? static_cast<float>(wentAll_) / static_cast<float>(wentOf_ * 2) : 0.0f;
        answer_ = cost_ > kMostCost ? Answer::Slower : look(pacer);
        return true;
    }
    void again() { *this = {}; }

private:
    Answer look(const Pacer& pacer) const {
        if (sent_ < kLeastSent) return Answer::NoRoom;
        if (pacer.count() >= 40 && pacer.widest() > kMostUneven) return Answer::Uneven;
        return Answer::Yes;
    }
    struct Sum { float ms = 0.0f; int count = 0; };
    std::array<Sum, 2> sum_{};
    Answer answer_ = Answer::Asking;
    int step_ = 0, at_ = 0, wentAll_ = 0, wentOf_ = 0, watched_ = 0, watchedWent_ = 0;
    float cost_ = 1.0f, sent_ = 0.0f;
};

// Whether a picture may be put in between at all. VODKA asks the window which of its pictures is next, draws on that one and
// shows it. A picture of ours in the middle of that would send its drawing to the wrong one, so ours only go up outside of
// it, and only once it is known that VODKA asks anew for every frame instead of counting along by itself.
class Turns {
public:
    static constexpr int kSure = 60;
    // Somebody other than the overlay asked, and was told `index`.
    void asked(std::uint32_t index) { open_ = true, told_ = index; }
    // The game's frame is about to go up on `index`.
    void shows(std::uint32_t index) {
        if (open_ && told_ == index) sure_ = std::min(sure_ + 1, kSure);
        else sure_ = 0, ++missed_;
        open_ = false;
    }
    bool open() const { return open_; }
    bool sure() const { return sure_ >= kSure; }
    int missed() const { return missed_; }

private:
    bool open_ = false;
    std::uint32_t told_ = 0;
    int sure_ = 0, missed_ = 0;
};

} // namespace coop_triple
