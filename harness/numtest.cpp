// The search for the frame's number in shader memory while the frames go on, and who puts it there.
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "coop_turns.h"
#include "coop_code_notes.h"
std::uintptr_t image = 0; std::atomic<std::uint64_t> built{0}; void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
#include "coop_split_ticks.inl"
static int bad = 0; static void check(bool ok, const char* w) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); bad += !ok; }
volatile std::uint32_t gameFrames = 70000, other = 5;
struct Block { std::uint32_t row[400]; };
__attribute__((noinline)) void fills(volatile Block* b) { b->row[1520 / 4] = gameFrames; b->row[3] = 1; }
__attribute__((noinline)) void fills_other(volatile Block* b) { b->row[1520 / 4] = other; b->row[3] = 1; }
int main() {
  static std::vector<std::uint32_t> mem(1u << 20); std::atomic<bool> go{true}; image = (std::uintptr_t)mem.data() - 0x1000;
  auto* heap = (std::uint8_t*)VirtualAlloc((void*)0x50000000, 96u << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); for (std::size_t i = 0; i < 96u << 20; i += 4) *(std::uint32_t*)(heap + i) = (std::uint32_t)(i * 2654435761u);
  std::thread game([&] { while (go) { ++built; const auto f = (std::uint32_t)built.load(); mem[100] = f + 40000; mem[200] = f + 90000; mem[300] = f + 90000; mem[400] = f + 900000;
    const std::size_t ring = (f % 16) * (4u << 20); *(std::uint32_t*)(heap + ring + 0x3000 + 1520) = f + 90000 - 2; *(std::uint32_t*)(heap + ring + 0x9000 + 40) = f + 90000 - 2; Sleep(8); } });
  while (!built) Sleep(1);
  std::vector<ticks::Found> counters{{400, false}, {800, false}, {1200, false}, {1600, false}};
  const auto memory = ticks::shader_memory(); std::size_t all = 0; bool in = false; for (auto& [a, s] : memory) all += s, in |= a == (std::uintptr_t)heap && s == 96u << 20; printf("%zu MB in %zu pieces\n", all >> 20, memory.size()); check(in, "the shaders' memory is found");
  const double t0 = GetTickCount(); const auto said = ticks::in_shaders((std::uintptr_t)mem.data(), counters, memory, [] { return built.load(); }); printf("%.0f ms\n%s\n", GetTickCount() - t0, said.c_str());
  check(said.find("at +1520: counter 320 or 4B0+0") != said.npos && said.find("at +40: counter 320") != said.npos, "the right one, at both places, and its twin"); check(said.find("counter 190") == said.npos && said.find("counter 640") == said.npos && said.find("+220") == said.npos, "and no other");
  go = false; game.join();
  const auto base = (std::uintptr_t)GetModuleHandleA(nullptr); static Block b; fills(&b); fills_other(&b);
  coop_study::CodeNotes n; n.counts((std::uint32_t)((std::uintptr_t)&gameFrames - base)); n.look_for({(std::uint32_t)((std::uintptr_t)&gameFrames - base), coop_study::Use::Reads, 2}); n.start(base);
  std::vector<std::string> lines; int calls = 0; double longest = 0; while (n && calls++ < 20000) { LARGE_INTEGER a, z, f; QueryPerformanceCounter(&a); n.go_on([&](const char* l) { lines.push_back(l); }); QueryPerformanceCounter(&z); QueryPerformanceFrequency(&f); longest = std::max(longest, (z.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart); }
  char want[64]; std::snprintf(want, sizeof(want), "code uses of 5F0: 1 in 1 functions, of"); bool found = false, code = false; char of[32]; std::snprintf(of, sizeof(of), "of %X-", (unsigned)((std::uintptr_t)&fills - base));
  for (auto& l : lines) { if (l.rfind("code uses of 5F0", 0) == 0) puts(l.c_str()); found |= l.find(want) != l.npos; code |= l.rfind("code ", 0) == 0 && l.find(of) != l.npos; }
  check(found, "one of two that put something there takes it from the counter"); check(code, "and its code is in the log"); printf("longest step %.1f ms of %d\n", longest, calls); const std::uint8_t takes[]{0x8B, 0x87, 0xF0, 5, 0, 0}, stack[]{0x89, 0x84, 0x24, 0xF0, 5, 0, 0}; check(!coop_study::puts_register(takes, 2) && coop_study::puts_register(stack, 3), "reading is not putting");
  puts(bad ? "FAILED" : "ALL OK"); fflush(stdout); _Exit(bad); }
