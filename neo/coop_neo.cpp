// SPDX-License-Identifier: GPL-3.0-or-later
//
// Starts the co-op mod under an ordinary VODKA (0.9.0). The co-op build of VODKA 0.7.3 does three things for the mod:
// it starts ScriptHook VI once the game is loaded and before it runs, it leaves one call of the game's alone, and it
// decides what the game may see of the controller while somebody else has the keyboard. VODKA loads every .asi in its
// mods folder before the game, so this does the same three things from there.
#include "page.h"

#include <windows.h>
#include <psapi.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
using namespace neo;

constexpr std::uint32_t kGameTimestamp = 1794606036; // GTA VI, build 1.0.2.1.
constexpr std::uintptr_t kPublishCall = 0xC6CB20, kPublish = 0xF51CB0;

FILE* logFile = nullptr;
void say(const char* words, ...) {
    char line[400];
    va_list list;
    va_start(list, words);
    std::vsnprintf(line, sizeof(line), words, list);
    va_end(list);
    std::fprintf(stderr, "co-op          %s\n", line);
    if (logFile) std::fprintf(logFile, "%s\n", line), std::fflush(logFile);
}

std::wstring variable(const wchar_t* name) {
    wchar_t out[1024];
    const DWORD n = GetEnvironmentVariableW(name, out, 1024);
    return n && n < 1024 ? std::wstring(out, n) : std::wstring{};
}
bool peek(const void* at, void* to, std::size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), at, to, size, &got) && got == size;
}
bool write(void* at, const void* from, std::size_t size) {
    DWORD old = 0, unused = 0;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, from, size);
    VirtualProtect(at, size, old, &unused);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return true;
}
// A pointer changes in one go, because other threads may go through it meanwhile.
bool swap_pointer(void* const* at, void* to) {
    DWORD old = 0, unused = 0;
    if (!VirtualProtect(const_cast<void**>(at), sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(const_cast<void* volatile*>(at), to);
    VirtualProtect(const_cast<void**>(at), sizeof(void*), old, &unused);
    return true;
}

struct Game {
    std::uint8_t* base = nullptr;
    std::uint64_t size = 0;
    std::uint32_t entry = 0, imports = 0; // From the file: VODKA's loaded copy has neither.
} game;

bool read_file_header() {
    const auto path = variable(L"LARP_GAME_DIR") + L"\\game_scarlett_master.exe";
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return say("the game's file cannot be read (%lu)", GetLastError()), false;
    std::uint8_t head[4096];
    DWORD got = 0;
    const bool read = ReadFile(file, head, sizeof(head), &got, nullptr);
    CloseHandle(file);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!read || got < sizeof(dos)) return false;
    std::memcpy(&dos, head, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || dos.e_lfanew + sizeof(nt) > got) return false;
    std::memcpy(&nt, head + dos.e_lfanew, sizeof(nt));
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.TimeDateStamp != kGameTimestamp)
        return say("this is not game version 1.0.2.1, so the co-op mod stays off"), false;
    game.entry = nt.OptionalHeader.AddressOfEntryPoint;
    game.imports = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    return game.entry && game.imports;
}

bool find_game() {
    HMODULE modules[512];
    DWORD bytes = 0;
    if (!EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes)) return false;
    const HMODULE own = GetModuleHandleW(nullptr);
    for (DWORD i = 0; i < std::min<DWORD>(bytes / sizeof(HMODULE), 512); ++i) {
        if (modules[i] == own) continue;
        const auto* at = reinterpret_cast<const std::uint8_t*>(modules[i]);
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (!peek(at, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || !peek(at + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) continue;
        if (nt.FileHeader.TimeDateStamp != kGameTimestamp || game.entry >= nt.OptionalHeader.SizeOfImage) continue;
        game.base = const_cast<std::uint8_t*>(at);
        game.size = nt.OptionalHeader.SizeOfImage;
        return true;
    }
    return false;
}

// Where the game keeps the address of GameInputCreate, once VODKA has filled it in.
void* const* input_slot() {
    for (std::uint32_t at = game.imports, i = 0; i < 256; ++i, at += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
        IMAGE_IMPORT_DESCRIPTOR d{};
        if (at + sizeof(d) > game.size || !peek(game.base + at, &d, sizeof(d)) || !d.Name) return nullptr;
        char name[16]{};
        if (d.Name + sizeof(name) > game.size || !peek(game.base + d.Name, name, 15)) continue;
        if (!_stricmp(name, "gameinput.dll")) return reinterpret_cast<void* const*>(game.base + d.FirstThunk);
    }
    return nullptr;
}

// ------------------------------------------------------------------ the controller

Page* page = nullptr;
bool make_page() {
    page = static_cast<Page*>(VirtualAlloc(reinterpret_cast<void*>(kPageAddress), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (reinterpret_cast<std::uintptr_t>(page) != kPageAddress) return page = nullptr, false;
    page->version.store(1, std::memory_order_relaxed);
    page->magic.store(kMagic, std::memory_order_release);
    return true;
}

using CreateFn = long(STDMETHODCALLTYPE*)(void** out);
using CurrentFn = long(STDMETHODCALLTYPE*)(void* self, std::uint32_t kind, void* device, void** reading);
using PadFn = std::uint8_t(STDMETHODCALLTYPE*)(void* reading, Pad* out);
using KeyCountFn = std::uint32_t(STDMETHODCALLTYPE*)(void* reading);
using KeyStateFn = std::uint32_t(STDMETHODCALLTYPE*)(void* reading, std::uint32_t count, void* out);
CreateFn nextCreate = nullptr;
PadFn nextPad = nullptr;
KeyCountFn nextKeyCount = nullptr;
KeyStateFn nextKeyState = nullptr;
// Places in the public GameInput interfaces.
constexpr std::size_t kCurrentReading = 4, kRelease = 2, kReadingKeyCount = 14, kReadingKeyState = 15, kReadingPad = 22;
constexpr std::uint32_t kGamepad = 0x40000;

bool keys_are_p2s() {
    const auto route = page ? page->route.load(std::memory_order_acquire) : 0u;
    return route != kNobodySaid && route != kKeyboard;
}
bool flag(const wchar_t* name) {
    wchar_t v[4]{};
    return GetEnvironmentVariableW(name, v, 4) == 1 && v[0] == L'1';
}

// While nobody plays P2, and while the two take turns at P1 (F11), the keyboard works P1 too. VODKA would do this
// better, but then it would do it for P2's keys as well.
void add_keys(Pad& pad) {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    if (process != GetCurrentProcessId()) return;
    const auto down = [](int key) { return GetAsyncKeyState(key) < 0; };
    static constexpr struct { int key; std::uint32_t button; } buttons[]{{VK_ESCAPE, kMenu}, {VK_TAB, kView}, {VK_RETURN, kA}, {VK_SPACE, kX}, {VK_BACK, kB}, {'F', kY}, {'R', kB}, {VK_UP, kUp}, {VK_DOWN, kDown},
                                                                         {VK_LEFT, kLeft}, {VK_RIGHT, kRight}, {'Q', kLeftShoulder}, {'E', kRightShoulder}, {'Z', kLeftStick}, {'C', kRightStick}, {VK_SHIFT, kA}};
    for (const auto& b : buttons)
        if (down(b.key)) pad.buttons |= b.button;
    const auto axis = [&](float& value, int less, int more) {
        const float typed = (down(more) ? 1.0f : 0.0f) - (down(less) ? 1.0f : 0.0f);
        if (typed != 0.0f) value = typed;
    };
    axis(pad.leftX, 'A', 'D'), axis(pad.leftY, 'S', 'W'), axis(pad.rightX, 'J', 'L'), axis(pad.rightY, 'K', 'I');
    if (down(VK_RBUTTON)) pad.leftTrigger = 1.0f;
    if (down(VK_LBUTTON)) pad.rightTrigger = 1.0f;
}

std::uint8_t STDMETHODCALLTYPE on_pad(void* reading, Pad* out) {
    const auto good = nextPad(reading, out);
    if (!good || !out || !page) return good;
    static SRWLOCK lock = SRWLOCK_INIT;
    static Boarding boarding;
    AcquireSRWLockExclusive(&lock);
    std::uint64_t buttons;
    std::uint32_t look;
    pack(*out, buttons, look);
    page->sequence.fetch_add(1);
    page->pads[0].buttonsAndSticks.store(buttons);
    page->pads[0].look.store(look);
    page->connected.store(1);
    page->sequence.fetch_add(1);
    Wants w;
    w.route = page->route.load(std::memory_order_acquire);
    w.camera = page->cameraRoute.load(std::memory_order_acquire);
    w.passengerCombat = page->passengerCombat.load(std::memory_order_acquire) != 0;
    // The variables only change when the plugin says so: a look now and then is plenty.
    static std::uint64_t lookedMs = 0;
    static bool menu = false, redirect = false;
    if (const auto now = GetTickCount64(); now - lookedMs >= 8) lookedMs = now, menu = flag(L"LARP_COOP_MENU_OPEN"), redirect = flag(L"LARP_COOP_PASSENGER_REDIRECT");
    w.menu = menu, w.redirect = redirect;
    if (w.route == kNobodySaid && !w.menu) add_keys(*out);
    const bool asked = shape(*out, w, boarding);
    ReleaseSRWLockExclusive(&lock);
    if (asked) SetEnvironmentVariableW(L"LARP_COOP_PASSENGER_REQUEST", L"1");
    return good;
}
std::uint32_t STDMETHODCALLTYPE on_key_count(void* reading) { return keys_are_p2s() ? 0 : nextKeyCount(reading); }
std::uint32_t STDMETHODCALLTYPE on_key_state(void* reading, std::uint32_t count, void* out) { return keys_are_p2s() ? 0 : nextKeyState(reading, count, out); }

bool watch_readings(void* input) {
    auto* const* inputTable = *static_cast<void* const* const*>(input);
    void* reading = nullptr;
    for (int tries = 0; tries < 100 && !reading; ++tries) {
        reinterpret_cast<CurrentFn>(inputTable[kCurrentReading])(input, kGamepad, nullptr, &reading);
        if (!reading) Sleep(5);
    }
    if (!reading) return say("the controller has no reading"), false;
    auto* const* table = *static_cast<void* const* const*>(reading);
    nextPad = reinterpret_cast<PadFn>(table[kReadingPad]);
    nextKeyCount = reinterpret_cast<KeyCountFn>(table[kReadingKeyCount]);
    nextKeyState = reinterpret_cast<KeyStateFn>(table[kReadingKeyState]);
    Pad pad{};
    const bool works = nextPad(reading, &pad) != 0;
    bool done = false;
    if (works)
        done = swap_pointer(&table[kReadingKeyCount], reinterpret_cast<void*>(&on_key_count)) && swap_pointer(&table[kReadingKeyState], reinterpret_cast<void*>(&on_key_state)) &&
            swap_pointer(&table[kReadingPad], reinterpret_cast<void*>(&on_pad));
    reinterpret_cast<std::uint32_t(STDMETHODCALLTYPE*)(void*)>(table[kRelease])(reading);
    say(done ? "the controller is P1's, and the keyboard and mouse are P2's" : "the controller cannot be watched (reads %d)", works);
    return done;
}

long STDMETHODCALLTYPE on_create(void** out) {
    const long result = nextCreate(out);
    static std::atomic<bool> done{false};
    if (result >= 0 && out && *out && !done.exchange(true)) watch_readings(*out);
    return result;
}

// ------------------------------------------------------------------ what VODKA changed

// Every place in the game's code that is not as in the file VODKA loaded it from: its own hooks. Goes to the log before
// the mod adds any, so that two of them on one spot show at once. Places the mod itself needs are marked.
void note_changes() {
    wchar_t path[1024];
    if (!GetModuleFileNameW(reinterpret_cast<HMODULE>(game.base), path, 1024)) return;
    const auto began = GetTickCount64();
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return say("VODKA's copy of the game cannot be read (%lu)", GetLastError());
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    peek(game.base, &dos, sizeof(dos));
    peek(game.base + dos.e_lfanew, &nt, sizeof(nt));
    // Places in the game's code that the mod hooks or whose bytes it relies on.
    static constexpr std::uint32_t needed[]{0x4F6C90, 0x874E80, 0xA81940, 0xA81AE1, 0xA81FA0, 0xA82204, 0xAE6EC0, 0xC6CB20, 0xF51CB0, 0xF5202A, 0x11C68F0, 0x11C6C34, 0x11C6CA0,
                                            0x22A3E9, 0x22AF09, 0x358E470, 0x358E486, 0x4A24896, 0x8012970, 0x4B40, 0x4D9DAB0};
    std::uint32_t places = 0, lines = 0, close = 0, jumps = 0;
    static std::uint8_t disk[1 << 20], live[1 << 20];
    for (unsigned s = 0; s < nt.FileHeader.NumberOfSections && s < 96; ++s) {
        IMAGE_SECTION_HEADER h{};
        peek(game.base + dos.e_lfanew + sizeof(nt) + s * sizeof(h), &h, sizeof(h));
        if (!(h.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const std::uint32_t size = std::min(h.SizeOfRawData, h.Misc.VirtualSize);
        for (std::uint32_t at = 0; at < size;) {
            const std::uint32_t part = std::min<std::uint32_t>(sizeof(disk), size - at);
            LARGE_INTEGER where;
            where.QuadPart = static_cast<LONGLONG>(h.PointerToRawData) + at;
            DWORD got = 0;
            if (!SetFilePointerEx(file, where, nullptr, FILE_BEGIN) || !ReadFile(file, disk, part, &got, nullptr) || got != part || !peek(game.base + h.VirtualAddress + at, live, part)) break;
            for (std::uint32_t i = 0; i < part;) {
                if (disk[i] == live[i]) {
                    ++i;
                    continue;
                }
                std::uint32_t end = i, last = i; // Up to eight equal bytes in between belong to the same change.
                for (; end < part && end - last <= 8; ++end)
                    if (disk[end] != live[end]) last = end;
                const std::uint32_t rva = h.VirtualAddress + at + i, length = last - i + 1;
                ++places;
                bool ours = false;
                for (const auto n : needed) ours |= n + 16 > rva && n < rva + length;
                close += ours;
                // Most changes stand in for instructions that only the console has. Hooks begin with a jump.
                const bool jump = live[i] == 0xE9 || (live[i] == 0xFF && i + 1 < part && live[i + 1] == 0x25) || (live[i] == 0x49 && i + 1 < part && live[i + 1] == 0xBB) || (live[i] == 0x48 && i + 1 < part && live[i + 1] == 0xB8);
                jumps += jump;
                if (ours || (jump && lines < 1500)) {
                    ++lines;
                    char bytes[3 * 16 + 1]{};
                    for (std::uint32_t k = 0; k < std::min<std::uint32_t>(length, 16); ++k) std::snprintf(bytes + k * 2, 3, "%02X", live[i + k]);
                    if (logFile) std::fprintf(logFile, "changed by VODKA: %X, %u bytes: %s%s\n", rva, length, bytes, ours ? "  <-- the mod needs this" : "");
                }
                i = last + 1;
            }
            at += part;
        }
    }
    CloseHandle(file);
    say("VODKA changed %u places in the game's code, %u with a jump, %u of them where the mod works (%llu ms)", places, jumps, close, static_cast<unsigned long long>(GetTickCount64() - began));
}

void note_modules() {
    HMODULE modules[512];
    DWORD bytes = 0;
    if (!logFile || !EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes)) return;
    for (DWORD i = 0; i < std::min<DWORD>(bytes / sizeof(HMODULE), 512); ++i) {
        wchar_t path[1024];
        MODULEINFO info{};
        if (!GetModuleFileNameW(modules[i], path, 1024) || wcsstr(path, L"\\System32\\") || wcsstr(path, L"\\system32\\")) continue;
        GetModuleInformation(GetCurrentProcess(), modules[i], &info, sizeof(info));
        const wchar_t* name = wcsrchr(path, L'\\');
        std::fprintf(logFile, "loaded: %p + %lX %ls\n", static_cast<void*>(modules[i]), info.SizeOfImage, name ? name + 1 : path);
    }
    std::fflush(logFile);
}

// ------------------------------------------------------------------ starting

struct TitleInfo {
    std::uint32_t size, version;
    void* base;
    std::uint64_t bytes;
    const wchar_t* path;
};
static_assert(sizeof(TitleInfo) == 32);

DWORD WINAPI start_core(void*) {
    const auto root = variable(L"VICTORY_SCRIPTHOOK_DIR");
    const auto core = LoadLibraryExW((root + L"\\shvi\\shvi_core.dll").c_str(), nullptr, 0x1100);
    if (!core) return say("shvi_core.dll does not load (%lu)", GetLastError()), 0;
    const auto start = reinterpret_cast<int(__cdecl*)(const TitleInfo*)>(reinterpret_cast<void*>(GetProcAddress(core, "victory_on_title_mapped")));
    if (!start) return say("shvi_core.dll is another version"), 0;
    static std::wstring path; // Stays: the core keeps the pointer.
    path = root + L"\\game_scarlett_master.exe";
    const TitleInfo info{sizeof(TitleInfo), 1, game.base, game.size, path.c_str()};
    const int result = start(&info);
    say(result ? "ScriptHook VI says no (%d)" : "ScriptHook VI has started", result);
    return 0;
}

// First-person view turns this call of the game's to VODKA, also while it is off. The mod's cameras know the game's own
// calls by where they come from, so it goes straight again. Only the field of view in first person is lost.
void straighten_publish() {
    std::uint8_t now[5]{};
    auto* at = game.base + kPublishCall;
    const auto want = static_cast<std::int32_t>(static_cast<std::int64_t>(kPublish) - static_cast<std::int64_t>(kPublishCall) - 5);
    if (!peek(at, now, sizeof(now)) || now[0] != 0xE8) return say("the camera call looks different (%02X), left alone", now[0]);
    std::int32_t to;
    std::memcpy(&to, now + 1, sizeof(to));
    if (to == want) return say("the camera call is the game's own");
    std::memcpy(now + 1, &want, sizeof(want));
    say(write(at, now, sizeof(now)) ? "the camera call is the game's own again" : "the camera call cannot be changed (%lu)", GetLastError());
}

using EntryFn = std::uint32_t(STDMETHODCALLTYPE*)(void*);
std::uint8_t entryBytes[14];
std::atomic<bool> entered{false};
std::uint32_t STDMETHODCALLTYPE on_entry(void* argument) {
    auto* entry = game.base + game.entry;
    write(entry, entryBytes, sizeof(entryBytes));
    entered = true;
    say("the game is loaded at %p and about to run", static_cast<void*>(game.base));
    note_modules();
    note_changes();
    straighten_publish();
    if (auto* const* slot = input_slot(); slot && *slot) {
        nextCreate = reinterpret_cast<CreateFn>(*slot);
        if (!swap_pointer(slot, reinterpret_cast<void*>(&on_create))) say("the controller's place cannot be changed (%lu)", GetLastError());
    } else {
        say("the game's controller import was not found");
    }
    // Everything the core hooks goes in before the first instruction of the game's.
    if (const HANDLE thread = CreateThread(nullptr, 0, &start_core, nullptr, 0, nullptr)) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    return reinterpret_cast<EntryFn>(entry)(argument);
}

DWORD WINAPI work(void*) {
    if (!read_file_header()) return 0;
    if (!make_page()) say("the page for the controllers is taken (%lu)", GetLastError());
    const auto began = GetTickCount64();
    while (!find_game()) {
        if (GetTickCount64() - began > 600000) return say("the game was never loaded"), 0;
        Sleep(1);
    }
    // VODKA fills in the game's imports after loading it, then places its own hooks, which takes a while, and starts it.
    void* const* slot = input_slot();
    const auto inGame = [&](const void* p) { return p >= game.base && p < game.base + game.size; };
    for (void* bound = nullptr; slot; Sleep(1)) {
        if (peek(slot, &bound, sizeof(bound)) && bound && !inGame(bound) && reinterpret_cast<std::uintptr_t>(bound) > 0x7FFFFFFFull && !(reinterpret_cast<std::uintptr_t>(bound) >> 47)) break;
        if (GetTickCount64() - began > 600000) return say("the game's imports were never filled in"), 0;
    }
    auto* entry = game.base + game.entry;
    std::uint8_t jump[14]{0xFF, 0x25, 0, 0, 0, 0};
    const auto to = reinterpret_cast<std::uint64_t>(&on_entry);
    std::memcpy(jump + 6, &to, sizeof(to));
    if (!peek(entry, entryBytes, sizeof(entryBytes)) || !write(entry, jump, sizeof(jump))) return say("the game's start cannot be changed (%lu)", GetLastError()), 0;
    say("waiting for the game to start");
    // F6 is the shared camera's key. The co-op build of VODKA passes it on.
    for (bool held = false;; Sleep(15)) {
        const bool down = GetAsyncKeyState(VK_F6) < 0 && GetAsyncKeyState(VK_SHIFT) >= 0;
        if (down && !held && entered) {
            DWORD process = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &process);
            if (process == GetCurrentProcessId()) SetEnvironmentVariableW(L"LARP_COOP_CAMERA_REQUEST", L"1");
        }
        held = down;
    }
}

} // namespace

extern "C" __declspec(dllexport) std::uint32_t coop_neo_version() { return 4; }

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, void*) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    // Started without the co-op launcher, for instance from an ordinary mods folder: stay out of the way.
    if (variable(L"VICTORY_SCRIPTHOOK") != L"1" || variable(L"VICTORY_SCRIPTHOOK_DIR").empty()) return TRUE;
    logFile = _wfopen((variable(L"VICTORY_SCRIPTHOOK_DIR") + L"\\shvi\\neo.log").c_str(), L"w");
    say("add-on 4.10 for VODKA 0.9.0");
    SetEnvironmentVariableW(L"LARP_MNK", L"0"); // The keyboard and the mouse are P2's: VODKA must not make a controller of them.
    if (const HANDLE thread = CreateThread(nullptr, 0, &work, nullptr, 0, nullptr)) CloseHandle(thread);
    return TRUE;
}
