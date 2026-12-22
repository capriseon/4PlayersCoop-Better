// Which steps of the game's drawing run in whose frames, counted for a few seconds, once per version. Included by
// coop_split.cpp, inside its unnamed namespace. Every step of a frame goes through one small function (known from VODKA,
// larp-game hooks.rs, GPL-3.0, with the names of the steps). A shadow map that is only drawn every few frames stands out:
// it then shows what the other player's camera left behind. Only counts, and takes its hook away again.
namespace phases {

constexpr std::uintptr_t kInvoke = 0x43C3890;
constexpr std::uint32_t kFrames = 240;
using InvokeFn = std::uint64_t (*)(const std::uint8_t* record, void*, void*, void*);
InvokeFn nextInvoke = nullptr;
std::atomic<bool> counting{false};
std::atomic<std::uint64_t> first{0};
struct Row {
    std::array<std::atomic<std::uint32_t>, 2> times{};
    std::atomic<std::uint32_t> pattern{0};
    std::atomic<std::uintptr_t> code{0};
};
std::array<Row, 96> rows;
int state = 0; // 1 counts, 2 is done.

std::uint64_t on_step(const std::uint8_t* record, void* a, void* b, void* c) {
    Inside guard;
    if (counting.load(std::memory_order_relaxed) && record) {
        std::uint32_t id;
        std::uintptr_t code;
        std::memcpy(&id, record + 0x1C, sizeof(id));
        std::memcpy(&code, record + 8, sizeof(code));
        if (id < rows.size()) {
            const auto frame = built.load(std::memory_order_relaxed);
            auto& row = rows[id];
            row.times[frame & 1].fetch_add(1, std::memory_order_relaxed);
            row.code.store(code, std::memory_order_relaxed);
            row.pattern.fetch_or(1u << (frame & 31), std::memory_order_relaxed);
        }
    }
    return nextInvoke(record, a, b, c);
}

const char* name(std::size_t id) {
    static constexpr std::pair<std::size_t, const char*> names[]{{1, "lighting"}, {17, "water"}, {18, "reflection map"}, {19, "indirect light"}, {21, "paraboloid shadows"}, {22, "sun shadows"},
        {23, "sun shadows 0"}, {24, "sun shadows 1"}, {25, "sun shadows 2"}, {26, "sun shadows 3"}, {33, "ground textures"}, {34, "height map"}, {43, "mirrors"}, {44, "trails"}, {46, "traced lamp shadows"},
        {47, "traced sun shadows"}, {48, "hair shadows"}};
    for (const auto& n : names)
        if (n.first == id) return n.second;
    return "";
}

// True while there is more to come. `found` gets the code of the steps that make shadows.
template <typename Found>
bool go_on(Log say, const Found& found) {
    if (state == 2) return false;
    if (state == 0) {
        state = 2;
        const auto at = image + kInvoke;
        if (!image || !readable(at, 16) || !(bytes_are(at, {0x8B, 0x51, 0x18, 0x48, 0x8B, 0x41, 0x08}) || bytes_are(at, {0xE9}) || bytes_are(at, {0xFF, 0x25}))) return false;
        void* next = nullptr;
        auto result = MH_CreateHook(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&on_step), &next);
        nextInvoke = reinterpret_cast<InvokeFn>(next);
        first = built.load();
        counting = true;
        if (result == MH_OK) result = MH_EnableHook(reinterpret_cast<void*>(at));
        if (result != MH_OK) {
            counting = false;
            return false;
        }
        state = 1;
        return true;
    }
    if (built.load() - first.load() < kFrames) return true;
    counting = false;
    MH_DisableHook(reinterpret_cast<void*>(image + kInvoke));
    state = 2;
    char line[160];
    for (std::size_t id = 0; id < rows.size(); ++id) {
        const auto even = rows[id].times[0].load(), odd = rows[id].times[1].load();
        if (!even && !odd) continue;
        const auto code = rows[id].code.load();
        std::snprintf(line, sizeof(line), "drawing step %zu %s: %u and %u times in %u frames, in frames %08X, code %llX", id, name(id), even, odd, kFrames, rows[id].pattern.load(),
                      static_cast<unsigned long long>(code >= image ? code - image : code));
        say(line);
        if (*name(id) && id >= 21 && id != 33 && id != 43 && code > image) found(code - image);
    }
    return true;
}

void detach() {
    counting = false;
    if (state == 1) MH_DisableHook(reinterpret_cast<void*>(image + kInvoke));
    state = 2;
}

} // namespace phases
