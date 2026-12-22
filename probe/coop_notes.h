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

// Notes for the log when the game goes down: what the mod last asked of it, and what the broken code was holding.
// Nothing is changed or caught; the game's own crash handling goes on as before.
namespace coop_notes {

struct Call {
    std::atomic<std::uint64_t> native{0}, first{0};
    std::atomic<std::uint32_t> at{0}; // Milliseconds, as GetTickCount counts.
};
struct State {
    std::array<Call, 64> calls{};
    std::atomic<std::uint32_t> count{0};
    std::atomic<bool> inside{false}, wantsFirst{false};
    std::atomic<int> written{0};
    const shvi_api* real = nullptr;
    shvi_api table{};
    void* handler = nullptr;
    std::uintptr_t image = 0, end = 0;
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
    state.real->native_init(native);
}
inline void on_push(std::uint64_t value) {
    if (state.wantsFirst.exchange(false)) state.calls[(state.count.load() - 1) % state.calls.size()].first = value;
    state.real->native_push64(value);
}
inline std::uint64_t* on_call() {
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

inline LONG CALLBACK on_exception(EXCEPTION_POINTERS* info) {
    const auto& what = *info->ExceptionRecord;
    const auto at = static_cast<std::uintptr_t>(info->ContextRecord->Rip);
    if (what.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || what.NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    if (at >= 0x10000 && (at < state.image || at >= state.end)) return EXCEPTION_CONTINUE_SEARCH;
    // Memory that is there but guarded is how the game and VODKA keep track of things. Only what is not there counts.
    MEMORY_BASIC_INFORMATION memory{};
    const auto wanted = what.ExceptionInformation[1];
    if (VirtualQuery(reinterpret_cast<const void*>(wanted), &memory, sizeof(memory)) && memory.State == MEM_COMMIT) return EXCEPTION_CONTINUE_SEARCH;
    if (state.written.fetch_add(1) < 2) write_notes(what, *info->ContextRecord);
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
