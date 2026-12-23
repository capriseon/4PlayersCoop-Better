// Watches a few of the game's own calls for coop_calls.h. Included by coop_split.cpp, inside its private namespace.
// Only copies what it is given and passes it on. After the first few of each kind it only passes on.
namespace calls {

constexpr int kEach = 14;
using Inner = std::uint64_t (*)(const void*);
std::array<Inner, coop_calls::watched.size()> next{};
std::array<void*, coop_calls::watched.size()> at{};
std::array<std::atomic<int>, coop_calls::watched.size()> count{};
std::mutex lock;
std::deque<coop_calls::Seen> seen;

void note(std::size_t which, const void* block) {
    const int nth = ++count[which];
    if (nth > kEach || !block) return;
    coop_calls::Seen s;
    s.which = static_cast<int>(which), s.nth = nth;
    // The end of it may lie past the memory it is in.
    for (std::size_t bytes = coop_calls::watched[which].bytes; bytes >= 0x20 && !s.bytes; bytes -= 0x20) {
        SIZE_T copied = 0;
        if (ReadProcessMemory(GetCurrentProcess(), block, s.words.data(), bytes, &copied) && copied == bytes) s.bytes = bytes;
    }
    std::lock_guard hold(lock);
    if (seen.size() < 80) seen.push_back(s);
}
template <std::size_t I>
std::uint64_t on_call(const void* block) {
    note(I, block);
    return next[I](block);
}
template <std::size_t... I>
constexpr std::array<Inner, sizeof...(I)> detours(std::index_sequence<I...>) { return {&on_call<I>...}; }

int attach() {
    if (!image) return -1;
    auto result = MH_Initialize();
    if (result != MH_OK && result != MH_ERROR_ALREADY_INITIALIZED) return -1;
    constexpr auto mine = detours(std::make_index_sequence<coop_calls::watched.size()>{});
    int n = 0;
    for (std::size_t i = 0; i < mine.size(); ++i) {
        const auto& w = coop_calls::watched[i];
        std::array<std::uint8_t, 0x60> code{};
        SIZE_T copied = 0;
        if (at[i] || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(image + w.entry), code.data(), code.size(), &copied) || copied != code.size() ||
            !coop_calls::is_it(code.data(), code.size(), w)) continue;
        void* const target = reinterpret_cast<void*>(image + w.inner);
        void* original = nullptr;
        if (MH_CreateHook(target, reinterpret_cast<void*>(mine[i]), &original) != MH_OK) continue;
        next[i] = reinterpret_cast<Inner>(original);
        if (MH_EnableHook(target) != MH_OK) {
            MH_RemoveHook(target);
            continue;
        }
        at[i] = target;
        ++n;
    }
    return n;
}
// The way back stays: a call may be on its way through.
bool detach() {
    bool any = false;
    for (auto& target : at)
        if (void* const was = std::exchange(target, nullptr)) MH_DisableHook(was), any = true;
    return any;
}

} // namespace calls
