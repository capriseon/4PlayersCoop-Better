// The hand-over of last frames, on a pretend graphics card: pictures are single numbers.
#include "/home/claude/split/probe/coop_split.cpp"
#include <cstdio>
using namespace coop_split;
static int bad = 0; static char* img;
#define CHECK(c, ...) do { bool ok = (c); bad += !ok; printf(ok ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
struct Obj { void** vt; long refs = 1; };
static void* vtRes[32], *vtDev[80], *vtQ[32], *vtL[96], *vtF[16];
struct Res : Obj { D3D12_RESOURCE_DESC d{}; int value = 0; UINT32 layout = 0; };
struct Fence : Obj { UINT64 v = 0; };
struct Queue_ : Obj { int id = 0; };
static ULONG STDMETHODCALLTYPE addRef(Obj* o) { return ++o->refs; }
static ULONG STDMETHODCALLTYPE release(Obj* o) { return --o->refs; }
static HRESULT STDMETHODCALLTYPE qi(Obj* o, REFIID, void** out) { ++o->refs; *out = o; return S_OK; }
static D3D12_RESOURCE_DESC* STDMETHODCALLTYPE getDesc(Res* r, D3D12_RESOURCE_DESC* out) { *out = r->d; return out; }
static bool late = false, hidden = false;
static int made = 0, layoutErrors = 0, copies = 0, fenceBack = 0, signals = 0, waits = 0;
static HRESULT STDMETHODCALLTYPE createFence(void*, UINT64, D3D12_FENCE_FLAGS, REFIID, void** out) { auto* f = new Fence; f->vt = vtF; *out = f; return S_OK; }
static HRESULT STDMETHODCALLTYPE createRes(void*, const D3D12_HEAP_PROPERTIES*, D3D12_HEAP_FLAGS, const D3D12_RESOURCE_DESC* d, D3D12_RESOURCE_STATES, const D3D12_CLEAR_VALUE*, REFIID, void** out) { auto* r = new Res; r->vt = vtRes; r->d = *d; r->value = -999; ++made; *out = r; return S_OK; }
static D3D12_RESOURCE_ALLOCATION_INFO* STDMETHODCALLTYPE allocInfo(void*, D3D12_RESOURCE_ALLOCATION_INFO* o, UINT, UINT, const D3D12_RESOURCE_DESC* d) { o->SizeInBytes = d->Width * d->Height * 8; o->Alignment = 65536; return o; }
static UINT64 STDMETHODCALLTYPE completed(Fence* f) { return f->v; }
static int stateErrors = 0; static std::unordered_map<Res*, int> states;
static void STDMETHODCALLTYPE resBarrier(void*, UINT n, const D3D12_RESOURCE_BARRIER* b) { for (UINT i = 0; i < n; ++i) { auto* r = (Res*)b[i].Transition.pResource; if (states[r] != (int)b[i].Transition.StateBefore) ++stateErrors; states[r] = b[i].Transition.StateAfter; } }
static void STDMETHODCALLTYPE copyRes(void*, Res* to, Res* from) { ++copies; if (states.count(from) && states[from] != D3D12_RESOURCE_STATE_COPY_SOURCE) ++stateErrors; if (states.count(to) && states[to] != D3D12_RESOURCE_STATE_COPY_DEST) ++stateErrors; if (from->layout != 7 && from->layout != 0) ++layoutErrors; if (to->layout != 8 && to->layout != 0) ++layoutErrors; to->value = from->value; }
static HRESULT STDMETHODCALLTYPE qSignal(Queue_*, Fence* f, UINT64 v) { ++signals; if (v <= f->v) ++fenceBack; f->v = v; return S_OK; }
static HRESULT STDMETHODCALLTYPE qWait(Queue_*, Fence* f, UINT64 v) { ++waits; if (v > f->v) ++fenceBack; return S_OK; }
__attribute__((noinline)) static void STDMETHODCALLTYPE barrier(void*, UINT32 n, const past::BarrierGroup* g) { for (UINT32 i = 0; i < n; ++i) for (UINT32 k = 0; k < g[i].count; ++k) { auto& b = g[i].textures[k]; auto* r = (Res*)b.resource; if (r->layout != b.layoutBefore) ++layoutErrors; r->layout = b.layoutAfter; } }
__attribute__((noinline)) static void STDMETHODCALLTYPE execute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const*) { static volatile UINT sink; sink = n + (q != nullptr); }
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    MH_Initialize(); logLine = [](const char* m) { printf("     %s\n", m); };
    for (auto* v : {vtRes, vtDev, vtQ, vtL, vtF}) { v[0] = (void*)&qi; v[1] = (void*)&addRef; v[2] = (void*)&release; }
    vtRes[10] = (void*)&getDesc; vtDev[25] = (void*)&allocInfo; vtDev[27] = (void*)&createRes; vtDev[36] = (void*)&createFence; vtF[8] = (void*)&completed;
    vtQ[10] = (void*)&execute; vtQ[14] = (void*)&qSignal; vtQ[15] = (void*)&qWait; vtL[17] = (void*)&copyRes; vtL[26] = (void*)&resBarrier; vtL[80] = (void*)&barrier;
    Obj dev{vtDev}, present{vtL}, work{vtL}, side{vtL}; Queue_ q, q2; q.vt = q2.vt = vtQ;
    Graphics g; g.device.hold((ID3D12Device*)&dev); g.queue.hold((ID3D12CommandQueue*)&q);
    auto tex = [&](UINT w, UINT h, DXGI_FORMAT f, UINT32 layout = 1) { auto* r = new Res; r->vt = vtRes; r->d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; r->d.Width = w; r->d.Height = h; r->d.DepthOrArraySize = r->d.MipLevels = 1; r->d.SampleDesc.Count = 1; r->d.Format = f; r->layout = layout; return r; };
    // Two shadow histories of the same kind, a depth pair, one from the other queue, one every frame writes, and a square one that must stay as it is.
    Res* a[2] = {tex(1280, 720, DXGI_FORMAT_R16_FLOAT), tex(1280, 720, DXGI_FORMAT_R16_FLOAT)}; Res* b[2] = {tex(1280, 720, DXGI_FORMAT_R16_FLOAT), tex(1280, 720, DXGI_FORMAT_R16_FLOAT)};
    Res* d[2] = {tex(1280, 720, DXGI_FORMAT_R32G8X24_TYPELESS), tex(1280, 720, DXGI_FORMAT_R32G8X24_TYPELESS)}; Res* c[2] = {tex(640, 360, DXGI_FORMAT_R11G11B10_FLOAT), tex(640, 360, DXGI_FORMAT_R11G11B10_FLOAT)};
    Res* fin[2] = {tex(1920, 1080, DXGI_FORMAT_R8G8B8A8_UNORM), tex(1920, 1080, DXGI_FORMAT_R8G8B8A8_UNORM)}; Res* scr[2] = {tex(1920, 1080, DXGI_FORMAT_R16G16B16A16_FLOAT), tex(1920, 1080, DXGI_FORMAT_R16G16B16A16_FLOAT)};
    Res* st = tex(1280, 720, DXGI_FORMAT_R16G16_FLOAT); Res* ui = tex(3840, 2160, DXGI_FORMAT_R32G8X24_TYPELESS);
    Res* every = tex(1280, 720, DXGI_FORMAT_R8G8B8A8_UNORM); Res* sq[2] = {tex(1024, 1024, DXGI_FORMAT_R16_FLOAT), tex(1024, 1024, DXGI_FORMAT_R16_FLOAT)};
    using B = void (*)(void*, UINT32, const past::BarrierGroup*); using X = void (*)(void*, UINT, void**); 
    auto turn = [&](Obj& list, Res* r, UINT32 to) { past::TextureBarrier t{}; t.layoutBefore = r->layout; t.layoutAfter = to; t.resource = (ID3D12Resource*)r; t.firstLevel = ~0u; past::BarrierGroup gr{1, 1, &t}; ((B)list.vt[80])(&list, 1, &gr); };
    auto send = [&](Queue_& qu, Obj& list) { void* l[] = {&list}; ((X)qu.vt[10])(&qu, 1, l); };
    Res* li[2] = {tex(1280, 2560, DXGI_FORMAT_R11G11B10_FLOAT), tex(1280, 2560, DXGI_FORMAT_R11G11B10_FLOAT)}; int liOwn = 0, liOther = 0; bool store = false;
    past::wanted = true; int n = 0, wrong = 0, seen = 0, order = 0;
    auto frame = [&](int player, bool second = true) { // A picture's number: the player and the frame that wrote it.
        const int w = n & 1, id = player * 1000000 + n; auto check = [&](Res* r) { ++seen; if (r->value / 1000000 != player || r->value % 1000000 != n - 2) ++wrong; };
        for (auto* p : {a, b, d}) { check(p[!w]); turn(work, p[!w], 6); turn(work, p[w], p == d ? 4 : 3); p[w]->value = id + 0; if (p != d) turn(work, p[w], 1); }
        if (store) { const int v = li[!w]->value; if (v == player * 1000000 + n - 2) ++liOwn; else if (v == (!player) * 1000000 + n - 1) ++liOther; turn(work, li[!w], 6); turn(work, li[w], 3); li[w]->value = id; turn(work, li[w], 1); }
        check(st); turn(work, st, 8); st->value = id; turn(work, st, 1); turn(work, ui, 4); ui->value = id; turn(work, ui, 1);
        every->layout = ~0u; turn(work, every, 2); every->value = id; turn(work, every, 1); past::upscaled(&work, late ? !player : player); turn(work, sq[w], 3); sq[w]->value = id; turn(work, sq[w], 1);
        for (auto* p : {fin, scr}) { turn(work, p[w], 2); p[w]->value = id; turn(work, p[w], 0); }
        send(q, work);
        if (second) { check(c[!w]); turn(side, c[w], 3); c[w]->value = id; turn(side, c[w], 1); send(q2, side); }
        ++n; if (!hidden) past::frame(g, (ID3D12GraphicsCommandList*)&present, player, 1920, 1080); send(q, present); order += every->value != id; order += ui->value != id; order += sq[w]->value != id; order += fin[w]->value != id; order += scr[w]->value != id; };
    for (int i = 0; i < 60; ++i) frame(i & 1);
    CHECK(past::ownCamera.load(), "found within 60 frames (%d pairs)", past::finder.pairs()); CHECK(past::handed, "and says that the picture had its own last frame"); wrong = seen = 0;
    for (int i = 60; i < 200; ++i) frame(i & 1);
    CHECK(seen == 700 && !wrong, "each player reads his own last frame (%d wrong of %d)", wrong, seen);
    CHECK(!layoutErrors && !order, "every picture is left as the game expects it, others are untouched (%d, %d)", layoutErrors, order);
    CHECK(!stateErrors, "the kept ones are always ready for what is done with them (%d)", stateErrors); CHECK(made == 9 && !fenceBack && signals && waits, "9 kept pictures (%d), queues wait in order (%d, %d signals, %d waits)", made, fenceBack, signals, waits);
    { store = true; for (int i = 0; i < 40; ++i) frame(i & 1); liOwn = liOther = 0; for (int i = 0; i < 40; ++i) frame(i & 1); CHECK(liOther == 40 && !liOwn, "the bounced light's store is left alone (%d, %d)", liOwn, liOther);
      int dropped = 0; past::storeOwn = true; wrong = 0; for (int i = 0; i < 40; ++i) { frame(i & 1); dropped += !past::handed; } liOwn = liOther = 0; for (int i = 0; i < 60; ++i) { frame(i & 1); dropped += !past::handed; } CHECK(liOwn == 60 && !liOther && !dropped && !wrong, "apart, each builds on his own (%d, %d), and the rest goes on meanwhile (%d, %d)", liOwn, liOther, dropped, wrong);
      past::storeOwn = false; for (int i = 0; i < 6; ++i) { frame(i & 1); dropped += !past::handed; } liOwn = liOther = 0; for (int i = 0; i < 40; ++i) { frame(i & 1); dropped += !past::handed; } CHECK(liOther == 40 && !dropped && !wrong && !layoutErrors, "together again: one for both (%d, %d, %d)", liOwn, liOther, dropped); store = false; for (int i = 0; i < 40; ++i) frame(i & 1);
    }
    { // The screen's own little maps, and one written a level at a time. Both twice, in turns.
      auto levels = [&](UINT w, UINT h, DXGI_FORMAT f, UINT n) { auto* r = tex(w, h, f); r->d.MipLevels = (UINT16)n; return r; };
      Res* sp[2] = {levels(2048, 88, DXGI_FORMAT_R32_UINT, 4), levels(2048, 88, DXGI_FORMAT_R32_UINT, 4)}; Res* py[2] = {levels(1120, 624, DXGI_FORMAT_R11G11B10_FLOAT, 6), levels(1120, 624, DXGI_FORMAT_R11G11B10_FLOAT, 6)}; Res* half[2] = {levels(560, 312, DXGI_FORMAT_R11G11B10_FLOAT, 5), levels(560, 312, DXGI_FORMAT_R11G11B10_FLOAT, 5)};
      int own = 0, other = 0, lost = 0, mixed = 0; bool more = false;
      // Told of one level at a time. The pretend card only knows one layout for all of it, which is set with the last.
      auto part = [&](Res* r, UINT32 from, UINT32 to, UINT32 upTo, bool byIndex) { const auto keep = r->layout; for (UINT32 l = 0; l < upTo; ++l) { past::TextureBarrier t{}; t.layoutBefore = from; t.layoutAfter = to; t.resource = (ID3D12Resource*)r; t.firstLevel = l; if (!byIndex) t.levels = 1, t.slices = 1; r->layout = from; past::BarrierGroup gr{1, 1, &t}; ((B)work.vt[80])(&work, 1, &gr); } if (upTo < r->d.MipLevels) r->layout = keep; };
      auto play = [&](int frames) { for (int i = 0; i < frames; ++i) { const int player = n & 1, w = n & 1, id = player * 1000000 + n; for (auto* p : {sp, py}) { const int v = p[!w]->value; if (v == player * 1000000 + n - 2) ++own; else if (v == (!player) * 1000000 + n - 1) ++other; else ++lost; part(p[w], 1, 3, p[w]->d.MipLevels, p == sp); p[w]->value = id; part(p[w], 3, 1, p[w]->d.MipLevels, p == sp); }
          if (half[!w]->value != (!player) * 1000000 + n - 1) ++mixed; part(half[w], 1, 3, 5, false); half[w]->value = id; part(half[w], 3, 1, 4, false); half[w]->layout = 1; more = true; frame(player); } };
      play(60); own = other = lost = mixed = 0; play(100); CHECK(own == 200 && !other && !lost && more, "maps with several levels: each goes on from his own (%d, %d, %d)", own, other, lost);
      CHECK(!mixed && !layoutErrors, "one whose levels are left in different ways is not touched (%d, %d)", mixed, layoutErrors); for (int i = 0; i < 40; ++i) frame(i & 1); }
    // The same player twice: the turns swap over. One frame is off, and it goes on.
    { frame(1); const bool still = past::ownCamera.load(); frame(0); frame(1); wrong = seen = 0; for (int i = 0; i < 40; ++i) frame(i & 1); CHECK(still && past::ownCamera.load() && past::slipped >= 1 && !wrong && seen == 200, "a player twice in a row: right again after two frames (%d wrong of %d, %d slipped, %d found again)", wrong, seen, past::slipped, past::lost); }
    { hidden = true; frame(0); hidden = false; frame(1); frame(0); frame(1); wrong = seen = 0; for (int i = 0; i < 40; ++i) frame(i & 1); CHECK(past::ownCamera.load() && past::twoAtOnce >= 1 && !wrong && seen == 200, "a frame that is never shown: the same (%d wrong of %d, %d at once, %d found again)", wrong, seen, past::twoAtOnce, past::lost); }
    CHECK(!layoutErrors && !order && !stateErrors, "all of it left as it should be (%d %d %d)", layoutErrors, order, stateErrors);
    for (int i = 0; i < 60; ++i) frame(!(n & 1));
    // Pictures that go away are let go of.
    for (int i = 0; i < 40; ++i) frame(!(n & 1), false); CHECK(past::pairs.size() == 4, "a pair that is gone is forgotten (%zu left)", past::pairs.size());
    past::wanted = false; int before = copies; for (int i = 0; i < 20; ++i) frame(n & 1); CHECK(copies == before && past::pairs.empty() && !past::ownCamera.load() && !past::bytes, "off: nothing is copied or kept");
    past::wanted = true; late = true; for (int i = 0; i < 100; ++i) frame(n & 1); CHECK(copies == before && !past::ownCamera.load(), "part of the next frame is on its way already: hands off"); late = false;
    past::cameraTrust = -1000000; past::cameraAgainMs = UINT64_MAX; for (int i = 0; i < 100; ++i) frame(n & 1); CHECK(copies == before && !past::ownCamera.load(), "nothing is handed over when the camera could not be changed");
    { // The camera: showing a viewport a camera makes the one before it the last, as the game does.
      img = (char*)VirtualAlloc(nullptr, 0xABD0000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); image = (decltype(image))img; static int owner; void* o = &owner; memcpy(img + kMainViewportOwnerRva, &o, 8);
      const unsigned char call[] = {0x48,0x83,0xEC,0x28, 0xE8,0xE5,0x05,0xE5,0xFB, 0x48,0x83,0xC4,0x28,0xC3}; memcpy(img + 0x4A24896 - 4, call, sizeof(call));
      const unsigned char jmp[] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(img + 0x874E80, jmp, 6); void* to = (void*)&on_apply_view; memcpy(img + 0x874E86, &to, 8);
      static bool works = true; nextApplyView = [](void*, const EngineCameraInput* c) { char* rec = img + 0xA94BBB0 + 3 * 0x730; if (works) memcpy(rec + 0x1F0, rec + 0xF0, 12); float at[3] = {c->pose.position.world(0), c->pose.position.world(1), c->pose.position.world(2)}; memcpy(rec + 0xF0, at, 12); };
      alternate = true; int wrongCam = 0, looked = 0; auto play = [&](int from, int to) { for (int i = from; i < to; ++i) { FramePlan p; p.p2 = i & 1; p.frame = i; p.view = View::from_angles({-500.0f + i * .1f, 40, 12}, 1, 0, 60, 1.777f); plan = &p; EngineCameraInput c{}; c.fovDegrees = 50; c.pose.position = encode({100.0f + i * .2f, -70, 30});
        ((void (*)(void*, const EngineCameraInput*))(img + 0x4A24896 - 4))(&owner, &c); plan = nullptr; float at[3]; memcpy(at, img + 0xA94BBB0 + 3 * 0x730 + 0x1F0, 12); const float want = i & 1 ? -500.0f + (i - 2) * .1f : 100.0f + (i - 2) * .2f; ++looked; wrongCam += fabsf(at[0] - want) > .02f; } };
      past::cameraTrust = 0; past::ownCamera = false; play(1, 41); CHECK(wrongCam == 40, "without it the last camera is the other player's (%d of %d)", wrongCam, looked);
      past::ownCamera = true; wrongCam = looked = 0; play(41, 141); CHECK(!wrongCam && past::cameraTrust.load() == 60, "with it, it is his own (%d wrong of %d, trust %d)", wrongCam, looked, past::cameraTrust.load());
      works = false; past::cameraTrust = 0; play(141, 160); CHECK(!past::ownCamera.load() && past::cameraTrust.load() < -60, "a game that does not go along switches it off"); CHECK(past::cameraAgainMs.load() > GetTickCount64() + 5000 && past::cameraAgainMs.load() < GetTickCount64() + 11000, "and it is tried again later"); }
    past::detach(); CHECK(!layoutErrors && !fenceBack, "no errors at the end"); printf(bad ? "FAILED %d\n" : "ALL OK\n", bad); fflush(stdout); _Exit(bad != 0);
}
