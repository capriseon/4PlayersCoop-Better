// Included by coop_split.cpp, inside its private namespace, before the code that shows the pictures.
// 3x frame generation (coop_triple.h). FSR 3 makes one picture in the middle of two and nothing else, so the ones at a third
// and at two thirds are that one, moved a sixth of the way back and on: with his own motion, and so little that hardly
// anything comes out from behind something else. They go up between two frames of the game, from a thread of the mod's own,
// through the window's Present like the game's. The overlay then calls the mod just as it does for a frame of the game.
namespace triple {

constexpr char kNudgeShader[] = R"(
Texture2D<float4> Mid : register(t0);     // FSR's, halfway.
Texture2D<float4> Now : register(t1);     // His new picture and the one before.
Texture2D<float4> Before : register(t2);
Texture2D<float2> Motion : register(t3);  // From his new picture back to the one before, in pixels of these two.
Texture2D<float> Depth : register(t4);    // Closer is larger.
RWTexture2D<float4> Early : register(u0);
RWTexture2D<float4> Late : register(u1);
SamplerState smooth : register(s0);
cbuffer Frame : register(b0) { float2 used; };
static float2 size;
// What is closest around there is what will be seen there.
float2 back(float2 uv) {
    const int2 mid = int2(clamp(uv * used, 0, used - 1));
    static const int2 around[5] = {int2(0, 0), int2(1, 1), int2(-1, 1), int2(1, -1), int2(-1, -1)};
    int2 best = mid;
    float most = -1;
    [unroll] for (int i = 0; i < 5; ++i) {
        const int2 at = clamp(mid + around[i], 0, int2(used) - 1);
        const float d = Depth.Load(int3(at, 0));
        if (d > most) most = d, best = at;
    }
    return Motion.Load(int3(best, 0)) / used;
}
float3 sharp(float2 uv) {
    const float2 spot = uv * size, mid = floor(spot - 0.5) + 0.5, f = spot - mid;
    const float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
    const float2 a = (mid - 1) / size, b = (mid + w2 / w12) / size, c = (mid + 2) / size;
    const float3 sum = Mid.SampleLevel(smooth, float2(b.x, a.y), 0).rgb * w12.x * w0.y + Mid.SampleLevel(smooth, float2(a.x, b.y), 0).rgb * w0.x * w12.y +
                       Mid.SampleLevel(smooth, b, 0).rgb * w12.x * w12.y + Mid.SampleLevel(smooth, float2(c.x, b.y), 0).rgb * w3.x * w12.y +
                       Mid.SampleLevel(smooth, float2(b.x, c.y), 0).rgb * w12.x * w3.y;
    return max(sum / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y), 0);
}
// What did not change at all does not move: his weapon, the map, a panel of the game's.
bool still(int2 at) {
    static const int2 around[5] = {int2(0, 0), int2(2, 0), int2(-2, 0), int2(0, 2), int2(0, -2)};
    [unroll] for (int i = 0; i < 5; ++i) {
        const int3 there = int3(clamp(at + around[i], 0, int2(size) - 1), 0);
        const float3 off = abs(Now.Load(there).rgb - Before.Load(there).rgb);
        if (max(off.r, max(off.g, off.b)) > 0.016) return false;
    }
    return true;
}
float3 at_time(float2 uv, float when) {
    // Where on his new picture is it that has come by here at that moment?
    float2 from = uv - back(uv) * (1 - when);
    from = uv - back(from) * (1 - when);
    const float2 moved = back(from) * (when - 0.5);
    const float2 pixels = moved * size;
    if (dot(pixels, pixels) < 0.0025) return Mid.SampleLevel(smooth, uv, 0).rgb;
    return sharp(uv + moved);
}
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    Mid.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) return;
    size = float2(width, height);
    [branch] if (still(int2(id.xy))) {
        const float4 same = float4(Mid.Load(int3(id.xy, 0)).rgb, 1);
        Early[id.xy] = same, Late[id.xy] = same;
        return;
    }
    const float2 uv = (id.xy + 0.5) / size;
    Early[id.xy] = float4(at_time(uv, 1.0 / 3), 1);
    Late[id.xy] = float4(at_time(uv, 2.0 / 3), 1);
}
)";

struct Nudge {
    Com<ID3D12Device> device;
    Com<ID3D12RootSignature> root;
    Com<ID3D12PipelineState> pass;
    Com<ID3D12DescriptorHeap> heap;
    UINT step = 0, next = 0;
    static constexpr UINT kSets = 32, kPer = 7;

    bool make(ID3D12Device* on) {
        if (pass && device.get() == on) return true;
        pass.reset();
        device.hold(on);
        using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
        using SerializeFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
        const HMODULE compiler = LoadLibraryW(L"d3dcompiler_47.dll"), runtime = LoadLibraryW(L"d3d12.dll");
        const auto compile = compiler ? reinterpret_cast<CompileFn>(reinterpret_cast<void*>(GetProcAddress(compiler, "D3DCompile"))) : nullptr;
        const auto serialize = runtime ? reinterpret_cast<SerializeFn>(reinterpret_cast<void*>(GetProcAddress(runtime, "D3D12SerializeRootSignature"))) : nullptr;
        if (!compile || !serialize) return false;
        Com<ID3DBlob> shader, errors, signature;
        if (FAILED(compile(kNudgeShader, sizeof(kNudgeShader) - 1, "coop_nudge", nullptr, nullptr, "main", "cs_5_0", 0, 0, reinterpret_cast<ID3DBlob**>(shader.out()),
                           reinterpret_cast<ID3DBlob**>(errors.out()))) || !shader) {
            log("split screen: the 3x shader did not compile: %.180s", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
            return false;
        }
        const D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 0, 0, 5}};
        D3D12_ROOT_PARAMETER given[2]{};
        given[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        given[0].DescriptorTable = {2, ranges};
        given[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        given[1].Constants = {0, 0, 2};
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        const D3D12_ROOT_SIGNATURE_DESC layout{2, given, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        if (FAILED(serialize(&layout, D3D_ROOT_SIGNATURE_VERSION_1, reinterpret_cast<ID3DBlob**>(signature.out()), reinterpret_cast<ID3DBlob**>(errors.out()))) || !signature ||
            FAILED(on->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), __uuidof(ID3D12RootSignature), root.out()))) return false;
        const D3D12_DESCRIPTOR_HEAP_DESC room{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSets * kPer, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        if (FAILED(on->CreateDescriptorHeap(&room, __uuidof(ID3D12DescriptorHeap), heap.out()))) return false;
        step = on->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_COMPUTE_PIPELINE_STATE_DESC state{};
        state.pRootSignature = root.get();
        state.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};
        return SUCCEEDED(on->CreateComputePipelineState(&state, __uuidof(ID3D12PipelineState), pass.out()));
    }
    // `from`: the one in the middle, his new picture, the one before, motion and depth.
    void record(ID3D12GraphicsCommandList* list, const std::array<ID3D12Resource*, 5>& from, const std::array<ID3D12Resource*, 2>& to, DXGI_FORMAT format, UINT width, UINT height,
                float usedWidth, float usedHeight) {
        const UINT set = next++ % kSets * kPer;
        D3D12_SHADER_RESOURCE_VIEW_DESC read{};
        read.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        read.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        read.Texture2D.MipLevels = 1;
        for (UINT i = 0; i < 5; ++i) {
            read.Format = i < 3 ? format : i == 3 ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R32_FLOAT;
            device->CreateShaderResourceView(from[i], &read, cpu(heap.get(), set + i, step));
        }
        D3D12_UNORDERED_ACCESS_VIEW_DESC write{};
        write.Format = format;
        write.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        for (UINT i = 0; i < 2; ++i) device->CreateUnorderedAccessView(to[i], nullptr, &write, cpu(heap.get(), set + 5 + i, step));
        ID3D12DescriptorHeap* heaps[]{heap.get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetComputeRootSignature(root.get());
        list->SetPipelineState(pass.get());
        auto table = heap->GetGPUDescriptorHandleForHeapStart();
        table.ptr += static_cast<UINT64>(set) * step;
        list->SetComputeRootDescriptorTable(0, table);
        const float used[2]{usedWidth, usedHeight};
        list->SetComputeRoot32BitConstants(1, 2, used, 0);
        list->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
    }
} nudge;

// --- When they are shown ---------------------------------------------------------------------------------------------

std::atomic<bool> wanted{false}, showing{false};
bool refused = false;                       // For good: something it needs is not there.
std::array<std::array<Com<ID3D12Resource>, 2>, 2> thirds; // Of each player: a third and two thirds of the way.
std::array<bool, 2> have{};                 // They belong to his newest picture.

// What the game's last frame was put together from, to do it again with another picture in one half.
struct Scene {
    bool ready = false;
    std::uint64_t present = 0;
    int eye = 0;
    UINT first = 0, count = 0;
    OnwardConstants constants{};
} scene;

using IndexFn = UINT(WINAPI*)(IDXGISwapChain3*);
IndexFn nextIndex = nullptr;
void* indexAt = nullptr;
std::uintptr_t gameFrom = 0, gameTo = 0;    // VODKA's own code. The overlay and Windows ask as well, in the middle of a Present.
std::atomic<bool> stuck{false};             // Two of them waited for each other.
std::mutex turnMutex;                       // Held while a picture of ours goes up. Whoever asks for the next one waits.
coop_triple::Turns turns;                   // Under turnMutex.
IDXGISwapChain3* chain = nullptr;           // The game's. Only compared, or used within a moment of its last frame.

struct Job {
    std::uint64_t present = 0;
    double atMs = 0.0, everyMs = 0.0;
    float send[2]{};
    UINT index = 0;
    IDXGISwapChain3* on = nullptr;
};
std::mutex jobMutex;
Job job;                                    // Under jobMutex.
HANDLE thread = nullptr, go = nullptr;
std::atomic<bool> quit{false};
std::atomic<DWORD> threadId{0};
std::atomic<int> tick{0};                   // Which one of the two is going up.
std::atomic<int> went{0}, closed{0}, failed{0};
std::atomic<long long> insideUs{0};

coop_triple::Pacer pacer;                   // From here on only touched where pictures are shown.
coop_triple::Judge judge;
double lastFrameMs = 0.0, frameMs = 0.0;
int waitedFor = 0, askedAgain = 0;
std::uint64_t retryAtMs = 0;

// When the card was done with each of them.
struct Clock {
    static constexpr UINT kFrames = 16;
    Com<ID3D12QueryHeap> marks;
    Graphics::Buffer read;
    UINT64 perSecond = 0;
    struct Of { std::uint64_t present = 0, done = 0; bool has[3]{}; };
    std::array<Of, kFrames> of{};

    bool make(Graphics& g) {
        if (marks) return true;
        const D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, kFrames * 3, 0};
        if (FAILED(g.queue->GetTimestampFrequency(&perSecond)) || !perSecond || FAILED(g.device->CreateQueryHeap(&desc, __uuidof(ID3D12QueryHeap), marks.out())) ||
            !make_buffer(g.device.get(), D3D12_HEAP_TYPE_READBACK, kFrames * 3 * sizeof(UINT64), read)) {
            marks.reset();
            return false;
        }
        return true;
    }
    void mark(Graphics& g, ID3D12GraphicsCommandList* list, std::uint64_t present, int which) {
        if (!marks) return;
        auto& mine = of[present % kFrames];
        if (mine.present != present) mine = {present, 0, {}};
        const UINT at = static_cast<UINT>(present % kFrames) * 3 + static_cast<UINT>(which);
        list->EndQuery(marks.get(), D3D12_QUERY_TYPE_TIMESTAMP, at);
        list->ResolveQueryData(marks.get(), D3D12_QUERY_TYPE_TIMESTAMP, at, 1, read.resource.get(), at * sizeof(UINT64));
        mine.has[which] = true;
        mine.done = g.fenceLast + 1;
    }
    // Where between the frame `present` and the next one its two came out, from 0 to 1.
    std::optional<std::array<float, 2>> between(const Graphics& g, std::uint64_t present) const {
        const auto &a = of[present % kFrames], &b = of[(present + 1) % kFrames];
        if (a.present != present || b.present != present + 1 || !a.has[0] || !a.has[1] || !a.has[2] || !b.has[0] || !g.done(a.done) || !g.done(b.done)) return std::nullopt;
        const auto* t = static_cast<const UINT64*>(read.mapped);
        const auto at = [&](std::uint64_t p, int i) { return t[p % kFrames * 3 + static_cast<UINT>(i)]; };
        const UINT64 from = at(present, 0), to = at(present + 1, 0);
        if (to <= from || (to - from) * 2 > perSecond) return std::nullopt;
        const auto part = [&](int i) { return static_cast<float>(static_cast<double>(static_cast<INT64>(at(present, i) - from)) / static_cast<double>(to - from)); };
        return std::array<float, 2>{part(1), part(2)};
    }
    void drop() {
        marks.reset();
        read = {};
        of = {};
    }
} card;

UINT WINAPI on_index(IDXGISwapChain3* self) {
    const auto from = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    // Ours, and the overlay's, which comes with the overlay's own lock held.
    // Windows asks as well, inside a Present and with its own lock held, which the thread of ours may be waiting for: that
    // froze the game on 23 December. So only VODKA itself is made to wait, and nobody for ever.
    if (GetCurrentThreadId() == threadId.load() || from < gameFrom || from >= gameTo) return nextIndex(self);
    std::unique_lock lock(turnMutex, std::try_to_lock);
    for (const auto since = GetTickCount64(); !lock;) {
        Sleep(0);
        if (lock.try_lock()) break;
        if (GetTickCount64() - since < 400) continue;
        stuck = true, showing = false;
        return nextIndex(self);
    }
    const UINT index = nextIndex(self);
    if (self == chain) turns.asked(index);
    return index;
}

void refuse(const char* why) {
    if (std::exchange(refused, true)) return;
    showing = false;
    log("split screen: FSR stays at 2x: %s", why);
}

// One of the two in between goes up. The overlay's hook calls present() on this thread, and that puts it together.
// `follows`: the first one went up, so the game's own frame is up as well. Says whether this one did.
bool send(const Job& mine, int which, bool follows) {
    do {
        {
            std::lock_guard lock(turnMutex);
            {
                std::lock_guard inner(jobMutex);
                if (quit || job.present != mine.present || !showing.load() || status.load() != Status::Live) return false;
            }
            if (turns.open()) {
                ++closed;
                return false; // The game's next one is as good as there.
            }
            // Its own frame has to be up first. The window moves on to its next picture with that.
            if (follows || nextIndex(mine.on) != mine.index) {
                DXGI_SWAP_CHAIN_DESC1 desc{};
                mine.on->GetDesc1(&desc);
                tick = which;
                const auto start = clock_ms();
                const HRESULT hr = mine.on->Present(0, desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING ? DXGI_PRESENT_ALLOW_TEARING : 0);
                insideUs += static_cast<long long>((clock_ms() - start) * 1000.0);
                tick = 0;
                if (FAILED(hr)) ++failed;
                return SUCCEEDED(hr);
            }
        }
        Sleep(1);
    } while (clock_ms() < mine.atMs + std::max(mine.everyMs * 0.95, 8.0));
    ++closed;
    return false;
}

DWORD WINAPI run(void*) {
    threadId = GetCurrentThreadId();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* high resolution */, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    std::uint64_t last = 0;
    bool up = false;
    while (!quit) {
        WaitForSingleObject(go, INFINITE);
        for (int which = 1; which <= 2 && !quit;) {
            Job mine;
            {
                std::lock_guard lock(jobMutex);
                mine = job;
            }
            if (mine.present != last) last = mine.present, which = 1, up = false;
            if (!mine.on) break;
            const double due = mine.atMs + mine.everyMs * mine.send[which - 1], left = due - clock_ms();
            if (left > 0.05 && timer) {
                LARGE_INTEGER wait{};
                wait.QuadPart = -static_cast<LONGLONG>(left * 10000.0);
                SetWaitableTimer(timer, &wait, 0, nullptr, nullptr, FALSE);
                const HANDLE both[]{go, timer};
                if (WaitForMultipleObjects(2, both, FALSE, 200) == WAIT_OBJECT_0) continue; // A new frame of the game's.
            }
            up = send(mine, which, which > 1 && up);
            ++which;
        }
    }
    if (timer) CloseHandle(timer);
    return 0;
}

bool attach(IDXGISwapChain3* on) {
    if (indexAt) return true;
    if (!gameTo) {
        const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* head = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<std::uintptr_t>(dos->e_lfanew));
        gameFrom = base, gameTo = base + head->OptionalHeader.SizeOfImage;
    }
    constexpr int kIndexSlot = 36; // IDXGISwapChain3::GetCurrentBackBufferIndex.
    void* const at = (*reinterpret_cast<void***>(on))[kIndexSlot];
    log("split screen: first use of FSR 3x");
    void* next = nullptr;
    auto result = MH_CreateHook(at, reinterpret_cast<void*>(&on_index), &next);
    nextIndex = reinterpret_cast<IndexFn>(next);
    if (result == MH_OK) result = MH_EnableHook(at);
    if (result != MH_OK) {
        MH_DisableHook(at);
        refuse(MH_StatusToString(result));
        return false;
    }
    indexAt = at;
    go = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    quit = false;
    thread = go ? CreateThread(nullptr, 0, &run, nullptr, 0, nullptr) : nullptr;
    if (!thread) refuse("it could not be started");
    return thread != nullptr;
}

bool fit(Graphics& g) {
    if (thirds[0][0]) return true;
    D3D12_HEAP_PROPERTIES place{};
    place.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = g.width, desc.Height = g.height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = g.format;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    const auto state = static_cast<D3D12_RESOURCE_STATES>(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    for (auto& mine : thirds)
        for (auto& one : mine)
            if (FAILED(g.device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, __uuidof(ID3D12Resource), one.out()))) {
                for (auto& all : thirds)
                    for (auto& some : all) some.reset(); // Not in use yet.
                return false;
            }
    return true;
}
void put_away(Graphics& g) {
    have = {};
    for (auto& mine : thirds)
        for (auto& one : mine)
            if (one) g.retired.emplace_back(g.fenceLast + 1, std::move(one));
}

// A frame of the game's is about to be put together. Says whether it is one with three pictures to it.
bool begin(Graphics& g, const shvi_present_info& info, bool splitting) {
    auto* const on = static_cast<IDXGISwapChain3*>(info.swap_chain);
    const auto ms = clock_ms();
    const float since = lastFrameMs > 0.0 ? static_cast<float>(ms - lastFrameMs) : 0.0f;
    lastFrameMs = ms;
    if (!wanted.load() || refused || !splitting) {
        showing = false;
        if (indexAt) {
            std::lock_guard lock(jobMutex);
            job = {};
        }
        return false;
    }
    if (!attach(on)) return false;
    bool sure;
    int missed;
    {
        // Whoever holds it in a Present of ours may be waiting for the overlay's lock, which this thread has. That cannot be
        // once the game asked for the window's next picture, but only then. So it is tried and never waited for.
        std::unique_lock lock(turnMutex, std::try_to_lock);
        for (int i = 0; i < 2000 && !lock; ++i) YieldProcessor(), static_cast<void>(lock.try_lock());
        if (!lock) {
            showing = false;
            return false;
        }
        if (chain != on) chain = on, turns = {};
        else turns.shows(info.back_buffer_index);
        sure = turns.sure(), missed = turns.missed();
    }
    if (!sure) {
        showing = false;
        if (++waitedFor == 900) log("split screen: FSR 3x is still waiting: the window's next picture was not asked for before %d frames", missed);
        if (waitedFor >= 3000) refuse("it is not known when the game draws to the window");
        return false;
    }
    if (stuck.load()) {
        refuse("two pictures waited for each other");
        return false;
    }
    if (failed.load() >= 3) {
        refuse("the window did not take the pictures in between");
        return false;
    }
    if (since > 1.0f && since < 150.0f) frameMs = frameMs > 0.0 ? frameMs + (std::clamp(static_cast<double>(since), frameMs * 0.6, frameMs * 1.7) - frameMs) * 0.15 : since;
    card.make(g);
    if (session.present > 6)
        if (const auto came = card.between(g, session.present - 5)) pacer.learn((*came)[0], (*came)[1]);
    using Answer = coop_triple::Judge::Answer;
    if (judge.answer() != Answer::Asking && judge.answer() != Answer::Yes) {
        showing = false;
        if (askedAgain >= 3 || GetTickCount64() < retryAtMs) return false;
        ++askedAgain;
        judge.again(), pacer.recount();
    }
    if (judge.frame(since, went.exchange(0), pacer)) {
        const auto answer = judge.answer();
        const char* const what = answer == Answer::Yes ? "3x stays" : answer == Answer::Slower ? "back to 2x, the game gets slower with it" :
            answer == Answer::Uneven ? "back to 2x, the pictures come out in bunches" : "back to 2x, there is hardly ever room for them";
        log("split screen: FSR 3x: %s. The game's frames take %.0f%% as long, %.0f%% of the pictures went up (%d found no room), the longest gap is %.0f%% of a frame, sent at %.0f%% and %.0f%%, %.2f ms each",
            what, judge.cost() * 100.0f, judge.sent() * 100.0f, closed.exchange(0), pacer.widest() * 100.0f, pacer.send(1) * 100.0f, pacer.send(2) * 100.0f,
            static_cast<double>(insideUs.exchange(0)) / 1000.0 / std::max(1.0, static_cast<double>(judge.sent()) * 2.0 * coop_triple::Judge::kFrames * coop_triple::Judge::kRounds));
        if (answer != Answer::Yes) retryAtMs = GetTickCount64() + 90000ull * static_cast<unsigned>(askedAgain + 1);
    }
    const bool on3 = judge.on() && nudge.make(g.device.get()) && fit(g);
    if (judge.on() && !on3) refuse("not enough video memory");
    if (showing.exchange(on3) != on3 && !on3) have = {};
    return on3;
}

struct Way { ID3D12Resource *motion, *depth; float usedWidth, usedHeight; };
// FSR has just made the one in the middle.
ID3D12Resource* spread(Graphics& g, ID3D12GraphicsCommandList* list, int eye, ID3D12Resource* mid, const Way& flow) {
    const auto p = static_cast<std::size_t>(eye);
    const auto kRead = static_cast<D3D12_RESOURCE_STATES>(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    const auto kDraw = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, kWrite = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    auto &early = thirds[p][0], &late = thirds[p][1];
    const D3D12_RESOURCE_BARRIER open[]{change(early.get(), kRead, kWrite), change(late.get(), kRead, kWrite), change(g.frames[p].get(), kDraw, kRead), change(g.earlier[p].get(), kDraw, kRead)};
    const D3D12_RESOURCE_BARRIER shut[]{change(early.get(), kWrite, kRead), change(late.get(), kWrite, kRead), change(g.frames[p].get(), kRead, kDraw), change(g.earlier[p].get(), kRead, kDraw)};
    list->ResourceBarrier(4, open);
    nudge.record(list, {mid, g.frames[p].get(), g.earlier[p].get(), flow.motion, flow.depth}, {early.get(), late.get()}, g.format, g.width, g.height, flow.usedWidth, flow.usedHeight);
    list->ResourceBarrier(4, shut);
    have[p] = true;
    return early.get();
}

// The picture for a player's half in the game's frame (0) or one of the two after it. Null is his real one.
ID3D12Resource* pick(int which, int player, int eye) {
    const auto p = static_cast<std::size_t>(player);
    if (!have[p]) return nullptr;
    const auto part = coop_triple::part(which, player == eye);
    return part == coop_triple::Part::Real ? nullptr : thirds[p][part == coop_triple::Part::Early ? 0 : 1].get();
}

// Which of the two is going up on this thread, or 0 for a frame of the game's.
int extra() { return threadId.load() && GetCurrentThreadId() == threadId.load() ? tick.load() : 0; }

// The game's frame is recorded. The two after it can be sent once it is up.
void end(const shvi_present_info& info) {
    if (!go) return;
    {
        std::lock_guard lock(jobMutex);
        job = {session.present, clock_ms(), frameMs, {pacer.send(1), pacer.send(2)}, info.back_buffer_index, static_cast<IDXGISwapChain3*>(info.swap_chain)};
    }
    SetEvent(go);
}

// Before the callback goes: the thread may be on its way into it.
void stop() {
    wanted = showing = false;
    if (thread) {
        quit = true;
        SetEvent(go);
        if (WaitForSingleObject(thread, 3000) == WAIT_OBJECT_0) {
            CloseHandle(thread);
            CloseHandle(go);
            thread = go = nullptr;
            threadId = 0;
        }
    }
    if (indexAt) {
        MH_DisableHook(indexAt);
        Sleep(20);
        MH_RemoveHook(indexAt);
        indexAt = nullptr;
    }
    job = {};
    turns = {};
    chain = nullptr;
    scene = {};
}

} // namespace triple
