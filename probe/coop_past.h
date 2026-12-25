#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

// Shadows, fog and the like are built up from the frame before. The game keeps such a picture twice: one is written
// while the other, last frame's, is read, and then they trade places. With two players taking turns, each of the two
// belongs to one player's frames, and every frame reads the other player's. Seen from outside: a picture as wide as
// the screen that is written in all of one player's frames and in none of the other's. This finds them and pairs them
// up. The graphics side is coop_split_past.inl.
namespace coop_past {

struct Shape { // What makes two pictures the same kind.
    std::uint32_t width = 0, height = 0, depth = 0, levels = 0, format = 0, volume = 0;
    bool operator==(const Shape& o) const {
        return width == o.width && height == o.height && depth == o.depth && levels == o.levels && format == o.format && volume == o.volume;
    }
    bool operator<(const Shape& o) const {
        const auto key = [](const Shape& s) { return std::array<std::uint32_t, 6>{s.width, s.height, s.depth, s.levels, s.format, s.volume}; };
        return key(*this) < key(o);
    }
};

// As wide as the screen, at any size. Shadow maps, water and maps are square and belong to the world, not to a view.
inline bool finished(const Shape& s, std::uint32_t width, std::uint32_t height) { // The picture for the screen.
    if (s.width != width || s.height != height) return false;
    for (const std::uint32_t format : {23u, 24u, 27u, 28u, 29u, 87u, 90u, 91u})
        if (s.format == format) return true;
    return false;
}
// A few numbers in a picture: how bright the last frames were, for the eyes to get used to it. With one of them for both,
// P2 outside is blown out white while P1 stands in a dark room.
inline bool tiny(const Shape& s) {
    if (!s.width || !s.height || s.width > 4 || s.height > 4 || s.depth != 1 || s.levels != 1 || s.volume) return false;
    for (const std::uint32_t format : {1u, 2u, 9u, 10u, 15u, 16u, 33u, 34u, 39u, 41u, 53u, 54u})
        if (s.format == format) return true;
    return false;
}
// The light that bounces around the world, in little maps of all directions. The game keeps it twice like the rest: every
// frame goes on from the other copy, which is the other player's (seen on 23 December: one set written in all of P1's
// frames, a second one of the same shapes in all of P2's). It belongs to places in the world, and which place has which
// little map seems to be said in buffers, which nobody here hands over. By itself a set per player may then show one
// place the light of another, so it is only on when it is asked for.
inline bool light_store(const Shape& s) {
    if (s.volume || s.depth != 1) return false;
    struct Kind { std::uint32_t width, height, format; };
    for (const auto& k : {Kind{1280, 2560, 26}, Kind{1280, 2560, 54}, Kind{2304, 576, 54}, Kind{2048, 512, 42}, Kind{1280, 320, 42}})
        if (s.width == k.width && s.height == k.height && s.format == k.format) return true;
    return false;
}
// The same for places on the screen: one little map, 8 wide, for each 16 pixels, 256 of them in a row and as many rows as
// the picture needs (seen at 1920x1080: 2048x256, which is just enough for its 8160). The light with four levels, and how
// far away it was. This one does belong to a view.
inline bool screen_probes(const Shape& s) {
    if (s.volume || s.depth != 1 || s.width != 2048 || s.height < 16 || s.height > 1024 || s.height % 8) return false;
    return (s.levels == 4 && s.format == 42) || (s.levels == 1 && s.format == 54);
}
inline bool of_a_view(const Shape& s, float aspect) {
    if (s.width < 80 || s.height < 45 || s.width > 8192 || s.height > 8192) return false;
    if (!s.volume && s.depth > 8) return false;
    const float shape = static_cast<float>(s.width) / static_cast<float>(s.height);
    return std::abs(shape / aspect - 1.0f) < 0.08f;
}

class Finder {
public:
    static constexpr int kWindow = 24;

    struct Picture {
        const void* at = nullptr;
        Shape shape{};
        std::uint32_t layout = 0; // Where the last barrier left it.
        bool whole = true;        // Barriers always covered all of it.
        bool shown = false;       // Handed to the screen: there are several of those, and they are no history.
        bool written = false;     // In the current frame.
        int order = 0;            // When in the frame it was first written.
        std::uint32_t writes = 0; // One bit per frame, the latest lowest.
        int age = 0, unwritten = 0;
        int side = -1;            // Whose frames write it.
        const void* partner = nullptr;
        // Many are one picture that every frame reads first and writes afterwards. Those keep what is in them from
        // frame to frame. Scratch pictures share their memory and are thrown away at the end or at the start.
        bool touched = false, carried = false;
        std::uint32_t keeps = 0;
        bool steady = false;
        // One with several levels may be written one level at a time. It counts once all of them are left the same way.
        std::array<std::uint32_t, 16> each{};
        std::uint32_t known = 0, seen = 0; // Which of them were ever told of, and which in the current frame.
        bool even = true;
        bool history() const { return steady || partner; }
    };
    static constexpr std::uint32_t kNothing = 0xFFFFFFFFu; // The layout of a picture whose contents do not matter.

    void note(const void* at, const Shape& shape, std::uint32_t layout, bool write, bool whole, std::uint32_t before = kNothing, std::uint32_t parts = 0) {
        auto it = std::find_if(pictures_.begin(), pictures_.end(), [&](const Picture& p) { return p.at == at; });
        if (it == pictures_.end() || !(it->shape == shape)) {
            if (it != pictures_.end()) *it = {};
            else if (pictures_.size() >= 1024) return;
            else it = pictures_.insert(pictures_.end(), Picture{});
            it->at = at;
            it->shape = shape;
        }
        const std::uint32_t count = shape.levels * (shape.volume ? 1u : shape.depth), all = count <= 16 ? (1u << count) - 1 : 0;
        parts = whole ? all : parts & all;
        if (whole ? !it->touched : (parts & ~it->seen) != 0 || !it->touched) it->carried = before != kNothing && (it->carried || !it->touched);
        it->touched = true, it->seen |= parts, it->known |= parts;
        for (std::uint32_t i = 0; i < 16 && parts >> i; ++i)
            if (parts >> i & 1) it->each[i] = layout;
        it->even = whole || (it->known == all && std::all_of(it->each.begin(), it->each.begin() + std::min(count, 16u), [&](std::uint32_t l) { return l == layout; }));
        it->whole = it->whole && (whole || parts); // Otherwise nobody knows how it is left.
        it->layout = layout;
        it->shown = it->shown || layout == 0;
        if (write && !std::exchange(it->written, true)) it->order = count_++;
    }

    // A frame of `player`'s is complete.
    // Now and then the turns slip: a frame is drawn and never shown, or a player gets two in a row. Then the two pictures
    // of a pair change owners, or both are written at once. That is plain to see, and nothing has to be learned again.
    enum class Turn { Fine, Slipped, Two, Nothing };
    Turn end(int player) {
        int pairsOf = 0, right = 0, wrong = 0;
        for (const auto& p : pictures_) {
            if (!p.partner || p.side < 0) continue;
            ++pairsOf;
            if (p.written) (p.side == (player & 1) ? right : wrong) += 1;
        }
        pairsOf /= 2;
        Turn turn = Turn::Fine;
        if (pairsOf >= 4) {
            const bool most = right * 4 >= pairsOf * 3, other = wrong * 4 >= pairsOf * 3;
            turn = most && other ? Turn::Two : other && right * 4 <= pairsOf ? Turn::Slipped : !right && !wrong ? Turn::Nothing : Turn::Fine;
        }
        if (turn == Turn::Two || turn == Turn::Nothing) { // Tells nothing about whose they are.
            count_ = 0;
            return turn;
        }
        if (turn == Turn::Slipped) {
            constexpr std::uint32_t all = (1u << kWindow) - 1;
            for (auto& p : pictures_) {
                if (!p.partner || p.side < 0) continue;
                p.side = 1 - p.side;
                p.writes = (p.side ? players_ : ~players_) & all;
            }
        }
        players_ = players_ << 1 | static_cast<std::uint32_t>(player & 1);
        ++frames_;
        count_ = 0;
        bool changed = false;
        constexpr std::uint32_t mask = (1u << kWindow) - 1;
        const auto p2 = players_ & mask, p1 = ~players_ & mask;
        const bool turns = frames_ >= kWindow && bits(p1) >= 8 && bits(p2) >= 8;
        for (auto& p : pictures_) {
            p.writes = p.writes << 1 | (p.written ? 1u : 0u);
            p.unwritten = p.written ? 0 : p.unwritten + 1;
            ++p.age;
            const auto w = p.writes & mask;
            const int side = turns && p.age >= kWindow && p.whole && p.even && !p.shown ? w == p1 ? 0 : w == p2 ? 1 : -1 : -1;
            changed |= side != p.side;
            p.side = side;
            p.keeps = p.keeps << 1 | (p.written && p.carried && p.even && p.layout != kNothing ? 1u : 0u);
            p.steady = turns && p.age >= kWindow && p.whole && !p.shown && (p.keeps & mask) == mask;
        }
        // Not written for a while: it may be gone, and another one may live there next.
        const auto before = pictures_.size();
        pictures_.erase(std::remove_if(pictures_.begin(), pictures_.end(), [](const Picture& p) { return p.unwritten > 3; }), pictures_.end());
        changed |= pictures_.size() != before;
        if (changed) pair_up();
        return turn;
    }
    // After `end` and whatever was done with the frame's pictures.
    void begin() {
        for (auto& p : pictures_) p.written = p.touched = false, p.seen = 0;
    }

    std::vector<Picture>& pictures() { return pictures_; }
    int pairs() const { return static_cast<int>(std::count_if(pictures_.begin(), pictures_.end(), [](const Picture& p) { return p.partner && p.side == 0; })); }
    int frames() const { return frames_; }
    int steady() const { return static_cast<int>(std::count_if(pictures_.begin(), pictures_.end(), [](const Picture& p) { return p.steady; })); }
    // Pictures of a view that every frame writes, for the log.
    int every() const { return static_cast<int>(std::count_if(pictures_.begin(), pictures_.end(), [](const Picture& p) { return p.age >= kWindow && (p.writes & 0xFFFFFF) == 0xFFFFFF; })); }
    void clear() { *this = {}; }

private:
    static int bits(std::uint32_t v) {
        int n = 0;
        for (; v; v &= v - 1) ++n;
        return n;
    }
    // The same passes run in both players' frames, in the same order.
    void pair_up() {
        std::array<std::vector<Picture*>, 2> sides;
        for (auto& p : pictures_) {
            p.partner = nullptr;
            if (p.side >= 0) sides[static_cast<std::size_t>(p.side)].push_back(&p);
        }
        for (auto& side : sides)
            std::sort(side.begin(), side.end(), [](const Picture* a, const Picture* b) { return a->shape == b->shape ? a->order < b->order : a->shape < b->shape; });
        for (std::size_t i = 0, j = 0; i < sides[0].size() && j < sides[1].size();) {
            const auto& shape = sides[0][i]->shape;
            if (shape < sides[1][j]->shape) {
                ++i;
                continue;
            }
            if (sides[1][j]->shape < shape) {
                ++j;
                continue;
            }
            std::size_t a = i, b = j;
            while (a < sides[0].size() && sides[0][a]->shape == shape) ++a;
            while (b < sides[1].size() && sides[1][b]->shape == shape) ++b;
            if (a - i == b - j) {
                for (std::size_t n = 0; i + n < a; ++n) {
                    sides[0][i + n]->partner = sides[1][j + n]->at;
                    sides[1][j + n]->partner = sides[0][i + n]->at;
                }
            }
            i = a, j = b;
        }
    }

    std::vector<Picture> pictures_;
    std::uint32_t players_ = 0;
    int frames_ = 0, count_ = 0;
};

} // namespace coop_past
