#include <windows.h>
#include <cstdio>
struct I { unsigned size, version; void* base; unsigned long long bytes; const wchar_t* path; };
extern "C" __declspec(dllexport) int __cdecl victory_on_title_mapped(const I* i) { auto* c = (unsigned char*)i->base + 0xC6CB20; printf("core: started, %u %u %ls, call %02X%02X%02X%02X%02X\n", i->size, i->version, i->path, c[0], c[1], c[2], c[3], c[4]); fflush(stdout); return 0; }
