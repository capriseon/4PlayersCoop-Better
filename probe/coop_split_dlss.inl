// Included by coop_split.cpp, inside its private namespace.
// Steps in where VODKA runs DLSS: P2's frames use a second DLSS feature with its own history, and
// both players' motion vectors are rewritten to point at their own previous picture.
namespace fsr {
struct Flow {
    Com<ID3D12Resource> depth, motion;
    UINT width = 0, height = 0, usedWidth = 0, usedHeight = 0;
    std::uint64_t count = 0; // One more for each of his pictures.
    coop_dlss::Eye eye{};
    bool cut = false;        // Nothing leads from his last picture to this one.
};
std::array<Flow, 2> flows; // Under sharp::sharpMutex.
std::atomic<bool> wanted{false}, ready{false};
} // namespace fsr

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
    void set(const char* name, const void* value) const { slot<void (*)(void*, const char*, const void*)>(0)(object, name, value); }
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
    float steps, cut;
};
cbuffer Movers : register(b1) { // coop_movers.h
    float4 seenFromNow[3]; // The camera of the frame just before.
    float4 seenLens;       // Its lens, and how many movers there are.
    float4 spans;          // How many frames' way the game's own number is: people in both pictures, people only in this one, then the rest.
    float4 up;             // Which way that is, and the line of Told.
    float4 mover[12], goes[12]; // Where each of them is, and how far he comes in one frame, towards the camera it is measured from.
};
Texture2D<float> Depth : register(t0);
Texture2D<float4> Motion : register(t1);
RWTexture2D<float2> Out : register(u0);
RWTexture2D<float2> Flow : register(u2);  // The same as Out in pixels, for FSR, and how far off everything is.
RWTexture2D<float> Deep : register(u3);
RWTexture2D<float4> Told : register(u4); // A line for every picture.
RWTexture2D<float4> Kept : register(u1); // How far each thing itself moves in a frame, in pictures, and how far off it is.

float3 carry(float4 rows[3], float3 p) { return float3(dot(rows[0], float4(p, 1)), dot(rows[1], float4(p, 1)), dot(rows[2], float4(p, 1))); }
float2 pixel(float3 p, float2 lens) {
    float2 at = p.xy * lens / -p.z;
    return float2(at.x * 0.5 + 0.5, 0.5 - at.y * 0.5) * size;
}

int who_is(float3 p) {
    [loop] for (int i = 0; i < (int)seenLens.z; ++i) {
        const float3 d = p - mover[i].xyz;
        const float h = dot(d, up.xyz);
        if (mover[i].w > 0.5 && abs(h) < 1.05 && length(d - up.xyz * h) < 0.5) return i;
    }
    return -1;
}
bool seen_before(float3 p) {
    const float3 s = carry(seenFromNow, p);
    return s.z < -0.05 && all(abs(s.xy * seenLens.xy) < -s.z);
}
float2 own_way(int2 id, float2 here, float3 o, out float2 told) {
    // The engine measured this against the frame just before, whichever player it showed. What
    // the cameras do not explain is the thing itself moving.
    told = Motion[id].xy * scale;
    const float2 own = here + told - pixel(o, before.zw);
    // Only then: whoever walks in front of his own camera hardly moves in the picture, and is no part of the street.
    return cut > 0.5 && dot(told, told) < dot(own, own) ? told : own;
}

// Where a pixel was in this player's last picture, and how far the thing in it moves by itself in one frame.
float2 look(int2 id, out float2 going, out float far) {
    const float2 here = float2(id) + 0.5;
    far = now.w / (Depth[id] + now.z);
    going = 0;
    const float2 spot = float2(here.x / size.x * 2 - 1, 1 - here.y / size.y * 2);
    const float3 p = float3(spot * far / now.xy, -far);

    float3 q = carry(sameFromNow, p);
    float3 o = carry(otherFromNow, p);
    if (o.z < -0.05) {
        float2 told;
        const float2 own = own_way(id, here, o, told);
        const float moved = length(own);
        // The game stores this with 11 bits, so a long way brings a rounding error with it.
        const bool moves = moved > 0.35 + length(told) * 0.003;
        float3 shift = 0;
        [branch] if (moves || min(spans.x, spans.y) < 0.5) {
            const int who = who_is(p);
            const bool both = seen_before(p);
            const float span = who >= 0 ? (both ? spans.x : spans.y) : (both ? spans.z : spans.w);
            if (moves && moved < size.y * 0.12 * max(span, 1)) {
                shift.xy = own * float2(2, -2) / size * -o.z / before.zw;
                if (span > 1.5) shift /= max(steps, 1);
            } else if (!moves && who >= 0 && span < 0.5) {
                shift = -goes[who].xyz; // The game says nothing, but it is known how fast he goes.
            }
        }
        [branch] if (any(shift != 0)) {
            o += shift * steps;
            q = carry(sameFromOther, o);
            // The same step as this camera sees it.
            const float3 w = p + shift.x * otherFromNow[0].xyz + shift.y * otherFromNow[1].xyz + shift.z * otherFromNow[2].xyz;
            if (w.z < -0.05) going = (here - pixel(w, now.xy)) / size;
        }
    }
    // Behind the earlier camera: point well outside, so nothing is taken from there.
    return q.z < -0.05 ? pixel(q, before.xy) : here + size * 2;
}

// How far the picture says each of them came, in what he should have come in one frame.
void measure() {
    [loop] for (int i = 0; i < (int)seenLens.z; ++i) {
        const float3 m = mover[i].xyz, o = carry(otherFromNow, m), was = o - goes[i].xyz;
        float ways = 0, count = 0, way = 0;
        [branch] if (m.z < -0.5 && o.z < -0.5 && was.z < -0.5) {
            const float2 middle = pixel(m, now.xy), e = pixel(was, before.zw) - pixel(o, before.zw);
            way = length(e);
            const float apart = max(size.y * now.y / -m.z * 0.5 * 0.05, 1);
            [branch] if (way > 1) {
                [loop] for (int k = 0; k < 49; ++k) {
                    const int2 id = int2(middle + (float2(k % 7, k / 7) - 3) * apart);
                    if (any(id < 0) || any(float2(id) >= size)) continue;
                    const float far = now.w / (Depth[id] + now.z);
                    if (abs(far + m.z) > 0.5) continue;
                    const float2 here = float2(id) + 0.5;
                    const float3 p = float3(float2(here.x / size.x * 2 - 1, 1 - here.y / size.y * 2) * far / now.xy, -far);
                    float2 told;
                    ways += dot(own_way(id, here, carry(otherFromNow, p), told), e) / (way * way);
                    count += 1;
                }
            }
        }
        Told[int2(i, (int)up.w)] = float4(count > 0 ? ways / count : 0, count, way, 1);
    }
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (any(float2(id.xy) >= size)) return;
    [branch] if (all(id.xy == 0) && seenLens.z > 0.5) measure();
    float2 going;
    float far;
    const float2 past = look(id.xy, going, far);
    const float2 to = clamp(past - float2(id.xy) - 0.5, -size * 4, size * 4);
    Out[id.xy] = to / scale;
    Flow[id.xy] = to;
    Deep[id.xy] = saturate(0.1 / max(far, 0.1)); // fsr::kNear. 1 right in front, 0 at the end of the world.
    // An edge is a mixture of both sides. It goes with the closer one, or it stays behind as a thin line.
    int2 close = id.xy;
    float most = Depth[close];
    [loop] for (int i = 0; i < 9; ++i) {
        const int2 at = clamp(int2(id.xy) + int2(i % 3, i / 3) - 1, 0, int2(size) - 1);
        if (Depth[at] > most) most = Depth[at], close = at;
    }
    [branch] if (any(close != int2(id.xy)) && now.w / (most + now.z) < far * 0.9) look(close, going, far);
    Kept[id.xy] = float4(going, min(far, 60000), 1);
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
coop_dlss::Spans spans; // Under sharpMutex.
// People and cars near the two of them, as the shader has them (register b1), and what it says about them.
struct MoverConstants {
    coop_dlss::Rows seenFromNow{};
    float seenLens[4]{}, spans[4]{1.0f, 1.0f, 1.0f, 1.0f}, up[4]{};
    float mover[coop_movers::kMost][4]{}, goes[coop_movers::kMost][4]{};
};
struct MovedFrame { std::uint64_t frame = 0; std::vector<coop_movers::Mover> all; };
struct Told { int count = 0; std::array<bool, coop_movers::kMost> person{}, both{}; };
std::array<MovedFrame, 16> moved;
coop_movers::Reach reach;
Graphics::Buffer moverUpload, moverAnswers;
Com<ID3D12Resource> moverTold;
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
constexpr UINT kHeapSets = 64, kPerSet = 7, kMoverStride = 768, kToldStride = 512;
std::array<Told, kHeapSets> toldAbout;
std::uint64_t frames = 0;
bool resumed = true, refused = false;
const void* lastHandle = nullptr;
std::atomic<bool> wanted{false}, stopWarp{false};

// The frames in between (coop_dlss::Onward): each player's picture is one frame old every other time, and is then moved
// on to where his camera is now.
std::atomic<bool> smooth{false}, quick{false};
Cameras cameras;
std::atomic<std::uint64_t> camerasTo{0}; // The last frame noted.
struct Left {                    // What a player's last frame left behind.
    Com<ID3D12Resource> kept;    // Of the motion shader.
    std::uint64_t frame = 0;     // 0: nothing to go by.
    Eye eye{};
    float used[2]{};
};
std::array<Left, 2> left;
struct Drawn { int player; std::uint64_t frame; std::array<std::uint64_t, 2> of; std::array<Eye, 2> eyes; std::array<std::array<float, 2>, 2> used; };
std::vector<Drawn> drawn;        // Upscaled, not shown yet.
std::array<std::uint64_t, 2> pictureOf{}; // The frame that each player's stored picture is from.
struct SmoothCounts { int asked = 0, given = 0, unknown = 0, gone = 0, cut = 0, soon = 0, other = 0, guessed = 0; double off = 0.0; } smoothCounts;
int smoothLines = 0;
std::atomic<bool> warpLogged{false};
bool attached = false;
void *evaluateAt = nullptr, *releaseAt = nullptr;
struct Counts {
    int from[Teller::kSources]{};
    int players[2]{}, unknown = 0, resets = 0, engineResets = 0;
    float jitter[2][2]{{9, -9}, {9, -9}};
    coop_turns::Places places;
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
    const D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 5, 0, 0, 2}};
    D3D12_ROOT_PARAMETER parameters[3]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants = {0, 0, sizeof(Constants) / 4};
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable = {2, ranges};
    parameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    parameters[2].Descriptor = {1, 0};
    const D3D12_ROOT_SIGNATURE_DESC layout{3, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    if (FAILED(serialize(&layout, D3D_ROOT_SIGNATURE_VERSION_1, reinterpret_cast<ID3DBlob**>(signature.out()),
                         reinterpret_cast<ID3DBlob**>(errors.out()))) || !signature ||
        FAILED(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           __uuidof(ID3D12RootSignature), root.out()))) return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC state{};
    state.pRootSignature = root.get();
    state.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};
    D3D12_DESCRIPTOR_HEAP_DESC room{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kHeapSets * kPerSet, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (FAILED(device->CreateDescriptorHeap(&room, __uuidof(ID3D12DescriptorHeap), heap.out()))) return false;
    heapStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    static_assert(sizeof(MoverConstants) <= kMoverStride && coop_movers::kMost * 16 <= kToldStride);
    moverUpload = {}, moverAnswers = {}, moverTold.reset(), toldAbout = {};
    {
        D3D12_HEAP_PROPERTIES place{};
        place.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = coop_movers::kMost, desc.Height = kHeapSets;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if (!make_buffer(device.get(), D3D12_HEAP_TYPE_UPLOAD, kHeapSets * kMoverStride, moverUpload) || !make_buffer(device.get(), D3D12_HEAP_TYPE_READBACK, kHeapSets * kToldStride, moverAnswers) ||
            FAILED(device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, __uuidof(ID3D12Resource), moverTold.out()))) return false;
    }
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

const auto kKeptState = static_cast<D3D12_RESOURCE_STATES>(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
bool fit_kept(Left& mine, ID3D12Resource* like) {
    const auto want = like->GetDesc();
    if (mine.kept) {
        const auto have = mine.kept->GetDesc();
        if (have.Width == want.Width && have.Height == want.Height) return true;
        old.push_back({frames, std::move(mine.kept)});
        mine.frame = 0;
    }
    D3D12_HEAP_PROPERTIES place{};
    place.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = want.Width;
    desc.Height = want.Height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return SUCCEEDED(device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, kKeptState, nullptr, __uuidof(ID3D12Resource), mine.kept.out()));
}

bool fit_flow(fsr::Flow& mine, ID3D12Resource* like) {
    const auto want = like->GetDesc();
    if (mine.depth && mine.motion && mine.width == want.Width && mine.height == want.Height) return true;
    for (auto* some : {&mine.depth, &mine.motion})
        if (*some) old.push_back({frames, std::move(*some)});
    mine.count = 0;
    mine.width = static_cast<UINT>(want.Width), mine.height = want.Height;
    D3D12_HEAP_PROPERTIES place{};
    place.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = want.Width;
    desc.Height = want.Height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    const auto make = [&](DXGI_FORMAT format, Com<ID3D12Resource>& out) {
        desc.Format = format;
        return SUCCEEDED(device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, kKeptState, nullptr, __uuidof(ID3D12Resource), out.out()));
    };
    return make(DXGI_FORMAT_R32_FLOAT, mine.depth) && make(DXGI_FORMAT_R16G16_FLOAT, mine.motion);
}

// What the shader found out about the people of 64 pictures ago goes to coop_movers::Reach.
void take_answers(UINT set) {
    auto& about = toldAbout[set];
    const int count = std::exchange(about.count, 0);
    if (!count || !moverAnswers.mapped) return;
    static int noted = 0, lines = 0, looked = 0, asked = 0, away = 0, hidden = 0, slow = 0;
    ++looked;
    for (int i = 0; i < count; ++i) {
        float f[4];
        std::memcpy(f, static_cast<const std::uint8_t*>(moverAnswers.mapped) + set * kToldStride + i * 16, sizeof(f));
        if (f[3] != 1.0f) continue;
        ++asked;
        if (!(f[2] > 0.0f)) { ++away; continue; }
        if (!(f[2] > 1.2f)) { ++slow; continue; }
        if (!(f[1] >= 8.0f)) { ++hidden; continue; }
        reach.note(about.person[static_cast<std::size_t>(i)], about.both[static_cast<std::size_t>(i)], f[0]);
        ++noted;
    }
    if (looked < (lines < 6 ? 400 : 3000) || lines >= 24) return;
    ++lines;
    const auto part = [](bool person, bool both) { return std::pair{reach.middle(person, both), reach.count(person, both)}; };
    const auto [a, an] = part(true, true);
    const auto [b, bn] = part(true, false);
    const auto [c, cn] = part(false, true);
    const auto [d, dn] = part(false, false);
    log("split screen: how far the picture says things came, in frames: people both see %.2f (%d), people only he sees %.2f (%d), cars both see %.2f (%d), cars only he sees %.2f (%d); taken for %.0f %.0f %.0f %.0f. Of %d in %d pictures %d were behind him, %d too slow to tell, %d hidden, %d used",
        a, an, b, bn, c, cn, d, dn, reach.frames(true, true), reach.frames(true, false), reach.frames(false, true), reach.frames(false, false), asked, looked, away, slow, hidden, noted);
    noted = looked = asked = away = hidden = slow = 0;
}

// `from`: the camera the game measured from. `before`: the one the frame just before was drawn with.
MoverConstants movers_for(std::optional<std::uint64_t> frame, const Eye& now, const Eye& from, const Eye& before, Told& about) {
    MoverConstants c;
    c.seenFromNow = coop_dlss::carry(now, before);
    c.seenLens[0] = static_cast<float>(before.sx), c.seenLens[1] = static_cast<float>(before.sy);
    for (int i = 0; i < 4; ++i) c.spans[i] = reach.frames(i < 2, i % 2 == 0);
    c.up[0] = static_cast<float>(now.right[2]), c.up[1] = static_cast<float>(now.up[2]), c.up[2] = static_cast<float>(now.back[2]);
    about = {};
    if (!frame) return c;
    const auto& there = moved[*frame % moved.size()];
    const float seconds = spans.seconds(*frame);
    if (there.frame != *frame || !(seconds > 0.0f)) return c;
    const auto turned = [](const Eye& e, const double (&v)[3], float (&out)[4]) {
        const double* axes[3]{e.right, e.up, e.back};
        for (int i = 0; i < 3; ++i) out[i] = static_cast<float>(v[0] * axes[i][0] + v[1] * axes[i][1] + v[2] * axes[i][2]);
    };
    for (const auto& m : there.all) {
        const auto n = static_cast<std::size_t>(about.count);
        if (n >= coop_movers::kMost) break;
        const double to[3]{m.at[0] - now.at[0], m.at[1] - now.at[1], m.at[2] - now.at[2]}, way[3]{m.speed[0] * seconds, m.speed[1] * seconds, m.speed[2] * seconds};
        const double other[3]{m.at[0] - before.at[0], m.at[1] - before.at[1], m.at[2] - before.at[2]};
        turned(now, to, c.mover[n]), turned(from, way, c.goes[n]);
        c.mover[n][3] = m.person ? 1.0f : 0.0f;
        float seen[4]{};
        turned(before, other, seen);
        about.person[n] = m.person;
        about.both[n] = seen[2] < -0.05f && std::fabs(seen[0] * before.sx) < -seen[2] && std::fabs(seen[1] * before.sy) < -seen[2];
        ++about.count;
    }
    c.seenLens[2] = static_cast<float>(about.count);
    return c;
}

void record_motion(ID3D12GraphicsCommandList* list, ID3D12Resource* depth, ID3D12Resource* told, const Constants& frame, MoverConstants movers, const Told& about, ID3D12Resource* kept, const fsr::Flow* flow) {
    const UINT set = heapNext++ % kHeapSets;
    take_answers(set);
    toldAbout[set] = about;
    movers.up[3] = static_cast<float>(set);
    std::memcpy(static_cast<std::uint8_t*>(moverUpload.mapped) + set * kMoverStride, &movers, sizeof(movers));
    const auto at = [&](UINT index) {
        auto handle = heap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += static_cast<SIZE_T>(set * kPerSet + index) * heapStep;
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
    write.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    device->CreateUnorderedAccessView(kept, nullptr, &write, at(3)); // None is fine: what goes there is dropped.
    write.Format = DXGI_FORMAT_R16G16_FLOAT;
    device->CreateUnorderedAccessView(flow ? flow->motion.get() : nullptr, nullptr, &write, at(4));
    write.Format = DXGI_FORMAT_R32_FLOAT;
    device->CreateUnorderedAccessView(flow ? flow->depth.get() : nullptr, nullptr, &write, at(5));
    write.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    device->CreateUnorderedAccessView(moverTold.get(), nullptr, &write, at(6));

    const auto open = change(motion.get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    const auto shut = change(motion.get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    list->ResourceBarrier(1, &open);
    if (kept) {
        const auto openKept = change(kept, kKeptState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        list->ResourceBarrier(1, &openKept);
    }
    const auto turn = [&](D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        if (!flow) return;
        const D3D12_RESOURCE_BARRIER both[]{change(flow->motion.get(), from, to), change(flow->depth.get(), from, to)};
        list->ResourceBarrier(2, both);
    };
    turn(kKeptState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12DescriptorHeap* heaps[]{heap.get()};
    list->SetDescriptorHeaps(1, heaps);
    list->SetComputeRootSignature(root.get());
    list->SetPipelineState(pass.get());
    list->SetComputeRoot32BitConstants(0, sizeof(Constants) / 4, &frame, 0);
    auto table = heap->GetGPUDescriptorHandleForHeapStart();
    table.ptr += static_cast<UINT64>(set) * kPerSet * heapStep;
    list->SetComputeRootDescriptorTable(1, table);
    list->SetComputeRootConstantBufferView(2, moverUpload.resource->GetGPUVirtualAddress() + set * kMoverStride);
    list->Dispatch((static_cast<UINT>(frame.size[0]) + 7) / 8, (static_cast<UINT>(frame.size[1]) + 7) / 8, 1);
    list->ResourceBarrier(1, &shut);
    if (about.count) {
        const auto open = change(moverTold.get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        const auto back = change(moverTold.get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        list->ResourceBarrier(1, &open);
        D3D12_TEXTURE_COPY_LOCATION to{}, line{};
        to.pResource = moverAnswers.resource.get();
        to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint = {set * kToldStride, {DXGI_FORMAT_R32G32B32A32_FLOAT, coop_movers::kMost, 1, 1, 256}};
        line.pResource = moverTold.get();
        const D3D12_BOX box{0, set, 0, coop_movers::kMost, set + 1, 1};
        list->CopyTextureRegion(&to, 0, 0, 0, &line, &box);
        list->ResourceBarrier(1, &back);
    }
    turn(D3D12_RESOURCE_STATE_UNORDERED_ACCESS, kKeptState);
    if (kept) {
        const auto shutKept = change(kept, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, kKeptState);
        list->ResourceBarrier(1, &shutKept);
    }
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
    const void *matrix = nullptr, *toldLens = nullptr;
    static float clip[4][4]; // sharpMutex is held.
    if (asked.denoise && (eyes[0] || eyes[2]) && map.get("WorldToViewMatrix", matrix) && map.get("ViewToClipMatrix", toldLens)) {
        float view[4][4];
        std::memcpy(view, matrix, sizeof(view));
        std::memcpy(clip, toldLens, sizeof(clip));
        eyes[1] = eye_of(view, clip, eyes[0] ? *eyes[0] : *eyes[2]);
    }
    Teller::Seen seen;
    for (std::size_t i = 0; i < eyes.size(); ++i)
        if (eyes[i]) seen[i] = views.is_p2(*eyes[i]);
    std::optional<Eye> eye;
    int player = 0;
    std::optional<std::uint64_t> which;
    bool mend = false; // Ray Reconstruction was told of the usual lens, and this picture has the other one.
    if (const auto from = teller.choose(seen)) {
        eye = eyes[*from];
        player = *seen[*from] ? 1 : 0;
        ++counts.from[*from];
        which = cameras.find(player, *eye);
        // One that is not recognised had most likely what his latest one has.
        const auto latest = camerasTo.load();
        const auto as = which ? *which : latest && static_cast<int>(latest & 1) != player ? latest - 1 : latest;
        const auto squeeze = lens::squeeze_of(as);
        const float shape = lens::plainAspect.load();
        if (const auto* noted = cameras.at(as, player); noted && squeeze && shape > 0.0f && *from == 1) {
            // The place is right in there and the lens is not. What was built says which it had.
            eye->sy = noted->sy * *squeeze;
            eye->sx = noted->sy / shape;
        }
        if (*from != 1 || squeeze) lens::drawn = coop_lens::measured(eye->sx, eye->sy, shape);
        mend = toldLens && lens::drawn.load() > 1.03f;
        if (mend) {
            static bool said = false;
            if (!std::exchange(said, true)) log("split screen: Ray Reconstruction was told of a lens of %.3f by %.3f, the picture has %.3f by %.3f, put right", clip[0][0], clip[1][1], eye->sx, eye->sy);
            clip[0][0] = static_cast<float>(eye->sx), clip[1][1] = static_cast<float>(eye->sy);
        }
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
    auto& mine = left[static_cast<std::size_t>(player)];
    mine.frame = 0;
    if (which) same::drawn(*which);
    // From whose last camera the game measured in this very frame, which was built a while ago.
    const bool own = which ? cameras.own(*which) && past::cameraTrust.load() >= 0 : past::ownCamera.load() && past::cameraTrust.load() > 0;
    // Measured from the other player's camera, nobody can say how somebody moves towards that one or away from it, and
    // people come apart. Then the picture is better left alone. Lists of another kind cannot hand anything to its shader.
    const bool keep = smooth.load() && own && !step.reset && list->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT && fit_kept(mine, asked.told);
    if (smooth.load()) {
        ++smoothCounts.asked;
        smoothCounts.other += !own;
        smoothCounts.unknown += !which;
        if (which && keep) mine.frame = *which, mine.eye = *eye, mine.used[0] = static_cast<float>(asked.width), mine.used[1] = static_cast<float>(asked.height);
        if (which) {
            if (drawn.size() >= 8) drawn.erase(drawn.begin());
            drawn.push_back({player, *which, {left[0].frame, left[1].frame}, {left[0].eye, left[1].eye}, {{{left[0].used[0], left[0].used[1]}, {left[1].used[0], left[1].used[1]}}}});
        }
    }
    // How far his last picture is back, in lengths of this frame.
    const float back = which && *which > static_cast<std::uint64_t>(step.steps) ? spans.between(*which - static_cast<std::uint64_t>(step.steps), *which, *which) : static_cast<float>(step.steps);
    auto& flow = fsr::flows[static_cast<std::size_t>(player)];
    const bool flowing = fsr::wanted.load() && list->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT && fit_flow(flow, asked.told);
    if (flowing) {
        ++flow.count;
        flow.eye = *eye;
        flow.cut = step.reset;
        flow.usedWidth = asked.width, flow.usedHeight = asked.height;
    }
    if (!step.reset) {
        Told about;
        const auto movers = movers_for(which, *eye, own ? step.same : step.other, step.other, about);
        record_motion(list, asked.depth, asked.told,
                      constants(*eye, step.same, own ? step.same : step.other, static_cast<float>(asked.width), static_cast<float>(asked.height),
                                asked.scaleX, asked.scaleY, back, asked.engineReset != 0), movers, about, keep ? mine.kept.get() : nullptr, flowing ? &flow : nullptr);
        map.set("MotionVectors", motion.get());
        if (asked.frameMs > 0.0f) map.set("FrameTimeDeltaInMsec", asked.frameMs * back);
    }
    // The engine asks for a new start whenever the view jumps, which is now every frame.
    map.set("Reset", reset ? 1 : 0);

    ++counts.players[player];
    counts.resets += reset;
    counts.engineResets += asked.engineReset != 0;
    float jitter = 0.0f, down = 0.0f;
    if (map.get("Jitter.Offset.X", jitter)) {
        counts.jitter[player][0] = std::min(counts.jitter[player][0], jitter);
        counts.jitter[player][1] = std::max(counts.jitter[player][1], jitter);
        if (counts.players[0] + counts.players[1] <= 600 && map.get("Jitter.Offset.Y", down)) counts.places.note(player, jitter, down);
    }
    if (counts.players[0] + counts.players[1] == 600) {
        log("split screen: DLSS frames P1 %d, P2 %d, unknown %d, told by %d/%d/%d, new starts %d (engine asked for %d), jitter P1 %.2f..%.2f P2 %.2f..%.2f",
            counts.players[0], counts.players[1], counts.unknown, counts.from[0], counts.from[1], counts.from[2], counts.resets, counts.engineResets,
            counts.jitter[0][0], counts.jitter[0][1], counts.jitter[1][0], counts.jitter[1][1]);
        log("split screen: drawn from %d places inside a pixel for P1 and %d for P2, %d of them the same", counts.places.count(0), counts.places.count(1), counts.places.common());
    }
    // Reflections move against the other player's picture as well. Without this one it works them out
    // from the hit distance and the camera, which belong to the right player.
    ID3D12Resource* mirrored = nullptr;
    if (asked.denoise && map.get("GBuffer.SpecularMvec", mirrored)) map.set("GBuffer.SpecularMvec", static_cast<ID3D12Resource*>(nullptr));
    past::upscaled(list, player != 0);
    scaledLast = player != 0 ? 1 : 0;
    ++scaledCount;
    if (mend) map.set("ViewToClipMatrix", static_cast<const void*>(clip));
    const auto result = nextEvaluate(list, use, params, progress);
    if (mend) map.set("ViewToClipMatrix", toldLens);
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

// The frame of `eye`'s is about to be shown. How each player's picture gets to where he is now.
void onwards(int eye, std::array<Onward, 2>& out, std::array<ID3D12Resource*, 2>& kept) {
    out = {};
    kept = {};
    if (!smooth.load()) return;
    std::lock_guard lock(sharpMutex);
    // The newest of his: a frame that was drawn but never shown is still in here.
    const auto it = std::find_if(drawn.rbegin(), drawn.rend(), [&](const Drawn& d) { return d.player == eye; });
    if (it == drawn.rend()) {
        pictureOf = {};
        return;
    }
    const Drawn now = *it;
    drawn.erase(drawn.begin(), it.base());
    pictureOf[static_cast<std::size_t>(eye)] = now.frame;
    // The newest camera is a frame or more ahead of the picture that is about to be shown.
    const auto newest = now.frame + (quick.load() ? 1 : 0);
    const bool soon = newest == now.frame || (cameras.at(newest, 0) && cameras.at(newest, 1));
    smoothCounts.soon += soon && newest != now.frame;
    const auto show = soon ? newest : now.frame;
    for (int player = 0; player < 2; ++player) {
        const auto p = static_cast<std::size_t>(player);
        kept[p] = left[p].kept.get();
        // What was kept has to belong to the picture that is there.
        if (!now.of[p] || now.of[p] >= show || !kept[p] || pictureOf[p] != now.of[p]) continue;
        const auto *from = cameras.at(now.of[p], player), *said = cameras.at(show, player);
        // P2's camera is the mod's own, so what was noted is right in every frame. P1's is not: see Cameras::passing.
        bool guessed = false;
        const auto to = player == 0 ? cameras.passing(show, 0, &guessed) : said ? std::optional<Eye>(*said) : std::nullopt;
        if (player == 0 && to && said) {
            const double lines = (said->back[0] - to->back[0]) * to->up[0] + (said->back[1] - to->back[1]) * to->up[1] + (said->back[2] - to->back[2]) * to->up[2];
            smoothCounts.off += std::fabs(lines) * to->sy * 540.0;
            smoothCounts.guessed += guessed;
        }
        if (!from || !to) {
            ++smoothCounts.gone;
            continue;
        }
        if (const auto way = onward(now.eyes[p], *from, *to, static_cast<int>(show - now.of[p]))) {
            out[p] = *way;
            out[p].frames = spans.between(now.of[p], show, now.of[p]);
            out[p].used[0] = now.used[p][0], out[p].used[1] = now.used[p][1];
            ++smoothCounts.given;
        } else {
            ++smoothCounts.cut;
        }
    }
    if (smoothCounts.asked >= 1200) {
        if (smoothLines++ < 20)
            log("split screen: frames in between: %d made for %d frames, %d frames not recognised, %d cameras gone, %d too far, %d measured from the other's camera, %d in order", smoothCounts.given, smoothCounts.asked,
                smoothCounts.unknown, smoothCounts.gone, smoothCounts.cut, smoothCounts.other, cameras.in_order());
        if (smoothLines < 20 && smoothCounts.given)
            log("split screen: frames in between: during P2's frames the game has P1's camera %.1f lines off on average; %d times his next one was not there yet", smoothCounts.off / smoothCounts.given, smoothCounts.guessed);
        smoothCounts = {};
    }
}
void note_cameras(std::uint64_t frame, const Eye& p1, const Eye& p2, bool own, float seconds, std::vector<coop_movers::Mover> movers) {
    std::lock_guard lock(sharpMutex);
    moved[frame % moved.size()] = {frame, std::move(movers)};
    spans.note(frame, seconds);
    // How unequal the two players' frames are: that is what made cars twitch.
    static double sum[2]{}, jump = 0.0;
    static float before = 0.0f;
    static int count = 0, lines = 0;
    if (seconds > 0.002f && seconds < 0.15f) {
        sum[frame & 1] += seconds, jump += before > 0.0f ? std::fabs(seconds - before) : 0.0, before = seconds;
        if (++count >= 1500) {
            if (lines++ < 30) log("split screen: frame lengths: P1's %.1f ms, P2's %.1f ms, from one to the next %.1f ms different", sum[0] / (count / 2) * 1000.0, sum[1] / (count / 2) * 1000.0, jump / count * 1000.0);
            sum[0] = sum[1] = jump = 0.0, count = 0;
        }
    }
    cameras.add(frame, p1, p2, own);
    camerasTo = frame;
}

// Where a player looked from in the last frame built for him.
std::optional<Eye> newest_eye(int player) {
    std::lock_guard lock(sharpMutex);
    auto frame = camerasTo.load();
    if (static_cast<int>(frame & 1) != player && frame) --frame;
    const auto* eye = cameras.at(frame, player);
    return eye ? std::optional<Eye>(*eye) : std::nullopt;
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
