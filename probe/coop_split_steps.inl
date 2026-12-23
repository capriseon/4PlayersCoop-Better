// Which steps of the drawing run in whose frames, counted for a few seconds, once per version. Included by coop_split.cpp,
// inside its private namespace. VODKA's authors found where the game starts each step and what the numbers stand for
// (larp-game, `render_phases`, GPL-3.0): 19 is the light that bounces around. Its store is made anew in every other frame,
// which with two players in turns is always the same one's. Only counts, and takes its hook away again.
namespace steps {

constexpr std::uintptr_t kStart = 0x43C3890;
constexpr std::uint32_t kFrames = 240;
struct Record { void* unknown; std::uint64_t (*run)(void*); void* with; std::uint32_t argument, id; };
static_assert(offsetof(Record, id) == 0x1C);
using StartFn = std::uint64_t (*)(const std::uint8_t* record);
StartFn nextStart = nullptr;
struct Row {
    std::array<std::atomic<std::uint32_t>, 2> runs{};
    std::atomic<std::uint32_t> pattern{0};
    std::array<std::atomic<std::uint64_t>, 3> code{};
};
std::array<Row, 96> rows;
std::atomic<bool> counting{false};
std::uint64_t first = 0;
int state = 0; // 1 counts, 2 is done.

std::uint64_t on_start(const std::uint8_t* record) {
    if (counting.load(std::memory_order_relaxed) && record) {
        std::uint64_t run;
        std::uint32_t id;
        std::memcpy(&run, record + 8, 8);
        std::memcpy(&id, record + 0x1C, 4);
        if (id < rows.size()) {
            auto& row = rows[id];
            const auto frame = built.load(std::memory_order_relaxed);
            row.runs[frame & 1].fetch_add(1, std::memory_order_relaxed);
            row.pattern.fetch_or(1u << (frame & 31), std::memory_order_relaxed);
            for (auto& c : row.code) {
                std::uint64_t none = 0;
                if (c.compare_exchange_strong(none, run) || none == run) break;
            }
        }
    }
    return nextStart(record);
}

// True while there is more to come. `follow` gets the code of the steps that are about light.
template <typename Follow>
bool go_on(const Follow& follow) {
    if (state == 2) return false;
    const auto at = reinterpret_cast<void*>(image + kStart);
    if (state == 0) {
        state = 2;
        if (!image || !readable(image + kStart, 16) || !bytes_are(image + kStart, {0x8B, 0x51, 0x18, 0x48, 0x8B, 0x41, 0x08})) {
            log("split screen: steps of the drawing: started somewhere else");
            return false;
        }
        void* next = nullptr;
        auto result = MH_CreateHook(at, reinterpret_cast<void*>(&on_start), &next);
        nextStart = reinterpret_cast<StartFn>(next);
        first = built.load();
        counting = true;
        if (result == MH_OK) result = MH_EnableHook(at);
        if (result != MH_OK) {
            counting = false;
            return false;
        }
        state = 1;
        return true;
    }
    if (built.load() - first < kFrames) return true;
    counting = false;
    MH_DisableHook(at);
    state = 2;
    for (std::size_t id = 0; id < rows.size(); ++id) {
        const auto& r = rows[id];
        if (!r.runs[0].load() && !r.runs[1].load()) continue;
        const auto place = [](std::uint64_t code) { return static_cast<unsigned long long>(code > image && code < image + 0x10000000 ? code - image : 0); };
        log("split screen: step %zu: %u times in P1's frames, %u in P2's, frames %08X, code %llX %llX %llX", id, r.runs[0].load(), r.runs[1].load(), r.pattern.load(), place(r.code[0].load()),
            place(r.code[1].load()), place(r.code[2].load()));
        if (id == 19 || id == 1)
            for (const auto& c : r.code)
                if (const auto rva = place(c.load())) follow(static_cast<std::uintptr_t>(rva));
    }
    return false;
}

void detach() {
    counting = false;
    if (state == 1) MH_DisableHook(reinterpret_cast<void*>(image + kStart));
    state = 2;
}

} // namespace steps
