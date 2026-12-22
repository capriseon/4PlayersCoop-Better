#include "../coop_input_bridge.h"
#include <windows.h>
#include <cstdio>

bool test_input_page() {
    constexpr std::uintptr_t address = 0x5A52434F0000ull;
    auto* page = static_cast<std::uint32_t*>(
        VirtualAlloc(reinterpret_cast<void*>(address), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!page) return false;
    coop_input::Bridge bridge;
    coop_input::Snapshot snapshot;
    const bool rejectedEmpty = !bridge.Read(snapshot);
    page[0] = 0x504f4f43;
    page[1] = 2;
    const bool rejectedUnknownVersion = !bridge.Read(snapshot);
    page[1] = 1;
    page[4] = 1;
    page[6] = 0x00ff1020;
    page[7] = 0x00008001;
    page[8] = 0x7fff0000;
    const bool read = bridge.Read(snapshot);
    const bool correctFrame = snapshot.connected == 1 &&
        snapshot.pads[0].buttonsAndSticks == 0x0000800100ff1020 &&
        snapshot.pads[0].look == 0x7fff0000;
    bridge.SetRoute(coop_input::Route::Keyboard);
    const bool wroteRoute = page[2] == 1;
    bridge.SetRoute(coop_input::Route::Controller1);
    const bool keyboardReserved = page[2] == 3;
    bridge.SetRoute(coop_input::Route::Muted);
    const bool testing = page[2] == 2;
    bridge.SetRoute(coop_input::Route::Keyboard);
    const bool restored = page[2] == 1;
    bridge.SetCameraRoute(coop_input::Route::Controller1);
    const bool wroteCam = page[22] == 3;
    bridge.SetCameraRoute(coop_input::Route::Legacy);
    const bool clearedCam = page[22] == 0;
    bridge.SetPassengerCombat(true);
    const bool wroteCombat = page[23] == 1 && page[22] == 0;
    bridge.SetPassengerCombat(false);
    const bool clearedCombat = page[23] == 0;
    page[3] = 1;
    page[4] = 4;
    bridge.Read(snapshot);
    const bool ignoredPartialFrame = snapshot.connected == 1;
    VirtualFree(page, 0, MEM_RELEASE);
    return rejectedEmpty && rejectedUnknownVersion && read && correctFrame && wroteRoute &&
           keyboardReserved && testing && restored && wroteCam && clearedCam && wroteCombat && clearedCombat && ignoredPartialFrame;
}

bool test_wheel_capture() {
    static int delivered = 0;
    WNDCLASSW type{};
    type.lpszClassName = L"coop_wheel_test";
    type.lpfnWndProc = [](HWND window, UINT message, WPARAM w, LPARAM l) -> LRESULT {
        if (message == WM_MOUSEWHEEL) ++delivered;
        return DefWindowProcW(window, message, w, l);
    };
    RegisterClassW(&type);
    const HWND window = CreateWindowW(type.lpszClassName, L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 200, 200,
                                      nullptr, nullptr, nullptr, nullptr);
    if (!window) return true; // No desktop to test on.
    SetForegroundWindow(window);
    if (GetForegroundWindow() != window) {
        DestroyWindow(window);
        return true;
    }
    const auto scroll = [&](int delta) {
        PostMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), 0);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
    };
    coop_input::CaptureWheel(true);
    scroll(120);
    scroll(240);
    const bool captured = delivered == 0 && coop_input::TakeWheel() == 3 && coop_input::TakeWheel() == 0;
    scroll(-80);
    const bool partial = coop_input::TakeWheel() == 0;
    scroll(-80);
    const bool completed = coop_input::TakeWheel() == -1;
    coop_input::CaptureWheel(false);
    scroll(120);
    const bool released = delivered == 1 && coop_input::TakeWheel() == 0;
    coop_input::ReleaseMouse();
    scroll(120);
    const bool unhooked = delivered == 2;
    DestroyWindow(window);
    printf("Wheel capture checked on a real window.\n");
    return captured && partial && completed && released && unhooked;
}
