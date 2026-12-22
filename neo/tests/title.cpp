// A stand-in for the game: reads its controller through GameInput and says what it sees.
#include <windows.h>
#include <cstdio>
extern "C" __declspec(dllimport) long STDMETHODCALLTYPE GameInputCreate(void**);
extern "C" __declspec(dllexport) unsigned g_pads[7];
unsigned g_pads[7];
extern "C" unsigned entry(void*) {
    void* input = nullptr; if (GameInputCreate(&input) < 0) return 100;
    auto* t = *(void***)input; int bad = 0;
    auto* page = (volatile unsigned*)0x5A52434F0000ull;
    auto read = [&](unsigned kind, void* out) { void* r = nullptr; ((long(STDMETHODCALLTYPE*)(void*, unsigned, void*, void**))t[4])(input, kind, nullptr, &r); auto* v = *(void***)r; int n; if (kind == 0x40000) n = ((unsigned char(STDMETHODCALLTYPE*)(void*, void*))v[22])(r, out); else n = ((unsigned(STDMETHODCALLTYPE*)(void*))v[14])(r); ((unsigned(STDMETHODCALLTYPE*)(void*))v[2])(r); return n; };
    if (page[0] != 0x504F4F43) bad |= 1;
    page[2] = 0; read(0x40000, g_pads); if (g_pads[0] != 0x24 || read(0x10, nullptr) != 2) bad |= 2;          // Nobody said: as it is.
    page[2] = 3; read(0x40000, g_pads); if (g_pads[0] != 0x24 || read(0x10, nullptr) != 0) bad |= 4;          // P1 on the controller: no keys.
    if (page[4] != 1 || (page[6] & 0xFFFF) != 0x24) bad |= 8;                                                    // And the plugin can read it.
    page[2] = 2; read(0x40000, g_pads); if (g_pads[0] != 0) bad |= 16;                                          // Muted.
    page[2] = 3; SetEnvironmentVariableA("LARP_COOP_MENU_OPEN", "1"); Sleep(30); read(0x40000, g_pads); if (g_pads[0] != 0x20) bad |= 32;
    return bad;
}
