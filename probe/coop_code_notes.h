#pragma once

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <string>
#include <vector>

// Questions about the game that can only be answered while it runs. Once per version, pieces of its code go to the
// log as text, a few lines at a time, so the next build does not have to guess how they work. Only reads.
namespace coop_study {

struct Piece {
    std::uintptr_t rva;
    int deep; // How many levels of the functions it calls come along.
};
// Addresses in this build of the game; Start() has already checked that it is this one.
inline constexpr std::array<Piece, 38> wanted{{
    {0x13B42CF, 0}, {0x1A5F9E2, 1}, {0x44E777E, 0}, {0x44C5BAD, 0},                 // Walking: where it stopped on 22 December.
    {0x4BD97A0, 3}, {0x3C14660, 2}, {0x4A93CD0, 2},                                 // Detail of characters, things and vehicles.
    {0x44C15B0, 2}, {0x4A95C70, 1}, {0x4A95DE0, 1}, {0x3C0E3E0, 1},                 // Animations.
    {0x4F2B0E8, 0}, {0x4DA925A, 0}, {0x35B4537, 0}, {0x35C7604, 0}, {0x526CC55, 0}, // Who reads the camera's place.
    {0x3A941D, 0}, {0x654CEC, 0}, {0x550C898, 1}, {0x520BD98, 0}, {0x520BCF2, 0}, {0x4FA000D, 0}, {0x557361A, 0},
    {0xF51E2D, 0}, {0x53AF8F4, 0}, {0x53AF8E2, 0}, {0xA8196D, 0}, {0xA817D1, 0}, {0x11D0A9, 0}, {0x3B0743, 0}, {0x7FE909, 0}, {0x8DFD99, 0},
    {0x4BF0730, 1}, {0x1E7F580, 0}, {0x5267747, 0},                                 // Sound.
    {0x3CCE120, 1}, {0x3CD6F80, 1}, {0x4C16F40, 0},                                 // Doors.
}};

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
    static constexpr std::size_t kMostBytes = 96 * 1024, kLongest = 3072, kLine = 540;

    explicit operator bool() const { return !waiting_.empty() || !lines_.empty(); }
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
        for (const auto& p : wanted) waiting_.push_back(p);
    }
    // A little every time it is called.
    template <typename Say>
    void go_on(const Say& say) {
        for (int i = 0; i < 3 && !lines_.empty(); ++i) {
            say(lines_.front().c_str());
            lines_.pop_front();
        }
        if (!lines_.empty() || waiting_.empty()) return;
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
            if (!peek(table_ + mid * sizeof(Entry), &e, sizeof(e))) return false;
            if (rva < e.begin) high = mid;
            else if (rva >= e.end) low = mid + 1;
            else {
                out = e;
                return true;
            }
        }
        return false;
    }
    void note(const Piece& piece) {
        if (bytes_ >= kMostBytes || image_ + piece.rva >= end_) return;
        Entry e{};
        const bool known = around(piece.rva, e);
        if (!known) e = {static_cast<std::uint32_t>(piece.rva), static_cast<std::uint32_t>(piece.rva + 256), 0};
        const bool first = seen_.insert(e.begin).second;
        // Very long ones: the part around the address asked for.
        std::uintptr_t from = e.begin, size = e.end - e.begin;
        if (size > kLongest) {
            if (piece.rva - e.begin > kLongest / 2) from = piece.rva - kLongest / 2;
            size = std::min<std::uintptr_t>(kLongest, e.end - from);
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
    std::deque<Piece> waiting_;
    std::deque<std::string> lines_;
    std::set<std::uint32_t> seen_;
};

} // namespace coop_study
