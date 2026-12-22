// Which layers of the sun's shadow map are drawn again in whose frames, counted for a few seconds, once per version.
// Included by coop_split.cpp, inside its unnamed namespace. From the notes of 22 December: 111C550 draws one layer, and
// leaves at once when the layer's bit at 4A04 of the shadows is not set. A layer that is due every other frame is
// always drawn for the same player, and the other one gets shadows made for somebody else's camera. Only counts, and
// takes its hook away again.
namespace phases {

constexpr std::uintptr_t kLayer = 0x111C550;
constexpr std::uint32_t kFrames = 240;
using LayerFn = std::uint64_t (*)(const std::uint8_t* shadows, std::uint32_t layer, void*, void*);
LayerFn nextLayer = nullptr;
std::atomic<bool> counting{false};
std::atomic<std::uint64_t> first{0};
struct Row {
    std::array<std::atomic<std::uint32_t>, 2> asked{}, drawn{};
    std::atomic<std::uint32_t> pattern{0}; // Over 32 frames.
};
std::array<Row, 8> rows;
std::array<std::atomic<std::uint32_t>, 2> masks{}, others{}; // Bytes 4A04 to 4A07 and 4A08 to 4A0B, as last seen.
int state = 0; // 1 counts, 2 is done.

std::uint64_t on_layer(const std::uint8_t* shadows, std::uint32_t layer, void* a, void* b) {
    Inside guard;
    if (counting.load(std::memory_order_relaxed) && shadows && layer < rows.size()) {
        std::uint32_t words[2];
        std::memcpy(words, shadows + 0x4A04, sizeof(words));
        const auto frame = built.load(std::memory_order_relaxed);
        auto& row = rows[layer];
        row.asked[frame & 1].fetch_add(1, std::memory_order_relaxed);
        if (words[0] >> layer & 1) {
            row.drawn[frame & 1].fetch_add(1, std::memory_order_relaxed);
            row.pattern.fetch_or(1u << (frame & 31), std::memory_order_relaxed);
        }
        masks[frame & 1].store(words[0], std::memory_order_relaxed);
        others[frame & 1].store(words[1], std::memory_order_relaxed);
    }
    return nextLayer(shadows, layer, a, b);
}

// True while there is more to come.
bool go_on(Log say) {
    if (state == 2) return false;
    const auto at = reinterpret_cast<void*>(image + kLayer);
    if (state == 0) {
        state = 2;
        if (!image || !readable(image + kLayer, 16) || !bytes_are(image + kLayer, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54})) return false;
        void* next = nullptr;
        auto result = MH_CreateHook(at, reinterpret_cast<void*>(&on_layer), &next);
        nextLayer = reinterpret_cast<LayerFn>(next);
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
    if (built.load() - first.load() < kFrames) return true;
    counting = false;
    MH_DisableHook(at);
    state = 2;
    char line[200];
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        if (!r.asked[0].load() && !r.asked[1].load()) continue;
        std::snprintf(line, sizeof(line), "sun shadow layer %zu: drawn in %u of %u even frames and %u of %u odd ones, in frames %08X", i, r.drawn[0].load(), r.asked[0].load(), r.drawn[1].load(), r.asked[1].load(), r.pattern.load());
        say(line);
    }
    std::snprintf(line, sizeof(line), "sun shadow marks: %08X %08X in even frames, %08X %08X in odd ones", masks[0].load(), others[0].load(), masks[1].load(), others[1].load());
    say(line);
    return true;
}

void detach() {
    counting = false;
    if (state == 1) MH_DisableHook(reinterpret_cast<void*>(image + kLayer));
    state = 2;
}

} // namespace phases
