// Each player's own last frame, for everything the game builds up over time (coop_past.h). Included by coop_split.cpp.
//
// All of the title's pictures change use through ID3D12GraphicsCommandList7::Barrier (VODKA, larp-gpu barriers.rs),
// so watching that call and the order the lists are sent in shows which picture is written when, and how it is left.
// At the end of a frame the picture just written is kept for its player, and the other player's last one is put in
// its place, because the next frame, his, is going to read it. The game's own idea of the last camera has to be his
// as well: on_apply_view sees to that. Both or neither.
namespace past {

using coop_past::Finder;
using coop_past::Shape;
using coop_past::finished;
using coop_past::tiny;

// Not in every compiler's d3d12.h.
struct TextureBarrier {
    UINT32 syncBefore, syncAfter, accessBefore, accessAfter, layoutBefore, layoutAfter;
    ID3D12Resource* resource;
    UINT32 firstLevel, levels, firstSlice, slices, firstPlane, planes;
    UINT32 flags;
};
static_assert(sizeof(TextureBarrier) == 64);
struct BarrierGroup {
    UINT32 type, count; // 1 is textures.
    const TextureBarrier* textures;
};
static_assert(sizeof(BarrierGroup) == 16);
constexpr GUID kList7{0xdd171223, 0x8b61, 0x4769, {0x90, 0xe3, 0x16, 0x0c, 0xcd, 0xe4, 0xe2, 0xc1}};
constexpr std::size_t kBarrierSlot = 80, kExecuteSlot = 10;
constexpr UINT32 kSyncAll = 0x1, kSyncCopy = 0x200, kAccessCommon = 0, kAccessCopyDest = 0x400, kAccessCopySource = 0x800;
constexpr UINT32 kLayoutCopySource = 7, kLayoutCopyDest = 8;

using BarrierFn = void(STDMETHODCALLTYPE*)(void*, UINT32, const BarrierGroup*);
using ExecuteFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
BarrierFn nextBarrier = nullptr;
ExecuteFn nextExecute = nullptr;
void *barrierAt = nullptr, *executeAt = nullptr;

struct Note {
    const void* at;
    Shape shape;
    UINT32 layout;
    bool write, whole;
    UINT32 before;
    UINT32 parts; // Which levels, one bit each, when it is not all of it.
};
struct Pair {
    std::array<const void*, 2> at{};              // Written by P1's frames, by P2's. Twice the same when it is one picture.
    Com<ID3D12Resource> kept;                     // The last one of whoever did not draw the latest frame.
    int whose = -1;
    std::uint64_t keptAt = 0, usedAt = 0;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
};
// To trade the picture just written for the one that was kept, a third is needed. One of each kind does for all pairs.
struct Spare {
    Shape shape;
    Com<ID3D12Resource> at;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    std::uint64_t usedAt = 0;
};
std::atomic<bool> wanted{false}, watching{false};
std::atomic<bool> listening{false}; // Only whose frame is sent last (ran_for), whether or not anything is handed over.
bool handing = false;               // What `wanted` was at the last frame.
bool handed = false; // The picture just shown had its player's own last frame to go on from.
std::atomic<bool> storeOwn{false}, ownCamera{false}; // The bounced light is handed over as well. The game measures from the same player's last camera.
std::atomic<int> cameraTrust{0};    // Goes up while that works, and down when it does not.
// It may only have been a bad moment, as right after a menu. After a while it is tried again, a few times.
std::atomic<std::uint64_t> cameraAgainMs{0};
int cameraFails = 0;
void camera_failed() { cameraAgainMs = ++cameraFails < 6 ? GetTickCount64() + 10000ull * static_cast<unsigned>(cameraFails) : UINT64_MAX; }
std::mutex mutex;
std::unordered_map<const void*, std::vector<Note>> open; // By list, until it is sent.
Finder finder;
std::vector<Pair> pairs;
std::vector<Spare> spares;
int noRoom = 0; // Pictures that did not fit, in the latest frame.
int slipped = 0, twoAtOnce = 0, empties = 0, lost = 0, tellings = 0;
std::uint64_t toldAt = 0;
bool off = false, saidStep = false, deaf = false;
std::uint32_t outWidth = 1920, outHeight = 1080;
// Shadow maps and the like are square and belong to the world. Some are only drawn again every few frames, around the
// camera of that frame. How often, and in whose frames, goes to the log.
struct Shared {
    const void* at;
    Shape shape;
    UINT32 layout = 0, slices = 0;
    bool now = false;
    std::uint32_t writes = 0;
    std::array<int, 2> by{};
};
std::vector<Shared> sharedMaps;
// The store of the light that bounces around. It is made anew in every other frame only, and who says so is looked for:
// the ways there, a few different ones for each of these.
struct Way { std::array<std::uint32_t, 20> at{}; unsigned deep = 0; };
struct Maker { std::uint32_t width, height; std::array<Way, 4> ways{}; unsigned count = 0; std::uint32_t now = 0, writes = 0; };
std::array<Maker, 4> makers{{{2304, 576}, {1280, 2560}, {2048, 512}, {1280, 320}}};
void note_maker(const Shape& shape, const void*) { // With `mutex` held.
    for (auto& m : makers) {
        if (m.width != shape.width || m.height != shape.height) continue;
        m.now = 1;
        if (m.count >= m.ways.size()) continue;
        std::array<void*, 40> all{};
        const unsigned deep = RtlCaptureStackBackTrace(1, static_cast<DWORD>(all.size()), all.data(), nullptr);
        Way way;
        for (unsigned i = 0; i < deep && way.deep < way.at.size(); ++i) {
            const auto at = reinterpret_cast<std::uintptr_t>(all[i]);
            if (at >= image && at < image + 0x10000000) way.at[way.deep++] = static_cast<std::uint32_t>(at - image);
        }
        if (std::none_of(m.ways.begin(), m.ways.begin() + m.count, [&](const Way& w) { return w.at == way.at; })) m.ways[m.count++] = way;
    }
}
// Where all of it passes, the innermost first.
std::vector<std::uint32_t> maker_places() {
    std::lock_guard lock(mutex);
    std::vector<std::uint32_t> out;
    for (const auto& m : makers)
        for (unsigned w = 0; w < m.count; ++w)
            for (unsigned i = 0; i < m.ways[w].deep; ++i)
                if (std::find(out.begin(), out.end(), m.ways[w].at[i]) == out.end()) out.push_back(m.ways[w].at[i]);
    return out;
}
void tell_makers() { // With `mutex` held.
    for (const auto& m : makers) {
        for (unsigned w = 0; w < m.count; ++w) {
            std::string words;
            for (unsigned i = 0; i < m.ways[w].deep; ++i) {
                char one[16];
                std::snprintf(one, sizeof(one), " %X", m.ways[w].at[i]);
                words += one;
            }
            log("split screen: light store %ux%u is written in %08X from%s", m.width, m.height, m.writes, words.empty() ? " outside the game's own code" : words.c_str());
        }
        if (!m.count) log("split screen: light store %ux%u was not seen", m.width, m.height);
    }
}
std::array<int, 2> sharedFrames{};
int calm = 0, most = 0, copied = 0, ran = 0, said = 0;
std::uint64_t presents = 0, bytes = 0;
// Other queues work side by side with the one frames are shown on. They wait for the copies.
struct Queue {
    Com<ID3D12CommandQueue> at;
    bool behind = false;
    Com<ID3D12Fence> fence; // One each: a fence that several queues raise could go backwards.
    std::uint64_t last = 0;
};
std::vector<Queue> queues;
ID3D12CommandQueue* mainQueue = nullptr;
Com<ID3D12Fence> fence;
std::uint64_t fenceLast = 0;
bool copiesOut = false;
// Where in the order of the lists the upscaler ran, and for whom. It tells whether a frame is really over when it
// is shown, or whether part of the next one has been sent already.
std::unordered_map<const void*, int> scaled;
int scaledFor = -1, sent = 0, scaledAt = 0, inStep = 0, outOfStep = 0;
double scaledPart = 0.0;

void upscaled(const void* list, bool p2) {
    if (!watching.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(mutex);
    if (scaled.size() < 256) scaled[list] = p2 ? 1 : 0;
}

// The player whose frame was sent last, going by the order the lists were really sent in. -1 when that is not known.
int ran_for() {
    if (!watching.load(std::memory_order_relaxed)) return -1;
    std::lock_guard lock(mutex);
    return scaledFor;
}

void give_up(const char* why) {
    off = true;
    ownCamera = false;
    log("split screen: separate shadows are off (%s)", why);
}

bool is_write(UINT32 layout) {
    switch (layout) {
        case 2: case 3: case 4: case 8: case 20: case 23: case 26: case 29: return true;
        default: return false;
    }
}
// Can be used on the queue the pictures are shown on.
bool reachable(UINT32 layout) { return layout <= 8 || (layout >= 18 && layout <= 23); }

// The parts of a small stack of levels that a barrier is about. 0 when that cannot be told apart.
UINT32 parts_of(const Shape& shape, const TextureBarrier& b) {
    const UINT32 slices = shape.volume ? 1u : shape.depth, all = shape.levels * slices;
    if (all > 16 || b.firstPlane) return 0;
    if (!b.levels) return b.firstLevel < all ? 1u << b.firstLevel : 0;
    UINT32 out = 0;
    const UINT32 from = shape.volume ? 0 : b.firstSlice, to = shape.volume ? 1 : std::min(slices, from + std::min(b.slices, slices));
    for (UINT32 s = from; s < to; ++s)
        for (UINT32 l = b.firstLevel; l < shape.levels && l - b.firstLevel < b.levels; ++l) out |= 1u << (l + s * shape.levels);
    return out;
}

void STDMETHODCALLTYPE on_barrier(void* list, UINT32 count, const BarrierGroup* groups) {
    Inside guard;
    nextBarrier(list, count, groups);
    if (!watching.load(std::memory_order_relaxed) || !wanted.load(std::memory_order_relaxed) || !groups) return;
    std::array<Note, 24> notes;
    std::size_t used = 0;
    const auto flush = [&] {
        if (!used) return;
        std::lock_guard lock(mutex);
        auto& kept = open[list];
        if (kept.size() < 4096) kept.insert(kept.end(), notes.begin(), notes.begin() + static_cast<std::ptrdiff_t>(used));
        used = 0;
    };
    for (UINT32 g = 0; g < count; ++g) {
        if (groups[g].type != 1 || !groups[g].textures) continue;
        for (UINT32 i = 0; i < groups[g].count; ++i) {
            const auto& b = groups[g].textures[i];
            if (!b.resource) continue;
            const auto desc = b.resource->GetDesc();
            if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D && desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE3D) continue;
            if (desc.SampleDesc.Count != 1) continue;
            const Shape shape{static_cast<std::uint32_t>(desc.Width), desc.Height, desc.DepthOrArraySize, desc.MipLevels, static_cast<std::uint32_t>(desc.Format),
                              desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? 1u : 0u};
            if (said < 2 && shape.width >= 256 && shape.height >= 256 && !of_a_view(shape, static_cast<float>(outWidth) / static_cast<float>(outHeight)) && is_write(b.layoutAfter)) {
                std::lock_guard lock(mutex);
                auto it = std::find_if(sharedMaps.begin(), sharedMaps.end(), [&](const Shared& m) { return m.at == b.resource; });
                if (it == sharedMaps.end() && sharedMaps.size() < 256) it = sharedMaps.insert(sharedMaps.end(), Shared{b.resource, shape});
                note_maker(shape, b.resource); // Before the list can be full: that is how it was missed on 23 December.
                if (it != sharedMaps.end()) it->now = true, it->layout = b.layoutAfter, it->slices |= b.levels && b.slices && b.firstSlice < 32 ? ((b.slices >= 32 ? 0xFFFFFFFFu : (1u << b.slices) - 1) << b.firstSlice) : 0;
            }
            if (!tiny(shape) && !coop_past::screen_probes(shape) && !(storeOwn.load(std::memory_order_relaxed) && coop_past::light_store(shape)) && (!of_a_view(shape, static_cast<float>(outWidth) / static_cast<float>(outHeight)) || finished(shape, outWidth, outHeight) || shape.width > outWidth)) continue; // Larger ones are menus and signs.
            const std::uint32_t all = shape.levels * (shape.volume ? 1u : shape.depth);
            // No level count: `firstLevel` is one subresource, or all of them.
            const bool whole = all == 1 || (!b.levels ? b.firstLevel == 0xFFFFFFFFu : b.firstLevel == 0 && b.levels >= shape.levels &&
                                                                                          (shape.volume || (b.firstSlice == 0 && b.slices >= shape.depth)));
            notes[used++] = {b.resource, shape, b.layoutAfter, is_write(b.layoutAfter), whole, b.flags & 1 ? Finder::kNothing : b.layoutBefore, whole ? 0u : parts_of(shape, b)};
            if (used == notes.size()) flush();
        }
    }
    flush();
}

void STDMETHODCALLTYPE on_execute(ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* lists) {
    Inside guard;
    if (watching.load(std::memory_order_relaxed) && lists) {
        std::lock_guard lock(mutex);
        if (queue != mainQueue && fence.get()) {
            auto it = std::find_if(queues.begin(), queues.end(), [&](const Queue& q) { return q.at.get() == queue; });
            if (it == queues.end()) {
                queues.emplace_back().at.hold(queue);
                it = std::prev(queues.end());
            }
            if (it->behind) {
                // Everything sent before now, the copies among it, comes first.
                if (std::exchange(copiesOut, false)) mainQueue->Signal(fence.get(), ++fenceLast);
                queue->Wait(fence.get(), fenceLast);
                it->behind = false;
            }
        }
        for (UINT i = 0; i < count; ++i) {
            ++sent;
            if (const auto mark = scaled.find(lists[i]); mark != scaled.end()) {
                scaledFor = mark->second;
                scaledAt = sent;
                scaled.erase(mark);
            }
            const auto it = open.find(lists[i]);
            if (it == open.end()) continue;
            for (const auto& note : it->second) finder.note(note.at, note.shape, note.layout, note.write, note.whole, note.before, note.parts);
            open.erase(it);
        }
    }
    nextExecute(queue, count, lists);
}

// The order lists are sent in, which is all that ran_for needs.
bool attach_queue(ID3D12CommandQueue* queue) {
    if (executeAt || deaf) return executeAt != nullptr;
    void* const execute = (*reinterpret_cast<void***>(queue))[kExecuteSlot];
    log("split screen: first use of the order frames are sent in");
    void* next = nullptr;
    auto result = MH_CreateHook(execute, reinterpret_cast<void*>(&on_execute), &next);
    nextExecute = reinterpret_cast<ExecuteFn>(next);
    if (result == MH_OK) result = MH_EnableHook(execute);
    if (result != MH_OK) {
        MH_DisableHook(execute);
        deaf = true;
        log("split screen: the order frames are sent in is not known (%s)", MH_StatusToString(result));
        return false;
    }
    executeAt = execute;
    return true;
}
bool attach(ID3D12GraphicsCommandList* list) {
    if (barrierAt) return true;
    void* list7 = nullptr;
    if (FAILED(list->QueryInterface(kList7, &list7)) || !list7) {
        give_up("this Windows has no list of that kind");
        return false;
    }
    void* const barrier = (*static_cast<void***>(list7))[kBarrierSlot];
    static_cast<IUnknown*>(list7)->Release();
    log("split screen: first use of the hooks for each player's own last frame");
    void* next = nullptr;
    auto result = MH_CreateHook(barrier, reinterpret_cast<void*>(&on_barrier), &next);
    nextBarrier = reinterpret_cast<BarrierFn>(next);
    if (result == MH_OK) result = MH_EnableHook(barrier);
    if (result != MH_OK) {
        MH_DisableHook(barrier);
        give_up(MH_StatusToString(result));
        return false;
    }
    barrierAt = barrier;
    return true;
}

void detach() {
    watching = false;
    ownCamera = false;
    if (barrierAt) MH_DisableHook(barrierAt);
    if (executeAt) MH_DisableHook(executeAt);
    barrierAt = executeAt = nullptr;
}

void forget(Graphics& g) {
    for (auto& pair : pairs)
        if (pair.kept.get()) g.retired.emplace_back(g.fenceLast + 1, std::move(pair.kept));
    for (auto& spare : spares)
        if (spare.at.get()) g.retired.emplace_back(g.fenceLast + 1, std::move(spare.at));
    pairs.clear();
    spares.clear();
    bytes = 0;
}

void stop(Graphics& g) {
    if (!watching.exchange(false) && !ownCamera.load()) return;
    ownCamera = false;
    std::lock_guard lock(mutex);
    open.clear();
    scaled.clear();
    scaledFor = -1;
    inStep = outOfStep = 0;
    scaledPart = 0.0;
    finder.clear();
    for (auto& q : queues) q.behind = false; // Kept: their fences may still be waited for.
    copiesOut = false;
    forget(g);
    calm = most = 0;
}

bool make_kept(ID3D12Device* device, const Finder::Picture& like, Com<ID3D12Resource>& out) {
    auto desc = static_cast<ID3D12Resource*>(const_cast<void*>(like.at))->GetDesc();
    desc.Alignment = 0;
    desc.Flags &= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    const auto info = device->GetResourceAllocationInfo(0, 1, &desc);
    if (info.SizeInBytes == UINT64_MAX || bytes + info.SizeInBytes > (500ull << 20)) return false;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr, __uuidof(ID3D12Resource), out.out()))) return false;
    bytes += info.SizeInBytes;
    return true;
}

void turn(void* list7, ID3D12Resource* picture, UINT32 from, UINT32 to) {
    const auto access = [](UINT32 layout) { return layout == kLayoutCopySource ? kAccessCopySource : layout == kLayoutCopyDest ? kAccessCopyDest : kAccessCommon; };
    const auto sync = [](UINT32 layout) { return layout == kLayoutCopySource || layout == kLayoutCopyDest ? kSyncCopy : kSyncAll; };
    if (from == to) return;
    TextureBarrier b{};
    b.syncBefore = sync(from), b.syncAfter = sync(to);
    b.accessBefore = access(from), b.accessAfter = access(to);
    b.layoutBefore = from, b.layoutAfter = to;
    b.resource = picture;
    b.firstLevel = 0xFFFFFFFFu;
    const BarrierGroup group{1, 1, &b};
    nextBarrier(list7, 1, &group);
}

void ready(ID3D12GraphicsCommandList* list, ID3D12Resource* picture, D3D12_RESOURCE_STATES& state, D3D12_RESOURCE_STATES want) {
    if (state == want) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Transition = {picture, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, state, want};
    list->ResourceBarrier(1, &b);
    state = want;
}

// A frame of `eye`'s is about to be shown: everything it drew has been sent, and nothing of the next one has.
void frame(Graphics& g, ID3D12GraphicsCommandList* list, int eye, std::uint32_t width, std::uint32_t height) {
    ++presents;
    handed = false;
    bool hand = wanted.load() && !off;
    if ((!hand && !listening.load()) || eye < 0 || (watching.load() && (width != outWidth || height != outHeight))) {
        stop(g);
        return;
    }
    if (!attach_queue(g.queue.get())) return;
    if (hand && !attach(list)) hand = false;
    std::lock_guard lock(mutex);
    if (hand && !fence.get() && FAILED(g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), fence.out()))) {
        give_up("no fence");
        hand = false;
    }
    if (!watching.load()) {
        outWidth = width, outHeight = height;
        mainQueue = g.queue.get();
        finder.clear();
        open.clear();
        handing = hand;
        watching = true;
        return;
    }
    if (!hand) {
        if (std::exchange(handing, false)) {
            ownCamera = false;
            open.clear();
            finder.clear();
            for (auto& q : queues) q.behind = false;
            copiesOut = false;
            forget(g);
            calm = most = 0;
        }
        scaledFor = -1;
        sent = scaledAt = 0;
        return;
    }
    if (!std::exchange(handing, true)) {
        finder.clear();
        open.clear();
        calm = most = 0;
    }
    const auto turned = finder.end(eye);
    slipped += turned == Finder::Turn::Slipped, twoAtOnce += turned == Finder::Turn::Two, empties += turned == Finder::Turn::Nothing;
    if (scaledFor >= 0) {
        (scaledFor == eye ? inStep : outOfStep) += 1;
        scaledPart += sent ? static_cast<double>(scaledAt) / sent : 0.0;
    }
    // What counts is how it goes lately: after a few dropped frames it used to stay off for minutes.
    if (inStep + outOfStep >= 90) inStep /= 2, outOfStep /= 2;
    for (auto& m : sharedMaps) {
        m.writes = m.writes << 1 | (m.now ? 1u : 0u);
        m.by[static_cast<std::size_t>(eye)] += std::exchange(m.now, false);
    }
    ++sharedFrames[static_cast<std::size_t>(eye)];
    for (auto& m : makers) m.writes = m.writes << 1 | std::exchange(m.now, 0u);
    const bool over = scaledFor == eye;
    scaledFor = -1;
    sent = scaledAt = 0;
    const int found = finder.pairs() + finder.steady();
    if (finder.frames() == 90 && said < 4)
        log("split screen: %d pictures keep their contents. The upscaler ran for the player on screen in %d frames, for the other in %d, after %.0f%% of the lists", finder.steady(),
            inStep, outOfStep, inStep + outOfStep ? scaledPart * 100.0 / (inStep + outOfStep) : 0.0);
    if (finder.frames() == 90 && said < 4) {
        ++said;
        log("split screen: %zu pictures as wide as the screen, %d of them in pairs that the players share, %d written by every frame", finder.pictures().size(), found * 2, finder.every());
        int tinies = 0, keptTinies = 0;
        for (const auto& p : finder.pictures())
            if (tiny(p.shape)) ++tinies, keptTinies += p.history();
        log("split screen: %d tiny pictures (how bright it was), %d of them kept for each player", tinies, keptTinies);
        std::string probes;
        for (const auto& p : finder.pictures()) {
            if (!coop_past::screen_probes(p.shape) || probes.size() > 400) continue;
            char one[96];
            std::snprintf(one, sizeof(one), " %ux%u levels %u writes %06X %s;", p.shape.width, p.shape.height, p.shape.levels, p.writes & 0xFFFFFFu,
                          p.partner ? "one for each" : p.steady ? "kept for each" : !p.whole ? "in parts" : !p.even ? "left unevenly" : "not kept");
            probes += one;
        }
        log("split screen: the screen's own little maps of light:%s", probes.empty() ? " none seen" : probes.c_str());
        if (said <= 2) {
            int maps = 0;
            for (const auto& m : sharedMaps)
                if ((m.writes & 0xFFFF) == 0xAAAA || (m.writes & 0xFFFF) == 0x5555 || ++maps <= 24)
                    log("split screen: shared map %ux%ux%u levels %u format %u%s, layout %u, parts %X, writes %08X, in %d of P1's %d frames and %d of P2's %d", m.shape.width, m.shape.height, m.shape.depth, m.shape.levels,
                        m.shape.format, m.shape.volume ? " volume" : "", m.layout, m.slices, m.writes, m.by[0], sharedFrames[0], m.by[1], sharedFrames[1]);
        }
        if (said <= 2) tell_makers();
        sharedMaps.clear();
        sharedFrames = {};
        int lines = 0;
        for (const auto& p : finder.pictures()) {
            if (!p.history() && p.layout == Finder::kNothing) continue; // Scratch.
            if (++lines > 90) break;
            log("split screen: picture %ux%ux%u levels %u format %u%s writes %06X side %d order %d layout %u%s%s", p.shape.width, p.shape.height, p.shape.depth, p.shape.levels,
                p.shape.format, p.shape.volume ? " volume" : "", p.writes & 0xFFFFFFu, p.side, p.order, p.layout, p.steady ? " kept" : p.partner ? " paired" : "", p.shown ? " shown" : !p.whole ? " in parts" : p.even ? "" : " uneven");
        }
    }
    // Some come and go with what is on the screen: water, smoke, a blurred background. Most of them gone at once is
    // something else, and the camera then has to go back as well.
    calm = found && found * 2 >= most ? calm + 1 : 0;
    most = calm ? std::max(found, most - (presents % 8 == 0 ? 1 : 0)) : 0;
    // Without the upscaler there is nothing to tell by, and the order is taken as it seems.
    const bool aligned = inStep + outOfStep < 15 || inStep > outOfStep * 4;
    if (!aligned && !std::exchange(saidStep, true)) log("split screen: separate shadows wait, a frame is not over when it is shown (%d, %d)", inStep, outOfStep);
    if (cameraTrust.load() < -60 && GetTickCount64() >= cameraAgainMs.load()) cameraTrust = 0;
    const bool work = aligned && calm > 20 && cameraTrust.load() > -60;
    if (work && !ownCamera.exchange(true)) log("split screen: first use of each player's own last frame (%d pictures)", found);
    if (!work && ownCamera.exchange(false)) {
        if (++lost <= 40) log("split screen: each player's own last frame has to be found again (%d pictures, calm %d, %d in step and %d not, trust %d)", found, calm, inStep, outOfStep, cameraTrust.load());
    }
    if (ownCamera.load()) {
        void* list7 = nullptr;
        if (SUCCEEDED(list->QueryInterface(kList7, &list7)) && list7) {
            // Work on other queues that these pictures come from has to be over.
            for (auto& q : queues) {
                if (!q.fence.get() && FAILED(g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), q.fence.out()))) continue;
                q.at->Signal(q.fence.get(), ++q.last);
                g.queue->Wait(q.fence.get(), q.last);
                q.behind = true;
            }
            noRoom = 0;
            for (auto& p : finder.pictures()) {
                if (!p.written || !p.even || !reachable(p.layout) || (!p.steady && (p.side != eye || !p.partner))) continue;
                const std::array<const void*, 2> at{p.steady ? p.at : eye ? p.partner : p.at, p.steady ? p.at : eye ? p.at : p.partner};
                auto pair = std::find_if(pairs.begin(), pairs.end(), [&](const Pair& x) { return x.at == at || (x.at[0] == at[1] && x.at[1] == at[0]); });
                if (pair == pairs.end()) {
                    Pair made;
                    made.at = at;
                    if (pairs.size() >= 128 || !make_kept(g.device.get(), p, made.kept)) {
                        ++noRoom;
                        continue;
                    }
                    pairs.push_back(std::move(made));
                    pair = std::prev(pairs.end());
                }
                pair->at = at; // They change owners when a turn slips.
                auto spare = std::find_if(spares.begin(), spares.end(), [&](const Spare& x) { return x.shape == p.shape; });
                if (spare == spares.end()) {
                    Spare made;
                    made.shape = p.shape;
                    if (!make_kept(g.device.get(), p, made.at)) {
                        ++noRoom;
                        continue;
                    }
                    spares.push_back(std::move(made));
                    spare = std::prev(spares.end());
                }
                pair->usedAt = spare->usedAt = presents;
                auto* picture = static_cast<ID3D12Resource*>(const_cast<void*>(p.at));
                turn(list7, picture, p.layout, kLayoutCopySource);
                ready(list, spare->at.get(), spare->state, D3D12_RESOURCE_STATE_COPY_DEST);
                list->CopyResource(spare->at.get(), picture);
                if (over && pair->whose == 1 - eye && presents - pair->keptAt <= 3) {
                    turn(list7, picture, kLayoutCopySource, kLayoutCopyDest);
                    ready(list, pair->kept.get(), pair->state, D3D12_RESOURCE_STATE_COPY_SOURCE);
                    list->CopyResource(picture, pair->kept.get());
                    turn(list7, picture, kLayoutCopyDest, p.layout);
                } else {
                    turn(list7, picture, kLayoutCopySource, p.layout);
                }
                std::swap(pair->kept, spare->at);
                std::swap(pair->state, spare->state);
                pair->whose = eye;
                pair->keptAt = presents;
                copiesOut = true;
                ++copied;
            }
            static_cast<IUnknown*>(list7)->Release();
            handed = over;
        }
        if (++ran == 600) log("split screen: each player's own last frame: %d pictures handed over in %d frames, %llu MB, %zu other queues, %d did not fit", copied, ran, bytes >> 20, queues.size(), noRoom);
    }
    if (presents - toldAt >= 3600) {
        if (toldAt && ++tellings <= 40)
            log("split screen: turns: %d slipped, %d came as two at once, %d empty, found again %d times; %zu pictures, %llu MB, %d did not fit", slipped, twoAtOnce, empties, lost, pairs.size(), bytes >> 20, noRoom);
        toldAt = presents;
    }
    const auto let_go = [&](Com<ID3D12Resource>& kept) {
        if (!kept.get()) return;
        auto desc = kept->GetDesc();
        bytes -= std::min<std::uint64_t>(bytes, g.device->GetResourceAllocationInfo(0, 1, &desc).SizeInBytes);
        g.retired.emplace_back(g.fenceLast + 1, std::move(kept));
    };
    for (auto it = pairs.begin(); it != pairs.end();) {
        if (presents - it->usedAt < 30) {
            ++it;
            continue;
        }
        let_go(it->kept);
        it = pairs.erase(it);
    }
    for (auto it = spares.begin(); it != spares.end();) {
        if (presents - it->usedAt < 30) {
            ++it;
            continue;
        }
        let_go(it->at);
        it = spares.erase(it);
    }
    finder.begin();
    if (open.size() > 4096) open.clear(); // Lists that were never sent.
}

} // namespace past
