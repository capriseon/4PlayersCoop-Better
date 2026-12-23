// Runs coop_split.cpp against a fake game image and a real D3D12 device.
extern "C" const void* volatile coop_far_place;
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
static float lateHair[3], heapCopy[3]; static bool wipe = false;
static void readPlace(float* o) { Pose p; memcpy(&p.x, img + 0xA951460, 16); o[0] = p.x + 32 * p.sx; o[1] = p.y + 32 * p.sy; o[2] = p.z; }
static Pose trueCam; static bool buildWrites = false;
static float headAtBuild, afterBuild[3];
static void coreBuild() { readPlace(lateHair); memcpy(&headAtBuild, img + 0xA951450, 4);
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
static void corePublish(const Cam* c) { ++publishes; lastPublished = c->pose; heapCopy[0] = c->pose.x + 32 * c->pose.sx; heapCopy[1] = c->pose.y + 32 * c->pose.sy; heapCopy[2] = c->pose.z; if (wipe) return; memcpy(img + 0xA951460, &c->pose.x, 16); float w[3] = {c->pose.x + 32 * c->pose.sx, c->pose.y + 32 * c->pose.sy, c->pose.z}; memcpy(img + 0xA9514A0, w, 12); float head = atan2f(-c->pose.a[1][0], c->pose.a[1][1]); memcpy(img + 0xA951450, &head, 4); }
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
    put(0x358e470, {0x8b,0x0d,0xd6,0xfa,0x5b,0x03}); put(0x358e486, {0x8b,0x35,0xc4,0xfa,0x5b,0x03}); put(0x22af09, {0x0f,0x84,3,1,0,0}); put(0x22a3e9, {0x0f,0x44,0xd1}); img[0x22a3e8]=0x55; img[0x22a3ec]=0x66;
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
    struct Pic { int who; float t; }; std::deque<Pic> pipe; int tick = 0; size_t latency = 2; std::vector<unsigned> shot; float similar = 0;
    auto px = [&](float x, float y) { unsigned v = shot[(int)(y * H) * (pitch / 4) + (int)(x * W)]; if (fmt == DXGI_FORMAT_R10G10B10A2_UNORM) return RGB((v & 1023) >> 2, ((v >> 10) & 1023) >> 2, ((v >> 20) & 1023) >> 2); return (COLORREF)(v & 0xFFFFFF); };
    auto frame = [&](bool dropPresent = false) { Publish(in);
        ((F0)(img + 0xA81940))(); readPlace(afterBuild); ++tick;
        float wx = lastApplied.pose.x + 32 * lastApplied.pose.sx; int who = fabsf(wx - 5) < .01f ? 0 : fabsf(wx + 1234.5f) < .01f ? 1 : 2;
        pipe.push_back({who, tick * 0.01f}); if (pipe.size() <= latency) return; Pic p = pipe.front(); pipe.pop_front(); if (dropPresent) return;
        int s = tick % 6; while (fe->GetCompletedValue() < busy[s]) Sleep(0);
        al[s]->Reset(); cl->Reset(al[s], nullptr); auto h = rh->GetCPUDescriptorHandleForHeapStart(); h.ptr += backIndex * step;
        // Left third dark, centre in the player's colour, minimap corner white, moving bar.
        float base[3][4] = {{.1f, .7f, .2f, 1}, {.8f, .2f, .1f, 1}, {.1f, .1f, .9f, 1}}; float* c = base[p.who];
        float c2[4] = {c[0], c[1], c[2], 1}; if (similar > 0 && p.who == 1) for (int i = 0; i < 3; ++i) c2[i] = base[0][i] * similar + c[i] * (1 - similar);
        cl->ClearRenderTargetView(h, c2, 0, nullptr); float white[4] = {1, 1, 1, 1}, dark[4] = {.05f, .05f, .05f, 1};
        D3D12_RECT map{0, (LONG)(H * .8f), (LONG)(W * .15f), (LONG)H}, bar{(LONG)(W * fmodf(p.t, 1)), 0, (LONG)(W * fmodf(p.t, 1)) + 12, (LONG)(H / 3)}; cl->ClearRenderTargetView(h, dark, 1, &bar); cl->ClearRenderTargetView(h, white, 1, &map);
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
    OwnPast(true);
    CHECK(Current() == Status::Live && n < 60, "live after %d frames", n); CHECK(!sawOther, "only P1's picture shows while starting");

    float px1 = -1200.3f, py1 = 700.1f; int badAim = 0, badEarly = 0, badLate = 0, badHead = 0, badHeap = 0, badFrames = 0, p2Frames = 0; float want[3]; bool count = false;
    auto same3 = [](const float* a, float x, float y, float z) { return fabsf(a[0] - x) < .01f && fabsf(a[1] - y) < .01f && fabsf(a[2] - z) < .01f; };
    float last1[3] = {}; auto tickGame = [&](bool still = false) {
        float at[3]; readPlace(at); if (count && !wipe && !same3(at, last1[0], last1[1], last1[2])) ++badAim;
        if (!still) { px1 += .013f; py1 -= .021f; } in.p2.position.x = -1234.5f; in.p2.position.y += .01f; Publish(in);
        Cam c{}; c.pose.a[0][0] = 1; c.pose.a[1][1] = 1; c.pose.a[2][2] = 1; short sx = (short)lroundf(px1 / 32), sy = (short)lroundf(py1 / 32); c.pose.x = px1 - 32 * sx; c.pose.y = py1 - 32 * sy; c.pose.z = 35; c.pose.sx = sx; c.pose.sy = sy; c.fov = 50;
        last1[0] = px1; last1[1] = py1; last1[2] = 35; float p2y = in.p2.position.y; callPublish(&c); float early[3]; readPlace(early); float heap[3]; memcpy(heap, heapCopy, 12); frame();
        float wx = lastApplied.pose.x + 32 * lastApplied.pose.sx; const bool p2 = fabsf(wx + 1234.5f) < .01f; p2Frames += p2 && count; const float ex = p2 ? -1234.5f : px1, ey = p2 ? p2y : py1, ez = p2 ? 33 : 35;
        float head; memcpy(&head, img + 0xA951450, 4); if (!count) return; ++badFrames; badEarly += !same3(early, ex, ey, ez); badLate += !same3(lateHair, ex, ey, ez); badHead += head != 0; badHeap += !same3(heap, ex, ey, ez); };
    auto fresh = [&] { badAim = badEarly = badLate = badHead = badHeap = badFrames = p2Frames = 0; count = true; };
    fresh(); for (int i = 0; i < 20; ++i) tickGame(); CHECK(badLate == 10 && !badAim, "without it, P2's hair is placed by P1's camera (%d of %d frames)", badLate, badFrames);
    // His game: hair is still placed shortly after the build, sound some way into the next update.
    int farBad = 0, farSeen = 0; bool farOn = false; int hairBad = 0, soundBad = 0, seenP2 = 0, seesP2 = 0, turnBad = 0, p1Turn = 0; float sawHead = 0;
    auto run = [&](int frames, bool measure) { hairBad = soundBad = seenP2 = seesP2 = turnBad = p1Turn = 0; for (int i = 0; i < frames; ++i) {
        count = false; const float p2y = in.p2.position.y + .01f; tickGame();
        const float x = lastApplied.pose.x + 32 * lastApplied.pose.sx; const bool p2 = fabsf(x + 1234.5f) < .01f; seenP2 += p2;
        if (measure && farOn) { ++farSeen; const auto* q_ = (const coop_scene::Place*)coop_far_place; farBad += !q_ || (p2 ? fabsf(q_->world(0) - px1) > .02f || fabsf(q_->world(1) - py1) > .03f || q_->z != 35 : fabsf(q_->world(0) + 1234.5f) > .02f || fabsf(q_->world(1) - p2y) > .03f || q_->z != 33); }
        const bool hair = p2 ? same3(afterBuild, -1234.5f, p2y, 33) && same3(lateHair, -1234.5f, p2y, 33) : same3(afterBuild, px1, py1, 35);
        Sleep(11); Publish(in); float sound[3]; readPlace(sound); float head; memcpy(&head, img + 0xA951450, 4);
        if (measure) { hairBad += !hair; soundBad += !same3(sound, px1, py1, 35); turnBad += head != 0; if (p2) seesP2 += fabsf(headAtBuild) > .5f; else p1Turn += headAtBuild != 0; } } };
    run(4, false); run(40, true); CHECK(hairBad == 20 && !soundBad, "off: hair wrong in P2's half, sound fine (%d, %d)", hairBad, soundBad);
    struct { coop_scene::Mode mode; const char* name; bool sound; } ways[]{{coop_scene::Mode::Deep, "way 4", false}, {coop_scene::Mode::Most, "way 1", true}, {coop_scene::Mode::More, "way 2", true}, {coop_scene::Mode::Nearly, "way 3", true}};
    for (const bool all : {false, true}) { SeeEveryone(all); for (const auto& way : ways) { PlaceWorld(way.mode); run(30, false); run(40, true);
        CHECK(seenP2 == 20 && hairBad <= (0), "%s: hair right for both players (%d wrong of 40)", way.name, hairBad); CHECK((soundBad <= (way.mode == coop_scene::Mode::Nearly ? 10 : 0)) == way.sound, "%s: sound %s (%d)", way.name, soundBad ? "wanders" : "stays with P1", soundBad);
        CHECK(seesP2 == (all ? 20 : 0) && !p1Turn && !turnBad, "%s: P2's direction in %d of 20 of his frames, never in P1's (%d) nor left behind (%d)", way.name, seesP2, p1Turn, turnBad); } }
    in.p1Busy = true; run(10, false); run(40, true); CHECK(!seesP2 && !hairBad, "P1 aims: his direction stays"); in.p1Busy = false;
    PlaceWorld(coop_scene::Mode::Off); run(10, false); run(40, true); CHECK(seesP2 == 20 && !turnBad && !soundBad, "hair fix off: P2 still sees everyone, P1 keeps his place and direction");
    SeeEveryone(false); PlaceWorld(coop_scene::Mode::Deep); run(620, false);
    { const auto before = logs.size(); CHECK(WatchReaders() && !WatchReaders(), "the sound check starts, once"); run(260, false); Sleep(400); int lines = 0; bool done = false; for (auto i = before; i < logs.size(); ++i) { lines += logs[i].find("called by") != std::string::npos; done |= logs[i].find("sound check: done") != std::string::npos; } CHECK(done && lines >= 2, "and reports who reads the place (%d)", lines); run(40, true); CHECK(!hairBad, "all as before afterwards"); }
    { using namespace coop_far; const unsigned char ask[] = {0xC5,0xF9,0x6F,0x05,0x88,0x1E,0x10,0x05, 0xC5,0xF9,0x69,0xC8, 0xC5,0xF1,0x72,0xE1,0x10, 0xC5,0xF8,0x5B,0xC9, 0xC5,0xF1,0xC6,0xC9,0x03, 0xC4,0xE2,0x79,0x98,0x0D,0x8D,0xEB,0x22,0x01, 0xC5,0xF8,0x29,0x09, 0xC3}; memcpy(img + kGetter, ask, sizeof(ask));
      for (auto& c : sites) { img[c.back - 5] = (char)0xE8; int rel = (int)(kGetter - c.back); memcpy(img + c.back - 4, &rel, 4); }
      FarDetail(Way::First); farOn = true; run(6, false); farBad = farSeen = 0; run(40, true); CHECK(farSeen == 40 && !farBad && !hairBad, "between two frames, detail is told where the next one's player is (%d wrong of %d)", farBad, farSeen);
      Cam c{}; c.pose.a[0][0] = c.pose.a[1][1] = c.pose.a[2][2] = 1; c.pose.x = 5; c.fov = 50; callPublish(&c); CHECK(!coop_far_place, "and from the next camera on it goes by that one"); run(6, false); FarDetail(Way::Off); farOn = false; run(6, false); CHECK(!coop_far_place, "off: nobody is told anything"); }
    { PlaceWorld(coop_scene::Mode::Deep); SeeEveryone(true); run(20, false); auto other = [&](float* o) { memcpy(o, img + 0xA9514A0, 12); }; int right = 0, wrong = 0, theirs = 0; auto look = [&](int n2) { right = wrong = theirs = 0; for (int i = 0; i < n2; ++i) { count = false; tickGame(); float o[3], m[3]; other(o); readPlace(m); const bool p2 = fabsf(lastApplied.pose.x + 32 * lastApplied.pose.sx + 1234.5f) < .01f; if (p2) { right += same3(o, px1, py1, 35) && fabsf(m[0] + 1234.5f) < .01f; theirs += fabsf(o[0] + 1234.5f) < .01f; } else wrong += !same3(o, px1, py1, 35); } };
      look(40); CHECK(theirs == 20 && !wrong, "ears: the copy that the sound goes by has P2's place in his frames (%d)", theirs);
      SteadySound(true, true, "pA9514A0"); const DWORD since = GetTickCount(); while (GetTickCount() - since < 7000) { run(1, false); SteadySound(true, true, "pA9514A0"); }
      look(40); CHECK(right == 20 && !wrong, "ears: that one keeps P1's place, the main one still has P2's (%d of 20, %d wrong)", right, wrong); run(40, true); CHECK(!hairBad, "ears: and the hair is still right (%d)", hairBad);
      SteadySound(false, false, ""); look(40); CHECK(theirs == 20 && !wrong, "ears: off, as before"); SeeEveryone(false); }
    PlaceWorld(coop_scene::Mode::Off); run(4, false); run(40, true); CHECK(hairBad == 20 && !soundBad, "off again: as before");
    PlaceWorld(coop_scene::Mode::More); SeeEveryone(true); run(4, false);
    auto byte = [](unsigned at) { return (unsigned char)img[at]; };
    OwnLighting(true); CHECK(byte(0x22af09) == 0x66 && byte(0x22a3ea) == 0x1f && byte(0x358e471) == 0xc1 && byte(0x358e487) == 0xc6 && byte(0x22a3e8) == 0x55 && byte(0x22a3ec) == 0x66, "separate lighting changes its four places and nothing beside them");
    OwnLighting(false); CHECK(byte(0x22af0a) == 0x84 && byte(0x22a3ea) == 0x44 && byte(0x358e470) == 0x8b && byte(0x358e48b) == 0x03, "and puts them back");
    img[0xabbe2e0] = 1; tickGame(); CHECK(Current() == Status::Idle, "the game's pause menu ends the split at the next picture, without the script"); img[0xabbe2e0] = 0; CHECK(Start(&api, logfn, why), "and it can start again"); for (int i = 0; i < 80 && Current() != Status::Live; ++i) tickGame(); CHECK(Current() == Status::Live, "live again");
    OwnLighting(true); run(4, false); Stop(); CHECK(byte(0x22af0a) == 0x84 && byte(0x358e487) == 0x35, "leaving split screen puts them back too");
    OwnLighting(true); CHECK(byte(0x22af0a) == 0x84, "nothing outside split screen");
    count = false; tickGame(); tickGame(); fresh(); for (int i = 0; i < 10; ++i) tickGame(); CHECK(!badAim && !badLate, "split off: all P1's");
    for (int i = 0; i < 12; ++i) tickGame();
    CHECK(dev->GetDeviceRemovedReason() == S_OK, "device healthy");
    { static std::vector<std::string> said; api.log = [](const char* m) { said.push_back(m); printf("     %s\n", m); }; api.native_init = [](uint64_t) {}; api.native_push64 = [](uint64_t) {}; api.native_call = []() -> uint64_t* { return nullptr; };
      const shvi_api* t = KeepNotes(&api); t->native_init(0x1111); t->native_push64(7); t->native_push64(8); t->native_call(); t->native_init(0x2222); t->native_call();
      // mov rax,[rdi]; ret inside the fake game, with an address nothing is at.
      put(0x2000, {0x48, 0x8B, 0x07, 0xC3}); static bool back = false; auto h = AddVectoredExceptionHandler(0, [](EXCEPTION_POINTERS* i) -> LONG { if (i->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH; i->ContextRecord->Rip += 3; back = true; return EXCEPTION_CONTINUE_EXECUTION; });
      auto fn = (uint64_t (*)(uint64_t))(img + 0x2000); __asm__ __volatile__("call *%0" : : "r"(fn), "D"(0x12345670ull) : "rax", "memory"); RemoveVectoredExceptionHandler(h); DropNotes();
      bool named = false, asked = false; for (auto& l : said) { named |= l.find("C0000005 at 2000") != std::string::npos; asked |= l.find("0000000000002222") != std::string::npos && l.find("0000000000001111(7)") != std::string::npos; } CHECK(back && named && asked, "a crash leaves notes and goes its way"); }
    { // A request whose inner function trips: the request's own function carries on, gives its lock back and returns.
      static std::vector<std::string> said; said.clear(); api.log = [](const char* m) { said.push_back(m); printf("     %s\n", m); };
      // outer 0x3000: push rsi; sub rsp,0x20; mov rsi,rcx; lock inc [rsi]; call 0x3040; lock dec [rsi]; mov [rsi+8],rax; add rsp,0x20; pop rsi; ret
      put(0x3000, {0x56, 0x48,0x83,0xEC,0x20, 0x48,0x89,0xCE, 0xF0,0xFF,0x06, 0xE8,0x30,0,0,0, 0xF0,0xFF,0x0E, 0x48,0x89,0x46,0x08, 0x48,0x83,0xC4,0x20, 0x5E, 0xC3});
      // middle 0x3040: push rsi; sub rsp,0x20; xor esi,esi; call 0x3080; mov rax,[rax+0x20]; add rsp,0x20; pop rsi; ret     leaf 0x3080: xor eax,eax; ret
      put(0x3040, {0x56, 0x48,0x83,0xEC,0x20, 0x31,0xF6, 0xE8,0x34,0,0,0, 0x48,0x8B,0x40,0x20, 0x48,0x83,0xC4,0x20, 0x5E, 0xC3});
      put(0x3080, {0x31,0xC0,0xC3});
      put(0x3100, {0x01,0x05,0x02,0x00, 0x05,0x32, 0x01,0x60}); // alloc 0x20 at 5, push rsi at 1
      static RUNTIME_FUNCTION table[2] = {{0x3000, 0x301D, {0x3100}}, {0x3040, 0x3056, {0x3100}}}; RtlAddFunctionTable(table, 2, (DWORD64)img);
      static struct { volatile int lock; int pad; volatile uint64_t out; } cell; static int calls; static bool atLeaf; calls = 0;
      api.native_init = [](uint64_t) {}; api.native_push64 = [](uint64_t) {};
      api.native_call = []() -> uint64_t* { ++calls; cell.out = 77; ((uint64_t (*)(void*))(img + 0x3000))((void*)&cell); static uint64_t r[2]; r[0] = 5; return r; };
      const shvi_api* t = KeepNotes(&api); bool fine = true;
      for (int i = 0; i < 5; ++i) { t->native_init(0x3333); t->native_push64(1); auto* r = t->native_call(); fine &= r && cell.lock == 0 && r[0] == (i < 3 ? 5u : 0u) && (i >= 3 || cell.out == 0); }
      CHECK(fine, "a request that trips inside the game gives its lock back and returns"); CHECK(calls == 3, "and after three times it rests"); Sleep(10200); t->native_init(0x3333); t->native_push64(1); t->native_call(); CHECK(calls == 4 && cell.lock == 0, "then it is tried again");
      t->native_init(0x4444); t->native_call(); CHECK(calls == 5 && cell.lock == 0, "other requests still are"); DropNotes(); (void)atLeaf; RtlDeleteFunctionTable(table);
      // A second lock further in, taken by whoever called the one that trips: that one has to be given back too.
      put(0x3200, {0x56, 0x48,0x83,0xEC,0x20, 0x48,0x89,0xCE, 0xF0,0xFF,0x46,0x04, 0xE8,0x2F,0xFE,0xFF,0xFF, 0xF0,0xFF,0x4E,0x04, 0x48,0x83,0xC4,0x20, 0x5E, 0xC3});
      put(0x3280, {0x56, 0x48,0x83,0xEC,0x20, 0x48,0x89,0xCE, 0xF0,0xFF,0x06, 0xE8,0x70,0xFF,0xFF,0xFF, 0xF0,0xFF,0x0E, 0x48,0x89,0x46,0x08, 0x48,0x83,0xC4,0x20, 0x5E, 0xC3});
      static RUNTIME_FUNCTION deeper[4] = {{0x3000, 0x301D, {0x3100}}, {0x3040, 0x3056, {0x3100}}, {0x3200, 0x321B, {0x3100}}, {0x3280, 0x329D, {0x3100}}}; RtlAddFunctionTable(deeper, 4, (DWORD64)img); cell.lock = cell.pad = 0;
      api.native_call = []() -> uint64_t* { ++calls; ((uint64_t (*)(void*))(img + 0x3280))((void*)&cell); static uint64_t r[2]; r[0] = 5; return r; };
      t = KeepNotes(&api); t->native_init(0x5555); auto* r = t->native_call(); CHECK(r && r[0] == 5 && cell.lock == 0 && cell.pad == 0, "a lock taken further in is given back as well (%d %d)", cell.lock, cell.pad); DropNotes(); }
    Shutdown(); CHECK(!cb, "callback removed"); coreDirect = 0; ((F0)(img + 0xA81940))(); CHECK(coreDirect == 1 && lastApplied.pose.x == 5, "hooks removed, bridge intact");
    CHECK(dev->GetDeviceRemovedReason() == S_OK, "device healthy"); printf(bad ? "FAILED %d\n" : "ALL OK\n", bad); return bad != 0;
}
