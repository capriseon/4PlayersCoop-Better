#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>
#include <vector>

// The game keeps the camera's place in its own data besides the view it draws. Hair is placed by it and
// characters pick their detail by it. In split screen that place is P1's, also in P2's frames: his
// character's hair floats beside him and he turns plain whenever P1 walks off. So for P2's frames the
// place is P2's, and P1's again once the frame is built.
namespace coop_scene {

// The game's own data has to hold P2's place while his frame is built, and most of the time until the next one:
// hair is still being placed long after the build is over. Sound is placed by the same data in that stretch. So the
// ways differ in how much of it P2's place stays. Shorter than 8 ms was tried in the game and is too short.
//   Most, More, Nearly: until this share of the usual time to the next camera has passed.
//   Deep: until the game's next update of the camera. Hair is right, sound wanders.
enum class Mode { Most, More, Nearly, Deep, Off, Count };
inline constexpr char setting[] = "split_p2_world";
inline constexpr std::array<const char*, 5> labels{"Way 1", "Way 2", "Way 3", "Way 4", "Off"};
inline constexpr std::array<const char*, 5> keys{"1", "2", "3", "4", "off"};
constexpr double share(Mode m) { return m == Mode::Most ? 0.72 : m == Mode::More ? 0.84 : m == Mode::Nearly ? 0.94 : 0.0; }
// Milliseconds after the build. `usual` and `last` are how long it took until the next camera, 0 when not known yet.
// Nothing for the ways that wait for something else.
constexpr double hold_ms(Mode m, double usual, double last) {
    const double stretch = usual < last ? usual : last;
    return share(m) > 0.0 && stretch > 0.5 ? share(m) * stretch : 0.0;
}
inline Mode parse(std::string_view value) {
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (value == keys[i]) return static_cast<Mode>(i);
    return Mode::Deep; // The one seen to work in the game.
}
inline Mode next(Mode mode) { return static_cast<Mode>((static_cast<unsigned>(mode) + 1) % static_cast<unsigned>(Mode::Count)); }

// A position as the engine packs it: within a 32 m square, and which square.
struct Place {
    float x, y, z;
    std::int16_t sectorX, sectorY;

    float world(int axis) const { return axis == 0 ? x + 32.0f * sectorX : axis == 1 ? y + 32.0f * sectorY : z; }
    bool operator==(const Place& o) const { return !std::memcmp(this, &o, sizeof(o)); }
};
static_assert(sizeof(Place) == 16);

struct Range {
    std::uintptr_t begin, end;
};

// Finds where the game keeps the camera's place, by looking for the one it was just given. A spot counts
// once it has followed the camera around.
class Copies {
public:
    static constexpr std::size_t kSlice = 2u << 20, kMost = 48;

    // Right after the game took P1's camera. `usable` says whether a stretch of memory can be read and written.
    template <typename Usable>
    void learn(const std::vector<Range>& ranges, const Place& now, const Usable& usable) {
        if (known_ && std::none_of(spots_.begin(), spots_.end(), [&](const Spot& s) { return s.at == known_; }) &&
            usable(known_, sizeof(Place)) && holds({known_, true, now}, now) && (now.x != 0.0f || now.y != 0.0f))
            spots_.push_back({known_, true, now, 6, 0, true});
        for (auto& spot : spots_) {
            if (holds(spot, now)) {
                ++spot.hits;
                spot.misses = 0;
                spot.moved = spot.moved || !(spot.first == now);
            } else if (++spot.misses >= 2 || !spot.moved) {
                spot.misses = 2;
            }
        }
        spots_.erase(std::remove_if(spots_.begin(), spots_.end(), [](const Spot& s) { return s.misses >= 2; }), spots_.end());
        if (passes_ >= 3 || ranges.empty()) return;
        if (range_ >= ranges.size()) {
            range_ = 0;
            offset_ = 0;
            ++passes_;
        }
        const auto& range = ranges[range_];
        const auto begin = range.begin + offset_, end = std::min(range.end, begin + kSlice);
        if (end > begin && usable(begin, end - begin)) search(begin, end, now);
        offset_ += kSlice;
        if (range.begin + offset_ >= range.end) {
            ++range_;
            offset_ = 0;
        }
    }

    // Changes every spot that still has `from`.
    int move(const Place& from, const Place& to) const {
        int changed = 0;
        for (const auto& spot : spots_) {
            if (!sure(spot) || !holds(spot, from)) continue;
            write(spot, to);
            ++changed;
        }
        return changed;
    }
    // One of them, if it has `from`. False when it does not.
    static bool put(std::uintptr_t at, bool packed, const Place& from, const Place& to) {
        const Spot one{at, packed, {}};
        if (!holds(one, from)) return false;
        write(one, to);
        return true;
    }
    // Where they are, counted from `base`.
    template <typename Say>
    void each(std::uintptr_t base, const Say& say) const {
        for (const auto& spot : spots_)
            if (sure(spot)) say(spot.at - base, spot.packed);
    }
    // Where it was in every log so far. Without this it is only believed once P1's camera has moved, and P1 can
    // stand still for minutes.
    void known(std::uintptr_t at) { known_ = at; }
    int found() const { return static_cast<int>(std::count_if(spots_.begin(), spots_.end(), sure)); }
    bool searched() const { return passes_ >= 1; }
    void clear() {
        const auto keep = known_;
        *this = {};
        known_ = keep;
    }

private:
    std::uintptr_t known_ = 0;
    struct Spot {
        std::uintptr_t at;
        bool packed;
        Place first;
        int hits = 1, misses = 0;
        bool moved = false;
    };
    static bool sure(const Spot& s) { return s.moved && s.hits >= 6; }
    static void write(const Spot& spot, const Place& to) {
        if (spot.packed) {
            std::memcpy(reinterpret_cast<void*>(spot.at), &to, sizeof(to));
        } else {
            const float world[3]{to.world(0), to.world(1), to.world(2)};
            std::memcpy(reinterpret_cast<void*>(spot.at), world, sizeof(world));
        }
    }
    static bool near_world(const float* at, const Place& p) {
        return std::fabs(at[0] - p.world(0)) < 0.004f && std::fabs(at[1] - p.world(1)) < 0.004f && std::fabs(at[2] - p.z) < 0.004f;
    }
    static bool holds(const Spot& s, const Place& p) {
        if (s.packed) return !std::memcmp(reinterpret_cast<const void*>(s.at), &p, sizeof(p));
        float at[3];
        std::memcpy(at, reinterpret_cast<const void*>(s.at), sizeof(at));
        return near_world(at, p);
    }
    void search(std::uintptr_t begin, std::uintptr_t end, const Place& now) {
        const float worldX = now.world(0);
        const bool plain = std::fabs(worldX) > 1.0f && std::fabs(now.world(1)) > 1.0f; // Zeros are everywhere.
        for (auto at = (begin + 15) & ~std::uintptr_t{15}; at + 16 <= end; at += 16) {
            const auto* value = reinterpret_cast<const float*>(at);
            const bool packed = value[0] == now.x && !std::memcmp(value, &now, sizeof(now));
            if (!packed && !(plain && std::fabs(value[0] - worldX) < 0.004f && near_world(value, now))) continue;
            if (spots_.size() >= kMost) return;
            if (std::none_of(spots_.begin(), spots_.end(), [&](const Spot& s) { return s.at == at; })) spots_.push_back({at, packed, now});
        }
    }

    std::vector<Spot> spots_;
    std::size_t range_ = 0, offset_ = 0;
    int passes_ = 0;
};

} // namespace coop_scene
