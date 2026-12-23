int dlsstest_first() { return 0; }
// Runs coop_split.cpp against a fake game image and a real D3D12 device.
#include "/home/claude/split/probe/coop_split.cpp"
static bool forceOwn = true;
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
static void coreApply(void*, const Cam* c) { lastApplied = *c; ++applied; }
static View gP1; static bool useP1 = false; static float gTilt = 0, gYaw = 0, gPitch = 0; static View tilted() { return View::from_angles({gP1.position.x, gP1.position.y, gP1.position.z}, gYaw, gPitch + gTilt, 50, 16.f / 9); }
static void coreBuild() {
    Cam c{}; c.pose.a[0][0] = 1; c.pose.a[1][1] = 1; c.pose.a[2][2] = 1; c.pose.x = 5; c.fov = 50; V4 f{};
    if (useP1) { const View was = gP1; if (gTilt != 0 && plan && plan->p2) gP1 = tilted(); const Point3 r[3]{gP1.right, gP1.forward, gP1.up}; for (int i = 0; i < 3; ++i) { c.pose.a[i][0] = r[i].x; c.pose.a[i][1] = r[i].y; c.pose.a[i][2] = r[i].z; } c.pose.x = gP1.position.x; c.pose.y = gP1.position.y; c.pose.z = gP1.position.z; c.fov = gP1.fov; gP1 = was; }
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
    memcpy(img + 0xA94D9F0, &owner, 8);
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
    std::function<void(int,int)> onBuilt, onDraw; std::function<void(int,int,unsigned*)> paint; std::function<void(int,int)> onShown; ID3D12Resource* upPic = nullptr;
    auto frame = [&](bool dropPresent = false) { if (forceOwn) past::ownCamera = true, past::cameraTrust = 60; Publish(in);
        ((F0)(img + 0xA81940))(); ++tick;
        float wx = lastApplied.pose.x + 32 * lastApplied.pose.sx; int who = useP1 ? fabsf(lastApplied.fov - 55) < .001f ? 1 : 0 : fabsf(wx - 5) < .01f ? 0 : fabsf(wx - in.p2.position.x) < .02f ? 1 : 2;
        pipe.push_back({who, tick * 0.01f, tick}); if (onBuilt) onBuilt(who, tick); if (pipe.size() <= latency) return; Pic p = pipe.front(); pipe.pop_front(); if (onDraw) onDraw(p.who, p.n); if (dropPresent) return;
        int s = tick % 6; while (fe->GetCompletedValue() < busy[s]) Sleep(0);
        al[s]->Reset(); cl->Reset(al[s], nullptr); auto h = rh->GetCPUDescriptorHandleForHeapStart(); h.ptr += backIndex * step;
        // Left third dark, centre in the player's colour, minimap corner white, moving bar.
        float base[3][4] = {{.1f, .7f, .2f, 1}, {.8f, .2f, .1f, 1}, {.1f, .1f, .9f, 1}}; float* c = base[p.who];
        float c2[4] = {c[0], c[1], c[2], 1}; if (similar > 0 && p.who == 1) for (int i = 0; i < 3; ++i) c2[i] = base[0][i] * similar + c[i] * (1 - similar);
        cl->ClearRenderTargetView(h, c2, 0, nullptr); float white[4] = {1, 1, 1, 1}, dark[4] = {.05f, .05f, .05f, 1};
        D3D12_RECT map{0, (LONG)(H * .8f), (LONG)(W * .15f), (LONG)H}, bar{(LONG)(W * fmodf(p.t, 1)), 0, (LONG)(W * fmodf(p.t, 1)) + 12, (LONG)(H / 3)}; cl->ClearRenderTargetView(h, dark, 1, &bar); cl->ClearRenderTargetView(h, white, 1, &map);
        if (paint) { if (!upPic) { D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_UPLOAD; D3D12_RESOURCE_DESC b{}; b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; b.Width = pitch * H; b.Height = b.DepthOrArraySize = b.MipLevels = 1; b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upPic)); }
            unsigned* pix; upPic->Map(0, nullptr, (void**)&pix); paint(p.who, p.n, pix); upPic->Unmap(0, nullptr);
            D3D12_RESOURCE_BARRIER z{}; z.Transition = {backs[backIndex], ~0u, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST}; cl->ResourceBarrier(1, &z); D3D12_TEXTURE_COPY_LOCATION to{}, fr{}; fr.pResource = upPic; fr.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; fr.PlacedFootprint.Footprint = {fmt, W, H, 1, pitch}; to.pResource = backs[backIndex]; cl->CopyTextureRegion(&to, 0, 0, 0, &fr, nullptr); std::swap(z.Transition.StateBefore, z.Transition.StateAfter); cl->ResourceBarrier(1, &z); }
        cl->OMSetRenderTargets(1, &h, FALSE, nullptr);
        shvi_present_info pi{sizeof(pi), W, H, (uint32_t)fmt, chainObj, dev, q, cl, (uint32_t)backIndex}; if (cb) cb(&pi, nullptr);
        D3D12_RESOURCE_BARRIER b{}; b.Transition = {backs[backIndex], ~0u, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE}; cl->ResourceBarrier(1, &b);
        D3D12_TEXTURE_COPY_LOCATION to{}, fr{}; to.pResource = rb; to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint.Footprint = {fmt, W, H, 1, pitch}; fr.pResource = backs[backIndex]; cl->CopyTextureRegion(&to, 0, 0, 0, &fr, nullptr);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter); cl->ResourceBarrier(1, &b);
        HRESULT c1 = cl->Close(); if (FAILED(c1)) { CHECK(false, "close %08lx", c1); } ID3D12CommandList* l[] = {cl}; q->ExecuteCommandLists(1, l); q->Signal(fe, ++fv); busy[s] = fv;
        while (fe->GetCompletedValue() < fv) Sleep(0);
        void* m; rb->Map(0, nullptr, &m); shot.resize(pitch / 4 * H); memcpy(shot.data(), m, pitch * H); rb->Unmap(0, nullptr); backIndex ^= 1; if (onShown) onShown(p.who, p.n); };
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
    const int RW = 426, RH = 240;
    using coop_dlss::Camera; using coop_dlss::Eye;
    std::map<int, Camera> cams; std::map<int, int> whos; int order = 0, prevDrawn = 0; std::map<int, int> drawIndex;
    auto camOf = [&](const View& v) { Camera c{}; const Point3 r[4]{v.right, v.up, {-v.forward.x, -v.forward.y, -v.forward.z}, v.position}; for (int i = 0; i < 4; ++i) { c.rows[i][0] = r[i].x; c.rows[i][1] = r[i].y; c.rows[i][2] = r[i].z; } c.nearPlane = 0.15f; c.farPlane = 8000; c.fovDegrees = v.fov; c.aspect = 16.f / 9; return c; };
    View p1 = View::from_angles({-1240, 760, 34}, 0.9f, -0.25f, 50, 16.f / 9);
    // Resources the size the upscaler reads, bigger than the part in use.
    const UINT TW = 448, TH = 256; ID3D12Resource *dep, *mot, *upD, *upM, *rbM, *pic; D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = TW; d.Height = TH; d.DepthOrArraySize = d.MipLevels = 1; d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_R32_TYPELESS; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&dep)); d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&mot)); dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&pic));
    auto buffer = [&](D3D12_HEAP_TYPE t, UINT64 n, ID3D12Resource** r) { hp.Type = t; D3D12_RESOURCE_DESC b{}; b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; b.Width = n; b.Height = b.DepthOrArraySize = b.MipLevels = 1; b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &b, t == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(r)); };
    const UINT PD = (TW * 4 + 255) & ~255u, PM = (TW * 8 + 255) & ~255u; buffer(D3D12_HEAP_TYPE_UPLOAD, PD * TH, &upD); buffer(D3D12_HEAP_TYPE_UPLOAD, PM * TH, &upM); buffer(D3D12_HEAP_TYPE_READBACK, PM * TH, &rbM);
    ID3D12CommandAllocator* ea; dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&ea)); ID3D12GraphicsCommandList* el; dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, ea, nullptr, IID_PPV_ARGS(&el)); el->Close();
    auto half = [](float f) -> unsigned short { unsigned u; memcpy(&u, &f, 4); int e = ((u >> 23) & 255) - 112; unsigned m = (u >> 13) & 1023, sg = (u >> 16) & 0x8000; if (e <= 0) return sg; if (e > 30) return sg | 0x7BFF; if (u & 0x1000) { ++m; if (m == 1024) { m = 0; ++e; } } return sg | (e << 10) | m; };
    auto unhalf = [](unsigned short h) { int e = (h >> 10) & 31; float m = (h & 1023) / 1024.f; float v = e ? ldexpf(1 + m, e - 15) : ldexpf(m, -14); return h & 0x8000 ? -v : v; };
    struct P2 { double x, y; bool ok; };
    auto project = [&](const Camera& c, const double* w) { Eye e = *Eye::from(c); double q[3]; const double* ax[3] = {e.right, e.up, e.back}; for (int i = 0; i < 3; ++i) q[i] = (w[0] - e.at[0]) * ax[i][0] + (w[1] - e.at[1]) * ax[i][1] + (w[2] - e.at[2]) * ax[i][2]; if (q[2] > -0.05) return P2{0, 0, false}; return P2{(q[0] * e.sx / -q[2] * .5 + .5) * RW, (.5 - q[1] * e.sy / -q[2] * .5) * RH, true}; };
    // Ground at z=30, and a wall-like box that slides: hit by rays near its middle.
    double slide[3] = {0.0, 0.0, 0.0}; double base[2] = {0, 0}; int from0 = 0; std::map<int, std::array<double, 2>> walked; auto boxAt = [&](int t) { auto w = walked.find(t); return w != walked.end() ? w->second : std::array<double, 2>{-1243 + base[0] + slide[0] * (t - from0), 768 + base[1] + slide[1] * (t - from0)}; };
    auto world = [&](const Camera& c, int px, int py, int t, double* w, bool& moving, double& dist) { Eye e = *Eye::from(c); double v[3] = {(((px + .5) / RW) * 2 - 1) / e.sx, (1 - ((py + .5) / RH) * 2) / e.sy, -1}, r[3]; for (int i = 0; i < 3; ++i) r[i] = v[0] * e.right[i] + v[1] * e.up[i] + v[2] * e.back[i];
        moving = false; dist = 1e9; if (r[2] < -1e-4) dist = (30 - e.at[2]) / r[2]; dist = std::min(dist, 7000.0);
        double c0[3] = {boxAt(t)[0], boxAt(t)[1], 31.2}; // Billboard box: plane facing the camera's back axis, 1.2 m wide.
        double den = r[0] * e.back[0] + r[1] * e.back[1] + r[2] * e.back[2]; double k = ((c0[0] - e.at[0]) * e.back[0] + (c0[1] - e.at[1]) * e.back[1] + (c0[2] - e.at[2]) * e.back[2]) / den; if (k > 0 && k < dist) { double h[3]; for (int i = 0; i < 3; ++i) h[i] = e.at[i] + r[i] * k; if (fabs(h[2] - c0[2]) < 1.2 && hypot(h[0] - c0[0], h[1] - c0[1]) < 1.2) { dist = k; moving = true; } }
        for (int i = 0; i < 3; ++i) w[i] = e.at[i] + r[i] * dist; };
    Par par; void* pv[17]; for (auto& x : pv) x = nullptr; pv[0] = pv[1] = (void*)&pset<void*>; pv[8] = (void*)&pget<8>; pv[3] = (void*)&pset<int>; pv[4] = (void*)&pset<unsigned>; pv[6] = (void*)&pset<float>; pv[9] = (void*)&pget<8>; pv[11] = pv[12] = pv[14] = (void*)&pget<4>; par.vt = pv;
    pset<unsigned>(&par, "Width", TW); pset<unsigned>(&par, "OutWidth", 640); pset<int>(&par, "DLSS.Feature.Create.Flags", 0x4b);
    static ID3D12Resource* gotMotion; static const void* gotHandle; static int gotReset; static float gotMs; static int calls, warps;
    ((void (*)(void*))(void*)GetProcAddress(ngx, "SetEval"))((void*)+[](void*, const void* h, const void* p) { auto* q = (const Par*)p; if (q->v.count("Latewarp.FrameID")) { ++warps; return; } ++calls; gotHandle = h; gotMotion = (ID3D12Resource*)q->v.at("MotionVectors"); gotReset = (int)q->v.at("Reset"); unsigned m = (unsigned)q->v.at("FrameTimeDeltaInMsec"); memcpy(&gotMs, &m, 4); });
    bool cutMode = false; double worstStatic = 0, worstMoving = 0, sumMoving = 0, naive = 0; long nStatic = 0, nMoving = 0, over = 0; int resets = 0, evals = 0, wrongHandle = 0, unchanged = 0; bool measure = false; std::map<const void*, int> who2; std::map<int,std::vector<int>> seen;
    const float SX = -1.0f * RW, SY = 1.0f * RH; // Fractions of the picture, one axis flipped, as an engine might.
    static bool frozen = false; std::map<int, std::array<Camera, 2>> both;
    onBuilt = [&](int who, int n) { View w1 = gP1; w1.fov = widen(50, widening(Layout::Stacked)); both[n] = {camOf(w1), camOf(in.p2)}; cams[n] = both[n][who == 1]; whos[n] = who; };
    onDraw = [&](int who, int n) {
        if (!cams.count(n)) return; const Camera& now = cams[n]; int index = 3; memcpy(img + 0xA210D14, &index, 4); static Camera stuck; if (!frozen) stuck = now; const Camera shown = stuck;
        static float wtv[4][4], vtc[4][4]; for (int r = 0; r < 3; ++r) { for (int c = 0; c < 2; ++c) wtv[r][c] = now.rows[c][r]; wtv[r][2] = -now.rows[2][r]; } for (int c = 0; c < 3; ++c) { double d = 0; for (int r = 0; r < 3; ++r) d -= (double)now.rows[3][r] * wtv[r][c]; wtv[3][c] = (float)d; } wtv[3][3] = 1; { Eye e0 = *Eye::from(now); vtc[0][0] = (float)e0.sx; vtc[1][1] = (float)e0.sy; } pset<void*>(&par, "WorldToViewMatrix", wtv); pset<void*>(&par, "ViewToClipMatrix", vtc); int none = 5; memcpy(img + 0xA210D10, &none, 4); if (cams.count(n + 1)) { char* ahead = img + 0xA94BBB0 + none * 0x730; memcpy(ahead + 0xC0, cams[n + 1].rows, 64); memcpy(ahead + 0x6D0, &cams[n + 1].nearPlane, 16); } char* rec = img + 0xA94BBB0 + index * 0x730; memcpy(rec + 0xC0, shown.rows, 64); memcpy(rec + 0x6D0, &shown.nearPlane, 16);
        while (fe->GetCompletedValue() < fv) Sleep(0); ea->Reset(); el->Reset(ea, nullptr);
        float* D; unsigned short* M; upD->Map(0, nullptr, (void**)&D); upM->Map(0, nullptr, (void**)&M); memset(D, 0, PD * TH); memset(M, 0, PM * TH); Eye e = *Eye::from(now); const bool havePrev = cams.count(prevDrawn);
        for (int y = 0; y < RH; ++y) for (int x = 0; x < RW; ++x) { double w[3], dist; bool mv; world(now, x, y, n, w, mv, dist); D[y * PD / 4 + x] = (float)(e.b / dist - e.a); if (!havePrev) continue; double was[3] = {w[0], w[1], w[2]}; if (mv) { const auto here = boxAt(n), then = boxAt(n - 1); for (int i = 0; i < 2; ++i) was[i] -= here[i] - then[i]; } int mine = prevDrawn; if (forceOwn) for (int k = n - 1; k > n - 8; --k) if (whos.count(k) && whos[k] == who) { mine = k; break; } Camera from = cutMode ? now : cams[mine]; auto q = project(from, was); double mx = q.ok ? q.x - (x + .5) : 0, my = q.ok ? q.y - (y + .5) : 0; M[y * PM / 2 + x * 4] = half((float)(mx / SX)); M[y * PM / 2 + x * 4 + 1] = half((float)(my / SY)); }
        upD->Unmap(0, nullptr); upM->Unmap(0, nullptr);
        auto put = [&](ID3D12Resource* to, ID3D12Resource* fr, DXGI_FORMAT f, UINT p) { D3D12_TEXTURE_COPY_LOCATION a{}, b{}; a.pResource = to; a.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; b.pResource = fr; b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; b.PlacedFootprint.Footprint = {f, TW, TH, 1, p}; el->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); };
        put(dep, upD, DXGI_FORMAT_R32_TYPELESS, PD); put(mot, upM, DXGI_FORMAT_R16G16B16A16_FLOAT, PM);
        D3D12_RESOURCE_BARRIER b[2]{}; b[0].Transition = {dep, ~0u, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE}; b[1].Transition = {mot, ~0u, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE}; el->ResourceBarrier(2, b);
        pset<void*>(&par, "Color", pic); pset<void*>(&par, "Output", pic); pset<void*>(&par, "Depth", dep); pset<void*>(&par, "MotionVectors", mot); pset<int>(&par, "Reset", cutMode); pset<float>(&par, "MV.Scale.X", SX); pset<float>(&par, "MV.Scale.Y", SY); pset<float>(&par, "Jitter.Offset.X", (n & 1) * .5f); pset<float>(&par, "FrameTimeDeltaInMsec", 16); pset<unsigned>(&par, "DLSS.Render.Subrect.Dimensions.Width", RW); pset<unsigned>(&par, "DLSS.Render.Subrect.Dimensions.Height", RH);
        int before = calls; evaluate(el, first, &par, nullptr); if (calls != before + 1) CHECK(false, "one DLSS call per frame");
        ++evals; resets += gotReset; wrongHandle += (gotHandle == first) != (who == 0); unchanged += gotMotion == mot; if ((void*)par.v.at("MotionVectors") != mot) CHECK(false, "the parameter map is put back");
        const bool rewrote = gotMotion != mot; if (rewrote) { D3D12_RESOURCE_BARRIER c{}; c.Transition = {gotMotion, ~0u, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE}; el->ResourceBarrier(1, &c); D3D12_TEXTURE_COPY_LOCATION a{}, s{}; a.pResource = rbM; a.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; a.PlacedFootprint.Footprint = {DXGI_FORMAT_R16G16_FLOAT, TW, TH, 1, PM}; s.pResource = gotMotion; el->CopyTextureRegion(&a, 0, 0, 0, &s, nullptr); std::swap(c.Transition.StateBefore, c.Transition.StateAfter); el->ResourceBarrier(1, &c); }
        for (auto& t : b) std::swap(t.Transition.StateBefore, t.Transition.StateAfter); el->ResourceBarrier(2, b);
        HRESULT hc = el->Close(); if (FAILED(hc)) CHECK(false, "the DLSS list closes %08lx", hc); ID3D12CommandList* l[] = {el}; q->ExecuteCommandLists(1, l); q->Signal(fe, ++fv); while (fe->GetCompletedValue() < fv) Sleep(0);
        prevDrawn = n; };
    // A world with something to see in it: the ground has stripes and spots, the box a face, and the sky a slope.
    auto noise = [](int x, int y) { unsigned h = x * 374761393u + y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 255) / 255.f; };
    auto smoothNoise = [&](double x, double y) { int ix = (int)floor(x), iy = (int)floor(y); float fx = (float)(x - ix), fy = (float)(y - iy); fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); return (noise(ix, iy) * (1 - fx) + noise(ix + 1, iy) * fx) * (1 - fy) + (noise(ix, iy + 1) * (1 - fx) + noise(ix + 1, iy + 1) * fx) * fy; };
    bool hud = true, night = false;
    auto draw = [&](const Camera& c, int n, unsigned* out, int stride) { Eye e = *Eye::from(c);
        for (int y = 0; y < (int)H; ++y) for (int x = 0; x < (int)W; ++x) { double v[3] = {(((x + .5) / W) * 2 - 1) / e.sx, (1 - ((y + .5) / H) * 2) / e.sy, -1}, r[3]; for (int i = 0; i < 3; ++i) r[i] = v[0] * e.right[i] + v[1] * e.up[i] + v[2] * e.back[i];
            double dist = 7000; float R, G, B; bool sky = true; if (r[2] < -1e-4) { double k = (30 - e.at[2]) / r[2]; if (k < 7000) { dist = k; sky = false; } }
            double c0[3] = {boxAt(n)[0], boxAt(n)[1], 31.2}; double den = r[0] * e.back[0] + r[1] * e.back[1] + r[2] * e.back[2], k = ((c0[0] - e.at[0]) * e.back[0] + (c0[1] - e.at[1]) * e.back[1] + (c0[2] - e.at[2]) * e.back[2]) / den; double h[3]; for (int i = 0; i < 3; ++i) h[i] = e.at[i] + r[i] * k; const double side = (h[0] - c0[0]) * e.right[0] + (h[1] - c0[1]) * e.right[1];
            if (k > 0 && k < dist && fabs(h[2] - c0[2]) < 1.2 && hypot(h[0] - c0[0], h[1] - c0[1]) < 1.2) { float t = smoothNoise(side * 5 + 40, (h[2] - c0[2]) * 5 + 9); R = .75f + .2f * t; G = .25f + .5f * t; B = .2f; }
            else if (sky) { float t = (float)(y + .5) / H; R = .45f + .2f * t; G = .6f + .2f * t; B = .85f; }
            else if (night) { double wx = e.at[0] + r[0] * dist, wy = e.at[1] + r[1] * dist; const double sx = wx * .5 - floor(wx * .5), sy = wy * .35 - floor(wy * .35); const float road = .05f + .02f * smoothNoise(wx, wy); const bool line = sx < .16 && sy < .7; R = line ? .55f : road; G = line ? .5f : road * .9f; B = line ? .42f : road * .8f; }
            else { double wx = e.at[0] + r[0] * dist, wy = e.at[1] + r[1] * dist; float fade = 1.f / (1.f + (float)dist * .03f); float t = smoothNoise(wx * 2.2, wy * 2.2) * .7f + smoothNoise(wx * .6, wy * .6) * .3f; t = .5f + (t - .5f) * fade; R = .2f + .35f * t; G = .3f + .45f * t; B = .2f + .2f * t; }
            if (hud) { int gx = x - 40, gy = y - 120; if (gx >= 0 && gx < 120 && gy >= 0 && gy < 14) { bool ink = noise(gx / 3 + 900, gy / 3 + 70) < .5f; if (ink) R = G = B = .97f; } }
            auto q8 = [](float f) { return (unsigned)(std::min(std::max(f, 0.f), 1.f) * 255 + .5f); }; out[y * stride + x] = q8(R) | q8(G) << 8 | q8(B) << 16 | 0xFF000000u; } };
    paint = [&](int who, int n, unsigned* pix) { if (both.count(n)) draw(both[n][who == 1], n, pix, pitch / 4); };
    std::vector<unsigned> truth(W * H), stale(W * H); double sumNew = 0, sumOld = 0, hudOff = 0; long count = 0, hudCount = 0, worse = 0; bool count_it = false; int saved = 0, late = 0; bool fresh = false; const char* saveAs = nullptr;
    onShown = [&](int who, int n) { if (!count_it || !both.count(n) || !both.count(n - 1)) return; const int other = (who == 1) != fresh ? 0 : 1; if (!both.count(n + late)) return; draw(both[n + late][other], n + late, truth.data(), W); const int then = fresh ? n : n - 1; draw(both[then][other], then, stale.data(), W);
        const int top = other ? H / 2 : 0; auto lum = [](unsigned a, unsigned b) { int d = 0; for (int s = 0; s < 24; s += 8) d += abs((int)(a >> s & 255) - (int)(b >> s & 255)); return d / 3.0; };
        for (int y = 3; y < (int)H / 2 - 5; ++y) for (int x = 8; x < (int)W - 8; ++x) { const int sy = y + H / 4; unsigned got = shot[(top + y) * (pitch / 4) + x], want = truth[sy * W + x], was = stale[sy * W + x]; const bool text = hud && x >= 40 && x < 160 && sy >= 120 && sy < 134; if (text) { hudOff += lum(got, want); ++hudCount; continue; } sumNew += lum(got, want); sumOld += lum(was, want); ++count; }
        if (saveAs && (other || !walked.size())) { FILE* f = fopen(saveAs, "wb"); for (auto* img2 : {&truth, &stale}) for (int y = 0; y < (int)H / 2; ++y) fwrite(img2->data() + (y + H / 4) * W, 4, W, f); for (int y = 0; y < (int)H / 2; ++y) fwrite(shot.data() + (top + y) * (pitch / 4), 4, W, f); fclose(f); saveAs = nullptr; } };
    in.sharpness = 0; in.even = false; in.layout = Layout::Stacked; useP1 = true;
    Sharpen(true); SmoothHalves(true, false);
    float a1 = .9f, a2 = 1.2f; 
    auto run = [&](const char* name, int frames, auto&& move, double least, const char* file = nullptr) { count_it = false; for (int i = 0; i < 12; ++i) { move(); frame(); } sumNew = sumOld = hudOff = 0; count = hudCount = 0; count_it = true; for (int i = 0; i < frames; ++i) { if (i == frames - 3) saveAs = file; move(); frame(); } count_it = false;
        CHECK(count > 10000 && (sumNew < sumOld * least || least > 1e8), "%s: %.2f off instead of %.2f, words %.2f", name, sumNew / count, sumOld / count, hudCount ? hudOff / hudCount : -1.0); };
    double t0 = 0; float x1 = -1240, y1 = 760, x2 = -1238, y2 = 761; auto set = [&] { gYaw = a1; gPitch = -.22f; gP1 = View::from_angles({x1, y1, 33}, a1, -.22f, 50, 16.f / 9); in.p2 = View::from_angles({x2, y2, 33}, a2, -.18f, 55, 16.f / 9); }; set();
    Sleep(900); for (int i = 0; i < 30; ++i) frame();
    from0 = tick; run("standing still", 10, [&] { set(); }, 1e9); CHECK(sumNew / count < .4, "still pictures stay as they are");
    gTilt = .014f; run("standing still while the game has P1's camera a little off", 10, [&] { set(); }, 1e9); CHECK(sumNew / count < .4, "and his picture does not move");
    run("turning with it", 16, [&] { a1 += .02f; a2 -= .03f; set(); }, .35, "sm_tilt.rgba"); gTilt = 0; a1 = .9f; a2 = 1.2f;
    run("turning", 16, [&] { a1 += .02f; a2 -= .03f; set(); }, .35, "sm_turn.rgba");
    run("walking and turning", 16, [&] { a1 -= .015f; a2 += .012f; x1 += .05f; y2 += .06f; set(); }, .4, "sm_walk.rgba");
    a1 = .35f; a2 = .6f; x1 = -1246; y1 = 761; x2 = -1247; y2 = 763; a1 = (float)atan2(x1 + 1243, 768 - y1); a2 = (float)atan2(x2 + 1243, 768 - y2); a1 = -(float)atan2(-1243 - x1, 768 - y1); a2 = -(float)atan2(-1243 - x2, 768 - y2); base[0] = -.9; from0 = tick + 14; slide[0] = .09; slide[1] = 0;
    run("something runs past", 20, [&] { set(); }, .75, "sm_run.rgba");
    base[0] = -.9; from0 = tick + 14; run("something runs past while they turn", 20, [&] { a1 += .012f; a2 += .01f; set(); }, .5, "sm_both.rgba");
    slide[0] = 0; base[0] = 0; SmoothHalves(false, false); run("switched off", 8, [&] { a1 += .02f; a2 -= .03f; set(); }, 1.2);
    SmoothHalves(true, false);
    night = true; run("a dark road with bright lines, turning", 16, [&] { a1 += .02f; a2 -= .03f; set(); }, .6, "sm_night.rgba"); run("and walking", 16, [&] { a1 -= .008f; a2 += .006f; x1 += .1f; y2 += .12f; set(); }, .6, "sm_night2.rgba"); night = false;
    // Whoever walks in front of P2's own camera stays where he is in the picture while the street goes by.
    for (const bool mine : {false, true}) { forceOwn = mine; walked.clear(); x2 = -1250; y2 = 760; a2 = -1.2f; x1 = -1262; y1 = 766; a1 = -1.0f; auto walk = [&](float speed) { a2 += .015f; x2 += speed * -sinf(a2) * -1 * -1; y2 += speed * cosf(a2); a1 += .012f; set(); walked[tick + 1] = {x2 - sinf(a2) * 3.4, y2 + cosf(a2) * 3.4}; }; walk(0); 
      run(mine ? "walking with him, measured from his own camera" : "measured from the other camera, it is left alone", 24, [&] { walk(.13f); }, mine ? .45 : 1.15, mine ? "sm_own.rgba" : "sm_him.rgba"); }
    // The camera swings around him fast: what comes out from behind him is street, not him again, and the edge is no comb.
    { forceOwn = true; walked.clear(); x2 = -1250; y2 = 760; a2 = -1.2f; x1 = -1262; y1 = 766; a1 = -1.0f; auto swing = [&](float by) { a2 += by; a1 += .012f; set(); walked[tick + 1] = {x2 - sinf(a2) * 3.4, y2 + cosf(a2) * 3.4}; }; swing(0);
      run("the camera swings around him", 24, [&] { swing(.11f); }, .62, "sm_swing.rgba"); forceOwn = false; }
    // Frames that are drawn and never shown.
    { forceOwn = false; walked.clear(); int k = 0, wrong = 0; long seen = 0; count_it = false; auto keepShown = onShown; onShown = [&](int who, int n) { // Which half changed must be the player's.
          if (!both.count(n)) return; const int p = who == 1; draw(both[n][p], n, truth.data(), W); double mineOff = 0, otherOff = 0; const int top = p ? H / 2 : 0, wrongTop = p ? 0 : H / 2; auto lum = [](unsigned a, unsigned b) { int d = 0; for (int s = 0; s < 24; s += 8) d += abs((int)(a >> s & 255) - (int)(b >> s & 255)); return d / 3.0; };
          for (int y = 10; y < (int)H / 2 - 10; y += 5) for (int x = 200; x < (int)W - 10; x += 7) { mineOff += lum(shot[(top + y) * (pitch / 4) + x], truth[(y + H / 4) * W + x]); otherOff += lum(shot[(wrongTop + y) * (pitch / 4) + x], truth[(y + H / 4) * W + x]); } ++seen; wrong += mineOff > otherOff; };
      SmoothHalves(false, false); a1 = .9f; a2 = 2.6f; x1 = -1240; y1 = 760; x2 = -1238; y2 = 761; for (int i = 0; i < 160; ++i) { a1 += .004f; a2 -= .004f; set(); ++k; frame(k % 23 == 0 || k % 31 == 0 || k % 32 == 0); }
      CHECK(seen > 100 && !wrong, "frames that are left out never swap the halves (%d wrong of %ld)", wrong, seen); onShown = keepShown; }
    { // The way back, as the mod does it: the upscaler is only listened to again once both pictures are up.
      for (int i = 0; i < 150; ++i) { set(); frame(); }
      CHECK(eyeCheck.knows(), "it has learned to tell them apart by the upscaler");
      for (int round = 0; round < 3; ++round) { Sharpen(false); if (round != 1) Stop(); else { Stop(); Start(&api, logfn, why); Stop(); } for (int i = 0; i < 12; ++i) { set(); frame(); } std::string w; CHECK(Start(&api, logfn, w), "starts again"); int k = 0; for (; k < 150 && Current() != Status::Live; ++k) { set(); frame(); } CHECK(Current() == Status::Live && k < 120, "split screen comes back after %d frames", k); Sharpen(true); for (int i = 0; i < 60; ++i) { set(); frame(); } } }
    CHECK(SUCCEEDED(dev->GetDeviceRemovedReason()), "device still fine"); Shutdown(); printf(bad ? "%d FAILED\n" : "ALL OK\n", bad); return bad;
}
