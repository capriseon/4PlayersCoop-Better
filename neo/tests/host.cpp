// A stand-in for VODKA 0.9.0, in the order it does things.
#include <windows.h>
#include <cstdio>
#include <vector>
#include <string>
static int refs; static unsigned char keysN() { return 2; }
struct Pad { unsigned b; float f[6]; };
static long STDMETHODCALLTYPE none(void*) { return -1; } static unsigned STDMETHODCALLTYPE rel(void*) { return --refs; }
static unsigned STDMETHODCALLTYPE keyCount(void* r) { return ((int*)r)[2] == 0x10 ? 2 : 0; } static unsigned STDMETHODCALLTYPE keyState(void*, unsigned, void*) { return 0; }
static unsigned char STDMETHODCALLTYPE padState(void* r, Pad* o) { if (((int*)r)[2] != 0x40000) return 0; *o = {0x24, {0, 1, .5f, 0, 0, 0}}; return 1; }
extern "C" void* const READING[25] = {(void*)none, (void*)none, (void*)rel, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)keyCount, (void*)keyState, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)none, (void*)padState, (void*)none, (void*)none};
struct R { void* const* v; int kind; int pad; }; static R pads{READING, 0x40000, 0}, keys{READING, 0x10, 0};
static long STDMETHODCALLTYPE current(void*, unsigned kind, void*, void** out) { ++refs; *out = kind == 0x40000 ? &pads : &keys; return 0; }
extern "C" void* const INPUT_[22] = {(void*)none, (void*)none, (void*)none, (void*)none, (void*)current}; static struct { void* const* v; } input{INPUT_};
static long STDMETHODCALLTYPE create(void** out) { *out = &input; return 0; }
int main(int c, char** v) {
    char mnk[8] = ""; std::string dir = v[1];
    if (!LoadLibraryA((dir + "\\coop_neo.asi").c_str())) { printf("mod did not load %lu\n", GetLastError()); return 1; }
    GetEnvironmentVariableA("LARP_MNK", mnk, 8); printf("LARP_MNK=%s\n", mnk);
    Sleep(200);
    // The prepared copy: a DLL without entry and imports.
    FILE* f = fopen((dir + "\\game\\game_scarlett_master.exe").c_str(), "rb"); std::vector<unsigned char> b; fseek(f, 0, SEEK_END); b.resize(ftell(f)); rewind(f); fread(b.data(), 1, b.size(), f); fclose(f);
    auto* nt = (IMAGE_NT_HEADERS64*)(b.data() + ((IMAGE_DOS_HEADER*)b.data())->e_lfanew); unsigned entry = nt->OptionalHeader.AddressOfEntryPoint; auto imports = nt->OptionalHeader.DataDirectory[1];
    nt->FileHeader.Characteristics |= IMAGE_FILE_DLL; nt->OptionalHeader.AddressOfEntryPoint = 0; nt->OptionalHeader.DataDirectory[1] = {}; nt->OptionalHeader.DataDirectory[12] = {};
    f = fopen((dir + "\\larp-image.dll").c_str(), "wb"); fwrite(b.data(), 1, b.size(), f); fclose(f);
    auto* base = (unsigned char*)LoadLibraryExA((dir + "\\larp-image.dll").c_str(), nullptr, 0); if (!base) { printf("no image %lu\n", GetLastError()); return 1; }
    Sleep(50);
    // Bind.
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + imports.VirtualAddress); d->Name; ++d) { auto* n = (char*)base + d->Name; auto* slot = (void**)(base + d->FirstThunk); auto* look = (ULONG_PTR*)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)); DWORD o; for (int i = 0; look[i]; ++i) { void* p = !_stricmp(n, "gameinput.dll") ? (void*)create : (void*)GetProcAddress(LoadLibraryA(n), look[i] >> 63 ? (char*)(look[i] & 0xFFFF) : (char*)base + look[i] + 2); VirtualProtect(&slot[i], 8, PAGE_READWRITE, &o); slot[i] = p; } }
    // First-person view's hook.
    { DWORD o; VirtualProtect(base + 0xC6CB20, 5, PAGE_EXECUTE_READWRITE, &o); int rel = 0x1000; memcpy(base + 0xC6CB21, &rel, 4); }
    Sleep(400);
    printf("starting the title\n"); fflush(stdout);
    unsigned code = ((unsigned(*)(void*))(base + entry))(nullptr); printf("title says %u\n", code); fflush(stdout); return code;
}
