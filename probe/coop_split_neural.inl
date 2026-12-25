// Included by coop_split.cpp, inside its private namespace, after coop_split_dlss.inl.
// DLSS 5 (VODKA's Neural Rendering) lights the finished picture and remembers what it did in the last one. The last one is
// the other player's here, so the light on everything was worked out anew from the wrong street in every frame. Each
// player gets a memory of his own: P1 keeps VODKA's, and P2 gets a second one that is made the same way.
namespace neural {

struct Made {
    void* first;           // VODKA's, P1's from now on.
    int feature;           // As what it was made.
    void* second = nullptr;
    bool fresh = true;
};
std::mutex mutex;          // Around `all`.
std::vector<Made> all;
std::atomic<bool> wanted{false}, showing{false};
std::atomic<int> lit{0}; // It worked on the picture that is about to be shown: 1 from one memory for both, 2 from his own.
bool attached = false, refused = false;
void *createAt = nullptr, *evaluateAt = nullptr, *releaseAt = nullptr;
sharp::CreateFn nextCreate = nullptr;
sharp::EvaluateFn nextEvaluate = nullptr;
sharp::ReleaseFn nextRelease = nullptr;
int counted[2]{}, unknown[2]{}, unsure = 0, lines = 0, differed = 0;
thread_local bool inside = false; // Making one asks for others on the way.

void refuse(const char* why) {
    if (std::exchange(refused, true)) return;
    showing = false;
    log("split screen: DLSS 5 stays shared by both of you: %s", why);
}

// How much of the card's memory is left for this program, in MB, or -1.
long long room(ID3D12GraphicsCommandList* list) {
    Com<ID3D12Device> device;
    if (FAILED(list->GetDevice(__uuidof(ID3D12Device), device.out()))) return -1;
    const HMODULE dxgi = GetModuleHandleW(L"dxgi.dll");
    using Factory = HRESULT(WINAPI*)(REFIID, void**);
    const auto make = dxgi ? reinterpret_cast<Factory>(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory1"))) : nullptr;
    Com<IDXGIFactory4> factory;
    Com<IDXGIAdapter3> card;
    if (!make || FAILED(make(__uuidof(IDXGIFactory4), factory.out())) || FAILED(factory->EnumAdapterByLuid(device->GetAdapterLuid(), __uuidof(IDXGIAdapter3), card.out()))) return -1;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if (FAILED(card->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) return -1;
    return (static_cast<long long>(info.Budget) - static_cast<long long>(info.CurrentUsage)) / 1048576;
}

std::uint32_t on_create(ID3D12GraphicsCommandList* list, int feature, void* params, void** handle) {
    if (inside) return nextCreate(list, feature, params, handle);
    inside = true;
    const auto result = nextCreate(list, feature, params, handle);
    inside = false;
    if (sharp::ok(result) && handle && *handle) {
        std::lock_guard lock(mutex);
        if (all.size() < 8) all.push_back({*handle, feature});
        if (lines++ < 8) log("split screen: DLSS 5 was made as feature %d", feature);
    }
    return result;
}

std::uint32_t on_evaluate(ID3D12GraphicsCommandList* list, const void* handle, const void* params, const void* progress) {
    if (inside) return nextEvaluate(list, handle, params, progress);
    // This happens right before a picture is shown, after everything of its frame was sent. So whoever's frame was sent last
    // is the one that is lit now. Without that: exactly one picture was made larger since the last one was shown. That one
    // goes by when the lists are written, which can be a frame ahead, and a wrong guess lights a half with the other's memory.
    const int asked = scaledCount.load() == 1 ? scaledLast.load() : -1, sent = past::ran_for(), player = sent >= 0 ? sent : asked;
    differed += sent >= 0 && asked >= 0 && sent != asked;
    lit = 1;
    if (!wanted.load() || refused || status.load() != Status::Live) {
        showing = false;
        return nextEvaluate(list, handle, params, progress);
    }
    std::lock_guard lock(mutex);
    const auto it = std::find_if(all.begin(), all.end(), [&](const Made& m) { return m.first == handle; });
    if (it == all.end()) {
        if (!std::exchange(unsure, 1)) log("split screen: DLSS 5 was made before the mod looked. Turn it off and on once with F10");
        return nextEvaluate(list, handle, params, progress);
    }
    if (player < 0) {
        const int times = scaledCount.load();
        ++unknown[times == 0 ? 0 : 1];
        if (++counted[0] == 600 && !counted[1]) refuse(unknown[0] > 300 ? "it works on the finished screen with both halves in it" : "it is not known whose picture it gets");
        return nextEvaluate(list, handle, params, progress);
    }
    ++counted[1];
    if (player == 0) {
        if (it->second) lit = 2;
        return nextEvaluate(list, handle, params, progress);
    }
    const sharp::Map map{const_cast<void*>(params)};
    if (!it->second) {
        const auto left = room(list);
        if (left >= 0 && left < 1200) {
            refuse("not enough video memory for a second one");
            return nextEvaluate(list, handle, params, progress);
        }
        void* second = nullptr;
        inside = true;
        const auto result = nextCreate(list, it->feature, const_cast<void*>(params), &second);
        inside = false;
        if (!sharp::ok(result) || !second) {
            char why[64];
            std::snprintf(why, sizeof(why), "a second one was refused, %08X", result);
            refuse(why);
            return nextEvaluate(list, handle, params, progress);
        }
        it->second = second, it->fresh = true;
        log("split screen: DLSS 5 remembers each player's picture by itself now (%lld MB were free)", left);
    }
    int before = 0;
    const bool had = map.get("DLSSNR.Reset", before);
    if (it->fresh) map.set("DLSSNR.Reset", 1);
    inside = true;
    const auto result = nextEvaluate(list, it->second, params, progress);
    inside = false;
    if (std::exchange(it->fresh, false)) map.set("DLSSNR.Reset", had ? before : 0);
    showing = sharp::ok(result);
    if (showing) lit = 2;
    static bool told = false;
    if (counted[1] >= 1200 && !std::exchange(told, true)) log("split screen: DLSS 5 for each: %d of %d pictures were not known, %d would have gone to the wrong player before, %lld MB are free", counted[0], counted[0] + counted[1], differed, room(list));
    if (!sharp::ok(result)) {
        refuse("P2's picture was refused");
        return nextEvaluate(list, handle, params, progress);
    }
    return result;
}

std::uint32_t on_release(void* handle) {
    if (inside) return nextRelease(handle);
    void* second = nullptr;
    {
        std::lock_guard lock(mutex);
        const auto it = std::find_if(all.begin(), all.end(), [&](const Made& m) { return m.first == handle; });
        if (it != all.end()) second = it->second, all.erase(it);
    }
    inside = true;
    if (second) nextRelease(second);
    const auto result = nextRelease(handle);
    inside = false;
    return result;
}

// From the first moment on, not only once the picture is split: it has to be seen how DLSS 5 is made. False: not there yet.
bool attach() {
    if (attached || refused) return true;
    const HMODULE module = GetModuleHandleW(L"nvngx_dlssnr.dll");
    if (!module) return false;
    const auto find = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(module, name)); };
    void *const create = find("NVSDK_NGX_D3D12_CreateFeature"), *const evaluate = find("NVSDK_NGX_D3D12_EvaluateFeature"), *const release = find("NVSDK_NGX_D3D12_ReleaseFeature");
    if (!create || !evaluate || !release) {
        refuse("this DLSS 5 is not known");
        return true;
    }
    attached = true;
    auto result = MH_Initialize();
    if (result == MH_ERROR_ALREADY_INITIALIZED) result = MH_OK;
    void *a = nullptr, *b = nullptr, *c = nullptr;
    if (result == MH_OK && (result = MH_CreateHook(create, reinterpret_cast<void*>(&on_create), &a)) == MH_OK) createAt = create;
    if (result == MH_OK && (result = MH_CreateHook(evaluate, reinterpret_cast<void*>(&on_evaluate), &b)) == MH_OK) evaluateAt = evaluate;
    if (result == MH_OK && (result = MH_CreateHook(release, reinterpret_cast<void*>(&on_release), &c)) == MH_OK) releaseAt = release;
    nextCreate = reinterpret_cast<sharp::CreateFn>(a), nextEvaluate = reinterpret_cast<sharp::EvaluateFn>(b), nextRelease = reinterpret_cast<sharp::ReleaseFn>(c);
    for (void* at : {releaseAt, createAt, evaluateAt})
        if (result == MH_OK) result = MH_EnableHook(at);
    if (result != MH_OK) {
        for (void* at : {createAt, evaluateAt, releaseAt})
            if (at) MH_DisableHook(at);
        refuse(MH_StatusToString(result));
    } else {
        log("split screen: DLSS 5 is there and watched");
    }
    return true;
}

void detach() {
    wanted = showing = false;
    for (void* at : {createAt, evaluateAt, releaseAt})
        if (at) MH_DisableHook(at);
}

} // namespace neural
