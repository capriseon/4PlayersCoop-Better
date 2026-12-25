// Tells the game's detail whose frame comes next (coop_far.h). Included by coop_split.cpp, inside its private namespace.
// The small function is replaced by one that looks at who asks. It is asked thousands of times in a frame, on every
// thread, so it is a handful of instructions and changes nothing but what the original changes.
extern "C" {
const void* volatile coop_far_place = nullptr; // Where the next player is, as the game packs a place. None: as the game has it.
const std::uint32_t* volatile coop_far_table = nullptr;
std::uint64_t coop_far_image = 0;
std::uint32_t coop_far_factor = 0;
extern const std::uint32_t* volatile coop_ears_table; // The same for the sound (coop_split_ears.inl), which goes first.
extern std::uint32_t coop_ears_factor;
extern const void* volatile coop_ears_place;
const void* coop_far_global = nullptr; // Where the game keeps the place.
void* coop_far_rest = nullptr;     // What comes after the first instruction, with the place in xmm0.
void coop_far_ask();
extern const std::uint8_t coop_far_after_read[];
// For the few that are asked about both players (coop_split_same.inl): the answer, or nothing when it should go on below.
// `saved` is what coop_out puts on the stack, from rbx on.
const std::uint32_t* volatile coop_same_table = nullptr;
std::uint32_t coop_same_factor = 0;
volatile std::uint32_t coop_same_counting = 0;
[[gnu::used]] const void* coop_same_choose(const std::uint64_t* saved, const float* xmm6); // Only called from below.
[[gnu::used]] void coop_same_count(const std::uint64_t* saved, const float* xmm6);
}
__asm__(R"(
    .text
    # Out to C++ and back with every register as it was, but for rax, xmm0 and xmm1. The upper halves of the wide ones are
    # left alone as well, so the old instructions are used here.
    .macro coop_out what
    push %rcx
    push %rdx
    push %r8
    push %r9
    push %r10
    push %r11
    push %r15
    push %r14
    push %r13
    push %r12
    push %rdi
    push %rsi
    push %rbp
    push %rbx
    mov %rsp, %rcx
    mov %rsp, %rbx
    and $-16, %rsp
    sub $112, %rsp
    movups %xmm6, 32(%rsp)
    movups %xmm2, 48(%rsp)
    movups %xmm3, 64(%rsp)
    movups %xmm4, 80(%rsp)
    movups %xmm5, 96(%rsp)
    lea 32(%rsp), %rdx
    cld
    call \what
    movups 48(%rsp), %xmm2
    movups 64(%rsp), %xmm3
    movups 80(%rsp), %xmm4
    movups 96(%rsp), %xmm5
    mov %rbx, %rsp
    pop %rbx
    pop %rbp
    pop %rsi
    pop %rdi
    pop %r12
    pop %r13
    pop %r14
    pop %r15
    pop %r11
    pop %r10
    pop %r9
    pop %r8
    pop %rdx
    pop %rcx
    .endm
    .balign 32
    .globl coop_far_ask
coop_far_ask:
    push %rax
    cmpl $0, coop_same_counting(%rip)
    jne 5f
3:
    mov coop_ears_table(%rip), %rax
    test %rax, %rax
    jz 2f
    push %rdx
    push %r8
    mov 24(%rsp), %rdx
    sub coop_far_image(%rip), %rdx
    mov coop_ears_factor(%rip), %r8d
    imul %edx, %r8d
    shr $18, %r8d
    cmp %edx, (%rax,%r8,4)
    pop %r8
    pop %rdx
    jne 2f
    mov coop_ears_place(%rip), %rax
    vmovdqa (%rax), %xmm0
    pop %rax
    jmp *coop_far_rest(%rip)
2:
    mov coop_same_table(%rip), %rax
    test %rax, %rax
    jz 4f
    push %rdx
    push %r8
    mov 24(%rsp), %rdx
    sub coop_far_image(%rip), %rdx
    mov coop_same_factor(%rip), %r8d
    imul %edx, %r8d
    shr $25, %r8d
    cmp %edx, (%rax,%r8,4)
    pop %r8
    pop %rdx
    jne 4f
    coop_out coop_same_choose
    test %rax, %rax
    jz 4f
    vmovdqa (%rax), %xmm0
    pop %rax
    jmp *coop_far_rest(%rip)
4:
    mov coop_far_place(%rip), %rax
    test %rax, %rax
    jz 1f
    push %rdx
    push %r8
    push %r9
    mov 32(%rsp), %rdx
    sub coop_far_image(%rip), %rdx
    mov coop_far_factor(%rip), %r8d
    imul %edx, %r8d
    shr $18, %r8d
    mov coop_far_table(%rip), %r9
    cmp %edx, (%r9,%r8,4)
    pop %r9
    pop %r8
    pop %rdx
    jne 1f
    vmovdqa (%rax), %xmm0
    pop %rax
    jmp *coop_far_rest(%rip)
1:
    mov coop_far_global(%rip), %rax
    vmovdqa (%rax), %xmm0
    .globl coop_far_after_read
coop_far_after_read:
    pop %rax
    jmp *coop_far_rest(%rip)
5:
    coop_out coop_same_count
    jmp 3b
)");

namespace far_detail {

static_assert(coop_far::Table::kBits == 14, "the shift above");
std::atomic<int> way{static_cast<int>(coop_far::Way::Off)};
std::array<std::vector<std::uint32_t>, 3> tables;
void* hookedAt = nullptr;
std::uint8_t* relay = nullptr; // Never freed: a call may be on its way through at any time.
std::uint64_t usual = 0;       // The game's own eight bytes.
bool failed = false;
struct alignas(16) Spot { PackedPosition at; };
Spot spots[2];

// Room close enough for the game's short jump.
std::uint8_t* room_near(std::uintptr_t at) {
    constexpr std::uintptr_t kReach = 0x70000000, kStep = 0x10000;
    for (std::uintptr_t to = (at + kStep) & ~(kStep - 1); to < at + kReach;) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<const void*>(to), &info, sizeof(info))) break;
        const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (info.State == MEM_FREE && end - to >= kStep)
            if (auto* got = VirtualAlloc(reinterpret_cast<void*>(to), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<std::uint8_t*>(got);
        to = (std::max(end, to + kStep) + kStep - 1) & ~(kStep - 1);
    }
    for (std::uintptr_t to = (at & ~(kStep - 1)) - kStep; to > kReach && to > at - kReach && to > kStep * 16;) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<const void*>(to), &info, sizeof(info))) break;
        if (info.State == MEM_FREE)
            if (auto* got = VirtualAlloc(reinterpret_cast<void*>(to), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<std::uint8_t*>(got);
        const auto begin = reinterpret_cast<std::uintptr_t>(info.State == MEM_FREE ? reinterpret_cast<void*>(to) : info.AllocationBase ? info.AllocationBase : info.BaseAddress);
        if (begin <= kStep) break;
        to = (begin - 1) & ~(kStep - 1);
    }
    return nullptr;
}
// The first instruction is eight bytes long and starts on a border of eight, so it is changed in one go and no thread can
// be in the middle of it. (MinHook does not know this kind of instruction.)
bool write_first(std::uintptr_t at, std::uint64_t bytes) {
    DWORD old = 0;
    if ((at & 7) || !VirtualProtect(reinterpret_cast<void*>(at), 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(at), static_cast<LONG64>(bytes));
    DWORD unused = 0;
    VirtualProtect(reinterpret_cast<void*>(at), 8, old, &unused);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 8);
    return true;
}

bool attach() {
    using namespace coop_far;
    static std::mutex mutex; // The ears (coop_split_ears.inl) ask for it from their own thread.
    std::lock_guard lock(mutex);
    if (hookedAt) return true;
    if (failed || !image) return false;
    const auto refuse = [](const char* why) {
        failed = true;
        log("split screen: detail by the right player is not possible (%s)", why);
        return false;
    };
    const auto at = image + kGetter;
    if (!bytes_are(at, {0xC5, 0xF9, 0x6F, 0x05}) || !bytes_are(at + 8, {0xC5, 0xF9, 0x69, 0xC8})) return refuse("this game is different");
    int wrong = 0;
    for (const auto& s : sites) {
        std::int32_t away = 0;
        if (!bytes_are(image + s.back - 5, {0xE8})) {
            ++wrong;
            continue;
        }
        std::memcpy(&away, reinterpret_cast<const void*>(image + s.back - 4), 4);
        wrong += static_cast<std::int64_t>(s.back) + away != kGetter;
    }
    if (wrong) return refuse("the callers are somewhere else");
    coop_far_factor = Table::factor();
    if (!coop_far_factor) return refuse("no table");
    for (std::size_t i = 0; i < tables.size(); ++i) tables[i] = Table::fill(static_cast<Way>(i), coop_far_factor);
    coop_far_table = tables[0].data();
    coop_far_image = image;
    coop_far_rest = reinterpret_cast<void*>(image + kGetterRead);
    std::int32_t away = 0;
    std::memcpy(&away, reinterpret_cast<const void*>(at + 4), 4);
    const auto global = static_cast<std::uintptr_t>(static_cast<std::intptr_t>(at + 8) + away);
    if ((global & 15) || !readable(global, 16)) return refuse("the place is somewhere else");
    coop_far_global = reinterpret_cast<const void*>(global);
    if (!relay && !(relay = room_near(at))) return refuse("no room close to the game");
    const void* const to = reinterpret_cast<const void*>(&coop_far_ask);
    const std::uint8_t jump[6]{0xFF, 0x25, 0, 0, 0, 0};
    std::memcpy(relay, jump, sizeof(jump));
    std::memcpy(relay + sizeof(jump), &to, sizeof(to));
    DWORD old = 0;
    if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &old)) return refuse("no room for code");
    log("split screen: first use of detail by the right player");
    std::memcpy(&usual, reinterpret_cast<const void*>(at), 8);
    std::uint8_t ours[8]{0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const auto distance = static_cast<std::int32_t>(reinterpret_cast<std::intptr_t>(relay) - static_cast<std::intptr_t>(at + 5));
    std::memcpy(ours + 1, &distance, 4);
    std::uint64_t word;
    std::memcpy(&word, ours, 8);
    if (!write_first(at, word)) return refuse("the game's code cannot be changed");
    hookedAt = reinterpret_cast<void*>(at);
    coop_watch::state.getterToo = reinterpret_cast<std::uintptr_t>(coop_far_after_read); // The read is here now.
    return true;
}

// A frame is built, and what happens from here on is for `p2`'s next one or for P1's.
void expect(bool p2, const PackedPosition& at) {
    if (!hookedAt || way.load(std::memory_order_relaxed) >= static_cast<int>(coop_far::Way::Off)) return;
    auto& spot = spots[p2 ? 1 : 0];
    spot.at = at;
    std::atomic_thread_fence(std::memory_order_release);
    coop_far_place = &spot;
}
// The game has the right place itself again.
void done() { coop_far_place = nullptr; }

void choose(coop_far::Way want) {
    const int to = static_cast<int>(want);
    if (way.load() == to) return;
    if (want != coop_far::Way::Off && !attach()) return;
    done();
    if (want != coop_far::Way::Off) coop_far_table = tables[static_cast<std::size_t>(to)].data();
    way = to;
    static int lines = 0;
    if (lines++ < 12) log("split screen: detail goes by the right player: %s", coop_far::labels[static_cast<std::size_t>(to)]);
}

void detach() {
    done();
    way = static_cast<int>(coop_far::Way::Off);
    if (hookedAt) write_first(reinterpret_cast<std::uintptr_t>(std::exchange(hookedAt, nullptr)), usual);
    coop_watch::state.getterToo = 0;
}

} // namespace far_detail
