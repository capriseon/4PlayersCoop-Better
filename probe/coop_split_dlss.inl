// Included by coop_split.cpp, inside its private namespace.
// Steps in where VODKA runs DLSS: P2's frames use a second DLSS feature with its own history, and
// both players' motion vectors are rewritten to point at their own previous picture.
namespace sharp {

using namespace coop_dlss;

// NVIDIA's parameter map. Its functions sit in this order in every core VODKA accepts;
// the sizes read back through it are checked before anything is changed.
struct Map {
    void* object;

    template <typename Fn>
    Fn slot(int index) const { return reinterpret_cast<Fn>((*static_cast<void***>(object))[index]); }
    void set(const char* name, float value) const { slot<void (*)(void*, const char*, float)>(6)(object, name, value); }
    void set(const char* name, int value) const { slot<void (*)(void*, const char*, int)>(3)(object, name, value); }
    void set(const char* name, ID3D12Resource* value) const {
        slot<void (*)(void*, const char*, ID3D12Resource*)>(1)(object, name, value);
    }
    template <typename T>
    bool get(int index, const char* name, T& value) const {
        std::uint64_t room = 0;
        const auto result = slot<std::uint32_t (*)(const void*, const char*, void*)>(index)(object, name, &room);
        if ((result & 0xFFF00000u) == 0xBAD00000u) return false;
        std::memcpy(&value, &room, sizeof(value));
        return true;
    }
    bool get(const char* name, ID3D12Resource*& value) const { return get(9, name, value) && value; }
    bool get(const char* name, int& value) const { return get(11, name, value); }
    bool get(const char* name, unsigned& value) const { return get(12, name, value); }
    bool get(const char* name, float& value) const { return get(14, name, value); }
    bool get(const char* name, const void*& value) const { return get(8, name, value) && value; }
};

using CreateFn = std::uint32_t (*)(ID3D12GraphicsCommandList*, int, void*, void**);
using EvaluateFn = std::uint32_t (*)(ID3D12GraphicsCommandList*, const void*, const void*, const void*);
using ReleaseFn = std::uint32_t (*)(void*);
CreateFn createFeature = nullptr;
EvaluateFn nextEvaluate = nullptr;
ReleaseFn nextRelease = nullptr;
constexpr int kSuperResolution = 1, kRayReconstruction = 13;
bool ok(std::uint32_t result) { return (result & 0xFFF00000u) != 0xBAD00000u; }

constexpr char kMotionShader[] = R"(
cbuffer Frame : register(b0) {
    float4 sameFromNow[3], otherFromNow[3], sameFromOther[3];
    float4 now, before;
    float2 size, scale;
    float steps;
};
Texture2D<float> Depth : register(t0);
Texture2D<float4> Motion : register(t1);
RWTexture2D<float2> Out : register(u0);

float3 carry(float4 rows[3], float3 p) { return float3(dot(rows[0], float4(p, 1)), dot(rows[1], float4(p, 1)), dot(rows[2], float4(p, 1))); }
float2 pixel(float3 p, float2 lens) {
    float2 at = p.xy * lens / -p.z;
    return float2(at.x * 0.5 + 0.5, 0.5 - at.y * 0.5) * size;
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (any(float2(id.xy) >= size)) return;
    float2 here = float2(id.xy) + 0.5;
    float far = now.w / (Depth[id.xy] + now.z);
    float2 spot = float2(here.x / size.x * 2 - 1, 1 - here.y / size.y * 2);
    float3 p = float3(spot * far / now.xy, -far);

    float3 q = carry(sameFromNow, p);
    float3 o = carry(otherFromNow, p);
    if (o.z < -0.05) {
        // The engine measured this against the frame just before, whichever player it showed. What
        // the cameras do not explain is the thing itself moving.
        float2 told = Motion[id.xy].xy * scale;
        float2 own = here + told - pixel(o, before.zw);
        if (dot(told, told) < dot(own, own)) own = told; // It took the change of view for a cut.
        float moved = length(own);
        // The game stores this with 11 bits, so a long way brings a rounding error with it.
        if (moved > 0.35 + length(told) * 0.003 && moved < size.y * 0.12) {
            o.xy += own * float2(2, -2) / size * -o.z / before.zw * steps;
            q = carry(sameFromOther, o);
        }
    }
    // Behind the earlier camera: point well outside, so nothing is taken from there.
    float2 past = q.z < -0.05 ? pixel(q, before.xy) : here + size * 2;
    Out[id.xy] = clamp(past - here, -size * 4, size * 4) / scale;
}
)";

struct Twin {
    void* first;   // VODKA's feature, P1's from now on.
    void* second;  // P2's.
};

struct Old {
    std::uint64_t frame;
    Com<ID3D12Resource> resource;
};

// All of it is used under VODKA's own DLSS lock, and this one as well.
std::mutex sharpMutex;
Views views;
History history;
Teller teller;
std::vector<Twin> twins;
std::vector<Old> old;
Com<ID3D12Device> device;
Com<ID3D12RootSignature> root;
Com<ID3D12PipelineState> pass;
Com<ID3D12DescriptorHeap> heap;
Com<ID3D12Resource> motion;
UINT heapStep = 0, heapNext = 0;
constexpr UINT kHeapSets = 64;
std::uint64_t frames = 0;
bool resumed = true, refused = false;
const void* lastHandle = nullptr;
std::atomic<bool> wanted{false}, stopWarp{false};
std::atomic<bool> warpLogged{false};
bool attached = false;
void *evaluateAt = nullptr, *releaseAt = nullptr;
struct Counts {
    int from[Teller::kSources]{};
    int players[2]{}, unknown = 0, resets = 0, engineResets = 0;
    float jitter[2][2]{{9, -9}, {9, -9}};
} counts;

void refuse(const char* why) {
    refused = true;
    log("split screen: separate DLSS histories are off (%s)", why);
}

constexpr std::uintptr_t kViewportTableRva = 0xA94BBB0, kViewportSize = 0x730, kViewportIndexRva = 0xA210D10;
constexpr std::uintptr_t kViewportCamera = 0xC0, kViewportLens = 0x6D0;

// The camera of the frame being drawn. The drawing threads use the second index.
bool read_camera(int which, Camera& out) {
    const auto index = *reinterpret_cast<const volatile std::int32_t*>(image + kViewportIndexRva + which * 4u);
    if (index < 0 || index >= 16) return false;
    const auto record = image + kViewportTableRva + static_cast<std::uintptr_t>(index) * kViewportSize;
    std::memcpy(out.rows, reinterpret_cast<const void*>(record + kViewportCamera), sizeof(out.rows));
    std::memcpy(&out.nearPlane, reinterpret_cast<const void*>(record + kViewportLens), 4 * sizeof(float));
    return true;
}

std::optional<Eye> to_eye(const View& view) {
    Camera c{};
    const Point3 rows[4]{view.right, view.up, {-view.forward.x, -view.forward.y, -view.forward.z}, view.position};
    for (int r = 0; r < 4; ++r) {
        c.rows[r][0] = rows[r].x;
        c.rows[r][1] = rows[r].y;
        c.rows[r][2] = rows[r].z;
    }
    c.nearPlane = 0.1f, c.farPlane = 1000.0f, c.fovDegrees = view.fov, c.aspect = view.aspect;
    return Eye::from(c);
}

void built_for_p2(const View& view) {
    if (!wanted.load()) return;
    if (const auto eye = to_eye(view)) {
        std::lock_guard lock(sharpMutex);
        views.add(*eye);
    }
}

DXGI_FORMAT readable_as(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_R32_TYPELESS:
    case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_R16_TYPELESS:
    case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_UNORM;
    case DXGI_FORMAT_R24G8_TYPELESS:
    case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    case DXGI_FORMAT_R32G8X24_TYPELESS:
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    case DXGI_FORMAT_R16G16_TYPELESS: return DXGI_FORMAT_R16G16_FLOAT;
    case DXGI_FORMAT_R32G32_TYPELESS: return DXGI_FORMAT_R32G32_FLOAT;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default: return format;
    }
}

bool make_pass(ID3D12Resource* sample) {
    Com<ID3D12Device> owner;
    if (FAILED(sample->GetDevice(__uuidof(ID3D12Device), owner.out()))) return false;
    if (pass && device.get() == owner.get()) return true;
    pass.reset();
    motion.reset();
    device = std::move(owner);
    using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
    using SerializeFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    const HMODULE compiler = LoadLibraryW(L"d3dcompiler_47.dll"), runtime = LoadLibraryW(L"d3d12.dll");
    const auto compileShader = compiler ? reinterpret_cast<CompileFn>(reinterpret_cast<void*>(GetProcAddress(compiler, "D3DCompile"))) : nullptr;
    const auto serialize = runtime ? reinterpret_cast<SerializeFn>(reinterpret_cast<void*>(GetProcAddress(runtime, "D3D12SerializeRootSignature"))) : nullptr;
    if (!compileShader || !serialize) return false;
    Com<ID3DBlob> shader, errors, signature;
    if (FAILED(compileShader(kMotionShader, sizeof(kMotionShader) - 1, "coop_dlss", nullptr, nullptr, "main", "cs_5_0", 0, 0,
                             reinterpret_cast<ID3DBlob**>(shader.out()), reinterpret_cast<ID3DBlob**>(errors.out()))) || !shader) {
        log("split screen: motion shader did not compile: %.180s", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
        return false;
    }
    const D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 2}};
    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants = {0, 0, sizeof(Constants) / 4};
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable = {2, ranges};
    const D3D12_ROOT_SIGNATURE_DESC layout{2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    if (FAILED(serialize(&layout, D3D_ROOT_SIGNATURE_VERSION_1, reinterpret_cast<ID3DBlob**>(signature.out()),
                         reinterpret_cast<ID3DBlob**>(errors.out()))) || !signature ||
        FAILED(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           __uuidof(ID3D12RootSignature), root.out()))) return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC state{};
    state.pRootSignature = root.get();
    state.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};
    D3D12_DESCRIPTOR_HEAP_DESC room{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kHeapSets * 3, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (FAILED(device->CreateDescriptorHeap(&room, __uuidof(ID3D12DescriptorHeap), heap.out()))) return false;
    heapStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    return SUCCEEDED(device->CreateComputePipelineState(&state, __uuidof(ID3D12PipelineState), pass.out()));
}

bool fit_motion(ID3D12Resource* like) {
    const auto want = like->GetDesc();
    if (motion) {
        const auto have = motion->GetDesc();
        if (have.Width == want.Width && have.Height == want.Height) return true;
        old.push_back({frames, std::move(motion)});
    }
    D3D12_HEAP_PROPERTIES place{};
    place.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = want.Width;
    desc.Height = want.Height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R16G16_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return SUCCEEDED(device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                                     nullptr, __uuidof(ID3D12Resource), motion.out()));
}

void record_motion(ID3D12GraphicsCommandList* list, ID3D12Resource* depth, ID3D12Resource* told, const Constants& frame) {
    const UINT set = heapNext++ % kHeapSets;
    const auto at = [&](UINT index) {
        auto handle = heap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += static_cast<SIZE_T>(set * 3 + index) * heapStep;
        return handle;
    };
    D3D12_SHADER_RESOURCE_VIEW_DESC read{};
    read.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    read.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    read.Texture2D.MipLevels = 1;
    read.Format = readable_as(depth->GetDesc().Format);
    device->CreateShaderResourceView(depth, &read, at(0));
    read.Format = readable_as(told->GetDesc().Format);
    device->CreateShaderResourceView(told, &read, at(1));
    D3D12_UNORDERED_ACCESS_VIEW_DESC write{};
    write.Format = DXGI_FORMAT_R16G16_FLOAT;
    write.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    device->CreateUnorderedAccessView(motion.get(), nullptr, &write, at(2));

    const auto open = change(motion.get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    const auto shut = change(motion.get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    list->ResourceBarrier(1, &open);
    ID3D12DescriptorHeap* heaps[]{heap.get()};
    list->SetDescriptorHeaps(1, heaps);
    list->SetComputeRootSignature(root.get());
    list->SetPipelineState(pass.get());
    list->SetComputeRoot32BitConstants(0, sizeof(Constants) / 4, &frame, 0);
    auto table = heap->GetGPUDescriptorHandleForHeapStart();
    table.ptr += static_cast<UINT64>(set) * 3 * heapStep;
    list->SetComputeRootDescriptorTable(1, table);
    list->Dispatch((static_cast<UINT>(frame.size[0]) + 7) / 8, (static_cast<UINT>(frame.size[1]) + 7) / 8, 1);
    list->ResourceBarrier(1, &shut);
}

struct Asked {
    ID3D12Resource *depth = nullptr, *told = nullptr;
    unsigned width = 0, height = 0;
    float scaleX = 1.0f, scaleY = 1.0f, frameMs = 0.0f;
    int engineReset = 0;
    bool denoise = false; // Ray Reconstruction.
};

// DLSS upscaling, with or without Ray Reconstruction. Frame generation and warp use the same entry point.
bool read_request(const Map& map, Asked& out) {
    ID3D12Resource *color = nullptr, *picture = nullptr;
    int flags = 0, denoise = 0;
    unsigned full = 0, most = 0;
    if (!map.get("Color", color) || !map.get("Output", picture) || !map.get("Depth", out.depth) || !map.get("MotionVectors", out.told) ||
        !map.get("DLSS.Feature.Create.Flags", flags) || !map.get("OutWidth", full) || !map.get("Width", most) ||
        !map.get("DLSS.Render.Subrect.Dimensions.Width", out.width) || !map.get("DLSS.Render.Subrect.Dimensions.Height", out.height)) return false;
    out.denoise = map.get("DLSS.Denoise.Mode", denoise) && denoise;
    constexpr int kLowResolutionMotion = 2, kJitteredMotion = 4, kInvertedDepth = 8;
    if (!(flags & kLowResolutionMotion) || (flags & kJitteredMotion) || !(flags & kInvertedDepth)) return false;
    const auto motionSize = out.told->GetDesc(), depthSize = out.depth->GetDesc();
    if (!out.width || !out.height || out.width > most || out.width > motionSize.Width || out.height > motionSize.Height ||
        out.width > depthSize.Width || out.height > depthSize.Height || full < out.width || full > 16384) return false;
    map.get("MV.Scale.X", out.scaleX);
    map.get("MV.Scale.Y", out.scaleY);
    map.get("FrameTimeDeltaInMsec", out.frameMs);
    map.get("Reset", out.engineReset);
    return out.scaleX != 0.0f && out.scaleY != 0.0f && std::isfinite(out.scaleX) && std::isfinite(out.scaleY);
}

std::uint32_t on_evaluate(ID3D12GraphicsCommandList* list, const void* handle, const void* params, const void* progress) {
    Inside guard;
    // Refused once, VODKA leaves Frame Warp alone for the session and shows the picture as it is.
    // It would bend both halves by P1's camera.
    if (unsigned number = 0; params && stopWarp.load() && Map{const_cast<void*>(params)}.get("Latewarp.FrameID", number)) {
        if (!warpLogged.exchange(true)) log("split screen: Frame Warp is on in settings.ini; the mod keeps it off");
        return 0xBAD00001u;
    }
    if (!list || !handle || !params || refused) return nextEvaluate(list, handle, params, progress);
    std::lock_guard lock(sharpMutex);
    const bool splitting = wanted.load() && alternate.load() && !showDecoy.load() && status.load() == Status::Live;
    const Map map{const_cast<void*>(params)};
    Asked asked;
    if (!splitting) {
        // The first frame after a split has the other player's motion in it.
        if (!resumed && read_request(map, asked)) {
            resumed = true;
            history.clear();
            map.set("Reset", 1);
        }
        return nextEvaluate(list, handle, params, progress);
    }
    ++frames;
    old.erase(std::remove_if(old.begin(), old.end(), [](const Old& item) { return frames - item.frame > 300; }), old.end());
    if (!read_request(map, asked)) return nextEvaluate(list, handle, params, progress);

    // Which player is this? The drawing threads' camera first, then what Ray Reconstruction is told, then
    // the game's side, which is usually a frame ahead.
    std::array<std::optional<Eye>, Teller::kSources> eyes;
    for (const int which : {1, 0}) {
        Camera camera{};
        if (read_camera(which, camera)) eyes[which ? 0 : 2] = Eye::from(camera);
    }
    if (const void *matrix = nullptr, *lens = nullptr;
        asked.denoise && (eyes[0] || eyes[2]) && map.get("WorldToViewMatrix", matrix) && map.get("ViewToClipMatrix", lens)) {
        float view[4][4], clip[4][4];
        std::memcpy(view, matrix, sizeof(view));
        std::memcpy(clip, lens, sizeof(clip));
        eyes[1] = eye_of(view, clip, eyes[0] ? *eyes[0] : *eyes[2]);
    }
    Teller::Seen seen;
    for (std::size_t i = 0; i < eyes.size(); ++i)
        if (eyes[i]) seen[i] = views.is_p2(*eyes[i]);
    std::optional<Eye> eye;
    int player = 0;
    if (const auto from = teller.choose(seen)) {
        eye = eyes[*from];
        player = *seen[*from] ? 1 : 0;
        ++counts.from[*from];
    }
    if (!eye || !views.any()) {
        ++counts.unknown;
        history.clear();
        return nextEvaluate(list, handle, params, progress);
    }

    if (!make_pass(asked.told) || !fit_motion(asked.told)) {
        refuse("the motion pass could not be made");
        return nextEvaluate(list, handle, params, progress);
    }
    // Switched between DLSS and Ray Reconstruction, or made again: whatever it remembers is old.
    if (std::exchange(lastHandle, handle) != handle) history.clear();
    const void* use = handle;
    bool fresh = false;
    if (player == 1) {
        auto it = std::find_if(twins.begin(), twins.end(), [&](const Twin& twin) { return twin.first == handle; });
        if (it == twins.end()) {
            log("split screen: first use of P2's own DLSS history");
            void* second = nullptr;
            const auto result = createFeature(list, asked.denoise ? kRayReconstruction : kSuperResolution, const_cast<void*>(params), &second);
            if (!ok(result) || !second) {
                char why[64];
                std::snprintf(why, sizeof(why), "a second DLSS feature was refused, %08X", result);
                refuse(why);
                return nextEvaluate(list, handle, params, progress);
            }
            twins.push_back({const_cast<void*>(handle), second});
            it = std::prev(twins.end());
            fresh = true;
            log("split screen: each player has a %s history now (%ux%u)", asked.denoise ? "Ray Reconstruction" : "DLSS", asked.width, asked.height);
        }
        use = it->second;
    }

    const auto step = history.advance(player, *eye);
    const bool reset = step.reset || fresh || resumed;
    resumed = false;
    if (!step.reset) {
        record_motion(list, asked.depth, asked.told,
                      constants(*eye, step.same, past::ownCamera.load() && past::cameraTrust.load() > 0 ? step.same : step.other, static_cast<float>(asked.width), static_cast<float>(asked.height),
                                asked.scaleX, asked.scaleY, step.steps));
        map.set("MotionVectors", motion.get());
        if (asked.frameMs > 0.0f) map.set("FrameTimeDeltaInMsec", asked.frameMs * static_cast<float>(step.steps));
    }
    // The engine asks for a new start whenever the view jumps, which is now every frame.
    map.set("Reset", reset ? 1 : 0);

    ++counts.players[player];
    counts.resets += reset;
    counts.engineResets += asked.engineReset != 0;
    float jitter = 0.0f;
    if (map.get("Jitter.Offset.X", jitter)) {
        counts.jitter[player][0] = std::min(counts.jitter[player][0], jitter);
        counts.jitter[player][1] = std::max(counts.jitter[player][1], jitter);
    }
    if (counts.players[0] + counts.players[1] == 600) {
        log("split screen: DLSS frames P1 %d, P2 %d, unknown %d, told by %d/%d/%d, new starts %d (engine asked for %d), jitter P1 %.2f..%.2f P2 %.2f..%.2f",
            counts.players[0], counts.players[1], counts.unknown, counts.from[0], counts.from[1], counts.from[2], counts.resets, counts.engineResets,
            counts.jitter[0][0], counts.jitter[0][1], counts.jitter[1][0], counts.jitter[1][1]);
    }
    // Reflections move against the other player's picture as well. Without this one it works them out
    // from the hit distance and the camera, which belong to the right player.
    ID3D12Resource* mirrored = nullptr;
    if (asked.denoise && map.get("GBuffer.SpecularMvec", mirrored)) map.set("GBuffer.SpecularMvec", static_cast<ID3D12Resource*>(nullptr));
    past::upscaled(list, player != 0);
    scaledLast = player != 0 ? 1 : 0;
    ++scaledCount;
    const auto result = nextEvaluate(list, use, params, progress);
    map.set("MotionVectors", asked.told);
    if (mirrored) map.set("GBuffer.SpecularMvec", mirrored);
    if (!ok(result) && use != handle) refuse("P2's DLSS frame was refused");
    return result;
}

std::uint32_t on_release(void* handle) {
    Inside guard;
    void* second = nullptr;
    {
        std::lock_guard lock(sharpMutex);
        const auto it = std::find_if(twins.begin(), twins.end(), [&](const Twin& twin) { return twin.first == handle; });
        if (it != twins.end()) {
            second = it->second;
            twins.erase(it);
        }
    }
    if (second) nextRelease(second); // VODKA lets go once no frame uses the feature, and P2's went in the same lists.
    return nextRelease(handle);
}

// False while DLSS is not loaded yet.
bool attach() {
    if (attached) return true;
    HMODULE core = GetModuleHandleW(L"_nvngx.dll");
    if (!core) core = GetModuleHandleW(L"nvngx.dll");
    if (!core) return false;
    attached = true;
    const auto find = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(core, name)); };
    void* const evaluate = find("NVSDK_NGX_D3D12_EvaluateFeature");
    void* const release = find("NVSDK_NGX_D3D12_ReleaseFeature");
    createFeature = reinterpret_cast<CreateFn>(find("NVSDK_NGX_D3D12_CreateFeature"));
    if (!evaluate || !release || !createFeature) {
        refuse("this DLSS is not known");
        return true;
    }
    log("split screen: first use of the DLSS hooks");
    void *evaluateNext = nullptr, *releaseNext = nullptr;
    auto result = MH_Initialize();
    if (result == MH_ERROR_ALREADY_INITIALIZED) result = MH_OK;
    if (result == MH_OK) result = MH_CreateHook(evaluate, reinterpret_cast<void*>(&on_evaluate), &evaluateNext);
    if (result == MH_OK) evaluateAt = evaluate;
    if (result == MH_OK) result = MH_CreateHook(release, reinterpret_cast<void*>(&on_release), &releaseNext);
    if (result == MH_OK) releaseAt = release;
    nextEvaluate = reinterpret_cast<EvaluateFn>(evaluateNext);
    nextRelease = reinterpret_cast<ReleaseFn>(releaseNext);
    if (result == MH_OK) result = MH_EnableHook(release);
    if (result == MH_OK) result = MH_EnableHook(evaluate);
    if (result != MH_OK) {
        if (evaluateAt) MH_DisableHook(evaluateAt);
        if (releaseAt) MH_DisableHook(releaseAt);
        refuse(MH_StatusToString(result));
    }
    return true;
}

// The camera table is only read while splitting, so only then does it have to be there.
void check_cameras() {
    static bool checked = false;
    if (checked || !image) return;
    checked = true;
    if (!readable(image + kViewportIndexRva, 8) || !readable(image + kViewportTableRva, 16) ||
        !readable(image + kViewportTableRva + kViewportSize * 16 - 16, 16)) {
        std::lock_guard lock(sharpMutex);
        refuse("the frame's camera cannot be read");
    }
}

} // namespace sharp
