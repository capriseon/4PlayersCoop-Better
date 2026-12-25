#pragma once

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <string_view>
#include <string>
#include <utility>
#include <vector>

// Questions about the game that can only be answered while it runs. Once per version, pieces of its code go to the
// log as text, a few lines at a time, so the next build does not have to guess how they work. Only reads.
namespace coop_study {

struct Piece {
    std::uintptr_t rva;
    int deep; // How many levels of the functions it calls come along.
};
// Addresses in this build of the game; Start() has already checked that it is this one.
// Punches, cover, crimes, what the game measures its detail from and the blocks of a few script calls went to the log on 23
// December. Now the light: what it remembers lies in buffers as well, and nobody here knows yet which ones.
inline constexpr std::array<Piece, 5> wanted{{
    {0x22A3E9, 2},  // Bounced light: whether this frame goes on from the last one (VODKA, `denoiser_histories`),
    {0x22AF09, 2},  // and reflections.
    {0x358F400, 0}, // The rest of what reflections are told. The first 3 KB are known.
    {0x4F942D0, 1}, // How finely they are worked out,
    {0x52053D0, 1}, // and when they are not smoothed.
}};
// The neighbours of the first two, all of them: the same part of the game.
inline constexpr std::uintptr_t kLightFrom = 0x229BD0, kLightTo = 0x22C070;
// And who uses these. A number that stands for a place inside something is looked for as it is, a function by the calls
// that go to it, and something in memory by whoever reads it. Of those, only the ones that then ask whether it is an even
// or an odd one: that is how the game does something in every other frame.
// Or it is put into something, this far from where that begins. `Puts` only counts what comes from a counter of frames.
enum class Use { Number, Calls, Turns, Reads, Puts };
struct Sought {
    std::uint32_t what;
    Use use;
    int most;       // How many of the functions that use it go to the log as code. The rest only by address.
};
// The frame's number for the shaders (coop_turns.h) is 1520 bytes into what they are told. Whoever puts it there is what
// has to be changed so that each player gets all the numbers. The counters of frames, found while the game runs
// (coop_split_ticks.inl), come on top.
inline constexpr std::array<Sought, 1> sought{{
    {1520, Use::Puts, 24},
}};
// How much detail something gets, and who loads and fades it. Everything around these was noted on 23 December, they were not.
inline constexpr std::array<Piece, 17> detailWanted{{
    {0x4E67F30, 0}, // What is seen, with its distance, for drawing: how big it is,
    {0x4F2B390, 1}, // and whether it is too far away.
    {0x4E75F30, 1}, // The lens in every distance. Whose, in P2's frame?
    {0x35A4BF0, 1}, // From a distance to a model's level.
    {0x4E726B0, 0}, // Where somebody's level for drawing is kept (3B8 in there).
    {0xCFB520, 0},  // Around the level that has to be loaded: may it,
    {0xCFB9E0, 0},  // is it the one on its way,
    {0xC3C670, 0},  // call that off,
    {0x98C4C0, 0},  // ask for one,
    {0x19E4DD0, 0}, // is it there,
    {0xCFBA00, 0},  // and put it on.
    {0x17AB090, 0}, // What comes after a level that is looked at every two seconds.
    {0x31F8870, 0}, // How somebody's distance is stretched,
    {0x2005BF0, 0}, // and what else changes his level.
    {0x4E7D3E0, 0}, // The other half of 4F93F00.
    {0xEA6F20, 0},  // Takes 0 to 3 by size and distance.
    {0x4E8B4F0, 1}, // Gets a list with the camera's place and every thing's size on the screen (73760).
}};
inline constexpr std::array<Sought, 9> detailSought{{
    {0x42EE, Use::Number, 8},      // Who goes by somebody's level.
    {0x31F7580, Use::Calls, 3},
    {0xCFB250, Use::Calls, 3},
    {0x4E726B0, Use::Calls, 10},   // One of them writes the level for drawing.
    {0x4E75F30, Use::Calls, 6},
    {0x4F93F00, Use::Calls, 4},
    {0x936460, Use::Calls, 3},     // Who comes first, and what the others go without.
    {0x4B3D50, Use::Calls, 2},
    {0x2090B20, Use::Calls, 2},
}};
// Whether what comes before `at` in `code` ends in putting a register that far into something: mov [register+offset], register.
inline bool puts_register(const std::uint8_t* code, std::size_t at) {
    if (at >= 2 && code[at - 2] == 0x89 && (code[at - 1] & 0xC0) == 0x80 && (code[at - 1] & 7) != 4) return true;
    return at >= 3 && code[at - 3] == 0x89 && (code[at - 2] & 0xC7) == 0x84; // Counted from the stack or the like.
}
// Whether what follows asks for even or odd: and r,1  test r,1  bt r,0, or the same with every fourth.
inline bool asks_for_turns(const std::uint8_t* code, std::size_t size) {
    for (std::size_t i = 0; i + 3 <= size; ++i) {
        const auto a = code[i], b = code[i + 1], c = code[i + 2];
        if ((a == 0xA8 || a == 0x24) && (b == 1 || b == 3)) return true;
        if (a == 0x83 && b >= 0xE0 && b <= 0xE7 && (c == 1 || c == 3)) return true;
        if (a == 0xF6 && b >= 0xC0 && b <= 0xC7 && (c == 1 || c == 3)) return true;
        if (a == 0x0F && b == 0xBA && c >= 0xE0 && c <= 0xE7 && i + 4 <= size && code[i + 3] < 2) return true;
    }
    return false;
}

inline std::string base64(const std::uint8_t* data, std::size_t size) {
    static constexpr char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(size * 4 / 3 + 4);
    for (std::size_t i = 0; i < size; i += 3) {
        const std::uint32_t v = data[i] << 16 | (i + 1 < size ? data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += letters[v >> 18];
        out += letters[v >> 12 & 63];
        out += i + 1 < size ? letters[v >> 6 & 63] : '=';
        out += i + 2 < size ? letters[v & 63] : '=';
    }
    return out;
}

class CodeNotes {
public:
    static constexpr std::size_t kMostBytes = 420 * 1024, kLongest = 3072, kLine = 540;

    explicit operator bool() const { return !waiting_.empty() || !lines_.empty() || searchAt_ < searchEnd_; }
    void start(std::uintptr_t image) {
        image_ = image;
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (!image || !peek(image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
            !peek(image + static_cast<std::uintptr_t>(dos.e_lfanew), &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return;
        end_ = image + nt.OptionalHeader.SizeOfImage;
        const auto& table = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        table_ = image + table.VirtualAddress;
        entries_ = table.VirtualAddress ? table.Size / sizeof(Entry) : 0;
        // All of it at once: it is asked thousands of times when the search is over.
        copy_.assign(entries_ < 2000000 ? entries_ : 0, Entry{});
        if (!copy_.empty() && !peek(table_, copy_.data(), copy_.size() * sizeof(Entry))) copy_.clear();
        // Where the code is: everything the game's own table of functions speaks of.
        Entry one{}, last{};
        if (!seek_.empty() && entries_ && peek(table_, &one, sizeof(one)) && peek(table_ + (entries_ - 1) * sizeof(Entry), &last, sizeof(last)) && one.begin < last.end && last.end < nt.OptionalHeader.SizeOfImage)
            searchAt_ = one.begin, searchEnd_ = last.end;
        else
            wait_for_wanted();
    }
    void first(Piece p) { waiting_.push_front(p); }
    void also(Piece p) { waiting_.push_back(p); }
    // One of the counters that Puts goes by. It is not looked for itself.
    void counts(std::uint32_t rva) { counters_.push_back(rva); }
    void look_for(const Sought& s) { seek_.push_back(s), found_.emplace_back(), all_.push_back(0); }
    // A little every time it is called.
    template <typename Say>
    void go_on(const Say& say) {
        for (int i = 0; i < 8 && !lines_.empty(); ++i) {
            say(lines_.front().c_str());
            lines_.pop_front();
        }
        if (!lines_.empty()) return;
        if (searchAt_ < searchEnd_) return search();
        if (waiting_.empty()) return;
        const auto piece = waiting_.front();
        waiting_.pop_front();
        note(piece);
        if (waiting_.empty()) lines_.push_back("code notes: done, " + std::to_string(bytes_) + " bytes");
    }

private:
    struct Entry { std::uint32_t begin, end, unwind; };
    static bool peek(std::uintptr_t at, void* to, std::size_t size) {
        SIZE_T copied = 0;
        return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, size, &copied) && copied == size;
    }
    // The function around an address, by the game's own table.
    bool around(std::uintptr_t rva, Entry& out) const {
        std::size_t low = 0, high = entries_;
        while (low < high) {
            const auto mid = (low + high) / 2;
            Entry e{};
            if (!copy_.empty()) e = copy_[mid];
            else if (!peek(table_ + mid * sizeof(Entry), &e, sizeof(e))) return false;
            if (rva < e.begin) high = mid;
            else if (rva >= e.end) low = mid + 1;
            else {
                out = e;
                return true;
            }
        }
        return false;
    }
    void wait_for_wanted() {
        for (const auto& p : wanted) waiting_.push_back(p);
        // The functions in between, by the game's own table.
        for (std::uintptr_t at = kLightFrom; at < kLightTo;) {
            Entry e{};
            if (!around(at, e)) {
                at += 16; // Between two of them.
                continue;
            }
            waiting_.push_back({e.begin, 0});
            at = e.end;
        }
    }
    // Whether the last bit of code before `at` reads one of the counters.
    bool from_counter(std::size_t at, std::uintptr_t from) const {
        for (std::size_t i = at > 200 ? at - 200 : 2; i + 4 <= at; ++i) {
            if (i < 2 || (room_[i - 2] != 0x8B && room_[i - 2] != 0x8D) || (room_[i - 1] & 0xC7) != 0x05) continue; // Itself, or where it is.
            std::uint32_t v;
            std::memcpy(&v, &room_[i], 4);
            if (std::binary_search(counters_.begin(), counters_.end(), static_cast<std::uint32_t>(from + i + 4) + v)) return true;
        }
        return false;
    }
    // A stretch at a time.
    void search() {
        std::sort(counters_.begin(), counters_.end());
        constexpr std::uintptr_t kStretch = 128u << 10; // A few milliseconds, as this goes on while they play.
        const auto from = searchAt_, size = std::min(kStretch, searchEnd_ - from);
        searchAt_ += size;
        constexpr std::size_t kAfter = 56; // How far on the question may be.
        room_.resize(static_cast<std::size_t>(size + 8 + kAfter));
        const std::size_t got = peek(image_ + from, room_.data(), room_.size()) ? room_.size() : peek(image_ + from, room_.data(), size) ? size : 0;
        const bool calls = std::any_of(seek_.begin(), seek_.end(), [](const Sought& s) { return s.use == Use::Calls; });
        std::vector<std::uint32_t> plain; // Looked for as they are. Hardly any byte in the code begins one, so this is quick.
        for (const auto& s : seek_)
            if (s.use == Use::Number || s.use == Use::Puts) plain.push_back(s.what);
        std::uint32_t low = 0xFFFFFFFFu;
        for (const auto& s : seek_)
            if (s.use == Use::Turns || s.use == Use::Reads) low = std::min(low, s.what);
        for (std::size_t i = 0; i + 4 <= got && i < size; ++i) {
            std::uint32_t v;
            std::memcpy(&v, &room_[i], 4);
            const auto next = static_cast<std::uint32_t>(from + i + 4) + v; // What it is, counted from the next instruction.
            const bool reads = i && (room_[i - 1] & 0xC7) == 0x05; // Something in memory, seen from here.
            // Nearly every byte is none of these, and there are a hundred million of them.
            const bool call = calls && i && (room_[i - 1] == 0xE8 || room_[i - 1] == 0xE9);
            if ((!reads || next + 4 < low) && !call && std::find(plain.begin(), plain.end(), v) == plain.end()) continue;
            for (std::size_t s = 0; s < seek_.size(); ++s) {
                bool uses = false;
                switch (seek_[s].use) {
                    case Use::Number: uses = v == seek_[s].what; break;
                    case Use::Calls: uses = i && (room_[i - 1] == 0xE8 || room_[i - 1] == 0xE9) && next == seek_[s].what; break;
                    case Use::Puts:
                        if (v == seek_[s].what && puts_register(room_.data(), i)) ++all_[s], uses = from_counter(i, from);
                        break;
                    case Use::Reads:
                        uses = (next == seek_[s].what || next + 1 == seek_[s].what || next + 4 == seek_[s].what) && reads;
                        break;
                    case Use::Turns: // With a number of one or four bytes after it, or none.
                        uses = (next == seek_[s].what || next + 1 == seek_[s].what || next + 4 == seek_[s].what) && reads;
                        if (uses) ++all_[s];
                        uses = uses && asks_for_turns(&room_[i + 4], std::min(kAfter, got - i - 4));
                        break;
                }
                if (uses && found_[s].size() < 600) found_[s].push_back(static_cast<std::uint32_t>(from + i));
            }
        }
        if (searchAt_ < searchEnd_) return;
        room_ = {};
        const std::deque<Piece> before = std::exchange(waiting_, {});
        for (std::size_t s = 0; s < seek_.size(); ++s) {
            std::vector<std::uint32_t> places;
            std::set<std::uint32_t> functions;
            for (const auto at : found_[s]) {
                Entry e{};
                if (!around(at, e)) continue; // Not in a function: chance.
                places.push_back(at);
                if (functions.insert(e.begin).second && static_cast<int>(functions.size()) <= seek_[s].most) waiting_.push_back({at, -1});
            }
            char head[96];
            std::snprintf(head, sizeof(head), "code uses of %X: %zu in %zu functions, of %d:", seek_[s].what, places.size(), functions.size(), seek_[s].use == Use::Turns || seek_[s].use == Use::Puts ? all_[s] : static_cast<int>(found_[s].size()));
            std::string line = head;
            for (const auto at : places) {
                char one[12];
                std::snprintf(one, sizeof(one), " %X", at);
                line += one;
                if (line.size() > 600) lines_.push_back(line), line = "code uses, more:";
            }
            lines_.push_back(line);
        }
        for (const auto& p : before) waiting_.push_back(p);
        wait_for_wanted();
        if (waiting_.empty()) lines_.push_back("code notes: done, " + std::to_string(bytes_) + " bytes");
    }
    void note(const Piece& piece) {
        if (bytes_ >= kMostBytes || image_ + piece.rva >= end_) return;
        Entry e{};
        const bool known = around(piece.rva, e);
        if (!known) e = {static_cast<std::uint32_t>(piece.rva), static_cast<std::uint32_t>(piece.rva + 256), 0};
        const bool first = seen_.insert(e.begin).second;
        // Very long ones: the part around the address asked for.
        std::uintptr_t from = e.begin, size = e.end - e.begin;
        const std::uintptr_t longest = piece.deep < 0 ? 1100 : kLongest;
        if (size > longest) {
            if (piece.rva - e.begin > longest / 2) from = piece.rva - longest / 2;
            size = std::min<std::uintptr_t>(longest, e.end - from);
        }
        std::vector<std::uint8_t> code(size);
        if (!first || !peek(image_ + from, code.data(), size)) return;
        bytes_ += size;
        char head[96];
        for (std::size_t at = 0; at < size; at += kLine) {
            std::snprintf(head, sizeof(head), "code %llX+%zX of %X-%X%s ", static_cast<unsigned long long>(from), at, e.begin, e.end, known ? "" : "?");
            lines_.push_back(head + base64(code.data() + at, std::min<std::size_t>(kLine, size - at)));
        }
        if (piece.deep <= 0) return;
        int followed = 0;
        for (std::size_t i = 0; i + 5 <= size && followed < 10; ++i) {
            if (code[i] != 0xE8 && code[i] != 0xE9) continue;
            std::int32_t away;
            std::memcpy(&away, &code[i + 1], 4);
            const auto to = static_cast<std::intptr_t>(from + i + 5) + away;
            Entry callee{};
            if (to <= 0 || image_ + static_cast<std::uintptr_t>(to) >= end_ || !around(static_cast<std::uintptr_t>(to), callee) ||
                callee.begin != static_cast<std::uint32_t>(to) || seen_.count(callee.begin)) continue;
            waiting_.push_front({static_cast<std::uintptr_t>(to), piece.deep - 1});
            ++followed;
        }
    }

    std::uintptr_t image_ = 0, end_ = 0, table_ = 0;
    std::size_t entries_ = 0, bytes_ = 0;
    std::vector<Entry> copy_;
    std::uintptr_t searchAt_ = 0, searchEnd_ = 0;
    std::vector<std::uint8_t> room_;
    std::vector<std::uint32_t> counters_;
    std::vector<Sought> seek_{sought.begin(), sought.end()};
    std::vector<std::vector<std::uint32_t>> found_ = std::vector<std::vector<std::uint32_t>>(sought.size());
    std::vector<int> all_ = std::vector<int>(sought.size());
    std::deque<Piece> waiting_;
    std::deque<std::string> lines_;
    std::set<std::uint32_t> seen_;
};

} // namespace coop_study
