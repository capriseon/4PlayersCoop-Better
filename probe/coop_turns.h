#pragma once
// The frame's number as the shaders see it. No engine calls.
//
// Much of the light is only worked out for some of the pixels in each frame, and the number says for which: every other one
// in the shadows of lamps (its lowest bit), one of four in far shadows (its lowest two), one of eight noises for bounced
// light. VODKA's own versions of these shaders show it, 1520 bytes into what describes the frame. With the players in turns
// P1 has the even numbers and P2 the odd ones: each of them only ever gets the same half, and the other half of his pixels
// is made up from old ones for good. Before that can be put right it has to be known where the number comes from.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

namespace coop_turns {

// How many places inside a pixel each player's pictures were drawn from. All of them are needed for sharp and calm edges.
class Places {
public:
    void note(int player, float x, float y) {
        const auto key = std::pair{static_cast<int>(x * 512.0f + (x < 0 ? -0.5f : 0.5f)), static_cast<int>(y * 512.0f + (y < 0 ? -0.5f : 0.5f))};
        auto& mine = seen_[static_cast<std::size_t>(player & 1)];
        if (mine.size() < 256 && std::find(mine.begin(), mine.end(), key) == mine.end()) mine.push_back(key);
    }
    int count(int player) const { return static_cast<int>(seen_[static_cast<std::size_t>(player & 1)].size()); }
    int common() const {
        return static_cast<int>(std::count_if(seen_[0].begin(), seen_[0].end(), [&](const auto& key) { return std::find(seen_[1].begin(), seen_[1].end(), key) != seen_[1].end(); }));
    }

private:
    std::array<std::vector<std::pair<int, int>>, 2> seen_;
};

// Which of the numbers that count the frames is in what the shaders are given. Those blocks begin at multiples of 256, so
// only one place in 256 bytes has to be looked at for each of the offsets below. A number that is there by chance does not
// go up from round to round, the right one does.
class Search {
public:
    static constexpr std::array<std::uint32_t, 3> kOffsets{1520, 220, 40}; // The frame's own block, far shadows, bounced light.
    static constexpr int kRounds = 6, kEnough = 4;
    static constexpr std::uint32_t kLate = 4; // The card's frames are a few behind.

    struct Hit {
        std::size_t counter = 0, offset = 0; // Which of the counters, and of kOffsets.
        int rounds = 0, places = 0;
        std::uint64_t at = 0;                      // The last place,
        std::array<std::uint32_t, 16> around{};    // and what is there: eight before it, itself, seven after it.
    };

    // The counters as they are now.
    void round(const std::vector<std::uint32_t>& values) {
        close();
        values_ = values;
        fill();
    }
    // The same round, a few frames later.
    void again(const std::vector<std::uint32_t>& values) {
        values_ = values;
        fill();
    }
    // A piece of memory. `at` is where it is, and it begins at a multiple of 256.
    void look(std::uint64_t at, const std::uint8_t* data, std::size_t size) {
        for (std::size_t block = 0; block + 256 <= size; block += 256) {
            for (std::size_t o = 0; o < kOffsets.size(); ++o) {
                const std::size_t place = block + (kOffsets[o] & 255);
                std::uint32_t value;
                std::memcpy(&value, data + place, 4);
                const auto it = now_.find(value);
                if (it == now_.end()) continue;
                auto& hit = hits_[it->second * kOffsets.size() + o];
                hit.counter = it->second, hit.offset = o;
                ++hit.places;
                hit.at = at + place;
                hit.around = {};
                const std::size_t from = place >= 32 ? place - 32 : 0, to = std::min(size, place + 32);
                std::memcpy(reinterpret_cast<std::uint8_t*>(hit.around.data()) + (32 - (place - from)), data + from, to - from);
                fresh_[it->second * kOffsets.size() + o] = true;
            }
        }
    }
    // The ones that were there nearly every time.
    std::vector<Hit> done() {
        close();
        std::vector<Hit> out;
        for (const auto& [key, hit] : hits_)
            if (hit.rounds >= kEnough) out.push_back(hit);
        std::sort(out.begin(), out.end(), [](const Hit& a, const Hit& b) { return a.offset != b.offset ? a.offset < b.offset : a.places > b.places; });
        return out;
    }
    // Another one that is this much ahead or behind could be meant as well. More than 8 is no neighbour.
    int apart(std::size_t a, std::size_t b) const {
        const auto off = a < values_.size() && b < values_.size() ? static_cast<std::int32_t>(values_[a] - values_[b]) : 9;
        return off >= -8 && off <= 8 ? off : 9;
    }

private:
    void fill() {
        now_.clear();
        for (std::uint32_t late = 0; late <= kLate; ++late)
            for (std::size_t i = 0; i < values_.size(); ++i)
                if (values_[i] > 1000 + late) now_.emplace(values_[i] - late, i); // Small numbers are everywhere. The first of equal ones stands for all.
    }
    void close() {
        for (const auto& [key, there] : fresh_) hits_[key].rounds += there;
        fresh_.clear();
    }
    std::vector<std::uint32_t> values_;
    std::unordered_map<std::uint32_t, std::size_t> now_;
    std::unordered_map<std::size_t, Hit> hits_;
    std::unordered_map<std::size_t, bool> fresh_;
};

} // namespace coop_turns
