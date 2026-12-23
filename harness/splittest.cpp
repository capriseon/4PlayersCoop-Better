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
static void coreBuild() {
    Cam c{}; c.pose.a[0][0] = 1; c.pose.a[1][1] = 1; c.pose.a[2][2] = 1; c.pose.x = 5; c.fov = 50; V4 f{};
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
    struct Pic { int who; float t; }; std::deque<Pic> pipe; int tick = 0; size_t latency = 2; std::vector<unsigned> shot; float similar = 0; bool foggy = false;
    auto px = [&](float x, float y) { unsigned v = shot[(int)(y * H) * (pitch / 4) + (int)(x * W)]; if (fmt == DXGI_FORMAT_R10G10B10A2_UNORM) return RGB((v & 1023) >> 2, ((v >> 10) & 1023) >> 2, ((v >> 20) & 1023) >> 2); return (COLORREF)(v & 0xFFFFFF); };
    int cross = 0;
    auto frame = [&](bool dropPresent = false) { Publish(in);
        ((F0)(img + 0xA81940))(); ++tick;
        float wx = lastApplied.pose.x + 32 * lastApplied.pose.sx; int who = fabsf(wx - 5) < .01f ? 0 : fabsf(wx + 1234.5f) < .01f ? 1 : 2;
        pipe.push_back({who, tick * 0.01f}); if (pipe.size() <= latency) return; Pic p = pipe.front(); pipe.pop_front(); if (dropPresent) return;
        int s = tick % 6; while (fe->GetCompletedValue() < busy[s]) Sleep(0);
        al[s]->Reset(); cl->Reset(al[s], nullptr); auto h = rh->GetCPUDescriptorHandleForHeapStart(); h.ptr += backIndex * step;
        // Left third dark, centre in the player's colour, minimap corner white, moving bar.
        float base[3][4] = {{.1f, .7f, .2f, 1}, {.8f, .2f, .1f, 1}, {.1f, .1f, .9f, 1}}; float* c = base[p.who];
        float c2[4] = {c[0], c[1], c[2], 1}; if ((similar > 0 && p.who == 1) || (foggy && p.who)) for (int i = 0; i < 3; ++i) c2[i] = base[0][i] * (foggy ? .999f : similar) + c[i] * (1 - (foggy ? .999f : similar));
        cl->ClearRenderTargetView(h, c2, 0, nullptr); float white[4] = {1, 1, 1, 1}, dark[4] = {.05f, .05f, .05f, 1};
        D3D12_RECT map{0, (LONG)(H * .8f), (LONG)(W * .15f), (LONG)H}, bar{(LONG)(W * fmodf(p.t, 1)), 0, (LONG)(W * fmodf(p.t, 1)) + 12, (LONG)(H / 3)}; cl->ClearRenderTargetView(h, dark, 1, &bar); cl->ClearRenderTargetView(h, white, 1, &map); if (cross) { const LONG x = W / 2, y = H / 2; D3D12_RECT arms[] = {{x, y, x + 1, y + 1}, {x - 13, y, x - 7, y + 1}, {x + 8, y, x + 14, y + 1}, {x, y - 13, x + 1, y - 7}, {x, y + 8, x + 1, y + 14}}; float mark[4] = {.95f, .95f, .95f, 1}; cl->ClearRenderTargetView(h, mark, cross > 1 ? 5 : 1, arms); }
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
    { frame(); const auto early = px(.75f, .5f); Sleep(500); (void)early; }
    frame(); frame();
    CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "P1 on the left %06lx, P2 on the right %06lx", px(.25f, .5f), px(.75f, .5f));
    { auto marks = [&](float mid) { int n2 = 0; for (int y = -20; y <= 20; ++y) for (int x = -20; x <= 20; ++x) n2 += GetBValue(px(mid + x / (float)W, .5f + y / (float)H)) > 90; return n2; };
      cross = 1; in.p1Dot = 18; for (int i = 0; i < 6; ++i) frame(); CHECK(marks(.25f) >= 1 && marks(.75f) == 0, "P1's dot is in his half (%d) and not in P2's (%d)", marks(.25f), marks(.75f));
      cross = 2; in.p1Dot = 64; for (int i = 0; i < 6; ++i) frame(); CHECK(marks(.25f) >= 25 && marks(.75f) == 0, "his crosshair while he aims as well (%d, %d)", marks(.25f), marks(.75f));
      in.p1Dot = 0; for (int i = 0; i < 6; ++i) frame(); CHECK(marks(.75f) >= 25, "without it nothing is touched (%d)", marks(.75f));
      in.p1Dot = 64; in.sharpness = .5f; for (int i = 0; i < 6; ++i) frame(); CHECK(marks(.75f) == 0, "sharpened too (%d)", marks(.75f)); in.sharpness = 0; cross = 0; in.p1Dot = 0; for (int i = 0; i < 6; ++i) frame();
      in.holdP2 = true; for (int i = 0; i < 6; ++i) frame(); CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "P2's half stays his while the wheel is open %06lx %06lx", px(.25f, .5f), px(.75f, .5f)); in.holdP2 = false; for (int i = 0; i < 4; ++i) frame(); }
    CHECK(GetRValue(px(.05f, .9f)) > 240 && green(px(.35f, .9f)) && red(px(.55f, .9f)), "minimap inset sits in P1's corner only");
    int wrong = 0; for (int i = 0; i < 60; ++i) { frame(); wrong += !(green(px(.25f, .5f)) && red(px(.75f, .5f))); } CHECK(!wrong, "steady for 60 frames (%d wrong)", wrong);
    bool p2s = false; for (int i = 0; i < 2; ++i) { ((F0)(img + 0xA81940))(); pipe.push_back({fabsf(lastApplied.pose.x - 5) < .01f ? 0 : 1, 0}); if (lastApplied.pose.x != 5) { p2s = true;
        CHECK(fabsf(lastApplied.pose.x + 32 * lastApplied.pose.sx + 1234.5f) < .01f && fabsf(lastApplied.pose.y + 32 * lastApplied.pose.sy - 777.25f) < .01f && lastApplied.fov == 60, "P2's pose and lens reach the engine");
        CHECK(fabsf(lastT.o.v[0] + 1234.5f) < .01f && fabsf(lastT.b.v[0] + in.p2.forward.x) < 1e-5f && fabsf(lastTall - tanf(60 * .00610865233f)) < 1e-5f, "P2's culling matches"); }
        else { CHECK(lastApplied.fov > 55 && lastTall > tanf(50 * .00610865233f) && fabsf(lastFov - lastApplied.fov) < 1e-4f && lastT.o.v[0] == 9, "P1 keeps his pose with a wider lens (%.1f)", lastApplied.fov); } }
    CHECK(p2s, "views take turns"); pipe.pop_front(); pipe.pop_front(); for (int i = 0; i < 6; ++i) frame();
    CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "still right after two lost frames");
    frame(true); int back = -1; for (int i = 0; i < 40; ++i) { frame(); if (back < 0 && i > 1 && green(px(.25f, .5f)) && red(px(.75f, .5f))) { back = i; } } CHECK(back >= 0 && green(px(.25f, .5f)) && red(px(.75f, .5f)), "one lost present is repaired (frame %d)", back);
    in.layout = Layout::Stacked; Item it; it.x = .4f; it.y = .7f; it.w = .1f; it.h = .1f; it.color = {0, 0, 255, 255}; in.overlay.push_back(it); it.text = true; it.x = .1f; it.y = .1f; it.h = .2f; it.words = "MWMW"; it.color = {255, 255, 255, 255}; in.overlay.push_back(it); Publish(in); frame(); frame(); frame();
    int ink = 0; for (float x = .1f; x < .4f; x += .003f) for (float y = .1f; y < .3f; y += .01f) ink += GetRValue(px(x, y)) > 200;
    CHECK(green(px(.5f, .4f)) && red(px(.6f, .9f)) && blue(px(.45f, .75f)) && ink > 100, "top and bottom, with overlay box and text (%d lit)", ink);
    in.layout = Layout::Whole; in.overlay.clear(); Publish(in); frame(); frame(); frame();
    CHECK(px(.3f, .1f) == 0 && green(px(.3f, .6f)) && red(px(.8f, .6f)) && GetRValue(px(.02f, .72f)) > 240, "whole picture with bars");
    in.layout = Layout::Sides; Publish(in);
    W = 800; H = 450; makeBacks(); for (int i = 0; i < 8; ++i) frame(); Sleep(500); frame(); frame(); CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "survives a resize");
    SwapPictures(); frame(); frame(); frame(); CHECK(red(px(.25f, .5f)) && green(px(.75f, .5f)), "pictures can be swapped by hand"); SwapPictures(); for (int i = 0; i < 12; ++i) frame(); CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "and swapped back");
    // Views that look almost the same: no flips, no trouble.
    similar = .97f; wrong = 0; for (int i = 0; i < 60; ++i) frame(); similar = 0; for (int i = 0; i < 12; ++i) frame(); CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "right again after both looked alike");
    Stop(); coreDirect = 0; ((F0)(img + 0xA81940))(); pipe.push_back({0, 0}); frame(); CHECK(coreDirect == 2, "dynamic camera works again after a split"); wrong = 0; for (int i = 0; i < 20; ++i) { frame(); wrong += !(green(px(.3f, .6f)) && green(px(.75f, .6f))); } CHECK(!wrong, "leaving never flashes P2's view (%d)", wrong);
    CHECK(Start(&api, logfn, why), "starts again"); for (n = 0; n < 80 && Current() != Status::Live; ++n) frame(); frame(); frame(); Sleep(500); frame(); frame(); CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "live again after %d", n);
    in.layout = Layout::Stacked; in.wholeP1 = true; Publish(in); for (int i = 0; i < 3; ++i) { frame(); Sleep(60); } CHECK(green(px(.5f, .3f)), "on the way in P1's picture stays"); for (int i = 0; i < 6; ++i) { frame(); Sleep(60); } frame();
    { const auto side = px(.12f, .22f); CHECK(GetGValue(side) > 20 && GetGValue(side) < 130 && GetRValue(side) < 60 && green(px(.4f, .3f)) && red(px(.5f, .8f)), "whole picture with soft sides (%06lx)", side);
      if (FILE* o = fopen("whole.rgba", "wb")) { fwrite(shot.data(), 4, shot.size(), o); fclose(o); printf("     %ux%u pitch %zu\n", W, H, shot.size() / H); } }
    in.wholeP1 = false; Publish(in); for (int i = 0; i < 8; ++i) { frame(); Sleep(60); } CHECK(green(px(.1f, .3f)), "and back"); in.layout = Layout::Sides; Publish(in); frame();
    Stop(); for (int i = 0; i < 12; ++i) frame(); foggy = true; CHECK(Start(&api, logfn, why), "starts while both look alike"); sawOther = false; for (n = 0; n < 60; ++n) { frame(); sawOther |= Current() == Status::Live; } CHECK(!sawOther, "does not split on a guess"); foggy = false; sawOther = false;
    for (n = 0; n < 200 && Current() != Status::Live; ++n) { frame(); if (n > 12 && Current() != Status::Live) sawOther |= !green(px(.5f, .9f)); } CHECK(!sawOther, "P2's picture never shows alone"); Sleep(500); for (int i = 0; i < 4; ++i) frame(); CHECK(green(px(.25f, .5f)) && red(px(.75f, .5f)), "the right way round after %d more", n);
    // Frame generation: an extra present for every frame.
    for (int i = 0; i < 400 && Current() == Status::Live; ++i) { frame(); auto save = pipe; pipe.clear(); pipe.push_back(save.front()); size_t l = latency; latency = 0; ++tick; 
        { // present the same picture again without building
            auto keepB = img[0xA81940]; (void)keepB; } latency = l; pipe = save; shvi_present_info pi{sizeof(pi), W, H, (uint32_t)fmt, chainObj, dev, q, cl, (uint32_t)backIndex}; int s = tick % 6; al[s]->Reset(); cl->Reset(al[s], nullptr); if (cb) cb(&pi, nullptr); cl->Close(); ID3D12CommandList* l2[] = {cl}; q->ExecuteCommandLists(1, l2); q->Signal(fe, ++fv); while (fe->GetCompletedValue() < fv) Sleep(0); }
    CHECK(Current() == Status::Failed, "frame generation is noticed: %s", Failure().c_str());
    for (int i = 0; i < 12; ++i) frame(); CHECK(green(px(.75f, .6f)), "and the normal picture returns");
    Shutdown(); CHECK(!cb, "callback removed"); coreDirect = 0; ((F0)(img + 0xA81940))(); CHECK(coreDirect == 1 && lastApplied.pose.x == 5, "hooks removed, bridge intact");
    CHECK(dev->GetDeviceRemovedReason() == S_OK, "device healthy"); printf(bad ? "FAILED %d\n" : "ALL OK\n", bad); return bad != 0;
}
