#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// Bodies that lie around during a job. One that a guard has in view for a while counts as found, one that was dragged
// away and never seen as hidden. No engine calls in here: those are in coop_clean.inl.
namespace coop_clean {

struct Body {
    static constexpr std::uint64_t kWarnMs = 500, kFoundMs = 4000, kSettleMs = 2500;
    static constexpr float kMoved = 3.0f;
    std::uint64_t lo = 0, hi = 0, fellMs = 0, lastMs = 0, seenMs = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f; // Where he came to lie.
    bool settled = false, moved = false, warned = false;
    int noted = -1; // The last answer that went into the log.

    bool found() const { return seenMs >= kFoundMs; }
    bool hidden() const { return moved && !found(); }
    // True when the two should be told that he can be seen.
    bool update(float px, float py, float pz, bool seen, std::uint64_t now) {
        const std::uint64_t step = lastMs ? std::min<std::uint64_t>(now - lastMs, 1200) : 0;
        lastMs = now;
        if (!settled) { // Falling down a flight of stairs is not being dragged.
            x = px, y = py, z = pz;
            settled = now - fellMs >= kSettleMs;
        } else if (std::hypot(px - x, py - y) > kMoved) {
            moved = true;
        }
        if (seen && !found()) seenMs += step;
        return seenMs >= kWarnMs && !std::exchange(warned, true);
    }
};

struct Scene {
    std::vector<Body> bodies;
    Body* find(std::uint64_t lo, std::uint64_t hi) {
        const auto it = std::find_if(bodies.begin(), bodies.end(), [&](const Body& b) { return b.lo == lo && b.hi == hi; });
        return it == bodies.end() ? nullptr : &*it;
    }
    int found() const { return static_cast<int>(std::count_if(bodies.begin(), bodies.end(), [](const Body& b) { return b.found(); })); }
    int hidden() const { return static_cast<int>(std::count_if(bodies.begin(), bodies.end(), [](const Body& b) { return b.hidden(); })); }
};

// `facing`: how much he looks that way, 1 is straight at it.
inline bool could_see(float away, float up, float facing) { return away < 25.0f && std::fabs(up) < 6.0f && facing > 0.25f; }

} // namespace coop_clean
