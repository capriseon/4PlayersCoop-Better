#pragma once

#include <cstdint>
#include <utility>

// The two change seats while the car rolls on. Two people cannot have one seat, so P2 goes over a free back seat.
// No engine calls in here: those are in coop_wheel.inl.
namespace coop_wheel {

inline constexpr int kDriver = -1, kFront = 0, kNowhere = -2;

struct Seats {
    int p1 = kNowhere, p2 = kNowhere; // Where they sit, in the same car.
    int back = kNowhere;              // A free seat behind the front ones.
    bool gas = false;                 // P1 has his foot down.
    float speed = 0.0f;               // Metres per second.
};

class Swap {
public:
    static constexpr float kMostSpeed = 16.0f; // Just under 60 km/h.
    static constexpr std::uint64_t kAskMs = 8000, kHandsOffMs = 350, kStepMs = 1700, kForceMs = 1500;
    enum class Do { Nothing, P2Back, SlideP1, PutP1, SeatP2, Done, NoAnswer, Stuck };
    enum class Step { Idle, Asked, Back, Slide, Seat };

    bool busy() const { return step_ != Step::Idle && step_ != Step::Asked; }
    bool asked() const { return step_ == Step::Asked; }
    bool takes() const { return takes_; } // P2 gets the wheel. Otherwise he gives it away.
    int p1Goal() const { return takes_ ? kFront : kDriver; }
    int p2Goal() const { return takes_ ? kDriver : kFront; }

    enum class Answer { Asks, Gives, Again, NoRoom, No };
    Answer press(const Seats& s, std::uint64_t now) {
        if (busy()) return Answer::No;
        if (asked()) return step_ = Step::Idle, Answer::Again; // Never mind.
        const bool take = s.p1 == kDriver && s.p2 == kFront, give = s.p2 == kDriver && s.p1 == kFront;
        if (!take && !give) return Answer::No;
        if (s.back < 1) return Answer::NoRoom;
        takes_ = take;
        go(Step::Asked, now);
        offMs_ = 0;
        return take ? Answer::Asks : Answer::Gives;
    }
    void stop() { step_ = Step::Idle; }

    Do update(const Seats& s, std::uint64_t now) {
        if (step_ == Step::Idle) return Do::Nothing;
        const auto spent = now - sinceMs_;
        if (s.p1 == kNowhere || s.p2 == kNowhere) { // Somebody got out. While changing seats the game may not know for a moment.
            if (asked() || spent > kStepMs) return end(busy() ? Do::Stuck : Do::NoAnswer);
            return Do::Nothing;
        }
        switch (step_) {
            case Step::Asked: {
                if (spent > kAskMs || s.back < 1 || s.p1 != (takes_ ? kDriver : kFront) || s.p2 != (takes_ ? kFront : kDriver)) return end(Do::NoAnswer);
                // P1 says yes by letting go of the gas. Who gives the wheel away has said so already.
                const bool ready = s.speed < kMostSpeed && (!takes_ || !s.gas);
                if (!ready) offMs_ = 0;
                else if (!offMs_) offMs_ = now;
                if (!ready || (takes_ && now - offMs_ < kHandsOffMs)) return Do::Nothing;
                back_ = s.back;
                go(Step::Back, now);
                return Do::P2Back;
            }
            case Step::Back:
                if (s.p2 == back_) return go(Step::Slide, now), Do::SlideP1;
                return spent > kStepMs ? end(Do::Stuck) : Do::Nothing;
            case Step::Slide:
                if (s.p1 == p1Goal()) return go(Step::Seat, now), Do::SeatP2;
                if (spent > kForceMs && !std::exchange(again_, true)) return Do::PutP1;
                return spent > kForceMs + kStepMs ? end(Do::Stuck) : Do::Nothing;
            case Step::Seat:
                if (s.p2 == p2Goal()) return end(Do::Done);
                if (spent > 700 && !std::exchange(again_, true)) return Do::SeatP2;
                return spent > kStepMs ? end(Do::Stuck) : Do::Nothing;
            default: return Do::Nothing;
        }
    }
    int back() const { return back_; }
    Step step() const { return step_; }

private:
    void go(Step to, std::uint64_t now) { step_ = to, sinceMs_ = now, again_ = false; }
    Do end(Do how) { return step_ = Step::Idle, how; }

    Step step_ = Step::Idle;
    std::uint64_t sinceMs_ = 0, offMs_ = 0;
    int back_ = kNowhere;
    bool takes_ = true, again_ = false;
};

} // namespace coop_wheel
