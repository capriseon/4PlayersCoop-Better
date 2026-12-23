#pragma once

#include <shvi/shvi.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Notes for the log when the game trips: what the mod last asked of it, and what the broken code was holding.
// When it trips inside something the mod asked for, that one request is given up. Every request takes a lock of the
// game's at its start and gives it back at its end. Left as it was, the lock stayed taken and the whole game stood
// still, which is what "crashed" looked like on 22 December, twice. Any other crash goes its way as before.
namespace coop_notes {

struct Call {
    std::atomic<std::uint64_t> native{0}, first{0};
    std::atomic<std::uint32_t> at{0}; // Milliseconds, as GetTickCount counts.
};
struct Tripped {
    std::uint64_t native = 0;
    int times = 0;
    std::uint64_t restUntil = 0;
};
struct State {
    static constexpr int kMostTimes = 3, kMostCaught = 200, kRestMs = 10000;
    std::array<Call, 64> calls{};
    std::atomic<std::uint32_t> count{0};
    std::atomic<bool> inside{false}, wantsFirst{false};
    std::atomic<DWORD> thread{0};
    std::array<Tripped, 32> tripped{}; // By request. Only the script's thread touches it.
    std::atomic<int> caught{0};
    std::atomic<int> attempts{0};      // Within this one request.
    bool skip = false;                 // This request tripped too often and rests for a while. Walking is one of them, so never for good.
    std::array<std::uint64_t, 16> nothing{};
    std::atomic<int> written{0};
    const shvi_api* real = nullptr;
    shvi_api table{};
    void* handler = nullptr;
    std::uintptr_t image = 0, end = 0;
    std::array<std::atomic<std::uint64_t>, 2> people{}; // P1 and P2, as the game keeps them.
    std::atomic<const char*> doing{""}; // Set by the script around bigger steps.
};
inline State state;

inline void on_init(std::uint64_t native) {
    const auto n = state.count.fetch_add(1);
    auto& call = state.calls[n % state.calls.size()];
    call.native = native;
    call.first = 0;
    call.at = GetTickCount();
    state.wantsFirst = true;
    state.skip = std::any_of(state.tripped.begin(), state.tripped.end(), [&](const Tripped& t) { return t.native == native && t.restUntil > GetTickCount64(); });
    if (!state.skip) state.real->native_init(native);
}
inline void on_push(std::uint64_t value) {
    if (state.skip) return;
    if (state.wantsFirst.exchange(false)) state.calls[(state.count.load() - 1) % state.calls.size()].first = value;
    state.real->native_push64(value);
}
inline std::uint64_t* on_call() {
    if (state.skip) {
        state.nothing.fill(0);
        return state.nothing.data();
    }
    state.thread = GetCurrentThreadId();
    state.attempts = 0;
    state.inside = true;
    auto* out = state.real->native_call();
    state.inside = false;
    return out;
}

inline bool peek(std::uintptr_t at, void* to, std::size_t bytes) {
    SIZE_T copied = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, bytes, &copied) && copied == bytes;
}

inline void write_notes(const EXCEPTION_RECORD& what, const CONTEXT& context) {
    const auto say = state.real->log;
    char line[400];
    const auto place = [](std::uintptr_t at) { return static_cast<unsigned long long>(at >= state.image && at < state.end ? at - state.image : at); };
    const DWORD now = GetTickCount();
    std::snprintf(line, sizeof(line), "crash notes: %08lX at %llX, thread %lu, %s, last step '%s'", what.ExceptionCode, place(context.Rip),
                  GetCurrentThreadId(), state.inside.load() ? "while the mod was asking the game for something" : "not inside a request of the mod", state.doing.load());
    say(line);
    // Whatever the registers point at: the first words tell what kind of thing it is.
    const struct { const char* name; std::uint64_t value; } registers[]{{"rax", context.Rax}, {"rbx", context.Rbx}, {"rcx", context.Rcx}, {"rdx", context.Rdx},
        {"rsi", context.Rsi}, {"rdi", context.Rdi}, {"rbp", context.Rbp}, {"r8", context.R8}, {"r12", context.R12}, {"r13", context.R13}, {"r14", context.R14}, {"r15", context.R15}};
    for (const auto& r : registers) {
        std::uint64_t words[6]{};
        if ((r.value & 7) || !peek(r.value, words, sizeof(words))) continue;
        for (std::size_t who = 0; who < state.people.size(); ++who)
            if (const auto person = state.people[who].load(); person && (person == r.value || std::find(std::begin(words), std::end(words), person) != std::end(words))) {
                std::snprintf(line, sizeof(line), "crash notes: %s %s P%zu", r.name, person == r.value ? "is" : "belongs to", who + 1);
                say(line);
            }
        std::snprintf(line, sizeof(line), "crash notes: %s %llX holds %llX %llX %llX %llX %llX %llX", r.name, static_cast<unsigned long long>(r.value),
                      place(words[0]), place(words[1]), place(words[2]), place(words[3]), place(words[4]), place(words[5]));
        say(line);
    }
    std::uint8_t code[48]{};
    if (peek(context.Rip - 24, code, sizeof(code))) {
        int used = std::snprintf(line, sizeof(line), "crash notes: code");
        for (std::size_t i = 0; i < sizeof(code); ++i) used += std::snprintf(line + used, sizeof(line) - static_cast<std::size_t>(used), i == 24 ? " | %02X" : " %02X", code[i]);
        say(line);
    }
    const auto count = state.count.load();
    const auto back = std::min<std::uint32_t>(count, 40);
    for (std::uint32_t i = 0; i < back;) {
        int used = std::snprintf(line, sizeof(line), "crash notes: asked");
        for (int n = 0; n < 5 && i < back; ++n, ++i) {
            const auto& call = state.calls[(count - 1 - i) % state.calls.size()];
            used += std::snprintf(line + used, sizeof(line) - static_cast<std::size_t>(used), " %016llX(%llX) %lu ms;", static_cast<unsigned long long>(call.native.load()),
                                  static_cast<unsigned long long>(call.first.load()), static_cast<unsigned long>(now - call.at.load()));
        }
        say(line);
    }
}

// Leaves `levels` functions of the game's, as if they came back with nothing, and lets the one that called them carry on.
// The one that tripped first of all: whoever called it may hold a lock and has to give it back. On 23 December the whole
// request was left at once, for a line test that met something half thrown away. The lock of everything solid stayed
// taken, and the game stood still. When that is not enough the next one goes as well, and in the end all of them.
inline bool give_up_request(CONTEXT& context, int levels) {
    const auto in_game = [](std::uint64_t at) { return at >= state.image && at < state.end; };
    CONTEXT at = context;
    for (int depth = 0; depth < 96; ++depth) {
        const CONTEXT inner = at;
        DWORD64 base = 0;
        const auto entry = in_game(at.Rip) ? RtlLookupFunctionEntry(at.Rip, &base, nullptr) : nullptr;
        if (entry) {
            void* data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, at.Rip, entry, &at, &data, &frame, nullptr);
        } else {
            // A function without a frame, or a jump to nowhere at the very beginning.
            if (!in_game(at.Rip) && depth) return false;
            if (!peek(at.Rsp, &at.Rip, sizeof(at.Rip))) return false;
            at.Rsp += 8;
        }
        if (at.Rsp <= inner.Rsp) return false;
        if (in_game(at.Rip)) {
            if (depth + 1 < levels) continue;
            context = at;
            context.Rax = 0;
            return true;
        }
        if (!depth) return false; // The request's own function tripped. There is nobody to go back to.
        context = inner;
        context.Rax = 0;
        return true;
    }
    return false;
}

inline void count_trip() {
    const auto native = state.calls[(state.count.load() - 1) % state.calls.size()].native.load();
    for (auto& t : state.tripped) {
        if (t.native && t.native != native) continue;
        t.native = native;
        const bool rests = ++t.times >= State::kMostTimes;
        if (rests) t.restUntil = GetTickCount64() + State::kRestMs;
        if (t.times <= 20) {
            char line[160];
            std::snprintf(line, sizeof(line), "crash notes: caught, the game goes on. Request %016llX tripped %d times%s", static_cast<unsigned long long>(native), t.times,
                          rests ? " and rests for 10 seconds" : "");
            state.real->log(line);
        }
        return;
    }
}

// A thread of the game's own asks something small that belongs to a person, just as another thread throws it away and
// makes a new one in its place. It is there again a moment later. This has taken the game down since the first split
// screen, always here: the next instruction takes a function out of it and jumps there.
constexpr std::uintptr_t kPassingRva = 0x26B07AF;
constexpr std::size_t kPassingSlot = 0x318;
inline std::uint64_t nothing() { return 0; }
inline bool bridge_passing(CONTEXT& context) {
    constexpr std::uint8_t kCode[]{0x48, 0x8B, 0x80, 0x18, 0x03, 0x00, 0x00};
    if (context.Rip != state.image + kPassingRva) return false;
    std::uint8_t code[sizeof(kCode)]{};
    if (!peek(context.Rip, code, sizeof(code)) || std::memcmp(code, kCode, sizeof(code))) return false;
    const auto in_game = [](std::uint64_t at) { return at >= state.image && at < state.end; };
    static std::atomic<int> times{0};
    bool back = false;
    for (int tries = 0; tries < 200 && !back; ++tries) {
        std::uint64_t kind = 0, call = 0;
        back = !(context.Rsi & 7) && peek(context.Rsi, &kind, sizeof(kind)) && in_game(kind) && peek(kind + kPassingSlot, &call, sizeof(call)) && in_game(call);
        if (back) context.Rax = kind;
        else YieldProcessor();
    }
    if (!back) { // Gone for good: ask nobody, who says no.
        static std::uint64_t nobody[kPassingSlot / 8 + 1];
        nobody[kPassingSlot / 8] = reinterpret_cast<std::uint64_t>(&nothing);
        context.Rax = reinterpret_cast<std::uint64_t>(&nobody[0]);
    }
    if (const int n = ++times; n <= 20) {
        char line[128];
        std::snprintf(line, sizeof(line), "crash notes: caught, the game goes on. Something was thrown away while a thread asked it, %s (%d)", back ? "and was there again" : "and stayed away", n);
        state.real->log(line);
    }
    return true;
}

// The same, wherever the game calls a function of something that is in rcx: "call [rax+n]", with rax read out of it an
// instant before. On 23 December it was P2's own task: he had just been given a new one while another thread of the game's
// was still at work on the old one, and what stood there by then was the start of something else.
constexpr std::uintptr_t kTaskCallRva = 0xA76CB4; // Only wants to know what kind of task it is. There, no answer will do.
inline bool bridge_call(CONTEXT& context) {
    std::uint8_t code[6]{};
    if (!peek(context.Rip, code, sizeof(code)) || code[0] != 0xFF) return false;
    std::int32_t slot = 0;
    if (code[1] == 0x50) slot = static_cast<std::int8_t>(code[2]);
    else if (code[1] == 0x90) std::memcpy(&slot, code + 2, 4);
    else return false;
    if (slot < 0 || slot > 0x1000 || (slot & 7) || (context.Rcx & 7)) return false;
    const auto in_game = [](std::uint64_t at) { return at >= state.image && at < state.end; };
    if (in_game(context.Rax)) return false; // It was all right, so it is something else.
    static std::atomic<int> times{0};
    if (times.load() >= 60) return false;
    bool back = false;
    for (int tries = 0; tries < 400 && !back; ++tries) {
        std::uint64_t kind = 0, call = 0;
        back = peek(context.Rcx, &kind, sizeof(kind)) && in_game(kind) && peek(kind + static_cast<std::uint64_t>(slot), &call, sizeof(call)) && in_game(call);
        if (back) context.Rax = kind;
        else YieldProcessor();
    }
    if (!back) {
        if (context.Rip != state.image + kTaskCallRva) return false;
        static std::uint64_t nobody[16];
        std::fill(std::begin(nobody), std::end(nobody), reinterpret_cast<std::uint64_t>(&nothing));
        context.Rax = reinterpret_cast<std::uint64_t>(&nobody[0]);
    }
    if (const int n = ++times; n <= 20) {
        char line[160];
        std::snprintf(line, sizeof(line), "crash notes: caught, the game goes on. What was to be called at %llX had just been replaced, %s (%d)",
                      static_cast<unsigned long long>(context.Rip - state.image), back ? "and the new one was there" : "and nothing was there", n);
        state.real->log(line);
    }
    return true;
}

inline LONG CALLBACK on_exception(EXCEPTION_POINTERS* info) {
    const auto& what = *info->ExceptionRecord;
    const auto at = static_cast<std::uintptr_t>(info->ContextRecord->Rip);
    if (what.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || what.NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    if (at >= 0x10000 && (at < state.image || at >= state.end)) return EXCEPTION_CONTINUE_SEARCH;
    // Memory that is there but guarded is how the game and VODKA keep track of things. Only what is not there counts.
    MEMORY_BASIC_INFORMATION memory{};
    const auto wanted = what.ExceptionInformation[1];
    if (VirtualQuery(reinterpret_cast<const void*>(wanted), &memory, sizeof(memory)) && memory.State == MEM_COMMIT) return EXCEPTION_CONTINUE_SEARCH;
    const bool passing = bridge_passing(*info->ContextRecord);
    if (passing || bridge_call(*info->ContextRecord)) return EXCEPTION_CONTINUE_EXECUTION;
    if (state.written.fetch_add(1) < 6) write_notes(what, *info->ContextRecord);
    if (state.inside.load() && state.thread.load() == GetCurrentThreadId()) {
        const int attempt = state.attempts.fetch_add(1);
        const bool may = attempt ? attempt < 24 : state.caught.fetch_add(1) < State::kMostCaught;
        if (may && give_up_request(*info->ContextRecord, attempt < 8 ? attempt + 1 : 96)) {
            if (!attempt) count_trip();
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// The table to use from here on. It passes every request on and remembers the last ones.
inline const shvi_api* start(const shvi_api* api, std::uintptr_t image) {
    state.real = api;
    const auto bytes = std::min<std::size_t>(api->size, sizeof(shvi_api));
    std::memcpy(&state.table, api, bytes);
    state.table.size = static_cast<std::uint32_t>(bytes);
    state.table.native_init = &on_init;
    state.table.native_push64 = &on_push;
    state.table.native_call = &on_call;
    state.image = image;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (peek(state.image, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE && peek(state.image + static_cast<std::uintptr_t>(dos.e_lfanew), &nt, sizeof(nt)))
        state.end = state.image + (nt.OptionalHeader.SizeOfImage ? nt.OptionalHeader.SizeOfImage : 0x10000000);
    if (state.end) state.handler = AddVectoredExceptionHandler(0, &on_exception);
    return &state.table;
}
inline void stop() {
    if (state.handler) RemoveVectoredExceptionHandler(state.handler);
    state.handler = nullptr;
}

} // namespace coop_notes
