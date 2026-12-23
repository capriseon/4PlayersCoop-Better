#pragma once
// Whether bounced light and reflections start afresh in every frame, or go on from the frame before.
//
// Starting afresh came first, when the frame before was the other player's. It leaves raw noise: soft dark patches that
// come and go on walls and poles while nobody moves. Since each player gets his own last frame back
// (coop_split_past.inl) the light can build up again, as long as that works. Which of the two is steadier in this
// game on this PC is measured once: how much a picture flickers while its camera stands still.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace coop_light_choice {

template <std::size_t N>
class Steady {
public:
    using Small = std::array<std::uint8_t, N>;
    static constexpr int kSettle = 24;     // Of a player's pictures, after a change.
    static constexpr int kEnough = 60;     // Pictures measured before it says anything.
    static constexpr int kTestFrames = 260; // The longest the other way is looked at.
    static constexpr int kHanding = 45;    // Frames in a row that own last frames have to work first.
    static constexpr int kAgain = 6;       // The same once it has worked for a while: one odd frame is no reason to start over.
    static constexpr int kSpare = 3;       // Frames in a row that may go without.

    // Every picture shown. `handed` says that this player's own last frame was given back for it.
    void frame(bool handed) {
        missed_ = handed ? 0 : missed_ + 1;
        if (missed_ > kSpare) handing_ = proven_ ? kHanding - kAgain : 0, gone_ = true;
        else if (handed) handing_ = std::min(handing_ + 1, 1 << 20), gone_ = false;
        proven_ |= handing_ > kHanding * 6;
        if (testing_ && (++testFor_ > kTestFrames || gone_)) testing_ = false, tested_ = true;
    }
    // A small copy of a player's picture. `still` is whether his camera stood still since his last one.
    void sample(int player, const Small& now, bool still, bool afresh) {
        auto& p = players_[static_cast<std::size_t>(player & 1)];
        if (afresh != p.afresh) p.afresh = afresh, p.since = 0;
        ++p.since;
        p.still = still ? p.still + 1 : 0;
        if (p.still >= 3 && p.since > kSettle) {
            // A flicker goes there and back. Something that moves through, or gets darker, does not count much.
            int sum = 0;
            for (std::size_t i = 0; i < N; ++i) sum += std::abs(int{now[i]} - 2 * int{p.last[0][i]} + int{p.last[1][i]});
            auto& m = marks_[afresh ? 1 : 0];
            m.sum += static_cast<double>(sum) / static_cast<double>(N);
            ++m.count;
        }
        p.last[1] = p.last[0], p.last[0] = now;
        const bool calm = players_[0].still >= 12 || players_[1].still >= 12;
        if (!testing_ && !tested_ && !afresh && marks_[0].count >= kEnough && marks_[1].count < kEnough && calm) testing_ = true, testFor_ = 0;
        if (testing_ && marks_[1].count >= kEnough) testing_ = false, tested_ = true;
    }
    bool afresh() const { return gone_ || handing_ < kHanding || testing_ || worse(); }
    bool testing() const { return testing_; }
    int count(bool afresh) const { return marks_[afresh ? 1 : 0].count; }
    double flicker(bool afresh) const { return marks_[afresh ? 1 : 0].count ? marks_[afresh ? 1 : 0].sum / marks_[afresh ? 1 : 0].count : 0.0; }
    // Building up flickers clearly more than starting over does.
    bool worse() const { return marks_[0].count >= kEnough && marks_[1].count >= kEnough && flicker(false) > flicker(true) * 1.25 + 0.05; }
    bool known() const { return marks_[0].count >= kEnough && marks_[1].count >= kEnough; }

private:
    struct Player { std::array<Small, 2> last{}; int still = 0, since = 0; bool afresh = false; };
    struct Mark { double sum = 0.0; int count = 0; };
    std::array<Player, 2> players_{};
    std::array<Mark, 2> marks_{};
    int handing_ = 0, testFor_ = 0, missed_ = 0;
    bool gone_ = true, proven_ = false, testing_ = false, tested_ = false;
};

} // namespace coop_light_choice
