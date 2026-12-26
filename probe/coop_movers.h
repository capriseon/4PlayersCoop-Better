#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Every picture is built on the one before, and for that the game says of each point how far it has moved. It measures a
// person's own movement from where he was the last time - but the last time what? If that is the frame before, it is one
// frame's way, and a player's last picture is two back, so it has to be taken twice. If it is the last time he was drawn,
// it depends on whether the other player saw him: then it is one frame's way while both see him and already two when only
// one of them does. And if he has to be drawn twice in a row for it, it is nothing at all in that case.
// Taken for the wrong one, everybody only one of the two sees is dragged along behind himself. So it is measured: the game
// says how fast somebody walks, and the picture says how far it thinks he came. No engine calls in here.
namespace coop_movers {

struct Mover {
    float at[3]{}, speed[3]{}; // The middle of him, and metres per second.
    bool person = true;        // Otherwise a car.
};
inline constexpr std::size_t kMost = 12;

// How many frames' way the game's own number is: 0, 1 or 2.
class Reach {
public:
    static constexpr int kEnough = 40, kBuckets = 44;
    static constexpr float kLow = -0.5f, kStep = 0.1f;

    // `both`: it was in the other player's picture of the frame before as well. `ways`: what was measured, in frames.
    void note(bool person, bool both, float ways) {
        if (!std::isfinite(ways)) return;
        auto& h = seen_[index(person, both)];
        const int b = std::clamp(static_cast<int>((ways - kLow) / kStep), 0, kBuckets - 1);
        ++h.in[static_cast<std::size_t>(b)], ++h.count;
        if (h.count >= 240) {
            h.count = 0;
            for (auto& n : h.in) h.count += n /= 2;
        }
        if (h.count >= kEnough) h.frames = snapped(middle(h), h.frames);
    }
    int count(bool person, bool both) const { return seen_[index(person, both)].count; }
    float middle(bool person, bool both) const { return middle(seen_[index(person, both)]); }
    // One while nobody knows, which is how it was taken until now. Cars go by what people do until they are known.
    float frames(bool person, bool both) const {
        const auto& h = seen_[index(person, both)];
        if (!person && h.count < kEnough) return frames(true, both) > 0.5f ? frames(true, both) : 1.0f;
        return h.count < kEnough ? 1.0f : h.frames;
    }

private:
    struct Seen { std::array<int, kBuckets> in{}; int count = 0; float frames = 1.0f; };
    static std::size_t index(bool person, bool both) { return (person ? 0u : 2u) + (both ? 0u : 1u); }
    static float middle(const Seen& h) {
        int sum = 0;
        for (std::size_t i = 0; i < h.in.size(); ++i)
            if ((sum += h.in[i]) * 2 >= h.count && h.count) return kLow + (static_cast<float>(i) + 0.5f) * kStep;
        return 0.0f;
    }
    // In between nothing changes.
    static float snapped(float ways, float before) { return ways < 0.3f ? 0.0f : ways > 0.7f && ways < 1.4f ? 1.0f : ways > 1.6f && ways < 2.6f ? 2.0f : before; }
    std::array<Seen, 4> seen_{};
};

} // namespace coop_movers
