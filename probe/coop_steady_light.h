#pragma once
// Whether bounced light and reflections start afresh in every frame, or go on from the frame before.
//
// Starting afresh came first, when the frame before was the other player's. It leaves raw noise: soft dark patches that
// come and go on walls and poles while nobody moves. Since each player gets his own last frame back
// (coop_split_past.inl) the light can build up again, as long as that works.
//
// Up to 5.1 both ways were tried in every session, in plain view. Seven logs say the same: going on flickers less (0.91
// against 1.48, 1.74 against 2.85) or as much (1.16 both, 1.68 against 1.63). So there is no trial any more. Going on it is
// as soon as there is something to go on from, and nothing changes back because of a few odd frames.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace coop_light_choice {

class Steady {
public:
    static constexpr int kHanding = 24; // Frames in a row that own last frames have to work first.
    static constexpr int kAgain = 6;    // The same once it has worked for a while: one odd frame is no reason to start over.
    static constexpr int kSpare = 3;    // Frames in a row that may go without at first,
    static constexpr int kPatience = 30; // and once it has worked. Going back to noise and out of it again is seen more.

    // Every picture shown. `handed` says that this player's own last frame was given back for it.
    void frame(bool handed) {
        missed_ = handed ? 0 : missed_ + 1;
        if (missed_ > (proven_ ? kPatience : kSpare)) handing_ = proven_ ? kHanding - kAgain : 0;
        else if (handed) handing_ = std::min(handing_ + 1, 1 << 20);
        proven_ |= handing_ > kHanding * 6;
    }
    // The split has ended: whatever is there next time has nothing to do with this.
    void rest() { handing_ = proven_ ? kHanding - kAgain : 0, missed_ = 0; }
    bool afresh() const { return handing_ < kHanding; }

private:
    int handing_ = 0, missed_ = 0;
    bool proven_ = false;
};

// How much a picture flickers while its camera stands still, counted apart for each way the light is made. It only goes to
// the log: what differs between two scenes is more than what differs between two ways.
template <std::size_t N, std::size_t Ways>
class Flicker {
public:
    using Small = std::array<std::uint8_t, N>;
    static constexpr int kSettle = 24; // Of a player's pictures, after a change.

    void sample(int player, const Small& now, bool still, std::size_t way) {
        if (way >= Ways) return;
        auto& p = players_[static_cast<std::size_t>(player & 1)];
        if (way != p.way) p.way = way, p.since = 0;
        ++p.since;
        p.still = still ? p.still + 1 : 0;
        if (p.still >= 3 && p.since > kSettle) {
            // A flicker goes there and back. Something that moves through, or gets darker, does not count much.
            int sum = 0;
            for (std::size_t i = 0; i < N; ++i) sum += std::abs(int{now[i]} - 2 * int{p.last[0][i]} + int{p.last[1][i]});
            auto& m = marks_[way][static_cast<std::size_t>(player & 1)];
            m.sum += static_cast<double>(sum) / static_cast<double>(N);
            ++m.count;
        }
        p.last[1] = p.last[0], p.last[0] = now;
    }
    int count(std::size_t way, int player) const { return marks_[way][static_cast<std::size_t>(player & 1)].count; }
    double of(std::size_t way, int player) const {
        const auto& m = marks_[way][static_cast<std::size_t>(player & 1)];
        return m.count ? m.sum / m.count : 0.0;
    }

private:
    struct Player { std::array<Small, 2> last{}; int still = 0, since = 0; std::size_t way = 0; };
    struct Mark { double sum = 0.0; int count = 0; };
    std::array<Player, 2> players_{};
    std::array<std::array<Mark, 2>, Ways> marks_{};
};

} // namespace coop_light_choice
