// The same detail for both: the callers that keep what they decide are told the closer player's place, on the game's own instructions.
#include "/home/claude/split/probe/coop_split.cpp"
#include <cstdio>
using namespace coop_split; static int bad = 0; static char* img;
#define CHECK(c, ...) do { bool ok = (c); bad += !ok; printf(ok ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
static void put(size_t at, std::initializer_list<int> b) { for (int x : b) img[at++] = (char)x; }
static std::vector<std::string> said;
struct Regs { uint64_t r[13]; uint64_t pad; float y[5][8]; }; // rbx rbp rsi rdi r12-r15 rax rdx r8.. r9 r10 ; ymm2..6
extern "C" { Regs* g_in; Regs* g_out; void* g_getter; void* g_ret; void* g_place; uint64_t g_rsp; void same_call(); void same_back(); }
__asm__(R"(
    .text
    .globl same_call
same_call:
    push %rbx; push %rbp; push %rsi; push %rdi; push %r12; push %r13; push %r14; push %r15
    sub $24, %rsp
    movups %xmm6, (%rsp)
    mov %rsp, g_rsp(%rip)
    sub $1024, %rsp
    mov g_in(%rip), %r11
    mov (%r11), %rbx; mov 8(%r11), %rbp; mov 16(%r11), %rsi; mov 24(%r11), %rdi; mov 32(%r11), %r12; mov 40(%r11), %r13; mov 48(%r11), %r14; mov 56(%r11), %r15
    mov 64(%r11), %rax; mov 72(%r11), %rdx; mov 80(%r11), %r8; mov 88(%r11), %r9; mov 96(%r11), %r10
    vmovups 112(%r11), %ymm2; vmovups 144(%r11), %ymm3; vmovups 176(%r11), %ymm4; vmovups 208(%r11), %ymm5; vmovups 240(%r11), %ymm6
    mov g_place(%rip), %rcx
    push g_ret(%rip)
    jmp *g_getter(%rip)
    .globl same_back
same_back:
    mov g_out(%rip), %r11
    mov %rbx, (%r11); mov %rbp, 8(%r11); mov %rsi, 16(%r11); mov %rdi, 24(%r11); mov %r12, 32(%r11); mov %r13, 40(%r11); mov %r14, 48(%r11); mov %r15, 56(%r11)
    mov %rax, 64(%r11); mov %rdx, 72(%r11); mov %r8, 80(%r11); mov %r9, 88(%r11); mov %r10, 96(%r11)
    mov %rcx, 104(%r11)
    vmovups %ymm2, 112(%r11); vmovups %ymm3, 144(%r11); vmovups %ymm4, 176(%r11); vmovups %ymm5, 208(%r11); vmovups %ymm6, 240(%r11)
    vzeroupper
    lea 1024(%rsp), %rax
    cmp g_rsp(%rip), %rax
    je 1f
    ud2
1:  mov g_rsp(%rip), %rsp
    movups (%rsp), %xmm6
    add $24, %rsp
    pop %r15; pop %r14; pop %r13; pop %r12; pop %rdi; pop %rsi; pop %rbp; pop %rbx
    ret
)");
int main() { setvbuf(stdout, nullptr, _IONBF, 0); using coop_far::kGetter;
    logLine = [](const char* m) { said.push_back(m); printf("     %s\n", m); }; MH_Initialize();
    img = (char*)VirtualAlloc(nullptr, 0xABD0000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); image = (uintptr_t)img;
    put(kGetter, {0xC5,0xF9,0x6F,0x05,0x88,0x1E,0x10,0x05, 0xC5,0xF9,0x69,0xC8, 0xC5,0xF1,0x72,0xE1,0x10, 0xC5,0xF8,0x5B,0xC9, 0xC5,0xF1,0xC6,0xC9,0x03, 0xC4,0xE2,0x79,0x98,0x0D,0x8D,0xEB,0x22,0x01, 0xC5,0xF8,0x29,0x09, 0xC3});
    float factor[4] = {32, 32, 0, 0}; memcpy(img + 0x6159C90, factor, 16); auto* global = (PackedPosition*)(img + 0xA02CF70);
    for (auto& s : coop_far::sites) { put(s.back - 5, {0xE8}); int rel = (int)(kGetter - s.back); memcpy(img + s.back - 4, &rel, 4); }
    CHECK((same::choose(true), !same::on && same::failed), "a game that is built differently is left alone"); same::failed = false;
    for (auto& a : coop_same::asks) memcpy(img + a.back, &a.next, 8);
    same::choose(true); CHECK(same::on && far_detail::hookedAt, "in place");
    for (auto& a : coop_same::asks) { put(a.back, {0xFF,0x25,0,0,0,0}); void* to = (void*)&same_back; memcpy(img + a.back + 6, &to, 8); } // Straight back to the test.
    const uint32_t others[]{0x576C4, 0x6E028, 0x4E67B72, coop_far::kFocusBack, 0x35A38C8, 0x10F2759};
    for (auto b : others) { put(b, {0xFF,0x25,0,0,0,0}); void* to = (void*)&same_back; memcpy(img + b + 6, &to, 8); }
    static uint8_t thing[0x8000]; static uint8_t entity[256]; alignas(16) static float place[4]; Regs in{}, out{}; g_in = &in; g_out = &out; g_getter = img + kGetter; g_place = place;
    const Point3 p1{-1234.5f, 777.25f, 33}, p2{-1010.25f, 790.5f, 30};
    // The thing at `at`, and `a` asks about it. Everything that is not the thing's register holds rubbish that must come back.
    auto ask = [&](uint32_t back, const coop_same::Asks* a, Point3 at) {
        for (int i = 0; i < 13; ++i) in.r[i] = 0x1111111111111111ull * (i + 1); for (int i = 0; i < 5; ++i) for (int k = 0; k < 8; ++k) in.y[i][k] = (float)(i * 10 + k);
        in.r[2] = (uint64_t)thing;
        if (a) { uint8_t raw[16]{}; if (a->packed) { auto p = encode(at); memcpy(raw, &p, 16); } else memcpy(raw, &at, 12);
            if (a->in == coop_same::In::Xmm6) memcpy(in.y[4], raw, 16); else { auto* base = a->in == coop_same::In::Rsi ? thing : entity; memcpy(base + a->offset, raw, 16); in.r[(int)a->in] = (uint64_t)base; } }
        g_ret = img + back; same_call();
        const bool kept = !memcmp(in.r, out.r, sizeof(in.r)) && !memcmp(in.y, out.y, sizeof(in.y)) && out.pad == (uint64_t)place; if (!kept) { ++bad; printf("FAIL registers after %X\n", back); }
        return Point3{place[0], place[1], place[2]}; };
    auto is = [](Point3 a, Point3 b) { return fabsf(a.x - b.x) < .01f && fabsf(a.y - b.y) < .01f && fabsf(a.z - b.z) < .01f; };
    auto all = [&](Point3 thingAt, Point3 want) { int n = 0; for (auto& a : coop_same::asks) n += is(ask(a.back, &a, thingAt), want); return n; }; const int every = (int)coop_same::asks.size();
    const Point3 nearP1{-1230, 780, 32}, nearP2{-1012, 788, 30};
    *global = encode(p1); CHECK(all(nearP2, p1) == every, "one picture: as the game has it");
    same::frame(encode(p1), encode(p2)); same::frame(encode(p1), encode(p2)); CHECK(same::asIs, "apart for the first time: only measured"); CHECK(all(nearP2, p1) == every, "so everybody gets the game's own");
    // The four seconds. In turns, with a level that follows whoever the game says.
    auto play = [&](int frames) { for (int f = 0; f < frames; ++f) { *global = encode(f & 1 ? p2 : p1); for (auto& a : coop_same::asks) { if (!a.level) continue;
            const Point3 cam = ask(a.back, &a, nearP2); const float d = hypotf(cam.x - nearP2.x, cam.y - nearP2.y); thing[a.level] = d < 60 ? 1 : 2; } same::lastMs -= 33.0; same::frame(encode(p1), encode(p2)); } };
    play(125); CHECK(!same::asIs && said.end() != std::find_if(said.begin(), said.end(), [](auto& l) { return l.find("before, as the game does it") != std::string::npos; }), "then it is said how it was");
    unsigned swung = 0; { for (auto& l : said) if (auto p = l.find("far player's place, "); p != std::string::npos) swung = atoi(l.c_str() + p + 20); } CHECK(swung > 1000, "levels swing when the game goes by the last camera (%u)", swung);
    play(380); { swung = 99999; for (auto& l : said) if (l.find("both, now") != std::string::npos) swung = atoi(l.c_str() + l.find("far player's place, ") + 20); } CHECK(swung == 0, "and not any more with the closer one (%u)", swung); CHECK(!same::counting, "nothing is counted from then on");
    for (int g = 0; g < 2; ++g) { *global = encode(g ? p2 : p1); CHECK(all(nearP2, p2) == every && all(nearP1, p1) == every, "whoever's turn it is, everybody hears of the closer one (%d)", g); }
    { const float nan = NAN; CHECK(all({nan, 0, 0}, p2) >= every - 9, "no place at all: the game's own, and no crash"); }
    { *global = encode(p1); far_detail::choose(coop_far::Way::Second); far_detail::expect(true, encode({5, 6, 7})); CHECK(all(nearP2, p2) == every, "it goes before the player of the next frame"); int n = 0; for (auto b : others) n += is(ask(b, nullptr, {}), b == coop_far::kFocusBack || b == 0x10F2759 ? Point3{5, 6, 7} : p1);
      CHECK(n == 6, "and everybody else is answered as before (%d)", n); far_detail::choose(coop_far::Way::Off); }
    { same::census = true; same::frame(encode(p1), encode(p2)); CHECK(coop_same_counting == 1, "who asks: counting"); for (int i = 0; i < 40; ++i) { ask(others[i % 6], nullptr, {}); ask(coop_same::asks[i % every].back, &coop_same::asks[i % every], nearP2); } CHECK(is(ask(coop_same::asks[0].back, &coop_same::asks[0], nearP1), p1), "with the right answers meanwhile");
      same::censusUntil = 0; same::frame(encode(p1), encode(p2)); CHECK(!coop_same_counting && said.back().find("of them") != std::string::npos, "and said once"); same::frame(encode(p1), encode(p2)); CHECK(!coop_same_counting, "not again"); }
    { auto time = [&](uint32_t back, const coop_same::Asks* a) { ask(back, a, nearP2); const double t0 = clock_ms(); for (int i = 0; i < 2000000; ++i) same_call(); return (clock_ms() - t0) / 2.0; };
      const double plain = time(others[0], nullptr), one = time(coop_same::asks[0].back, &coop_same::asks[0]); same::choose(false); const double without = time(others[0], nullptr); printf("     a question costs %.1f ns, %.1f with this, %.1f for one of these\n", without, plain, one); same::choose(true); }
    { static std::atomic<bool> stop{false}; static std::atomic<long> odd{0}, n{0}; HANDLE t[2]; // Asked for by others while the places change all the time.
      for (auto& h : t) h = CreateThread(0, 0, [](void*) -> DWORD { static thread_local uint8_t who[0x100]; auto p = encode({410, -90, 12}); memcpy(who + 0x70, &p, 16); uint64_t saved[32]{}; saved[3] = (uint64_t)who; saved[2] = (uint64_t)who; saved[15] = image + 0x9364B8; float x[4]{}; while (!stop) { if (auto* a = (const PackedPosition*)coop_same_choose(saved, x)) { const float gx = a->world(0); if (!(fabsf(gx - 400) < 6)) ++odd; } ++n; } return 0; }, 0, 0, 0);
      const double t0 = clock_ms(); int k = 0; while (clock_ms() - t0 < 1000) { ++k; same::frame(encode({400.f + k % 5, -90, 12}), encode({900.f + k % 7, 100, 12})); if (k % 50 == 0) same::rest(); } stop = true; WaitForMultipleObjects(2, t, TRUE, 5000); CHECK(!odd && n > 10000, "never half of one place and half of another (%ld of %ld)", odd.load(), n.load()); }
    same::rest(); *global = encode(p1); CHECK(all(nearP2, p1) == every, "one picture again: the game's own"); same::detach(); far_detail::detach(); CHECK(all(nearP2, p1) == every && !insideHooks, "taken away again");
    { auto* dos = (IMAGE_DOS_HEADER*)img; dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x80; auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80); nt->Signature = IMAGE_NT_SIGNATURE; nt->OptionalHeader.SizeOfImage = 0xABD0000; // Who else asks: found in the code.
      auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION]; dir.VirtualAddress = 0x200000; struct E { uint32_t b, e, u; }; static E table[] = {{0x100000, 0x100040, 0}, {0x100040, 0x100080, 0}, {0x4E67F30, 0x4E67F60, 0}, {0x5000000, 0x5000010, 0}}; dir.Size = sizeof(table); memcpy(img + 0x200000, table, sizeof(table));
      put(0x100000, {0x8A,0x86,0xEE,0x42,0,0}); put(0x100040, {0xE8,0,0,0,0}); int rel = 0x4E726B0 - 0x100045; memcpy(img + 0x100041, &rel, 4);
      coop_study::CodeNotes notes; for (auto& q : coop_study::detailSought) notes.look_for(q); notes.start((uintptr_t)img); for (auto& p : coop_study::detailWanted) notes.first(p); std::vector<std::string> got; double worst = 0; for (int i = 0; i < 900 && notes; ++i) { const double t0 = clock_ms(); notes.go_on([&](const char* l) { got.push_back(l); }); worst = std::max(worst, clock_ms() - t0); }
      auto has = [&](const char* w) { for (auto& l : got) if (l.find(w) != std::string::npos) return true; return false; }; CHECK(has("code uses of 42EE: 1 in 1 functions, of 1: 100002") && has("code uses of 4E726B0: 1 in 1 functions, of 1: 100041") && has("code 4E67F30+0") && has("done"), "who goes by a level and who asks for one is found, %.1f ms at a time at most", worst); }
    printf(bad ? "FAILED %d\n" : "ALL OK\n", bad); fflush(stdout); _Exit(bad != 0); }
