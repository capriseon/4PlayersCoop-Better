#include <cstdlib>
#include <set>
// Runs coop_split.cpp against a fake game image and a real D3D12 device.
#include "coop_split.h"
#include <shvi/shvi.h>
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>
using namespace coop_split;
#include "coop_dlss.h"
#include <map>
#include <string>
#include <functional>
using namespace coop_split;
static float gotLens[2]{};
struct Par { void** vt; std::map<std::string,unsigned long long> v; };
template<class T> static void pset(Par*p,const char*n,T x){ unsigned long long r=0; memcpy(&r,&x,sizeof x); p->v[n]=r; }
template<int N> static unsigned pget(const Par*p,const char*n,unsigned long long*o){ auto i=p->v.find(n); if(i==p->v.end()) return 0xBAD00000u; if(N==8) *o=i->second; else *(unsigned*)o=(unsigned)i->second; return 1; }
static std::function<void(int,float)> g_draw;

static int bad = 0;
#define CHECK(c, ...) do { bool ok_ = (c); if (!ok_) ++bad; printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); } while (0)
static std::vector<std::string> logs;
static void logfn(const char* m) { logs.push_back(m); printf("     log: %s\n", m); }

struct Pose { float a[3][4]; float x, y, z; short sx, sy; };
struct alignas(16) Cam { Pose pose; char l[16]; float fov; char e[0x5C]; };
struct alignas(16) V4 { float v[4]; };
struct alignas(16) T4 { V4 r, u, b, o; };
static char* img;
static int coreDirect, applied; static Cam lastApplied; static T4 lastT; static float lastTall, lastWide, lastFov; static float lastYawX;
static void* owner = (void*)0x1234;
using F0 = void (*)(); using F1 = void (*)(const Pose*, float, float, const V4*);
using F2 = void (*)(void*, const T4*, const V4*, const V4*, const V4*, const V4*); using F3 = void (*)(void*, const Cam*);
static F1 callPrepare; static F2 callFrustum; static F3 callApply;
static bool from(void* r, unsigned long long rva) { return (char*)r == img + rva + 5; }
static void corePrepare(const Pose* p, float fov, float, const V4*) {
    if (from(__builtin_return_address(0), 0xA81AE1)) ++coreDirect;
    lastFov = fov;
    T4 t{}; for (int i = 0; i < 3; ++i) { t.r.v[i] = 9; t.u.v[i] = 9; t.b.v[i] = 9; t.o.v[i] = 9; } (void)p;
    float tn = tanf(50 * 0.00610865233f); V4 tall{{tn,tn,tn,tn}}, wide{{tn*1.9f,0,0,0}}, n{};
    callFrustum(nullptr, &t, &wide, &tall, &n, &n);
}
static void coreFrustum(void*, const T4* t, const V4* h, const V4* v, const V4*, const V4* o) { lastT = *t; lastTall = v->v[0]; lastWide = h->v[0]; (void)o; }
static int how = 1; // How this game takes the shape: 1 from the camera, 2 from the viewport, 3 asks for it, 4 not at all, 5 shaders do not follow, 6 one function writes it down (the real one), 7 the same, but nothing drawn follows.
struct Port { char before[0x120]; float aspect; char after[0xA00]; } port; static float asked = 16.f / 9; static float coreAspect() { return asked; }
static float (*callAspect)(); static struct { float n, f, fov, aspect; } took;
// The real one's record: near, far, fov, aspect, then the last frame's, then the half views.
static float lastWas[4]; alignas(16) static unsigned char portRecord[0x730]; static int lastWrong; static float wroteFov, wroteAspect;
static void coreSetter(unsigned char* r, float fov, float aspect, float n, float f, unsigned char hasLast) { float l[4] = {n, f, fov, aspect}; memcpy(r + 0x6D0, l, 16); if (!hasLast) memcpy(r + 0x6E0, l, 16); float t[2]; t[1] = tanf(fov * .5f / 57.2957795f); t[0] = t[1] * aspect; memcpy(r + 0x6F0, t, 8);
    float was[2]; memcpy(was, r + 0x6E8, 8); if (hasLast && wroteFov > 0 && (fabsf(was[0] - wroteFov) > .02f || fabsf(was[1] - wroteAspect) > .001f)) ++lastWrong; wroteFov = fov; wroteAspect = aspect; }
static void coreApply(void* o, const Cam* c) { lastApplied = *c; ++applied; if (o != &port) return;
    if (how >= 5) { static bool had; float w[4] = {lastWas[0], lastWas[1], lastWas[2], lastWas[3]}; memcpy(portRecord + 0x6E0, w, 16); ((void (*)(unsigned char*, float, float, float, float, unsigned char))(img + 0x51D15D0))(portRecord, c->fov, 16.f / 9, 0.15f, 8000, had); had = true; lastWas[0] = 0.15f; lastWas[1] = 8000; lastWas[2] = c->fov; lastWas[3] = 16.f / 9; memcpy(&took, portRecord + 0x6D0, 16); return; }
    float a = 16.f / 9; if (how == 1) memcpy(&a, c->e + 0x1C, 4); if (how == 2) a = ((Port*)o)->aspect; if (how == 3) a = callAspect();
    took = {0.15f, 8000, c->fov, a}; char* rec = img + 0xA94BBB0 + 7 * 0x730; float at[3] = {c->pose.x + 32 * c->pose.sx, c->pose.y + 32 * c->pose.sy, c->pose.z}; memcpy(rec + 0xF0, at, 12); memcpy(rec + 0x6D0, &took, 16); float t[2]; t[1] = tanf(c->fov * .5f / 57.2957795f); t[0] = t[1] * a; memcpy(rec + 0x6F0, t, 8); }
static int movies[3]; static double gotDt; static void coreMovie(char* m, double dt) { ++movies[m[0]]; gotDt = dt; }
static void coreBuild() {
    Cam c{}; c.pose.a[0][0] = 1; c.pose.a[1][1] = 1; c.pose.a[2][2] = 1; c.pose.x = 5; c.fov = 50; V4 f{}; { float a = 16.f / 9; memcpy(c.e + 0x1C, &a, 4); }
    callPrepare(&c.pose, 50, 1.0f, &f);
    callApply(owner, &c);
}
static void put(unsigned long long rva, std::initializer_list<int> b) { for (int x : b) img[rva++] = (char)x; }
static void jump(unsigned long long rva, unsigned long long relay, void* to) {
    put(relay, {0xFF, 0x25, 0, 0, 0, 0}); memcpy(img + relay + 6, &to, 8);
    img[rva] = (char)0xE9; int rel = (int)(relay - (rva + 5)); memcpy(img + rva + 1, &rel, 4);
}
// The game's own idea of where the camera is, taken once per update. Hair reads it.
static void (*callPublish)(const Cam*); static float kept[2]; static Pose lastPublished; static int publishes;
static void corePublish(const Cam* c) { ++publishes; lastPublished = c->pose; memcpy(img + 0xA951460, &c->pose.x, 16); float w[3] = {c->pose.x + 32 * c->pose.sx, c->pose.y + 32 * c->pose.sy, c->pose.z}; memcpy(img + 0xA9514A0, w, 12); float head = atan2f(-c->pose.a[1][0], c->pose.a[1][1]); memcpy(img + 0xA951450, &head, 4); }
static void make_image() {
    img = (char*)VirtualAlloc(nullptr, 0xABD0000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    jump(0xA81940, 0x1000, (void*)&coreBuild); jump(0x11C68F0, 0x1020, (void*)&corePrepare);
    jump(0x11C6CA0, 0x1040, (void*)&coreFrustum); jump(0x874E80, 0x1060, (void*)&coreApply);
    put(0xA81AE1 - 4, {0x48,0x83,0xEC,0x28, 0xE8,0x0A,0x4E,0x74,0x00, 0x48,0x83,0xC4,0x28,0xC3});
    put(0x4A24896 - 4, {0x48,0x83,0xEC,0x28, 0xE8,0xE5,0x05,0xE5,0xFB, 0x48,0x83,0xC4,0x28,0xC3});
    put(0x11C6C34 - 24, {0x48,0x83,0xEC,0x38, 0x48,0x8B,0x44,0x24,0x60, 0x48,0x89,0x44,0x24,0x20, 0x48,0x8B,0x44,0x24,0x68, 0x48,0x89,0x44,0x24,0x28, 0xE8,0x67,0,0,0, 0x48,0x83,0xC4,0x38,0xC3});
    put(0xAE6EC0, {0x48,0x83,0xEC,0x28,0xC5,0xFA,0x59,0x05,0,0,0,0,0x48,0x83,0xC4,0x28,0xC3});
    jump(0xF51CB0, 0x1080, (void*)&corePublish); put(0xC6CB20 - 4, {0x48,0x83,0xEC,0x28, 0xE8,0x8B,0x51,0x2E,0x00, 0x48,0x83,0xC4,0x28,0xC3}); callPublish = (void (*)(const Cam*))(img + 0xC6CB20 - 4);
    { auto* dos = (IMAGE_DOS_HEADER*)img; dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x80; auto* nt = (IMAGE_NT_HEADERS64*)(img + 0x80); nt->Signature = IMAGE_NT_SIGNATURE; nt->FileHeader.NumberOfSections = 2; nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64); auto* sec = IMAGE_FIRST_SECTION(nt); sec[0].VirtualAddress = 0x1000; sec[0].Misc.VirtualSize = 0x1000; sec[0].Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ; sec[1].VirtualAddress = 0xA000000; sec[1].Misc.VirtualSize = 0x960000; sec[1].Characteristics = IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE; }
    if (getenv("LENS")) how = atoi(getenv("LENS")); port.aspect = 16.f / 9; owner = &port;
    memcpy(img + 0xA94D9F0, &owner, 8);
    if (how >= 5) { put(0x51D15D0, {0x56, 0x48, 0x83, 0xEC, 0x30, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x30, 0x5E, 0xFF, 0x25, 0, 0, 0, 0}); void* to = (void*)&coreSetter; memcpy(img + 0x51D15D0 + 22, &to, 8); for (int at : {0x875B64, 0x87558D}) { put(at, {0xE8}); int rel = 0x51D15D0 - (at + 5); memcpy(img + at + 1, &rel, 4); } }
    put(0x73C0D0, {0x48, 0x83, 0xEC, 0x28, 0x48, 0xB8}); { void* to = (void*)&coreAspect; memcpy(img + 0x73C0D6, &to, 8); } put(0x73C0DE, {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0xC3}); callAspect = (float (*)())(img + 0x73C0D0);
    put(0x590C90, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xB8}); { void* to = (void*)&coreMovie; memcpy(img + 0x590C99, &to, 8); } put(0x590CA1, {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x30, 0x5B, 0x5F, 0x5E, 0xC3});
    callPrepare = (F1)(img + 0xA81AE1 - 4); callApply = (F3)(img + 0x4A24896 - 4); callFrustum = (F2)(img + 0x11C6C34 - 24);
}
static shvi_present_fn cb; 
static int reg(shvi_present_fn f, void*) { cb = f; return 0; }
static int unreg(shvi_present_fn, void*) { cb = nullptr; return 0; }

static ID3D12Resource* backs[2]; static int backIndex;
static HRESULT STDMETHODCALLTYPE getBuffer(void*, UINT i, REFIID iid, void** out) { return backs[i]->QueryInterface(iid, out); }
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    shvi_api api{}; api.size = sizeof(api); api.present_register = reg; api.present_unregister = unreg;
    std::string why;
    CHECK(!Start(&api, logfn, why) && !cb, "refuses without the game: %s", why.c_str());
    make_image();
    ((F0)(img + 0xA81940))();
    CHECK(applied == 1 && lastApplied.pose.x == 5, "fake engine works before hooking");
    img[0x4A24896 + 1] ^= 1; CHECK(!Start(&api, logfn, why), "refuses a different build: %s", why.c_str()); img[0x4A24896 + 1] ^= 1;
    char keep = img[0x874E80]; img[0x874E80] = 0x41; CHECK(!Start(&api, logfn, why), "refuses without the camera bridge: %s", why.c_str()); img[0x874E80] = keep;
    CHECK(Start(&api, logfn, why) && cb, "starts %s", why.c_str());
    FrameInput in; in.p2 = View::from_angles({-1234.5f, 777.25f, 33}, 1.0f, -0.2f, 60, 1.777f);
    in.decoy = View::from_angles({0, 0, 50}, 2.0f, 0.9f, 60, 1.777f); Publish(in);
    coreDirect = 0; ((F0)(img + 0xA81940))();
    CHECK(lastApplied.pose.x == 5 && lastApplied.fov == 50, "starting frames are the game's own");
    Stop(); coreDirect = 0; ((F0)(img + 0xA81940))(); CHECK(coreDirect == 1 && lastApplied.pose.x == 5 && lastApplied.fov == 50, "stopped: the bridge sees the engine's own calls");
    CHECK(Start(&api, logfn, why), "starts once more");

    HMODULE d3d = LoadLibraryA("d3d12.dll"); auto mk = (PFN_D3D12_CREATE_DEVICE)(void*)GetProcAddress(d3d, "D3D12CreateDevice");
    ID3D12Device* dev = nullptr; HRESULT hr = mk(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev));
    if (FAILED(hr)) { printf("NO DEVICE %08lx\n", hr); return 2; }
    D3D12_COMMAND_QUEUE_DESC qd{}; ID3D12CommandQueue* q; dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
    const DXGI_FORMAT fmt = getenv("FMT") ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    UINT W = 640, H = 360; 
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2; ID3D12DescriptorHeap* rh; dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rh));
    UINT step = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    ID3D12Resource* rb = nullptr; UINT pitch = 0;
    auto makeBacks = [&] {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = W; d.Height = H; d.DepthOrArraySize = d.MipLevels = 1; d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        for (int i = 0; i < 2; ++i) { if (backs[i]) { ULONG n = backs[i]->Release(); CHECK(n == 0, "no reference to the old back buffer is kept (%lu)", n); } dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr, IID_PPV_ARGS(&backs[i])); auto h = rh->GetCPUDescriptorHandleForHeapStart(); h.ptr += i * step; dev->CreateRenderTargetView(backs[i], nullptr, h); }
        pitch = (W * 4 + 255) & ~255u; if (rb) rb->Release(); hp.Type = D3D12_HEAP_TYPE_READBACK; D3D12_RESOURCE_DESC b{}; b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; b.Width = pitch * H; b.Height = b.DepthOrArraySize = b.MipLevels = 1; b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&rb)); };
    makeBacks();
    ID3D12CommandAllocator* al[6]; UINT64 busy[6]{}; for (auto& a : al) dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
    ID3D12GraphicsCommandList* cl; dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al[0], nullptr, IID_PPV_ARGS(&cl)); cl->Close();
    ID3D12Fence* fe; dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fe)); UINT64 fv = 0; 
    void* vt[64]{}; vt[9] = (void*)&getBuffer; void* chainObj[1] = {vt};
    struct Pic { int who; float t; int n; }; std::deque<Pic> pipe; int tick = 0; size_t latency = 2; std::vector<unsigned> shot; float similar = 0;
    auto px = [&](float x, float y) { unsigned v = shot[(int)(y * H) * (pitch / 4) + (int)(x * W)]; if (fmt == DXGI_FORMAT_R10G10B10A2_UNORM) return RGB((v & 1023) >> 2, ((v >> 10) & 1023) >> 2, ((v >> 20) & 1023) >> 2); return (COLORREF)(v & 0xFFFFFF); };
    std::function<void(int,int)> onBuilt, onDraw; std::map<int, float> squeezeOf; bool stripes = false; static char movie[3][0x200]; static unsigned long long names[3] = {0x944FA9D9, 0x3D88F3F5, 0x12345678}; for (int i = 0; i < 3; ++i) { movie[i][0] = (char)i; void* at = &names[i]; memcpy(movie[i] + 0xB0, &at, 8); }
    auto frame = [&](bool dropPresent = false) { Publish(in); for (auto& m : movie) ((void (*)(void*, double))(img + 0x590C90))(m, 0.25);
        ((F0)(img + 0xA81940))(); ++tick;
        float wx = lastApplied.pose.x + 32 * lastApplied.pose.sx; int who = fabsf(wx - 5) < .01f ? 0 : fabsf(wx - in.p2.position.x) < .02f ? 1 : 2;
        pipe.push_back({who, tick * 0.01f, tick}); if (onBuilt) onBuilt(who, tick); if (pipe.size() <= latency) return; Pic p = pipe.front(); pipe.pop_front(); if (onDraw) onDraw(p.who, p.n); if (dropPresent) return;
        int s = tick % 6; while (fe->GetCompletedValue() < busy[s]) Sleep(0);
        al[s]->Reset(); cl->Reset(al[s], nullptr); auto h = rh->GetCPUDescriptorHandleForHeapStart(); h.ptr += backIndex * step;
        // Left third dark, centre in the player's colour, minimap corner white, moving bar.
        float base[3][4] = {{.1f, .7f, .2f, 1}, {.8f, .2f, .1f, 1}, {.1f, .1f, .9f, 1}}; float* c = base[p.who];
        float c2[4] = {c[0], c[1], c[2], 1}; if (similar > 0 && p.who == 1) for (int i = 0; i < 3; ++i) c2[i] = base[0][i] * similar + c[i] * (1 - similar);
        cl->ClearRenderTargetView(h, c2, 0, nullptr); float white[4] = {1, 1, 1, 1}, dark[4] = {.05f, .05f, .05f, 1};
        D3D12_RECT map{0, (LONG)(H * .8f), (LONG)(W * .15f), (LONG)H}, bar{(LONG)(W * fmodf(p.t, 1)), 0, (LONG)(W * fmodf(p.t, 1)) + 12, (LONG)(H / 3)}; cl->ClearRenderTargetView(h, dark, 1, &bar); cl->ClearRenderTargetView(h, white, 1, &map);
        if (stripes) { const float k = squeezeOf.count(p.n) ? squeezeOf[p.n] : 1; for (int i = 0; i < 40; ++i) { const float v0 = .5f + (i - 20) * .025f, v1 = v0 + .025f; const LONG y0 = (LONG)lroundf((.5f + (v0 - .5f) * k) * H), y1 = (LONG)lroundf((.5f + (v1 - .5f) * k) * H); if (y1 <= 0 || y0 >= (LONG)H) continue; D3D12_RECT at{0, std::max<LONG>(y0, 0), (LONG)W, std::min<LONG>(y1, H)}; const float lit = .1f + (i * 7 % 10) * .06f; float col[4] = {p.who == 1 ? lit : .1f, p.who == 0 ? lit : .1f, .1f, 1}; cl->ClearRenderTargetView(h, col, 1, &at); }
            if (p.who == 0) { D3D12_RECT dot{(LONG)W / 2 - 4, (LONG)H / 2 - 1, (LONG)W / 2 + 4, (LONG)H / 2 + 1}; cl->ClearRenderTargetView(h, white, 1, &dot); } }
        cl->OMSetRenderTargets(1, &h, FALSE, nullptr);
        shvi_present_info pi{sizeof(pi), W, H, (uint32_t)fmt, chainObj, dev, q, cl, (uint32_t)backIndex}; if (cb) cb(&pi, nullptr);
        D3D12_RESOURCE_BARRIER b{}; b.Transition = {backs[backIndex], ~0u, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE}; cl->ResourceBarrier(1, &b);
        D3D12_TEXTURE_COPY_LOCATION to{}, fr{}; to.pResource = rb; to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint.Footprint = {fmt, W, H, 1, pitch}; fr.pResource = backs[backIndex]; cl->CopyTextureRegion(&to, 0, 0, 0, &fr, nullptr);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter); cl->ResourceBarrier(1, &b);
        HRESULT c1 = cl->Close(); if (FAILED(c1)) { CHECK(false, "close %08lx", c1); } ID3D12CommandList* l[] = {cl}; q->ExecuteCommandLists(1, l); q->Signal(fe, ++fv); busy[s] = fv;
        while (fe->GetCompletedValue() < fv) Sleep(0);
        void* m; rb->Map(0, nullptr, &m); shot.resize(pitch / 4 * H); memcpy(shot.data(), m, pitch * H); rb->Unmap(0, nullptr); backIndex ^= 1; };
    auto green = [&](COLORREF c) { return GetGValue(c) > 140 && GetRValue(c) < 80; }; auto red = [&](COLORREF c) { return GetRValue(c) > 160 && GetGValue(c) < 90; }; auto blue = [&](COLORREF c) { return GetBValue(c) > 180; };
    bool sawOther = false; int n = 0;
    for (; n < 80 && Current() != Status::Live; ++n) { frame(); if (shot.size() && Current() != Status::Live) sawOther |= !green(px(.5f, .9f)); }
    CHECK(Current() == Status::Live && n < 60, "live after %d frames", n); CHECK(!sawOther, "only P1's picture shows while starting");

    frame(); frame();
    HMODULE ngx = LoadLibraryA("_nvngx.dll"); CHECK(ngx != nullptr, "stand-in DLSS loaded");
    auto evaluate = (unsigned (*)(void*, const void*, const void*, const void*))(void*)GetProcAddress(ngx, "NVSDK_NGX_D3D12_EvaluateFeature");
    auto create = (unsigned (*)(void*, int, void*, void**))(void*)GetProcAddress(ngx, "NVSDK_NGX_D3D12_CreateFeature");
    auto release = (unsigned (*)(void*))(void*)GetProcAddress(ngx, "NVSDK_NGX_D3D12_ReleaseFeature");
    auto made = (int (*)())(void*)GetProcAddress(ngx, "Made"); auto live = (int (*)())(void*)GetProcAddress(ngx, "Live");
    void* first = nullptr; create(nullptr, 1, nullptr, &first);
    const int RW = 160, RH = 90;
    using coop_dlss::Camera; using coop_dlss::Eye;
    std::map<int, Camera> cams; std::map<int, int> whos; int order = 0, prevDrawn = 0; std::map<int, int> drawIndex;
    auto camOf = [&](const View& v) { Camera c{}; const Point3 r[4]{v.right, v.up, {-v.forward.x, -v.forward.y, -v.forward.z}, v.position}; for (int i = 0; i < 4; ++i) { c.rows[i][0] = r[i].x; c.rows[i][1] = r[i].y; c.rows[i][2] = r[i].z; } c.nearPlane = 0.15f; c.farPlane = 8000; c.fovDegrees = v.fov; c.aspect = 16.f / 9; return c; };
    View p1 = View::from_angles({-1240, 760, 34}, 0.9f, -0.25f, 50, 16.f / 9);
    // Resources the size the upscaler reads, bigger than the part in use.
    const UINT TW = 192, TH = 108; ID3D12Resource *dep, *mot, *upD, *upM, *rbM, *pic; D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = TW; d.Height = TH; d.DepthOrArraySize = d.MipLevels = 1; d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_R32_TYPELESS; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&dep)); d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&mot)); dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&pic));
    auto buffer = [&](D3D12_HEAP_TYPE t, UINT64 n, ID3D12Resource** r) { hp.Type = t; D3D12_RESOURCE_DESC b{}; b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; b.Width = n; b.Height = b.DepthOrArraySize = b.MipLevels = 1; b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &b, t == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(r)); };
    const UINT PD = (TW * 4 + 255) & ~255u, PM = (TW * 8 + 255) & ~255u; buffer(D3D12_HEAP_TYPE_UPLOAD, PD * TH, &upD); buffer(D3D12_HEAP_TYPE_UPLOAD, PM * TH, &upM); buffer(D3D12_HEAP_TYPE_READBACK, PM * TH, &rbM);
    ID3D12CommandAllocator* ea; dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&ea)); ID3D12GraphicsCommandList* el; dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, ea, nullptr, IID_PPV_ARGS(&el)); el->Close();
    auto half = [](float f) -> unsigned short { unsigned u; memcpy(&u, &f, 4); int e = ((u >> 23) & 255) - 112; unsigned m = (u >> 13) & 1023, sg = (u >> 16) & 0x8000; if (e <= 0) return sg; if (e > 30) return sg | 0x7BFF; if (u & 0x1000) { ++m; if (m == 1024) { m = 0; ++e; } } return sg | (e << 10) | m; };
    auto unhalf = [](unsigned short h) { int e = (h >> 10) & 31; float m = (h & 1023) / 1024.f; float v = e ? ldexpf(1 + m, e - 15) : ldexpf(m, -14); return h & 0x8000 ? -v : v; };
    struct P2 { double x, y; bool ok; };
    auto project = [&](const Camera& c, const double* w) { Eye e = *Eye::from(c); double q[3]; const double* ax[3] = {e.right, e.up, e.back}; for (int i = 0; i < 3; ++i) q[i] = (w[0] - e.at[0]) * ax[i][0] + (w[1] - e.at[1]) * ax[i][1] + (w[2] - e.at[2]) * ax[i][2]; if (q[2] > -0.05) return P2{0, 0, false}; return P2{(q[0] * e.sx / -q[2] * .5 + .5) * RW, (.5 - q[1] * e.sy / -q[2] * .5) * RH, true}; };
    // Ground at z=30, and a wall-like box that slides: hit by rays near its middle.
    double slide[3] = {0.0, 0.0, 0.0}; double base[2] = {0, 0}; int from0 = 0;
    auto world = [&](const Camera& c, int px, int py, int t, double* w, bool& moving, double& dist) { Eye e = *Eye::from(c); double v[3] = {(((px + .5) / RW) * 2 - 1) / e.sx, (1 - ((py + .5) / RH) * 2) / e.sy, -1}, r[3]; for (int i = 0; i < 3; ++i) r[i] = v[0] * e.right[i] + v[1] * e.up[i] + v[2] * e.back[i];
        moving = false; dist = 1e9; if (r[2] < -1e-4) dist = (30 - e.at[2]) / r[2]; dist = std::min(dist, 7000.0);
        double c0[3] = {-1243 + base[0] + slide[0] * (t - from0), 768 + base[1] + slide[1] * (t - from0), 31.2}; // Billboard box: plane facing the camera's back axis, 1.2 m wide.
        double den = r[0] * e.back[0] + r[1] * e.back[1] + r[2] * e.back[2]; double k = ((c0[0] - e.at[0]) * e.back[0] + (c0[1] - e.at[1]) * e.back[1] + (c0[2] - e.at[2]) * e.back[2]) / den; if (k > 0 && k < dist) { double h[3]; for (int i = 0; i < 3; ++i) h[i] = e.at[i] + r[i] * k; if (fabs(h[2] - c0[2]) < 1.2 && hypot(h[0] - c0[0], h[1] - c0[1]) < 1.2) { dist = k; moving = true; } }
        for (int i = 0; i < 3; ++i) w[i] = e.at[i] + r[i] * dist; };
    Par par; void* pv[17]; for (auto& x : pv) x = nullptr; pv[0] = pv[1] = (void*)&pset<void*>; pv[8] = (void*)&pget<8>; pv[3] = (void*)&pset<int>; pv[4] = (void*)&pset<unsigned>; pv[6] = (void*)&pset<float>; pv[9] = (void*)&pget<8>; pv[11] = pv[12] = pv[14] = (void*)&pget<4>; par.vt = pv;
    pset<unsigned>(&par, "Width", TW); pset<unsigned>(&par, "OutWidth", 640); pset<int>(&par, "DLSS.Feature.Create.Flags", 0x4b);
    static ID3D12Resource* gotMotion; static const void* gotHandle; static int gotReset; static float gotMs; static int calls, warps;
    ((void (*)(void*))(void*)GetProcAddress(ngx, "SetEval"))((void*)+[](void*, const void* h, const void* p) { auto* q = (const Par*)p; if (q->v.count("Latewarp.FrameID")) { ++warps; return; } ++calls; gotHandle = h; gotMotion = (ID3D12Resource*)q->v.at("MotionVectors"); gotReset = (int)q->v.at("Reset"); unsigned m = (unsigned)q->v.at("FrameTimeDeltaInMsec"); memcpy(&gotMs, &m, 4); if (q->v.count("ViewToClipMatrix")) { auto* l = (const float*)q->v.at("ViewToClipMatrix"); if (l) gotLens[0] = l[0], gotLens[1] = l[5]; } });
    bool cutMode = false; double worstStatic = 0, worstMoving = 0, sumMoving = 0, naive = 0; long nStatic = 0, nMoving = 0, over = 0; int resets = 0, evals = 0, wrongHandle = 0, unchanged = 0; bool measure = false; std::map<const void*, int> who2; std::map<int,std::vector<int>> seen;
    const float SX = -1.0f * RW, SY = 1.0f * RH; // Fractions of the picture, one axis flipped, as an engine might.
    static bool frozen = false; static float trueX, trueY; static int lensOff = 0;
    onBuilt = [&](int who, int n) { cams[n] = who == 1 ? camOf(in.p2) : camOf(p1); whos[n] = who; if (who < 2 && how != 7) cams[n].fovDegrees = took.fov, cams[n].aspect = took.aspect, squeezeOf[n] = took.aspect / (16.f / 9); if (how == 7) squeezeOf[n] = 1; };
    onDraw = [&](int who, int n) {
        if (!cams.count(n)) return; const Camera& now = cams[n]; int index = 3; memcpy(img + 0xA210D14, &index, 4); static Camera stuck; if (!frozen) stuck = now; const Camera shown = stuck;
        static float wtv[4][4], vtc[4][4]; for (int r = 0; r < 3; ++r) { for (int c = 0; c < 2; ++c) wtv[r][c] = now.rows[c][r]; wtv[r][2] = -now.rows[2][r]; } for (int c = 0; c < 3; ++c) { double d = 0; for (int r = 0; r < 3; ++r) d -= (double)now.rows[3][r] * wtv[r][c]; wtv[3][c] = (float)d; } wtv[3][3] = 1; { Eye e0 = *Eye::from(now); vtc[0][0] = how == 5 ? (float)e0.sy * 9 / 16 : (float)e0.sx; vtc[1][1] = how == 8 ? (float)e0.sx * 16 / 9 : (float)e0.sy; trueX = (float)e0.sx; trueY = (float)e0.sy; } pset<void*>(&par, "WorldToViewMatrix", wtv); pset<void*>(&par, "ViewToClipMatrix", vtc); int none = 5; memcpy(img + 0xA210D10, &none, 4); if (cams.count(n + 1)) { char* ahead = img + 0xA94BBB0 + none * 0x730; memcpy(ahead + 0xC0, cams[n + 1].rows, 64); memcpy(ahead + 0x6D0, &cams[n + 1].nearPlane, 16); } char* rec = img + 0xA94BBB0 + index * 0x730; memcpy(rec + 0xC0, shown.rows, 64); memcpy(rec + 0x6D0, &shown.nearPlane, 16);
        while (fe->GetCompletedValue() < fv) Sleep(0); ea->Reset(); el->Reset(ea, nullptr);
        float* D; unsigned short* M; upD->Map(0, nullptr, (void**)&D); upM->Map(0, nullptr, (void**)&M); memset(D, 0, PD * TH); memset(M, 0, PM * TH); Eye e = *Eye::from(now); const bool havePrev = cams.count(prevDrawn);
        for (int y = 0; y < RH; ++y) for (int x = 0; x < RW; ++x) { double w[3], dist; bool mv; world(now, x, y, n, w, mv, dist); D[y * PD / 4 + x] = (float)(e.b / dist - e.a); if (!havePrev) continue; double was[3] = {w[0], w[1], w[2]}; if (mv) for (int i = 0; i < 3; ++i) was[i] -= slide[i] * (n - prevDrawn); Camera from = cutMode ? now : cams[prevDrawn]; auto q = project(from, was); double mx = q.ok ? q.x - (x + .5) : 0, my = q.ok ? q.y - (y + .5) : 0; M[y * PM / 2 + x * 4] = half((float)(mx / SX)); M[y * PM / 2 + x * 4 + 1] = half((float)(my / SY)); }
        upD->Unmap(0, nullptr); upM->Unmap(0, nullptr);
        auto put = [&](ID3D12Resource* to, ID3D12Resource* fr, DXGI_FORMAT f, UINT p) { D3D12_TEXTURE_COPY_LOCATION a{}, b{}; a.pResource = to; a.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; b.pResource = fr; b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; b.PlacedFootprint.Footprint = {f, TW, TH, 1, p}; el->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); };
        put(dep, upD, DXGI_FORMAT_R32_TYPELESS, PD); put(mot, upM, DXGI_FORMAT_R16G16B16A16_FLOAT, PM);
        D3D12_RESOURCE_BARRIER b[2]{}; b[0].Transition = {dep, ~0u, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE}; b[1].Transition = {mot, ~0u, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE}; el->ResourceBarrier(2, b);
        pset<void*>(&par, "Color", pic); pset<void*>(&par, "Output", pic); pset<void*>(&par, "Depth", dep); pset<void*>(&par, "MotionVectors", mot); pset<int>(&par, "Reset", cutMode); pset<float>(&par, "MV.Scale.X", SX); pset<float>(&par, "MV.Scale.Y", SY); pset<float>(&par, "Jitter.Offset.X", (n & 1) * .5f); pset<float>(&par, "FrameTimeDeltaInMsec", 16); pset<unsigned>(&par, "DLSS.Render.Subrect.Dimensions.Width", RW); pset<unsigned>(&par, "DLSS.Render.Subrect.Dimensions.Height", RH);
        int before = calls; evaluate(el, first, &par, nullptr); if (calls != before + 1) CHECK(false, "one DLSS call per frame"); if (gotLens[1] > 0 && squeezeOf[n] > 1.03f && (fabsf(gotLens[0] / trueX - 1) > .002f || fabsf(gotLens[1] / trueY - 1) > .002f)) { if (++lensOff < 6 || (n > 100 && lensOff < 12)) printf("     n %d who %d got %.4f %.4f true %.4f %.4f\n", n, who, gotLens[0], gotLens[1], trueX, trueY); }
        ++evals; resets += gotReset; wrongHandle += (gotHandle == first) != (who == 0); unchanged += gotMotion == mot; if ((void*)par.v.at("MotionVectors") != mot) CHECK(false, "the parameter map is put back");
        const bool rewrote = gotMotion != mot; if (rewrote) { D3D12_RESOURCE_BARRIER c{}; c.Transition = {gotMotion, ~0u, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE}; el->ResourceBarrier(1, &c); D3D12_TEXTURE_COPY_LOCATION a{}, s{}; a.pResource = rbM; a.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; a.PlacedFootprint.Footprint = {DXGI_FORMAT_R16G16_FLOAT, TW, TH, 1, PM}; s.pResource = gotMotion; el->CopyTextureRegion(&a, 0, 0, 0, &s, nullptr); std::swap(c.Transition.StateBefore, c.Transition.StateAfter); el->ResourceBarrier(1, &c); }
        for (auto& t : b) std::swap(t.Transition.StateBefore, t.Transition.StateAfter); el->ResourceBarrier(2, b);
        HRESULT hc = el->Close(); if (FAILED(hc)) CHECK(false, "the DLSS list closes %08lx", hc); ID3D12CommandList* l[] = {el}; q->ExecuteCommandLists(1, l); q->Signal(fe, ++fv); while (fe->GetCompletedValue() < fv) Sleep(0);
        int own = 0; for (int k = n - 1; k > n - 8; --k) if (whos.count(k) && whos[k] == who) { own = k; break; }
        if (measure && rewrote && own && !gotReset) { unsigned short* G; rbM->Map(0, nullptr, (void**)&G); for (int y = 0; y < RH; ++y) for (int x = 0; x < RW; ++x) { double w[3], dist; bool mv; world(now, x, y, n, w, mv, dist); double was[3] = {w[0], w[1], w[2]}; if (mv) for (int i = 0; i < 3; ++i) was[i] -= slide[i] * (n - own); auto want = project(cams[own], was); if (!want.ok || !project(cams[prevDrawn], was).ok) continue; if (fabs(want.x - x) > RW || fabs(want.y - y) > RH) continue; double gx = unhalf(G[y * PM / 2 + x * 2]) * SX + x + .5, gy = unhalf(G[y * PM / 2 + x * 2 + 1]) * SY + y + .5; double err = hypot(gx - want.x, gy - want.y); if (mv) { worstMoving = std::max(worstMoving, err); sumMoving += err; ++nMoving; auto no = project(cams[own], w); naive += hypot(no.x - want.x, no.y - want.y); } else { worstStatic = std::max(worstStatic, err); ++nStatic; if (err > .5) ++over; } } rbM->Unmap(0, nullptr); }
        prevDrawn = n; };
    float ang = 1.0f; auto go = [&](int n) { for (int i = 0; i < n; ++i) { ang += .004f; p1.position.x += .02f; p1 = View::from_angles(p1.position, .9f + .003f * tick, -.25f, 50, 16.f / 9); View v = View::from_angles({-1236.f + .015f * tick, 762, 33}, ang + .3f, -0.2f, 55, 16.f / 9); in.p2 = v; frame(); } };
    // splittest tells eyes apart by P2's old place.
    if (how == 5 || how == 8) { void* second = nullptr; create(nullptr, 13, nullptr, &second); pset<int>(&par, "DLSS.Denoise.Mode", 1); pset<void*>(&par, "GBuffer.SpecularMvec", pic); first = second; }
    in.layout = Layout::Stacked; in.minimap = false; Sharpen(true); go(10); measure = true; go(20); CHECK(nStatic > 10000 && worstStatic < .6, "usual lens: still things %.2f px off", worstStatic);
    auto rows = [&](const char* what) { int wrong = 0, seen = 0; for (int player = 0; player < 2; ++player) for (int i = 10; i < 30; ++i) { const float v = .5f + (i - 20) * .025f + .0125f, y = player * .5f + (v - .25f); const float lit = .1f + (i * 7 % 10) * .06f; const COLORREF c = px(.8f, y); const int got = player ? GetRValue(c) : GetGValue(c); ++seen; if (abs(got - (int)(lit * 255)) > 9) ++wrong; } CHECK(!wrong, "%s: every line of the world is where it belongs (%d of %d wrong)", what, wrong, seen); };
    // Two DLSS runs a frame would be a menu's.
    stripes = true; measure = false; Sleep(750); go(8); rows("usual lens"); CHECK(squeezeOf[tick] == 1.0f, "not asked for: the usual one");
    if (how == 5 || how == 8) { frozen = true; go(30); } // Only Ray Reconstruction's own camera is any good then.
    OwnLens(true); go(3); worstStatic = 0; nStatic = 0; measure = true; go(8); const float k = squeezeOf[tick];
    if (how <= 3 || how == 5 || how == 6 || how == 8) {
        CHECK(HasOwnLens() && fabsf(k - 2) < .01f && fabsf(squeezeOf[tick - 1] - 2) < .01f, "both halves are squeezed (%.2f)", k); rows("squeezed");
        go(40); CHECK(HasOwnLens(), "and stay so"); CHECK(worstStatic < .8 && nStatic > 20000, "motion right, also across the change: %.2f px off (%ld)", worstStatic, nStatic); rows("squeezed for longer"); if (how == 5 || how == 8) { lensOff = 0; go(10); CHECK(!lensOff && gotLens[1] > 0, "Ray Reconstruction gets the lens the picture was drawn with (%d wrong)", lensOff); CHECK((void*)par.v.at("ViewToClipMatrix") != nullptr, "and the map is put back"); }
        if (how == 6) CHECK(!lastWrong, "the last frame's lens is the one it had (%d wrong)", lastWrong);
        CHECK(port.aspect == 16.f / 9, "the viewport's own shape is put back"); CHECK(fabsf(took.fov - coop_lens::narrower(tick & 1 ? 55 : 50, 2)) < .1f || fabsf(took.fov - coop_lens::narrower(tick & 1 ? 50 : 55, 2)) < .1f, "the angle fits (%.2f)", took.fov);
        { auto over = [&](float y) { return GetRValue(px(.5f, y)) > 200; }; int tall = 0; for (int y = 0; y < (int)H / 2; ++y) tall += over((y + .5f) / H); printf("     P1's mark is %d lines tall\n", tall); in.p1Dot = 18; go(2); tall = 0; for (int y = 0; y < (int)H / 2; ++y) tall += over((y + .5f) / H); CHECK(tall == 2, "P1's crosshair keeps its shape (%d lines)", tall); in.p1Dot = 0; go(2); }
        in.wholeP1 = true; measure = false; go(12); CHECK(fabsf(squeezeOf[tick] * squeezeOf[tick - 1] - 2) < .05f, "P1's whole picture: only P2 stays squeezed (%.2f %.2f)", squeezeOf[tick], squeezeOf[tick - 1]); in.wholeP1 = false; Sleep(300); go(12); go(12); CHECK(fabsf(squeezeOf[tick] - 2) < .01f && fabsf(squeezeOf[tick - 1] - 2) < .01f, "and back"); rows("and back");
        if (how == 1) { SmoothHalves(true, true); measure = false; go(30); int bad2 = 0; for (int i = 0; i < 6; ++i) { go(1); for (int player = 0; player < 2; ++player) { const COLORREF c = px(.8f, player * .5f + .3f); bad2 += player ? GetGValue(c) > 60 : GetRValue(c) > 60; } } CHECK(!bad2, "with the frames in between: nobody's picture in the other half"); SmoothHalves(false, true); }
    } else {
        go(60); CHECK(!HasOwnLens() && squeezeOf[tick] == 1.0f && squeezeOf[tick - 1] == 1.0f, "this game cannot: the usual lens stays"); rows("and nothing changes");
    }
    { movies[0] = movies[1] = movies[2] = 0; go(20); CHECK(movies[0] == 20 && movies[1] == 20 && movies[2] == 20, "the HUD is left alone at first"); OwnHud(true); go(1); std::set<int> with; movies[0] = movies[1] = movies[2] = 0;
      for (int i = 0; i < 20; ++i) { const int before = movies[0]; go(1); if (movies[0] != before) with.insert(whos[tick]); }
      CHECK(movies[0] == 10 && movies[1] == 10 && movies[2] == 20 && with.size() == 1 && *with.begin() == 0, "P1's HUD only in P1's frames, other movies in all (%d %d %d)", movies[0], movies[1], movies[2]); CHECK(gotDt == 0.25, "what it is told gets through"); OwnHud(false); go(4); }
    OwnLens(false); go(8); CHECK(squeezeOf[tick] == 1.0f, "switched off"); rows("switched off");
    const int l0 = live(); release(first); CHECK(live() == l0 - 2, "letting go of one lets go of both");
    CHECK(SUCCEEDED(dev->GetDeviceRemovedReason()), "device still fine");
    Shutdown(); { Par warp; warp.vt = pv; pset<unsigned>(&warp, "Latewarp.FrameID", 7); int was = warps; evaluate(el, first, &warp, nullptr); CHECK(warps == was + 1, "after unloading, DLSS is untouched"); }
    printf(bad ? "%d FAILED\n" : "ALL OK\n", bad); return bad;
}
