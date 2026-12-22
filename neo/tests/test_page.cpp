// g++ -std=c++17 test_page.cpp && ./a.out
#include "../page.h"
#include <cstdio>
using namespace neo;
static int bad = 0;
static void check(bool good, const char* what) { if (!good) ++bad, std::printf("FAIL %s\n", what); }
int main() {
    Pad p; p.buttons = 0x1020; p.leftTrigger = 1; p.leftX = -1; p.rightY = 1;
    std::uint64_t b; std::uint32_t l; pack(p, b, l);
    check(b == 0x0000800100ff1020ull && l == 0x7fff0000u, "packs a controller the way VODKA's co-op build does");
    const auto shaped = [](Pad pad, Wants w, Boarding* keep = nullptr) { Boarding one; shape(pad, w, keep ? *keep : one); return pad; };
    Pad all; all.buttons = kA | kY | kUp | kRightStick; all.leftX = .5f; all.rightX = .7f; all.rightTrigger = 1;
    Wants w; check(shaped(all, w).buttons == all.buttons, "nobody said: untouched");
    w.route = kController1; check(shaped(all, w).buttons == all.buttons && shaped(all, w).leftX == .5f, "his controller");
    w.route = kMuted; check(!shaped(all, w).buttons && shaped(all, w).leftX == 0, "muted");
    w.route = kController1; w.menu = true; check(shaped(all, w).buttons == (kY | kRightStick) && shaped(all, w).leftX == .5f, "the mod's menu keeps its buttons");
    w.menu = false; w.passengerCombat = true; check(shaped(all, w).rightTrigger == 0, "a passenger's trigger is the mod's");
    w.passengerCombat = false; w.camera = kMuted; check(shaped(all, w).rightX == 0 && !(shaped(all, w).buttons & kRightStick) && shaped(all, w).leftX == .5f, "the camera is the driver's");
    Boarding held; w = {}; w.redirect = true; Pad y; y.buttons = kY;
    Pad one = y; check(shape(one, w, held) && !one.buttons, "Y asks for a seat");
    w.redirect = false; one = y; check(!shape(one, w, held) && !one.buttons, "the rest of the press is his no more");
    one = {}; shape(one, w, held); one = y; check(!shape(one, w, held) && one.buttons == kY, "the next one is the game's");
    std::puts(bad ? "FAILED" : "ALL OK"); return bad;
}
