#pragma once

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// Finds out who reads four bytes of the game's memory, for two seconds, when asked to from the menu. The processor
// itself reports every access (a debug register), so nothing in the game is changed. The report goes to the log: it
// says which code reads the camera's place for hair and which for sound, and when.
namespace coop_watch {

struct Reader {
    std::atomic<std::uintptr_t> at{0}; // The instruction after the access.
    std::atomic<DWORD> thread{0};
    std::atomic<std::uint32_t> p1{0}, p2{0};                    // Reads that found P1's place and P2's.
    std::atomic<std::uint32_t> first{UINT32_MAX}, last{0};      // Microseconds since the last frame was built.
    std::array<std::atomic<std::uintptr_t>, 4> callers{};
};

// Nearly all of the game asks one small function for the place. Who called it, and when in a frame: characters and things
// pick their detail by it, and with two cameras taking turns the time decides whose camera that is.
struct Caller {
    static constexpr std::size_t kSlots = 10;
    std::atomic<std::uintptr_t> at{0};
    std::array<std::atomic<std::uint32_t>, kSlots * 2> when{}; // Every 3 ms after a frame was built, with P1's place and with P2's.
    std::atomic<std::uint32_t> threads{0};                      // One bit for each of 32 kinds: 1 is one thread only.
};

inline constexpr std::uintptr_t kFocusMark = std::uintptr_t{1} << 63;
struct State {
    std::array<Caller, 1024> asks{};
    std::uintptr_t getter = 0; // Its instruction after the read.
    std::atomic<std::uintptr_t> getterToo{0}; // The same in the mod's own, when the function is hooked.
    std::uintptr_t focusBack = 0;             // Where the game's own "measured from" gets its answer. Who asked that is one further up.
    std::array<Reader, 512> readers{};
    std::atomic<bool> on{false}, busy{false};
    std::atomic<std::uint32_t> hits{0}, lost{0};
    std::uintptr_t address = 0, image = 0, imageEnd = 0;
    std::uint32_t (*since)() = nullptr;    // Microseconds since the last build.
    bool (*holdsP2)() = nullptr;
    void (*say)(const char*) = nullptr;
    void* handler = nullptr;
};
inline State state;
inline constexpr std::uint32_t kMostHits = 400000;
inline constexpr DWORD64 kSwitch = 1, kOurs = kSwitch | (DWORD64{3} << 16) | (DWORD64{3} << 18); // Reads and writes of four bytes.

inline LONG CALLBACK on_exception(EXCEPTION_POINTERS* info) {
    auto* context = info->ContextRecord;
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(context->Dr6 & 1) || context->Dr0 != state.address || !state.address)
        return EXCEPTION_CONTINUE_SEARCH;
    context->Dr6 = 0;
    if (!state.on.load() || state.hits.fetch_add(1) >= kMostHits) {
        context->Dr7 &= ~DWORD64{0xF0003}; // Enough: this thread runs free again.
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const auto at = static_cast<std::uintptr_t>(context->Rip);
    const DWORD thread = GetCurrentThreadId();
    if (at == state.getter || (at && at == state.getterToo.load(std::memory_order_relaxed))) {
        // Such a small function keeps nothing on the stack: the way back is right there.
        const auto* top = reinterpret_cast<const std::uintptr_t*>(context->Rsp) + (at == state.getter ? 0 : 1); // The mod's own has one register saved there.
        auto from = *top;
        // Its frame: 58 bytes and two registers. Marked with the top bit, for the report.
        const bool focus = from == state.focusBack;
        if (focus) from = top[0x70 / 8] | kFocusMark;
        const auto slot = std::min<std::size_t>(state.since() / 3000, Caller::kSlots - 1) + (state.holdsP2() ? Caller::kSlots : 0);
        auto place = (from * 0x9E3779B97F4A7C15ull) >> 24;
        for (std::size_t tries = 0; tries < state.asks.size(); ++tries, ++place) {
            auto& c = state.asks[place % state.asks.size()];
            std::uintptr_t empty = 0;
            if (!c.at.compare_exchange_strong(empty, from) && empty != from) continue;
            ++c.when[slot];
            c.threads |= 1u << (thread / 4 % 32);
            break;
        }
    }
    auto index = (at * 0x9E3779B97F4A7C15ull ^ thread * 0x85EBCA6Bull) >> 20;
    for (std::size_t tries = 0; tries < state.readers.size(); ++tries, ++index) {
        auto& r = state.readers[index % state.readers.size()];
        std::uintptr_t empty = 0;
        const bool mine = r.at.compare_exchange_strong(empty, at);
        if (mine) {
            r.thread = thread;
            // Whatever looks like a way back into the game, nearest first.
            const auto* stack = reinterpret_cast<const std::uintptr_t*>(context->Rsp);
            const auto* end = reinterpret_cast<const std::uintptr_t*>(reinterpret_cast<const NT_TIB*>(NtCurrentTeb())->StackBase);
            std::size_t found = 0;
            for (int i = 0; i < 160 && stack + i < end && found < r.callers.size(); ++i)
                if (stack[i] > state.image + 0x1000 && stack[i] < state.imageEnd) r.callers[found++] = stack[i];
        } else if (empty != at || r.thread.load() != thread) {
            continue;
        }
        ++(state.holdsP2() ? r.p2 : r.p1);
        const auto when = state.since();
        for (auto old = r.first.load(); when < old && !r.first.compare_exchange_weak(old, when);) {}
        for (auto old = r.last.load(); when > old && !r.last.compare_exchange_weak(old, when);) {}
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    ++state.lost;
    return EXCEPTION_CONTINUE_EXECUTION;
}

// Sets or clears the watch on every other thread. Threads that already use this register are left alone.
inline int each_thread(bool set) {
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (list == INVALID_HANDLE_VALUE) return 0;
    std::vector<DWORD> threads;
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Thread32First(list, &entry); more; more = Thread32Next(list, &entry))
        if (entry.th32OwnerProcessID == GetCurrentProcessId() && entry.th32ThreadID != GetCurrentThreadId()) threads.push_back(entry.th32ThreadID);
    CloseHandle(list);
    int done = 0;
    for (const DWORD id : threads) {
        const HANDLE thread = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION, FALSE, id);
        if (!thread) continue;
        // Nothing may ask for memory until it runs again: it could be holding the lock.
        if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
            alignas(16) CONTEXT context{};
            context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(thread, &context)) {
                const bool ours = context.Dr0 == state.address && (context.Dr7 & kSwitch);
                if (set ? !(context.Dr7 & 0xFF) : ours) {
                    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
                    context.Dr0 = set ? state.address : 0;
                    context.Dr6 = 0;
                    context.Dr7 = set ? context.Dr7 | kOurs : context.Dr7 & ~DWORD64{0xF0003};
                    done += SetThreadContext(thread, &context) != 0;
                }
            }
            ResumeThread(thread);
        }
        CloseHandle(thread);
    }
    return done;
}

inline std::string thread_name(DWORD id) {
    using Describe = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static const auto describe = reinterpret_cast<Describe>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription")));
    std::string out;
    const HANDLE thread = describe ? OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id) : nullptr;
    if (!thread) return out;
    PWSTR words = nullptr;
    if (SUCCEEDED(describe(thread, &words)) && words) {
        for (const wchar_t* c = words; *c && out.size() < 40; ++c) out += *c < 128 ? static_cast<char>(*c) : '?';
        LocalFree(words);
    }
    CloseHandle(thread);
    return out;
}

// Where its code starts, for threads without a name.
inline std::uintptr_t thread_start(DWORD id) {
    using Query = LONG(WINAPI*)(HANDLE, int, void*, ULONG, ULONG*);
    static const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread")));
    const HANDLE thread = query ? OpenThread(THREAD_QUERY_INFORMATION, FALSE, id) : nullptr;
    std::uintptr_t at = 0;
    if (thread) {
        query(thread, 9, &at, sizeof(at), nullptr);
        CloseHandle(thread);
    }
    return at;
}

inline void report() {
    std::vector<const Reader*> found;
    for (const auto& r : state.readers)
        if (r.at.load()) found.push_back(&r);
    std::sort(found.begin(), found.end(), [](const Reader* a, const Reader* b) { return a->p1 + a->p2 > b->p1 + b->p2; });
    char line[320];
    std::snprintf(line, sizeof(line), "sound check: %zu readers, %u reads, %u not kept", found.size(), state.hits.load(), state.lost.load());
    state.say(line);
    std::size_t lines = 0;
    for (const auto* r : found) {
        if (++lines > 120) break;
        const auto name = thread_name(r->thread);
        const auto place = [](std::uintptr_t at) { return static_cast<unsigned long long>(at > state.image && at < state.imageEnd ? at - state.image : at); };
        std::snprintf(line, sizeof(line), "sound check: %llX%s thread %lu '%s' from %llX, P1 %u P2 %u from %.2f to %.2f ms, called by %llX %llX %llX %llX", place(r->at),
                      r->at > state.image && r->at < state.imageEnd ? "" : " (not the game)", r->thread.load(), name.c_str(), place(thread_start(r->thread)), r->p1.load(), r->p2.load(),
                      r->first.load() / 1000.0, r->last.load() / 1000.0, place(r->callers[0]), place(r->callers[1]), place(r->callers[2]), place(r->callers[3]));
        state.say(line);
    }
    std::vector<const Caller*> asks;
    for (const auto& c : state.asks)
        if (c.at.load()) asks.push_back(&c);
    std::sort(asks.begin(), asks.end(), [](const Caller* a, const Caller* b) { return a->at.load() < b->at.load(); });
    lines = 0;
    for (const auto* c : asks) {
        if (++lines > 400) break;
        int threads = 0;
        for (auto bits = c->threads.load(); bits; bits &= bits - 1) ++threads;
        const auto at = c->at.load() & ~kFocusMark;
        std::string out = c->at.load() & kFocusMark ? "asks for the focus from " : "asks from ";
        std::snprintf(line, sizeof(line), "%llX on %d:", static_cast<unsigned long long>(at > state.image && at < state.imageEnd ? at - state.image : at), threads);
        out += line;
        for (std::size_t i = 0; i < c->when.size(); ++i) {
            std::snprintf(line, sizeof(line), i == Caller::kSlots ? " | %u" : " %u", c->when[i].load());
            out += line;
        }
        state.say(out.c_str());
        if (lines % 12 == 0) Sleep(15); // The log is written by the game's thread as well.
    }
    state.say("sound check: done");
}

inline DWORD WINAPI work(void*) {
    const int watching = each_thread(true);
    char line[96];
    std::snprintf(line, sizeof(line), "sound check: watching %d threads for two seconds", watching);
    state.say(line);
    Sleep(2000);
    state.on = false;
    each_thread(false);
    Sleep(50);
    each_thread(false);
    report();
    state.busy = false;
    return 0;
}

// `address` is where the camera's place is kept. False when it is already looking.
inline bool start(std::uintptr_t address, std::uintptr_t image, std::uintptr_t imageEnd, std::uint32_t (*since)(), bool (*holdsP2)(), void (*say)(const char*)) {
    if (!address || (address & 3) || state.busy.exchange(true)) return false;
    for (auto& r : state.readers) {
        r.at = 0, r.thread = 0, r.p1 = 0, r.p2 = 0, r.first = UINT32_MAX, r.last = 0;
        for (auto& c : r.callers) c = 0;
    }
    for (auto& c : state.asks) {
        c.at = 0, c.threads = 0;
        for (auto& w : c.when) w = 0;
    }
    state.getter = image + 0x4F2B0E8;
    state.focusBack = image + 0x4EC37D9;
    state.hits = 0, state.lost = 0;
    state.address = address, state.image = image, state.imageEnd = imageEnd;
    state.since = since, state.holdsP2 = holdsP2, state.say = say;
    if (!state.handler) state.handler = AddVectoredExceptionHandler(1, &on_exception);
    state.on = true;
    const HANDLE thread = state.handler ? CreateThread(nullptr, 0, &work, nullptr, 0, nullptr) : nullptr;
    if (!thread) {
        state.on = false;
        state.busy = false;
        return false;
    }
    CloseHandle(thread);
    return true;
}

// Before the plugin goes away.
inline void stop() {
    state.on = false;
    for (int i = 0; i < 300 && state.busy.load(); ++i) Sleep(10);
    if (state.handler) RemoveVectoredExceptionHandler(state.handler);
    state.handler = nullptr;
}

} // namespace coop_watch
