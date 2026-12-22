#include "coop_input_bridge.h"

#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <utility>

namespace coop_input {
namespace {

struct Page {
    std::atomic<std::uint32_t> magic, version, route, sequence, connected;
    struct Pad {
        std::atomic<std::uint64_t> buttonsAndSticks;
        std::atomic<std::uint32_t> look;
    } pads[4];
    std::atomic<std::uint32_t> cameraRoute, passengerCombat;
};

static_assert(sizeof(Page) == 96 && offsetof(Page, pads) == 24 && offsetof(Page, cameraRoute) == 88);
static_assert(offsetof(Page, passengerCombat) == 92);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

Page* FindPage() {
    constexpr std::uintptr_t address = 0x5A52434F0000ull;
    auto* page = reinterpret_cast<Page*>(address);
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(page, &info, sizeof(info)) || info.BaseAddress != page ||
        info.State != MEM_COMMIT || info.Protect != PAGE_READWRITE || info.RegionSize < sizeof(Page)) {
        return nullptr;
    }
    return page->magic.load(std::memory_order_acquire) == 0x504F4F43 &&
        page->version.load(std::memory_order_relaxed) == 1 ? page : nullptr;
}

} // namespace

bool Bridge::Read(Snapshot& snapshot) {
    if (!page_) page_ = FindPage();
    const auto* page = static_cast<const Page*>(page_);
    if (!page) return false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto seq = page->sequence.load();
        if (seq & 1) continue;
        Snapshot next;
        next.connected = page->connected.load();
        for (int slot = 0; slot < 4; ++slot) {
            next.pads[slot] = {page->pads[slot].buttonsAndSticks.load(), page->pads[slot].look.load()};
        }
        if (page->sequence.load() == seq) {
            snapshot = next;
            break;
        }
    }
    return true;
}

void Bridge::SetRoute(Route route) const {
    if (page_) static_cast<Page*>(page_)->route.store(static_cast<std::uint32_t>(route), std::memory_order_release);
}

void Bridge::SetCameraRoute(Route route) const {
    if (page_) static_cast<Page*>(page_)->cameraRoute.store(static_cast<std::uint32_t>(route), std::memory_order_release);
}

void Bridge::SetPassengerCombat(bool active) const {
    if (page_) static_cast<Page*>(page_)->passengerCombat.store(active ? 1u : 0u, std::memory_order_release);
}

std::filesystem::path PreferencesPath() {
    if (const auto* data = _wgetenv(L"LARP_DATA_DIR"); data && *data) {
        return std::filesystem::path(data) / "coop-input.cfg";
    }
    if (const auto* appData = _wgetenv(L"LOCALAPPDATA"); appData && *appData) {
        return std::filesystem::path(appData) / "larp" / "data" / "coop-input.cfg";
    }
    return {};
}

bool SavePreferences(const std::filesystem::path& path, const std::string& contents) {
    if (path.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temporary = path;
    temporary += "." + std::to_string(GetCurrentProcessId()) + ".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    file << contents;
    file.close();
    const bool saved = file &&
        MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved) std::filesystem::remove(temporary, error);
    return saved;
}

bool GameHasFocus() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

std::optional<Cursor> ReadCursor() {
    if (!GameHasFocus()) return {};
    const HWND window = GetForegroundWindow();
    RECT client{};
    POINT point{};
    if (!GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0 ||
        !GetCursorPos(&point) || !ScreenToClient(window, &point) ||
        point.x < 0 || point.y < 0 || point.x >= client.right || point.y >= client.bottom) return {};
    const float width = static_cast<float>(client.right), height = static_cast<float>(client.bottom);
    return Cursor{static_cast<float>(point.x) / width, static_cast<float>(point.y) / height, width / height};
}

void ConfineCursor(bool confine) {
    static bool confined = false;
    if (!confine) {
        // Only release our own clip: the host sets one for mouse look.
        if (std::exchange(confined, false)) ClipCursor(nullptr);
        return;
    }
    const HWND window = GetForegroundWindow();
    RECT client{};
    if (!GetClientRect(window, &client) || client.right <= 4 || client.bottom <= 4) return;
    POINT origin{};
    if (!ClientToScreen(window, &origin)) return;
    const RECT clip{origin.x + 1, origin.y + 1, origin.x + client.right - 1, origin.y + client.bottom - 1};
    confined = ClipCursor(&clip) != 0;
}

namespace {
bool lookHeld = false;
std::atomic<ULONGLONG> lookMs{0}; // When the mouse last turned a camera.
}

MouseLook TakeMouseLook() {
    MouseLook out;
    const HWND window = GetForegroundWindow();
    RECT client{};
    if (!GameHasFocus() || !GetClientRect(window, &client) || client.right <= 4 || client.bottom <= 4) {
        lookHeld = false;
        return out;
    }
    out.aspect = static_cast<float>(client.right) / static_cast<float>(client.bottom);
    POINT middle{client.right / 2, client.bottom / 2}, point{};
    if (!ClientToScreen(window, &middle) || !GetCursorPos(&point)) return out;
    if (lookHeld) {
        out.x = static_cast<float>(point.x - middle.x);
        out.y = static_cast<float>(point.y - middle.y);
    }
    if (!lookHeld || point.x != middle.x || point.y != middle.y) SetCursorPos(middle.x, middle.y);
    lookHeld = true;
    lookMs.store(GetTickCount64(), std::memory_order_relaxed);
    return out;
}

void ReleaseMouseLook() {
    lookHeld = false;
    lookMs.store(0, std::memory_order_relaxed);
}

namespace {

HHOOK wheelHook = nullptr;
DWORD wheelThread = 0;
std::atomic<bool> wheelCaptured{false};
std::atomic<int> wheelDelta{0};

// Runs on the window's thread as it takes each message off its queue.
LRESULT CALLBACK OnMessage(int code, WPARAM removed, LPARAM data) {
    auto* message = reinterpret_cast<MSG*>(data);
    if (code == HC_ACTION && removed == PM_REMOVE && message->message == WM_MOUSEWHEEL &&
        wheelCaptured.load(std::memory_order_relaxed)) {
        wheelDelta.fetch_add(GET_WHEEL_DELTA_WPARAM(message->wParam), std::memory_order_relaxed);
        message->message = WM_NULL;
    }
    // The pointer would sit in the middle of the picture, right where the two halves meet. The window has just set its
    // own look for it. The next movement after the look is let go brings it back.
    if (code == HC_ACTION && message->message == WM_MOUSEMOVE) {
        const auto last = lookMs.load(std::memory_order_relaxed);
        if (last && GetTickCount64() - last < 500) SetCursor(nullptr);
    }
    return CallNextHookEx(nullptr, code, removed, data);
}

} // namespace

void CaptureWheel(bool capture) {
    if (capture) {
        const DWORD thread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        if (thread && thread != wheelThread) {
            if (wheelHook) UnhookWindowsHookEx(wheelHook);
            wheelHook = SetWindowsHookExW(WH_GETMESSAGE, OnMessage, nullptr, thread);
            wheelThread = thread; // Remembered on failure too, so a refusal is not retried every tick.
        }
    }
    if (wheelCaptured.exchange(capture) != capture) wheelDelta.store(0);
}

int TakeWheel() {
    int delta = wheelDelta.load();
    // Precise wheels report fractions of a notch. Leave the remainder for next time.
    while (!wheelDelta.compare_exchange_weak(delta, delta % WHEEL_DELTA)) {}
    return delta / WHEEL_DELTA;
}

void ReleaseMouse() {
    wheelCaptured.store(false);
    if (wheelHook) UnhookWindowsHookEx(std::exchange(wheelHook, nullptr));
    wheelThread = 0;
    ConfineCursor(false);
}

} // namespace coop_input
