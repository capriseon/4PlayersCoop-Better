// Raises the settings in coop_quality.h while the screen is split. Included by coop_split.cpp, inside its unnamed
// namespace. The change goes the way the game's own menu page sends one: a copy of the current block, handed to the
// settings manager. The moment for it is the one VODKA uses, when the game asks the manager whether it has news.
namespace quality {

constexpr std::uintptr_t kAsks = 0x4F6C90, kUpdate = 0xCAB420;
constexpr std::size_t kCurrent = 0x848, kPending = 0x2488, kRestart = 0x248B, kSetSlot = 0x40, kUpdateSlot = 0x18, kAsksSlot = 0x20;

using AsksFn = std::uint64_t(STDMETHODCALLTYPE*)(std::uint8_t* manager);
using SetFn = std::uint8_t(STDMETHODCALLTYPE*)(std::uint8_t* manager, const void* block);
AsksFn nextAsks = nullptr;
void* hookedAt = nullptr;
std::atomic<bool> wanted{false};
std::atomic<int> state{0}; // 0 as the game has it, 1 ours, -1 not possible.
std::array<float, coop_quality::fields.size()> before{}, ours{};
int checks = 0, lines = 0;

void hand_over(std::uint8_t* manager, bool on) {
    alignas(16) static std::uint8_t copy[coop_quality::kBlock];
    std::memcpy(copy, manager + kCurrent, sizeof(copy));
    int changed = 0;
    for (std::size_t i = 0; i < coop_quality::fields.size(); ++i) {
        const auto& f = coop_quality::fields[i];
        const float now = coop_quality::read(copy, f);
        if (on) before[i] = now, ours[i] = coop_quality::better(f, now);
        const float want = on ? ours[i] : now == ours[i] ? before[i] : now; // Changed in F10 meanwhile: that stays.
        if (want == now) continue;
        coop_quality::write(copy, f, want);
        ++changed;
        if (on) log("split screen: more detail: %s from %.2f to %.2f", f.name, now, want);
    }
    if (changed) {
        const auto set = *reinterpret_cast<SetFn*>(*reinterpret_cast<std::uintptr_t*>(manager) + kSetSlot);
        const bool taken = set(manager, copy) & 1;
        log("split screen: more detail %s, %d settings%s", on ? "is on" : "is off again", changed, taken ? "" : ", but the game took no change");
    }
    state = on ? 1 : 0;
    checks = 0;
}

std::uint64_t STDMETHODCALLTYPE on_asks(std::uint8_t* manager) {
    Inside guard;
    const bool on = wanted.load();
    const int now = state.load();
    if (manager && now >= 0 && (now == 1) != on) {
        static bool checked = false;
        if (!std::exchange(checked, true)) {
            std::uintptr_t table = 0;
            const bool good = readable(reinterpret_cast<std::uintptr_t>(manager), 8) && readable(reinterpret_cast<std::uintptr_t>(manager) + kCurrent, coop_quality::kBlock) &&
                readable(reinterpret_cast<std::uintptr_t>(manager) + kPending, 8) && readable(table = *reinterpret_cast<std::uintptr_t*>(manager), kSetSlot + 8) &&
                *reinterpret_cast<std::uintptr_t*>(table + kUpdateSlot) == image + kUpdate && *reinterpret_cast<std::uintptr_t*>(table + kAsksSlot) == image + kAsks;
            if (!good) {
                state = -1;
                log("split screen: more detail is not possible, the settings are somewhere else in this game");
            }
        }
        // Nothing else of the game's under way.
        if (state.load() >= 0 && !manager[kPending] && !manager[kRestart]) hand_over(manager, on);
    } else if (manager && now == 1 && ++checks % 60 == 0 && !manager[kPending]) {
        // VODKA puts its own draw distance over the first three whenever settings are taken.
        int put = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            const auto& f = coop_quality::fields[i];
            const float have = coop_quality::read(manager + kCurrent, f);
            if (have == ours[i] || std::fabs(have - before[i]) > 0.001f) continue;
            coop_quality::write(manager + kCurrent, f, ours[i]);
            ++put;
        }
        if (put && lines++ < 4) log("split screen: more detail: %d settings had gone back to VODKA's, put in again", put);
    }
    return nextAsks(manager);
}

bool attach() {
    if (hookedAt) return true;
    if (state.load() < 0) return false;
    const auto at = image + kAsks;
    // As the game has it, or with VODKA's jump there.
    if (!bytes_are(at, {0x8B, 0x91, 0x40, 0x08, 0x00, 0x00}) && !bytes_are(at, {0xE9}) && !bytes_are(at, {0xFF, 0x25}) && !bytes_are(at, {0x49, 0xBB}) && !bytes_are(at, {0x48, 0xB8})) {
        state = -1;
        log("split screen: more detail is not possible, this game's settings are different");
        return false;
    }
    log("split screen: first use of more detail");
    void* next = nullptr;
    auto result = MH_CreateHook(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&on_asks), &next);
    nextAsks = reinterpret_cast<AsksFn>(next);
    if (result == MH_OK) result = MH_EnableHook(reinterpret_cast<void*>(at));
    if (result != MH_OK) {
        state = -1;
        log("split screen: more detail is not possible (%s)", MH_StatusToString(result));
        return false;
    }
    hookedAt = reinterpret_cast<void*>(at);
    return true;
}

void detach() {
    if (hookedAt) MH_DisableHook(std::exchange(hookedAt, nullptr));
}

} // namespace quality
