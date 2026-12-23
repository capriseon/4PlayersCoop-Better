// Included by coop_split.cpp, inside its private namespace, after coop_split_dlss.inl.
// AMD's FSR 3 frame generation, once for each player. The game draws the two in turn, so every other picture of a player's
// is missing. FSR makes it from the one before and the one after, with nothing but his own pictures, depth and motion.
// The one after has to be there first: he sees everything one frame of the game later than without.
//
// FSR is asked for the picture alone (no swap chain), so what is shown and when stays with the mod. The files are the ones
// in VODKA's "fsr" folder. The headers in "ffx" are AMD's, under the MIT licence.
namespace fsr {

struct Functions {
    PfnFfxCreateContext create = nullptr;
    PfnFfxDestroyContext destroy = nullptr;
    PfnFfxConfigure configure = nullptr;
    PfnFfxQuery query = nullptr;
    PfnFfxDispatch dispatch = nullptr;
} ffx;

// What the game writes over its picture stays where it is while the street behind it moves. FSR takes it along, and it
// smears. So words are taken out first: something bright that did not change, only a few pixels wide, among things that did.
// What is around them goes in their place, and alpha says where they were, to put the real ones back afterwards.
constexpr char kWordsShader[] = R"(
Texture2D<float4> Now : register(t0);
Texture2D<float4> Before : register(t1);
RWTexture2D<float4> Clean : register(u0);
static int2 size;
bool ink(int2 at) {
    at = clamp(at, 0, size - 1);
    const float3 c = Now.Load(int3(at, 0)).rgb;
    if (min(c.r, min(c.g, c.b)) < 0.62) return false;
    const float3 off = abs(c - Before.Load(int3(at, 0)).rgb);
    return max(off.r, max(off.g, off.b)) < 0.03;
}
bool ends(int2 at, int2 way) {
    [loop] for (int d = 2; d <= 14; d += 2) if (!ink(at + way * d)) return true;
    return false;
}
// A stroke ends on both sides. The edge of a bright sky does not.
bool stroke(int2 at) {
    if (!ink(at)) return false;
    return (ends(at, int2(1, 0)) && ends(at, int2(-1, 0))) || (ends(at, int2(0, 1)) && ends(at, int2(0, -1)));
}
bool words(int2 at) {
    [loop] for (int i = 0; i < 9; ++i) if (stroke(at + int2(i % 3, i / 3) - 1)) return true;
    return false;
}
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    Now.GetDimensions(size.x, size.y);
    if (any(int2(id.xy) >= size)) return;
    float4 out_ = float4(Now.Load(int3(id.xy, 0)).rgb, 0);
    [branch] if (words(id.xy)) {
        static const int2 ways[8] = {int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1), int2(1, 1), int2(-1, 1), int2(1, -1), int2(-1, -1)};
        float3 sum = 0;
        float all = 0;
        [loop] for (int i = 0; i < 8; ++i)
            [loop] for (int d = 2; d <= 18; d += 2) {
                const int2 at = clamp(int2(id.xy) + ways[i] * d, 0, size - 1);
                if (ink(at) || ink(at + int2(1, 0)) || ink(at - int2(1, 0)) || ink(at + int2(0, 1)) || ink(at - int2(0, 1))) continue;
                sum += Now.Load(int3(at, 0)).rgb / d, all += 1.0 / d;
                break;
            }
        out_ = float4(all > 0 ? sum / all : out_.rgb, 1);
    }
    Clean[id.xy] = out_;
}
)";
struct Words {
    Com<ID3D12Device> device;
    Com<ID3D12RootSignature> root;
    Com<ID3D12PipelineState> pass;
    Com<ID3D12DescriptorHeap> heap;
    UINT step = 0, next = 0;
    static constexpr UINT kSets = 32;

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
        if (FAILED(compile(kWordsShader, sizeof(kWordsShader) - 1, "coop_words", nullptr, nullptr, "main", "cs_5_0", 0, 0, reinterpret_cast<ID3DBlob**>(shader.out()),
                           reinterpret_cast<ID3DBlob**>(errors.out()))) || !shader) {
            log("split screen: the words shader did not compile: %.180s", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
            return false;
        }
        const D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 2}};
        D3D12_ROOT_PARAMETER table{};
        table.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        table.DescriptorTable = {2, ranges};
        const D3D12_ROOT_SIGNATURE_DESC layout{1, &table, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        if (FAILED(serialize(&layout, D3D_ROOT_SIGNATURE_VERSION_1, reinterpret_cast<ID3DBlob**>(signature.out()), reinterpret_cast<ID3DBlob**>(errors.out()))) || !signature ||
            FAILED(on->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), __uuidof(ID3D12RootSignature), root.out()))) return false;
        const D3D12_DESCRIPTOR_HEAP_DESC room{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSets * 3, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        if (FAILED(on->CreateDescriptorHeap(&room, __uuidof(ID3D12DescriptorHeap), heap.out()))) return false;
        step = on->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_COMPUTE_PIPELINE_STATE_DESC state{};
        state.pRootSignature = root.get();
        state.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};
        return SUCCEEDED(on->CreateComputePipelineState(&state, __uuidof(ID3D12PipelineState), pass.out()));
    }
    // All of them ready to be read, and `to` ready to be written.
    void record(ID3D12GraphicsCommandList* list, ID3D12Resource* now, ID3D12Resource* before, ID3D12Resource* to, DXGI_FORMAT format, UINT width, UINT height) {
        const UINT set = next++ % kSets * 3;
        D3D12_SHADER_RESOURCE_VIEW_DESC read{};
        read.Format = format;
        read.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        read.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        read.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(now, &read, cpu(heap.get(), set, step));
        device->CreateShaderResourceView(before, &read, cpu(heap.get(), set + 1, step));
        D3D12_UNORDERED_ACCESS_VIEW_DESC write{};
        write.Format = format;
        write.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        device->CreateUnorderedAccessView(to, nullptr, &write, cpu(heap.get(), set + 2, step));
        ID3D12DescriptorHeap* heaps[]{heap.get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetComputeRootSignature(root.get());
        list->SetPipelineState(pass.get());
        auto table = heap->GetGPUDescriptorHandleForHeapStart();
        table.ptr += static_cast<UINT64>(set) * step;
        list->SetComputeRootDescriptorTable(0, table);
        list->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
    }
} words;

struct Size { UINT width = 0, height = 0; bool operator==(const Size& o) const { return width == o.width && height == o.height; } };
struct Contexts {
    std::array<ffxContext, 2> of{};
    Size shown, drawn;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    Com<ID3D12Device> device;
    std::uint64_t bytes = 0;
    double ms = 0.0;
    std::uint32_t error = 0;
    const char* step = "";
};

enum class Step { None, Making, Made, Refused };
std::atomic<Step> step{Step::None};
std::unique_ptr<Contexts> making;           // Only the worker's until it says Made or Refused.
std::unique_ptr<Contexts> now;              // Only touched where pictures are shown.
std::vector<std::pair<std::uint64_t, std::unique_ptr<Contexts>>> leaving;
std::array<Com<ID3D12Resource>, 2> clean;   // Each player's new picture without the words in it.
Com<ID3D12Resource> between;                // The picture in between, for as long as it takes to put it on the screen.
std::array<std::uint64_t, 2> seen{}, given{}; // The upscaler's count for the last picture, and FSR's own.
std::array<double, 2> lastMs{};
std::uint64_t idleSinceMs = 0;
bool refused = false;
int failures = 0;
struct { int made = 0, fresh = 0, late = 0; } counts;
int lines = 0;

FfxApiResource as_resource(ID3D12Resource* r, std::uint32_t state) { return ffxApiGetResourceDX12(r, state); }

bool load() {
    if (ffx.dispatch) return true;
    constexpr wchar_t kLoader[] = L"amd_fidelityfx_loader_dx12.dll";
    HMODULE module = GetModuleHandleW(kLoader); // VODKA has it open already when it offers FSR itself.
    const auto from = [&](std::wstring folder) {
        if (module || folder.empty()) return;
        module = LoadLibraryExW((folder + L"\\fsr\\" + kLoader).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module) module = LoadLibraryExW((folder + L"\\" + kLoader).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    };
    const auto parents = [&](HMODULE of, int levels) {
        wchar_t path[1024]{};
        const DWORD n = GetModuleFileNameW(of, path, 1023);
        std::wstring at(path, n);
        for (int i = 0; i <= levels && !module; ++i) {
            const auto cut = at.find_last_of(L"\\/");
            if (cut == std::wstring::npos) return;
            at.resize(cut);
            from(at);
        }
    };
    parents(nullptr, 2);
    HMODULE mine = nullptr;
    // ...\coop\runtime\shvi\plugins\story_probe.asi, and VODKA's folder is the one with "coop" in it.
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&step), &mine)) parents(mine, 5);
    if (!module) return false;
    const auto find = [&](auto& to, const char* name) { to = reinterpret_cast<std::decay_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(module, name))); return to != nullptr; };
    Functions f;
    if (!find(f.create, "ffxCreateContext") || !find(f.destroy, "ffxDestroyContext") || !find(f.configure, "ffxConfigure") || !find(f.query, "ffxQuery") || !find(f.dispatch, "ffxDispatch")) return false;
    ffx = f;
    return true;
}

void destroy(Contexts& c) {
    for (auto& context : c.of)
        if (context) ffx.destroy(&context, nullptr), context = nullptr;
}

// It takes a while, and nobody should have to look at a still picture for it.
DWORD WINAPI make(void*) {
    auto& c = *making;
    const auto start = clock_ms();
    c.step = "its files were not found";
    if (!load()) {
        step = Step::Refused;
        return 0;
    }
    for (auto& context : c.of) {
        ffxCreateBackendDX12Desc backend{};
        backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
        backend.device = c.device.get();
        ffxCreateContextDescFrameGeneration desc{};
        desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
        desc.header.pNext = &backend.header;
        desc.displaySize = {c.shown.width, c.shown.height};
        desc.maxRenderSize = {c.drawn.width, c.drawn.height};
        desc.backBufferFormat = ffxApiGetSurfaceFormatDX12(c.format);
        desc.flags = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED | FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE;
        if (c.format == DXGI_FORMAT_R16G16B16A16_FLOAT) desc.flags |= FFX_FRAMEGENERATION_ENABLE_HIGH_DYNAMIC_RANGE;
        c.step = "it could not be set up";
        c.error = ffx.create(&context, &desc.header, nullptr);
        if (c.error != FFX_API_RETURN_OK || !context) {
            context = nullptr;
            destroy(c);
            step = Step::Refused;
            return 0;
        }
        FfxApiEffectMemoryUsage used{};
        ffxQueryDescFrameGenerationGetGPUMemoryUsage ask{};
        ask.header.type = FFX_API_QUERY_DESC_TYPE_FRAMEGENERATION_GPU_MEMORY_USAGE;
        ask.gpuMemoryUsageFrameGeneration = &used;
        if (ffx.query(&context, &ask.header) == FFX_API_RETURN_OK) c.bytes += used.totalUsageInBytes;
    }
    c.step = "the pass for words could not be made";
    if (!words.make(c.device.get())) {
        destroy(c);
        step = Step::Refused;
        return 0;
    }
    c.ms = clock_ms() - start;
    step = Step::Made;
    return 0;
}

void put_away(Graphics& g) {
    if (now) leaving.emplace_back(g.fenceLast + 1, std::move(now));
    triple::put_away(g);
    for (auto* some : {&between, &clean[0], &clean[1]})
        if (*some) g.retired.emplace_back(g.fenceLast + 1, std::move(*some));
}

void refuse(const char* why, std::uint32_t error) {
    refused = true;
    ready = false;
    log("split screen: FSR for each half is off: %s (%u)", why, error);
}

void tidy(Graphics& g) {
    for (auto& old : leaving)
        if (g.done(old.first)) destroy(*old.second), old.second.reset();
    leaving.erase(std::remove_if(leaving.begin(), leaving.end(), [](const auto& old) { return !old.second; }), leaving.end());
}

// Not in use. The map or a menu is up for a moment only, so what took a while to make stays for a while.
void idle(Graphics& g) {
    ready = false;
    seen = {};
    const auto ms = GetTickCount64();
    if (!idleSinceMs) idleSinceMs = ms;
    if (now && ms - idleSinceMs > 30000) put_away(g);
}
void rest(Graphics& g) {
    idle(g);
    if (!leaving.empty()) {
        g.queue->Signal(g.fence.get(), ++g.fenceLast);
        tidy(g);
    }
}

bool fit(Graphics& g, const Flow& flow) {
    const Size shown{g.width, g.height}, drawn{flow.width, flow.height};
    if (now && now->shown == shown && now->drawn == drawn && now->format == g.format && now->device.get() == g.device.get()) return true;
    const auto at = step.load();
    if (at == Step::Making) return false;
    if (at == Step::Refused) {
        refuse(making->step, making->error);
        making.reset();
        step = Step::None;
        return false;
    }
    if (at == Step::Made) {
        put_away(g);
        now = std::move(making);
        step = Step::None;
        given = seen = {};
        log("split screen: FSR for each half is ready (%ux%u from %ux%u, %.0f MB, took %.0f ms)", now->shown.width, now->shown.height, now->drawn.width, now->drawn.height,
            static_cast<double>(now->bytes) / 1048576.0, now->ms);
        return fit(g, flow); // The size may have changed meanwhile.
    }
    if (ffxApiGetSurfaceFormatDX12(g.format) == FFX_API_SURFACE_FORMAT_UNKNOWN || g.format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || g.format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) {
        refuse("it cannot write pictures of this kind", static_cast<std::uint32_t>(g.format));
        return false;
    }
    making = std::make_unique<Contexts>();
    making->shown = shown, making->drawn = drawn, making->format = g.format;
    making->device.hold(g.device.get());
    step = Step::Making;
    log("split screen: first use of FSR for each half");
    const HANDLE worker = CreateThread(nullptr, 0, &make, nullptr, 0, nullptr);
    if (worker) {
        CloseHandle(worker);
    } else {
        making.reset();
        step = Step::None;
        refuse("it could not be started", 0);
    }
    return false;
}

const auto kRead = static_cast<D3D12_RESOURCE_STATES>(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
bool fit_between(Graphics& g) {
    if (between && clean[0] && clean[1]) return true;
    D3D12_HEAP_PROPERTIES place{};
    place.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = g.width, desc.Height = g.height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = g.format;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    for (auto* some : {&between, &clean[0], &clean[1]})
        if (FAILED(g.device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, kRead, nullptr, __uuidof(ID3D12Resource), some->out()))) return false;
    return true;
}
ID3D12Resource* without_words(std::size_t p) { return clean[p].get(); }

// `eye`'s new picture has just been kept. Gives the one between it and his last one, or nothing when there is none:
// at the start, after a cut, or when one of his went missing. With `three` it is the first of two, and triple:: has both.
ID3D12Resource* frame(Graphics& g, ID3D12GraphicsCommandList* list, int eye, bool three) {
    tidy(g);
    if (!wanted.load()) idle(g);
    if (!wanted.load() || refused || eye < 0) return nullptr;
    idleSinceMs = 0;
    const auto p = static_cast<std::size_t>(eye);
    std::lock_guard lock(sharp::sharpMutex); // What the upscaler left behind is written under it.
    const Flow& flow = flows[p];
    if (!flow.count || !flow.depth || !flow.motion || !fit(g, flow) || !fit_between(g)) return nullptr;
    const auto ms = clock_ms();
    const auto new_ones = flow.count - seen[p];
    if (!new_ones) return nullptr;
    const bool afresh = !seen[p] || new_ones != 1 || flow.cut;
    counts.fresh += afresh;
    counts.late += seen[p] && new_ones != 1;
    seen[p] = flow.count;
    const auto id = ++given[p];
    auto* context = &now->of[p];

    ffxConfigureDescFrameGeneration set{};
    set.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    set.frameGenerationEnabled = true;
    set.flags = FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
    set.frameID = id;
    // The older of the two ways to say this, which every version knows.
    ffxDispatchDescFrameGenerationPrepareCameraInfo camera{};
    camera.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_CAMERAINFO;
    for (int i = 0; i < 3; ++i) {
        camera.cameraPosition[i] = static_cast<float>(flow.eye.at[i]);
        camera.cameraUp[i] = static_cast<float>(flow.eye.up[i]);
        camera.cameraRight[i] = static_cast<float>(flow.eye.right[i]);
        camera.cameraForward[i] = static_cast<float>(-flow.eye.back[i]);
    }
    ffxDispatchDescFrameGenerationPrepare before{};
    before.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
    before.header.pNext = &camera.header;
    before.frameID = id;
    before.commandList = list;
    before.renderSize = {flow.usedWidth, flow.usedHeight};
    before.motionVectorScale = {1.0f, 1.0f}; // In pixels already.
    before.frameTimeDelta = static_cast<float>(std::clamp(lastMs[p] > 0.0 ? ms - lastMs[p] : 33.0, 4.0, 200.0));
    before.cameraNear = kNear;
    before.cameraFar = 100000.0f;
    before.cameraFovAngleVertical = static_cast<float>(2.0 * std::atan(1.0 / flow.eye.sy));
    before.viewSpaceToMetersFactor = 1.0f;
    before.depth = as_resource(flow.depth.get(), FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    before.motionVectors = as_resource(flow.motion.get(), FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    ffxDispatchDescFrameGeneration make{};
    make.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
    make.commandList = list;
    make.presentColor = as_resource(clean[p].get(), FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    make.outputs[0] = as_resource(between.get(), FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    make.numGeneratedFrames = 1;
    make.reset = afresh;
    make.backbufferTransferFunction = g.format == DXGI_FORMAT_R16G16B16A16_FLOAT ? FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SCRGB : FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    make.minMaxLuminance[0] = 0.0f, make.minMaxLuminance[1] = 1000.0f;
    make.frameID = id;
    lastMs[p] = ms;

    {
        // The two kept pictures are only ready for drawing with.
        const auto kDraw = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, kWrite = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        const D3D12_RESOURCE_BARRIER open[]{change(g.frames[p].get(), kDraw, kRead), change(g.earlier[p].get(), kDraw, kRead), change(clean[p].get(), kRead, kWrite)};
        const D3D12_RESOURCE_BARRIER shut[]{change(g.frames[p].get(), kRead, kDraw), change(g.earlier[p].get(), kRead, kDraw), change(clean[p].get(), kWrite, kRead),
                                            change(between.get(), kRead, kWrite)};
        list->ResourceBarrier(3, open);
        words.record(list, g.frames[p].get(), g.earlier[p].get(), clean[p].get(), g.format, g.width, g.height);
        list->ResourceBarrier(4, shut);
    }
    const auto shut = change(between.get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, kRead);
    auto result = ffx.configure(context, &set.header);
    const char* where = "being set";
    if (result == FFX_API_RETURN_OK) result = ffx.dispatch(context, &before.header), where = "its first half";
    if (result == FFX_API_RETURN_OK) result = ffx.dispatch(context, &make.header), where = "its second half";
    list->ResourceBarrier(1, &shut);
    if (result != FFX_API_RETURN_OK) {
        seen[p] = 0;
        if (++failures <= 3) log("split screen: FSR gave up on a picture (%u, %s)", result, where);
        if (failures >= 10) refuse("it gave up too often", result);
        return nullptr;
    }
    if (afresh) return nullptr;
    ready = true;
    if (++counts.made == 1200) {
        if (lines++ < 10) log("split screen: FSR for each half: 1200 pictures made, %d times started afresh, %d of them because pictures were missing", counts.fresh, counts.late);
        counts = {};
    }
    if (three && triple::thirds[p][0]) return triple::spread(g, list, eye, between.get(), {flow.motion.get(), flow.depth.get(), static_cast<float>(flow.usedWidth), static_cast<float>(flow.usedHeight)});
    return between.get();
}

void stop() {
    wanted = ready = false;
    for (int i = 0; i < 300 && step.load() == Step::Making; ++i) Sleep(10);
    if (step.load() == Step::Making) return; // Then it is better left alone.
    if (making && step.load() == Step::Made) destroy(*making);
    making.reset();
    step = Step::None;
    if (!gfx) return;
    if (now || !leaving.empty()) {
        gfx->queue->Signal(gfx->fence.get(), ++gfx->fenceLast);
        gfx->wait(gfx->fenceLast, 1000);
        put_away(*gfx);
        for (auto& old : leaving) destroy(*old.second);
        leaving.clear();
    }
}

} // namespace fsr
