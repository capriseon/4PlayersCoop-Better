#pragma once
// Which of the world's objects are near a place, without asking the game for a reference to every one of them.
// A reference takes a slot in a table of the game's own that its scripts need as well. Listing a whole city block
// that way filled the table, and the game went down with it.
//
// So this walks the game's list of objects by itself and reads where each one is. Where that is kept inside an
// object is not written down anywhere: it is learned from a few objects whose place the game has told.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace coop_things {

struct Spot {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline bool finite(const Spot& s) { return std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.z); }

struct Known { // An object, and where the game says it is.
    std::uintptr_t object = 0;
    Spot at{};
};

enum class Form { World, Squares, Count }; // Metres in the world, or within a 32 m square plus which square.

struct Where {
    int through = -1; // Offset of a pointer to follow first, or -1.
    int offset = 0;
    Form form = Form::World;
    bool operator==(const Where& o) const { return through == o.through && offset == o.offset && form == o.form; }
};

struct Pool {
    std::uintptr_t items = 0, info = 0;
    std::uint32_t stride = 0, capacity = 0, required = 0;
    bool live(std::uint32_t i) const {
        std::uint32_t flags;
        std::memcpy(&flags, reinterpret_cast<const void*>(info + 4ull * i), 4);
        return (required & ~flags) == 0;
    }
};

// `readable(address, bytes)` says whether memory can be read.
template <typename Readable>
bool open(std::uintptr_t global, const Readable& readable, Pool& out) {
    const auto word = [](std::uintptr_t at) { std::uint64_t v; std::memcpy(&v, reinterpret_cast<const void*>(at), 8); return static_cast<std::uintptr_t>(v); };
    const auto half = [](std::uintptr_t at) { std::uint32_t v; std::memcpy(&v, reinterpret_cast<const void*>(at), 4); return v; };
    if (!readable(global, 8)) return false;
    const auto pool = word(global);
    if (!pool || !readable(pool, 0x38)) return false;
    out = {word(pool), word(pool + 0x28), half(pool + 0x8), half(pool + 0xC), half(pool + 0x30)};
    return out.items && out.info && out.stride >= 0x40 && out.stride <= 0x10000 && out.capacity && out.capacity <= 0x1FFFF &&
        readable(out.info, 4ull * out.capacity) && readable(out.items, std::size_t{out.stride} * out.capacity);
}

inline Spot take(std::uintptr_t at, Form form) {
    Spot s;
    std::memcpy(&s, reinterpret_cast<const void*>(at), sizeof(s));
    if (form == Form::Squares) {
        std::int16_t square[2];
        std::memcpy(square, reinterpret_cast<const void*>(at + 12), sizeof(square));
        s.x += 32.0f * square[0], s.y += 32.0f * square[1];
    }
    return s;
}

class Finder {
public:
    static constexpr int kReach = 0x300, kThrough = 0x100, kBeyond = 0x100;
    static constexpr std::size_t kEnough = 8;

    bool learned() const { return learned_; }
    const Where& where() const { return where_; }
    int agreed() const { return agreed_; }
    int asked() const { return asked_; }

    // True when nine in ten of them are where this reads them.
    template <typename Readable>
    bool learn(const std::vector<Known>& known, const Pool& pool, const Readable& readable) {
        std::vector<Known> good;
        for (const auto& k : known) {
            if (!inside(pool, k.object) || !coop_things::finite(k.at) || std::fabs(k.at.x) + std::fabs(k.at.y) < 1.0f) continue;
            // Several in one place prove nothing.
            if (std::any_of(good.begin(), good.end(), [&](const Known& g) { return std::fabs(g.at.x - k.at.x) + std::fabs(g.at.y - k.at.y) < 0.5f; })) continue;
            good.push_back(k);
        }
        asked_ = static_cast<int>(good.size()), agreed_ = 0;
        if (good.size() < kEnough) return false;
        std::vector<Where> maybe;
        const auto add = [&](const Where& w) { if (std::find(maybe.begin(), maybe.end(), w) == maybe.end()) maybe.push_back(w); };
        const int reach = std::min<int>(kReach, static_cast<int>(pool.stride)) - 16;
        for (std::size_t n = 0; n < 3; ++n) { // One of them could be an odd one.
            for (int form = 0; form < static_cast<int>(Form::Count); ++form) {
                for (int at = 0; at <= reach; at += 4)
                    if (close(take(good[n].object + at, static_cast<Form>(form)), good[n].at)) add({-1, at, static_cast<Form>(form)});
                for (int through = 0; through < std::min(kThrough, reach); through += 8) {
                    const auto next = follow(good[n].object + through);
                    if (!next || !readable(next, kBeyond + 16)) continue;
                    for (int at = 0; at <= kBeyond; at += 4)
                        if (close(take(next + at, static_cast<Form>(form)), good[n].at)) add({through, at, static_cast<Form>(form)});
                }
            }
        }
        const auto better = [](const Where& a, const Where& b) { return (a.through < 0) != (b.through < 0) ? a.through < 0 : a.offset < b.offset; };
        for (const auto& w : maybe) {
            int hits = 0;
            for (const auto& k : good) {
                Spot s;
                hits += place(k.object, w, readable, s) && close(s, k.at);
            }
            if (hits > agreed_ || (hits == agreed_ && hits && better(w, where_))) agreed_ = hits, where_ = w;
        }
        return learned_ = agreed_ * 10 >= asked_ * 9;
    }

    struct Near {
        std::uintptr_t object;
        float away;
    };
    // The nearest first. Between `from` and `to` metres.
    template <typename Readable>
    const std::vector<Near>& near_to(const Pool& pool, const Spot& at, float from, float to, std::size_t most, const Readable& readable) {
        found_.clear();
        live_ = 0;
        if (!learned_ || !coop_things::finite(at)) return found_;
        for (std::uint32_t i = 0; i < pool.capacity; ++i) {
            if (!pool.live(i)) continue;
            ++live_;
            const auto object = pool.items + std::size_t{pool.stride} * i;
            Spot s;
            if (!place(object, where_, readable, s)) continue;
            const float dx = s.x - at.x, dy = s.y - at.y, dz = s.z - at.z, away = dx * dx + dy * dy + dz * dz;
            if (away >= from * from && away <= to * to) found_.push_back({object, away});
        }
        const auto nearer = [](const Near& a, const Near& b) { return a.away < b.away; };
        if (found_.size() > most) {
            std::nth_element(found_.begin(), found_.begin() + static_cast<std::ptrdiff_t>(most), found_.end(), nearer);
            found_.resize(most);
        }
        std::sort(found_.begin(), found_.end(), nearer);
        return found_;
    }
    int live() const { return live_; }

private:
    static bool inside(const Pool& p, std::uintptr_t object) {
        return object >= p.items && object < p.items + std::size_t{p.stride} * p.capacity && (object - p.items) % p.stride == 0;
    }
    static bool close(const Spot& a, const Spot& b) {
        return coop_things::finite(a) && std::fabs(a.x - b.x) < 0.05f && std::fabs(a.y - b.y) < 0.05f && std::fabs(a.z - b.z) < 0.05f;
    }
    static std::uintptr_t follow(std::uintptr_t at) {
        std::uint64_t v;
        std::memcpy(&v, reinterpret_cast<const void*>(at), 8);
        return v >= 0x10000 && v < 0x7FFFFFFF0000ull && v % 8 == 0 ? static_cast<std::uintptr_t>(v) : 0;
    }
    template <typename Readable>
    static bool place(std::uintptr_t object, const Where& w, const Readable& readable, Spot& out) {
        auto at = object;
        if (w.through >= 0) {
            at = follow(object + w.through);
            if (!at || !readable(at, w.offset + 16)) return false;
        }
        out = take(at + w.offset, w.form);
        return coop_things::finite(out);
    }

    Where where_{};
    bool learned_ = false;
    int agreed_ = 0, asked_ = 0, live_ = 0;
    std::vector<Near> found_;
};

} // namespace coop_things
