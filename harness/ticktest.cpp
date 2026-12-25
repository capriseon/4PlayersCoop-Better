#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "coop_turns.h"
std::uintptr_t image = 0; std::atomic<std::uint64_t> built{0}; void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
#include "coop_split_ticks.inl"
int main() { int bad = 0;
  static std::vector<std::uint32_t> mem(24u << 18); std::atomic<bool> go{true}; image = (std::uintptr_t)mem.data() - 0x1000;
  std::thread game([&] { std::uint32_t x = 1; while (go) { ++built; const auto f = (std::uint32_t)built.load(); mem[100] = f; mem[5000000] = f * 1 + 77777; mem[70000] = f & 1; mem[70001] = (f & 1) ^ 1; mem[90000] = f / 2; mem[90001] = f * 2; for (int i = 0; i < 40000; ++i) x = x * 1664525 + 1013904223, mem[200000 + i] = x; for (int i = 0; i < 3000; ++i) x = x * 1664525 + 1013904223, mem[300000 + i] = x >> 31; mem[400000] = GetTickCount(); Sleep(16); } });
  const double t0 = GetTickCount(); auto f = ticks::search((std::uintptr_t)mem.data(), {{0u, (std::uint32_t)(mem.size() * 4)}}, [] { return built.load(); }); printf("%zu found in %.0f ms\n", f.size(), GetTickCount() - t0);
  auto has = [&](std::uint32_t i, bool t) { for (auto& e : f) if (e.rva == i * 4 && e.turns == t) return true; return false; };
  auto check = [&](bool ok, const char* w) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); bad += !ok; };
  check(has(100, false) && has(5000000, false), "the counters"); check(has(70000, true) && has(70001, true), "what takes turns"); check(!has(90000, false) && !has(90001, false) && !has(400000, false), "not what counts otherwise"); check(f.size() <= 6, "and hardly anything by chance");
  go = false; game.join(); puts(bad ? "FAILED" : "ALL OK"); fflush(stdout); _Exit(bad); }
