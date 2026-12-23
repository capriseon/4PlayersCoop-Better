// Which numbers in the game's own memory count the frames, or are one thing in even frames and another in odd ones.
// Something in there decides that the bounced light's store is made anew in every other frame, and for two players in turns
// that is always the same one's. Looked for once per version, on a thread of its own, and only read. Included by
// coop_split.cpp, inside its private namespace.
namespace ticks {

struct Found { std::uint32_t rva; bool turns; };
std::vector<Found> found;
std::atomic<int> state{0}; // 1 looks, 2 is done.
std::thread worker;
std::atomic<bool> stop{false};
int looked = 0;

bool copy(std::uintptr_t at, void* to, std::size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, size, &got) && got == size;
}

// The frame a piece was read in. Read again when a new one began meanwhile, or it could be either.
template <typename Clock>
bool copy_within(const Clock& clock, std::uintptr_t at, void* to, std::size_t size, std::uint64_t& frame) {
    for (int i = 0; i < 4; ++i) {
        frame = clock();
        if (!copy(at, to, size)) return false;
        if (clock() == frame) return true;
    }
    return false;
}

template <typename Clock>
std::vector<Found> search(std::uintptr_t base, const std::vector<std::pair<std::uint32_t, std::uint32_t>>& parts, const Clock& clock) {
    constexpr std::size_t kPiece = 1024 * 1024;
    struct Maybe { std::uint32_t rva, value; std::uint64_t frame; bool turns; int right = 0, wrong = 0; };
    std::vector<Maybe> maybe;
    std::vector<std::uint32_t> before(kPiece / 4), after(kPiece / 4);
    const auto wait_for = [&](std::uint64_t frame) { // At most two seconds.
        for (int i = 0; i < 1000 && clock() < frame && !stop; ++i) Sleep(2);
        return clock() >= frame && !stop;
    };
    for (const auto& [from, size] : parts) {
        for (std::uint32_t at = 0; at + 4 <= size; at += static_cast<std::uint32_t>(kPiece)) {
            const auto bytes = std::min<std::size_t>(kPiece, size - at) & ~std::size_t{3};
            std::uint64_t f0 = 0, f1 = 0;
            if (!copy_within(clock, base + from + at, before.data(), bytes, f0) || !wait_for(f0 + 3) || !copy_within(clock, base + from + at, after.data(), bytes, f1)) {
                if (stop) return {};
                continue;
            }
            const auto passed = static_cast<std::uint32_t>(f1 - f0);
            for (std::size_t i = 0; i < bytes / 4; ++i) {
                const auto a = before[i], b = after[i];
                if (a == b) continue;
                const bool counts = b - a >= passed - 1 && b - a <= passed + 1, turns = (a ^ b) == 1 && (a | b) == 1;
                if ((counts || turns) && maybe.size() < 60000) maybe.push_back({static_cast<std::uint32_t>(from + at + i * 4), b, f1, turns && !counts});
            }
        }
    }
    // Then only those, again and again. A small one may be both at first: 0 to 1.
    for (int round = 0; round < 24 && !stop; ++round) {
        if (!wait_for(clock() + 1 + static_cast<unsigned>(round % 3))) break;
        for (auto& m : maybe) {
            std::uint32_t now = 0;
            std::uint64_t frame = 0;
            if (m.wrong > 2 || !copy_within(clock, base + m.rva, &now, 4, frame)) continue;
            const auto passed = static_cast<std::uint32_t>(frame - m.frame);
            const bool counts = now - m.value >= passed - (passed > 0) && now - m.value <= passed + 1, turns = now < 2 && m.value < 2 && ((now ^ m.value) == (passed & 1));
            if (!counts && turns && m.right == 0) m.turns = true;
            (m.turns ? turns : counts) ? ++m.right : ++m.wrong;
            m.value = now, m.frame = frame;
        }
        maybe.erase(std::remove_if(maybe.begin(), maybe.end(), [](const Maybe& m) { return m.wrong > 2; }), maybe.end());
    }
    std::vector<Found> out;
    for (const auto& m : maybe)
        if (m.right >= 18) out.push_back({m.rva, m.turns});
    return out;
}

// True while there is more to come.
template <typename Take>
bool go_on(const Take& take) {
    if (state == 0) {
        state = 1;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> parts;
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (image && copy(image, &dos, sizeof(dos)) && copy(image + static_cast<std::uintptr_t>(dos.e_lfanew), &nt, sizeof(nt))) {
            for (unsigned i = 0; i < nt.FileHeader.NumberOfSections && i < 40; ++i) {
                IMAGE_SECTION_HEADER part{};
                if (!copy(image + static_cast<std::uintptr_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader + i * sizeof(part), &part, sizeof(part))) break;
                if (!(part.Characteristics & IMAGE_SCN_MEM_WRITE) || (part.Characteristics & IMAGE_SCN_MEM_EXECUTE) || part.Misc.VirtualSize > 200u << 20) continue;
                parts.push_back({part.VirtualAddress, part.Misc.VirtualSize});
                looked += static_cast<int>(part.Misc.VirtualSize >> 20);
            }
        }
        worker = std::thread([parts = std::move(parts)] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            found = search(image, parts, [] { return built.load(); });
            state = 2;
        });
        return true;
    }
    if (state == 1) return true;
    if (worker.joinable()) {
        worker.join();
        log("split screen: frame counters: %zu in %d MB", found.size(), looked);
        std::string line;
        for (const auto& f : found) {
            char one[16];
            std::snprintf(one, sizeof(one), " %X%s", f.rva, f.turns ? "t" : "");
            line += one;
            if (line.size() > 400) log("split screen: frame counters:%s", line.c_str()), line.clear();
        }
        if (!line.empty()) log("split screen: frame counters:%s", line.c_str());
        for (const auto& f : found) take(f);
    }
    return false;
}

void detach() {
    stop = true;
    if (worker.joinable()) worker.join();
}

} // namespace ticks
