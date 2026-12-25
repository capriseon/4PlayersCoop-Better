// Whose place detail is chosen by, on the game's own instructions, and what heals when something is replaced under a call.
#include "/home/claude/split/probe/coop_split.cpp"
#include <cstdio>
using namespace coop_split; static int bad = 0; static char* img;
#define CHECK(c, ...) do { bool ok = (c); bad += !ok; printf(ok ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
static void put(size_t at, std::initializer_list<int> b) { for (int x : b) img[at++] = (char)x; }
static std::vector<std::string> said;
int main() { setvbuf(stdout, nullptr, _IONBF, 0); using namespace coop_far;
    logLine = [](const char* m) { said.push_back(m); printf("     %s\n", m); }; MH_Initialize();
    img = (char*)VirtualAlloc(nullptr, 0xABD0000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); image = (uintptr_t)img;
    { auto* dos = (IMAGE_DOS_HEADER*)img; dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x80; auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80); nt->Signature = IMAGE_NT_SIGNATURE; nt->OptionalHeader.SizeOfImage = 0xABD0000; }
    put(kGetter, {0xC5,0xF9,0x6F,0x05,0x88,0x1E,0x10,0x05, 0xC5,0xF9,0x69,0xC8, 0xC5,0xF1,0x72,0xE1,0x10, 0xC5,0xF8,0x5B,0xC9, 0xC5,0xF1,0xC6,0xC9,0x03, 0xC4,0xE2,0x79,0x98,0x0D,0x8D,0xEB,0x22,0x01, 0xC5,0xF8,0x29,0x09, 0xC3});
    float factor[4] = {32, 32, 0, 0}; memcpy(img + 0x4f2b103 + 0x122eb8d, factor, 16); auto* global = (PackedPosition*)(img + 0xA02CF70); *global = encode({-1234.5f, 777.25f, 33});
    CHECK(!far_detail::attach(), "a game with other callers is left alone"); far_detail::failed = false;
    for (auto& s : sites) { put(s.back - 5, {0xE8}); int rel = (int)(kGetter - s.back); memcpy(img + s.back - 4, &rel, 4); }
    auto from = [&](uint32_t back) { // Calls it from there: a small way in and out around the call.
        char keepA[4], keepB[5]; memcpy(keepA, img + back - 9, 4); memcpy(keepB, img + back, 5); put(back - 9, {0x48,0x83,0xEC,0x28}); put(back, {0x48,0x83,0xC4,0x28,0xC3}); FlushInstructionCache(GetCurrentProcess(), 0, 0);
        alignas(16) float out[4]{}; ((void (*)(float*))(img + back - 9))(out); memcpy(img + back - 9, keepA, 4); memcpy(img + back, keepB, 5); return Point3{out[0], out[1], out[2]}; };
    auto near_ = [](Point3 a, Point3 b) { return fabsf(a.x - b.x) < .01f && fabsf(a.y - b.y) < .01f && fabsf(a.z - b.z) < .01f; }; const Point3 has{-1234.5f, 777.25f, 33}, next{410.25f, -90.5f, 12};
    uint32_t focus = kFocusBack, dist = 0, other = 0; for (auto& s : sites) { if (s.kind == 1 && !dist) dist = s.back; if (s.kind == 0) other = s.back; }
    CHECK(near_(from(focus), has) && near_(from(other), has), "as the game has it, without the hook");
    far_detail::choose(Way::First); CHECK(far_detail::hookedAt && near_(from(focus), has), "hooked, nothing expected: still the game's own");
    far_detail::expect(true, encode(next)); CHECK(near_(from(focus), next) && near_(from(dist), has) && near_(from(other), has), "way 1: only the focus goes by the next player");
    int right = 0; for (auto& s : sites) right += near_(from(s.back), s.kind == 2 ? next : has); CHECK(right == (int)sites.size(), "all %zu callers get the answer meant for them (%d)", sites.size(), right);
    far_detail::choose(Way::Second); far_detail::expect(false, encode(next)); CHECK(near_(from(focus), next) && near_(from(dist), next) && near_(from(other), has), "way 2: whoever measures a distance as well");
    far_detail::choose(Way::Third); far_detail::expect(true, encode(next)); CHECK(near_(from(other), next), "way 3: everybody"); far_detail::done(); CHECK(near_(from(other), has) && near_(from(focus), has), "over: the game's own again");
    { // Nothing but xmm0, xmm1 and rcx's target changes: some callers count on it.
      far_detail::choose(Way::First); far_detail::expect(true, encode(next)); static uint64_t before[10], after[10]; alignas(16) static float out[4]; void* fn = img + kGetter;
      __asm__ volatile("mov $0x1111,%%rax; mov $0x2222,%%rdx; mov $0x3333,%%r8; mov $0x4444,%%r9; mov $0x5555,%%r10; mov %%rax,0(%0); mov %%rdx,8(%0); mov %%r8,16(%0); mov %%r9,24(%0); mov %%r10,32(%0); lea %2,%%rcx; mov %3,%%r11; sub $40,%%rsp; call *%%r11; add $40,%%rsp; mov %%rax,0(%1); mov %%rdx,8(%1); mov %%r8,16(%1); mov %%r9,24(%1); mov %%r10,32(%1);" : : "r"(before), "r"(after), "m"(out), "m"(fn) : "rax","rcx","rdx","r8","r9","r10","r11","memory","cc","xmm0","xmm1");
      CHECK(!memcmp(before, after, 40) && near_({out[0], out[1], out[2]}, has), "and the registers stay as they were"); }
    { // The ears: single callers keep P1's place, whoever else is told what.
      const Point3 p1{55.5f, 66.25f, 7}; auto all = ears::all_callers(); coop_ears_factor = ears::factor_for(all); CHECK(coop_ears_factor && all.size() > sites.size(), "every caller has a slot of its own (%zu)", all.size());
      for (auto r : ears::kMore) { put(r - 5, {0xE8}); int rel = (int)(kGetter - r); memcpy(img + r - 4, &rel, 4); }
      far_detail::choose(Way::Third); far_detail::expect(true, encode(next)); scene.p1.pose.position = encode(p1); ears::hold({}, {other, ears::kMore[3]});
      CHECK(near_(from(other), next), "held: not before P2's next frame"); ears::placed(encode(next), encode(p1)); int good = 0; for (auto r : all) { const bool mine = r == other || r == ears::kMore[3]; const bool listed = std::any_of(sites.begin(), sites.end(), [&](auto& s) { return s.back == r; }); good += near_(from(r), mine ? p1 : listed ? next : has); }
      CHECK(good == (int)all.size(), "held: those two hear P1's place, everybody else what he did before (%d of %zu)", good, all.size());
      static uint64_t before[10], after[10]; alignas(16) static float out[4]; void* fn = img + kGetter;
      __asm__ volatile("mov $0x1111,%%rax; mov $0x2222,%%rdx; mov $0x3333,%%r8; mov $0x4444,%%r9; mov $0x5555,%%r10; mov %%rax,0(%0); mov %%rdx,8(%0); mov %%r8,16(%0); mov %%r9,24(%0); mov %%r10,32(%0); lea %2,%%rcx; mov %3,%%r11; sub $40,%%rsp; call *%%r11; add $40,%%rsp; mov %%rax,0(%1); mov %%rdx,8(%1); mov %%r8,16(%1); mov %%r9,24(%1); mov %%r10,32(%1);" : : "r"(before), "r"(after), "m"(out), "m"(fn) : "rax","rcx","rdx","r8","r9","r10","r11","memory","cc","xmm0","xmm1");
      CHECK(!memcmp(before, after, 40), "held: the registers stay as they were"); ears::rest(); CHECK(near_(from(other), next), "one picture: nobody is told ours"); ears::placed(encode(next), encode(p1)); CHECK(near_(from(other), p1), "and two again"); ears::hold({}, {}); CHECK(near_(from(other), next) && !coop_ears_table, "let go"); far_detail::choose(Way::First); }
    { static std::atomic<bool> stop{false}; static std::atomic<long> odd{0}, n{0}; put(0x9000, {0x48,0x83,0xEC,0x28, 0xE8,0,0,0,0, 0x48,0x83,0xC4,0x28,0xC3}); // Many threads ask while it changes all the time.
      memcpy(img + focus - 9, img + 0x9000, 4); put(focus, {0x48,0x83,0xC4,0x28,0xC3}); HANDLE t[4]; for (auto& h : t) h = CreateThread(0, 0, [](void*) -> DWORD { while (!stop) { alignas(16) float o[4]; ((void (*)(float*))(img + kFocusBack - 9))(o); ++n; const bool a = fabsf(o[0] + 1234.5f) < .1f && fabsf(o[1] - 777.25f) < .1f, b = fabsf(o[0] - 410.25f) < 3.f && fabsf(o[1] + 90.5f) < .1f; if (!a && !b) ++odd; } return 0; }, 0, 0, 0);
      const double t0 = clock_ms(); int k = 0; while (clock_ms() - t0 < 1500) { far_detail::expect(++k & 1, encode({410.25f + (k % 5) * .5f, -90.5f, 12})); if (k % 3 == 0) far_detail::done(); if (k % 50 == 0) far_detail::choose(k % 100 ? Way::Second : Way::First); } stop = true; WaitForMultipleObjects(4, t, TRUE, 5000);
      CHECK(!odd && n > 100000, "never half of one place and half of another (%ld wrong of %ld)", odd.load(), n.load()); }
    far_detail::detach(); CHECK(near_(from(focus), has), "taken away again");
    { // A call through something that another thread is replacing. code: push rbx; sub rsp,0x20; mov rbx,rcx; mov rax,[rbx]; (busy: test byte [rdx],1; jz) call [rax+0x18]; add rsp,0x20; pop rbx; ret
      static shvi_api api{}; api.size = sizeof(api); api.log = [](const char* m) { said.push_back(m); printf("     %s\n", m); }; api.native_init = [](uint64_t) {}; api.native_push64 = [](uint64_t) {}; static uint64_t r[2]; api.native_call = []() -> uint64_t* { return r; };
      put(0xA76CA0, {0x53, 0x48,0x83,0xEC,0x20, 0x48,0x89,0xCB, 0x48,0x8B,0x01, 0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90, 0xFF,0x50,0x18, 0x48,0x83,0xC4,0x20, 0x5B, 0xC3}); put(0xB000, {0xB8,0x2A,0,0,0,0xC3}); *(uint64_t*)(img + 0xC018) = (uint64_t)img + 0xB000;
      static uint64_t thing[2]; auto ask = (int (*)(void*))(img + 0xA76CA0); KeepNotes(&api); coop_notes::start(&api, (uintptr_t)img);
      thing[0] = (uint64_t)img + 0xC000; CHECK(ask(thing) == 42, "a call through something that is there");
      thing[0] = 0x7ffa00000032; HANDLE h = CreateThread(0, 0, [](void*) -> DWORD { const double t0 = clock_ms(); while (clock_ms() - t0 < 0.05) YieldProcessor(); return 0; }, 0, 0, 0); WaitForSingleObject(h, 1000);
      CHECK(ask(thing) == 0, "replaced and not there any more: no answer, and it goes on");
      static HANDLE go = CreateEvent(0, 0, 0, 0); (void)go; int healed = 0; for (int i = 0; i < 12; ++i) { thing[0] = 0x7ffa00000032; HANDLE w = CreateThread(0, 0, [](void*) -> DWORD { ((volatile uint64_t*)thing)[0] = (uint64_t)img + 0xC000; return 0; }, 0, 0, 0); healed += ask(thing) == 42; WaitForSingleObject(w, 1000); CloseHandle(w); }
      CHECK(healed >= 1, "replaced and there again: asked the new one (%d of 12)", healed); bool told = false; for (auto& l : said) told |= l.find("just been replaced") != std::string::npos; CHECK(told, "and the log says so"); DropNotes(); }
    { // Who does something every other frame: found in the code by what it reads and what it asks next.
      auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80); auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION]; dir.VirtualAddress = 0x200000; struct E { uint32_t b, e, u; }; static E table[] = {{0x100000, 0x100040, 0}, {0x100040, 0x100080, 0}, {0x100080, 0x1000C0, 0}, {0x1000C0, 0x100100, 0}, {0x5000000, 0x5000010, 0}}; dir.Size = sizeof(table); memcpy(img + 0x200000, table, sizeof(table));
      auto rel = [&](uint32_t at, uint32_t end, uint32_t to) { int r = (int)(to - end); memcpy(img + at, &r, 4); };
      put(0x100000, {0x8B,0x05,0,0,0,0, 0xA8,0x01}); rel(0x100002, 0x100006, 0x6CEE308);            // mov eax,[frame]; test al,1
      put(0x100040, {0x8B,0x05,0,0,0,0, 0x48,0x89,0xC1}); rel(0x100042, 0x100046, 0x6CEE308);       // Reads it and does not ask.
      put(0x100080, {0xF6,0x05,0,0,0,0,0x01, 0x83,0xE0,0x01}); rel(0x100082, 0x100087, 0xABCE29C);  // test byte [tick],1
      put(0x1000C0, {0x8B,0x05,0,0,0,0, 0xA8,0x01, 0x8B,0x05,0,0,0,0, 0x90}); rel(0x1000C2, 0x1000C6, 0x7001000);
      coop_study::CodeNotes notes; notes.look_for({0x7001000, coop_study::Use::Turns, 5}); notes.look_for({0x6CEE308, coop_study::Use::Reads, 13}); notes.look_for({0xABCE29C, coop_study::Use::Reads, 30}); notes.start((uintptr_t)img); std::vector<std::string> got; notes.first({0x100040, 0}); for (int i = 0; i < 6000 && notes; ++i) notes.go_on([&](const char* l) { got.push_back(l); });
      auto has2 = [&](const char* w) { for (auto& l : got) if (l.find(w) != std::string::npos) return true; return false; }; for (auto& l : got) if (l.find("uses") != std::string::npos) printf("     %s\n", l.c_str());
      CHECK(has2("code uses of 6CEE308: 2 in 2 functions, of 2: 100002 100042") && has2("code uses of ABCE29C: 1 in 1 functions, of 1: 100082") && has2("code uses of 7001000: 1 in 1 functions, of 1: 1000C2"), "whoever reads the counters is found, and who asks for even or odd"); CHECK(has2("code 100000+0") && has2("code 100080+0") && has2("code 1000C0+0") && has2("done"), "and their code is noted"); }
    printf(bad ? "FAILED %d\n" : "ALL OK\n", bad); fflush(stdout); _Exit(bad != 0); }
