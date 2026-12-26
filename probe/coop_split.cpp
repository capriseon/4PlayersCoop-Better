// Split screen for GTA VI build 1794606036: engine hooks and the picture made at Present.
// The hooks sit on top of the ones coop_camera_bridge.inl installs. That bridge passes a call
// through untouched unless it comes straight from the engine, so the two never both adjust a frame.
#include "coop_split.h"
#include "coop_things.h"
#include "coop_steady_light.h"
#include "coop_turns.h"
#include "coop_dlss.h"
#include "coop_far.h"
#include "coop_same.h"
#include "coop_scene.h"
#include "coop_watch.h"
#include "coop_light.h"
#include "coop_calls.h"
#include "coop_code_notes.h"
#include "coop_notes.h"
#include "coop_past.h"
#include "coop_quality.h"
#include "coop_boom.h"
#include "coop_ears.h"
#include "coop_triple.h"

#include "minhook/include/MinHook.h"
#include <shvi/shvi.h>

#include <windows.h>
#include <d3d12.h>
#include <d3dcommon.h>
#include <dxgi1_4.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#pragma GCC diagnostic ignored "-Wattributes"
#pragma GCC diagnostic ignored "-Wunused-function"
#include "ffx/framegeneration/include/ffx_framegeneration.h"
#include "ffx/api/include/dx12/ffx_api_dx12.h"
#pragma GCC diagnostic pop

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>

#if defined(_MSC_VER)
#include <intrin.h>
#define COOP_RETURN_ADDRESS() _ReturnAddress()
#else
#define COOP_RETURN_ADDRESS() __builtin_return_address(0)
#endif

namespace coop_split {
namespace {

const shvi_api* host = nullptr;
Log logLine = nullptr;

template <typename... Args>
void log(const char* format, Args... args) {
    if (!logLine) return;
    char line[256];
    std::snprintf(line, sizeof(line), format, args...);
    logLine(line);
}

std::mutex stateMutex; // Guards everything down to the hooks.
std::atomic<float> tickSeconds{0.0f};
FrameInput shared;
std::string failure;
bool swapAsked = false;

std::atomic<Status> status{Status::Idle};
std::atomic<bool> alternate{false};     // The engine renders P2 every other frame.
std::atomic<bool> showDecoy{false};     // P2's frames look away while the frames are being told apart.
std::atomic<std::uint64_t> publishedAt{0};
std::atomic<std::uint64_t> built{0};    // Frames the engine has built.

void engage(bool on);
namespace sharp { std::optional<coop_dlss::Eye> newest_eye(int player); }
namespace sharp {
void built_for_p2(const View& view);
extern std::atomic<bool> smooth;
void onwards(int eye, std::array<coop_dlss::Onward, 2>& out, std::array<ID3D12Resource*, 2>& kept);
void note_cameras(std::uint64_t frame, const coop_dlss::Eye& p1, const coop_dlss::Eye& p2, bool own, float seconds, std::vector<coop_movers::Mover> movers);
}
struct Graphics;
// FSR's frame generation, once per player (coop_split_fsr.inl).
namespace fsr {
constexpr float kNear = 0.1f;
struct Flow; // What the upscaler's pass leaves behind for it.
extern std::atomic<bool> wanted, ready;
ID3D12Resource* frame(Graphics& g, ID3D12GraphicsCommandList* list, int eye, bool three);
ID3D12Resource* without_words(std::size_t player); // What FSR was given for it. Its alpha says where words were.
void rest(Graphics& g);
void stop();
}
namespace past { extern std::atomic<bool> ownCamera, storeOwn; extern std::atomic<int> cameraTrust; void camera_failed(); }
void drop_engine_hooks();

void fail(const char* why) {
    {
        std::lock_guard lock(stateMutex);
        failure = why;
    }
    engage(false);
    alternate = false;
    status = Status::Failed;
    log("split screen: stopped (%s)", why);
}

// ------------------------------------------------------------------ engine hooks

constexpr std::uintptr_t kBuildFrameRva = 0xA81940;
constexpr std::uintptr_t kPrepareSceneRva = 0x11C68F0;
constexpr std::uintptr_t kPrepareSceneCallRva = 0xA81AE1;
constexpr std::uintptr_t kBuildFrustumRva = 0x11C6CA0;
constexpr std::uintptr_t kBuildFrustumCallRva = 0x11C6C34;
constexpr std::uintptr_t kApplyViewRva = 0x874E80;
constexpr std::uintptr_t kPublishCallRva = 0x4A24896;
constexpr std::uintptr_t kSceneLensScaleRva = 0xAE6EC0;
constexpr std::uintptr_t kMainViewportOwnerRva = 0xA94D9F0;
constexpr std::uintptr_t kPublishSceneRva = 0xF51CB0;
constexpr std::uintptr_t kPublishSceneCallRva = 0xC6CB20;

using PackedPosition = coop_scene::Place;
struct alignas(16) EnginePose {
    float axes[3][4]; // Right, forward, up.
    PackedPosition position;
};
struct alignas(16) EngineCameraInput {
    EnginePose pose;
    std::byte lensFields[0x10];
    float fovDegrees;
    std::byte extraFields[0x5C];
};
static_assert(sizeof(EnginePose) == 0x40);
static_assert(offsetof(EngineCameraInput, fovDegrees) == 0x50);
static_assert(sizeof(EngineCameraInput) == 0xB0);
struct alignas(16) Vector {
    float lane[4];
};
struct alignas(16) FrustumTransform {
    Vector right, up, backward, origin;
};

using BuildFrameFn = void (*)();
using PrepareSceneFn = void (*)(const EnginePose*, float, float, const Vector*);
using BuildFrustumFn = void (*)(void*, const FrustumTransform*, const Vector*, const Vector*, const Vector*, const Vector*);
using ApplyViewFn = void (*)(void*, const EngineCameraInput*);
BuildFrameFn nextBuildFrame = nullptr;
PrepareSceneFn nextPrepareScene = nullptr;
BuildFrustumFn nextBuildFrustum = nullptr;
ApplyViewFn nextApplyView = nullptr;
using PublishSceneFn = void (*)(const EngineCameraInput*);
PublishSceneFn nextPublishScene = nullptr;

std::uintptr_t image = 0;
std::atomic<int> insideHooks{0};
bool hooked = false;
struct Patch {
    std::uintptr_t rva;
    std::uint8_t bytes[5];
};
std::array<Patch, 5> patches{{{kBuildFrameRva, {}}, {kPrepareSceneRva, {}}, {kBuildFrustumRva, {}}, {kApplyViewRva, {}}, {kPublishSceneRva, {}}}};

struct FramePlan {
    bool p2 = false;
    std::uint64_t frame = 0;
    View view{};
    float widening = 1.0f; // P1's lens. The rest of P1's camera is the game's own.
    float lens = 0.0f;     // The field of view this frame's scene was prepared with.
};
// The engine prepares a frame on the thread that builds it.
thread_local FramePlan* plan = nullptr;

PackedPosition encode(Point3 at) {
    const auto sector = [](float value) {
        const float scaled = std::clamp(value / 32.0f, -32768.0f, 32767.0f);
        return static_cast<std::int16_t>(std::lround(scaled));
    };
    PackedPosition out{};
    out.sectorX = sector(at.x);
    out.sectorY = sector(at.y);
    out.x = at.x - 32.0f * out.sectorX;
    out.y = at.y - 32.0f * out.sectorY;
    out.z = at.z;
    return out;
}

void set_pose(EnginePose& pose, const View& view) {
    const Point3 rows[3]{view.right, view.forward, view.up};
    for (int row = 0; row < 3; ++row) {
        pose.axes[row][0] = rows[row].x;
        pose.axes[row][1] = rows[row].y;
        pose.axes[row][2] = rows[row].z;
        pose.axes[row][3] = 0.0f;
    }
    pose.position = encode(view.position);
}

bool usable(const View& view) {
    for (const Point3& v : {view.position, view.right, view.forward, view.up})
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return false;
    return std::fabs(view.position.x) < 1000000.0f && std::fabs(view.position.y) < 1000000.0f &&
        view.fov >= 20.0f && view.fov <= 100.0f;
}

struct Inside {
    Inside() { insideHooks.fetch_add(1); }
    ~Inside() { insideHooks.fetch_sub(1); }
};

bool readable(std::uintptr_t at, std::size_t bytes) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info))) return false;
    constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
        PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return info.State == MEM_COMMIT && (info.Protect & kReadable) && !(info.Protect & PAGE_GUARD) &&
        at + bytes <= reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
}

bool from_engine(void* caller, std::uintptr_t callRva) {
    return reinterpret_cast<std::uintptr_t>(caller) == image + callRva + 5;
}

// The camera's place in the game's own data (coop_scene.h). The game takes it once per update, some way
// ahead of building the frame.
struct Scene {
    std::mutex mutex;
    coop_scene::Copies copies;
    std::vector<coop_scene::Range> data;
    bool sectionsRead = false;
    EngineCameraInput p1{};
    PackedPosition p2{};
    View view{};                 // P2's camera, kept for the frame it was given to the game for.
    std::uint64_t viewFor = 0;
    View other{};                // His camera at that moment in every update, also when the frame is P1's.
    std::uint64_t otherFor = 0;
    std::uint64_t placedFor = 0; // The frame the game's data holds P2's place for. 0 when it holds P1's.
    bool turned = false;         // It holds P2's direction as well.
    int placed = 0, builtForP2 = 0, early = 0, whole = 0;
    DWORD publishThread = 0;
    bool logged = false;
    double publishedMs = 0.0, builtMs = 0.0;    // When these last happened,
    double before = 0.0, building = 0.0, after = 0.0; // and how long each stretch takes, added up.
    int timed = 0;
    double usual = 0.0, last = 0.0;             // From the end of a frame of P2's to the next camera.
    bool builtP2 = false;
} scene;
std::atomic<double> lastBuilt{0.0};
std::atomic<bool> scenePlaced{false}; // As `placedFor`, for whoever cannot wait for the lock.
std::atomic<int> sceneMode{static_cast<int>(coop_scene::Mode::Off)};
std::atomic<bool> seeEveryone{false};

double clock_ms() {
    static const double each = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1000.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * each;
}

// The parts of the game's image that hold its variables.
void read_sections() {
    if (!scene.sectionsRead) scene.copies.known(image + 0xA02CF70);
    if (std::exchange(scene.sectionsRead, true) || !readable(image, sizeof(IMAGE_DOS_HEADER))) return;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000 ||
        !readable(image + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS64))) return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    const auto* section = IMAGE_FIRST_SECTION(nt);
    const unsigned count = std::min<unsigned>(nt->FileHeader.NumberOfSections, 64);
    if (!readable(reinterpret_cast<std::uintptr_t>(section), count * sizeof(*section))) return;
    for (unsigned i = 0; i < count; ++i) {
        const auto flags = section[i].Characteristics;
        if ((flags & IMAGE_SCN_MEM_WRITE) && !(flags & IMAGE_SCN_MEM_DISCARDABLE))
            scene.data.push_back({image + section[i].VirtualAddress, image + section[i].VirtualAddress + section[i].Misc.VirtualSize});
    }
}

// Plain memory all the way. Pages someone watches or protects are left alone.
bool plain_memory(std::uintptr_t at, std::size_t bytes) {
    for (const auto end = at + bytes; at < end;) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info)) || info.State != MEM_COMMIT ||
            (info.Protect != PAGE_READWRITE && info.Protect != PAGE_WRITECOPY && info.Protect != PAGE_EXECUTE_READWRITE)) return false;
        at = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
    }
    return true;
}

// The game's data back to P1. `scene.mutex` is held.
void restore_scene() {
    if (!std::exchange(scene.placedFor, 0)) return;
    scenePlaced = false;
    // Nowhere to put it back by hand: let the game take P1's camera again.
    const int moved = scene.copies.move(scene.p2, scene.p1.pose.position);
    if (std::exchange(scene.turned, false) || !moved) nextPublishScene(&scene.p1);
}

// The same without calling into the game, for other threads. Only the place is still P2's by then.
void put_back(std::uint64_t frame) {
    if (scene.placedFor != frame) return;
    scene.placedFor = 0;
    scenePlaced = false;
    scene.copies.move(scene.p2, scene.p1.pose.position);
}

namespace far_detail {
void expect(bool p2, const PackedPosition& at);
void done();
}
namespace same { // One detail for both (coop_split_same.inl).
void frame(const PackedPosition& p1, const Point3& ahead1, const PackedPosition& p2, const Point3& ahead2);
void rest();
}
namespace ears { // The game's ears (coop_split_ears.inl). `scene.mutex` is held.
void home(const PackedPosition& mine);
void rest();
void placed(const PackedPosition& theirs, const PackedPosition& mine);
void turn(bool p2);
}

// Gives P1's place back a set time after P2's frame was built, for the ways that ask for one.
struct Keeper {
    HANDLE thread = nullptr, wake = nullptr;
    std::atomic<bool> leaving{false};
    std::atomic<std::uint64_t> frame{0};
    std::atomic<double> due{0.0};

    static DWORD WINAPI run(void* self) {
        auto& k = *static_cast<Keeper*>(self);
        while (WaitForSingleObject(k.wake, INFINITE) == WAIT_OBJECT_0 && !k.leaving.load()) {
            const auto frame = k.frame.load();
            for (double left; (left = k.due.load() - clock_ms()) > 0.0;) {
                if (left > 2.0) Sleep(1);
                else YieldProcessor();
            }
            std::lock_guard lock(scene.mutex);
            if (frame) put_back(frame);
        }
        return 0;
    }
    bool after(std::uint64_t which, double ms) {
        if (!thread) {
            wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            thread = wake ? CreateThread(nullptr, 0, &run, this, 0, nullptr) : nullptr;
            if (thread) SetThreadPriority(thread, THREAD_PRIORITY_HIGHEST);
        }
        if (!thread) return false;
        frame = which;
        due = clock_ms() + ms;
        SetEvent(wake);
        return true;
    }
    void stop() {
        if (thread) {
            leaving = true;
            SetEvent(wake);
            WaitForSingleObject(thread, 2000);
            CloseHandle(thread);
        }
        if (wake) CloseHandle(wake);
        thread = wake = nullptr;
        leaving = false;
    }
} keeper;

void on_publish_scene(const EngineCameraInput* input) {
    Inside guard;
    if (from_engine(COOP_RETURN_ADDRESS(), kPublishSceneCallRva)) far_detail::done();
    const auto mode = static_cast<coop_scene::Mode>(sceneMode.load());
    if (!input || !from_engine(COOP_RETURN_ADDRESS(), kPublishSceneCallRva) || (mode == coop_scene::Mode::Off && !seeEveryone.load()) ||
        !alternate.load() || showDecoy.load() || status.load() != Status::Live) {
        if (std::lock_guard lock(scene.mutex); scene.placedFor) restore_scene();
        ears::rest();
        same::rest();
        nextPublishScene(input);
        return;
    }
    std::lock_guard lock(scene.mutex);
    read_sections();
    scene.publishThread = GetCurrentThreadId();
    const auto frame = built.load() + 1; // The one this update is for.
    View view;
    bool busy;
    float lens;
    {
        std::lock_guard state(stateMutex);
        lens = widening(shared.layout) * shared.p1Lens;
        view = shared.p2;
        busy = shared.p1Busy;
    }
    // What the last frame of P2's left behind goes back first, so nothing of P1's update starts from it.
    restore_scene();
    scene.publishedMs = clock_ms();
    if (scene.builtMs > 0.0) {
        const double stretch = scene.publishedMs - scene.builtMs;
        scene.after += stretch;
        if (scene.builtP2 && stretch < 100.0) {
            scene.last = stretch;
            scene.usual += (stretch - scene.usual) * (scene.usual > 0.0 ? 0.1 : 1.0);
        }
    }
    // Whoever comes into P1's wider view has to be ready as well.
    EngineCameraInput mine = *input;
    if (lens > 1.0f) mine.fovDegrees = widen(input->fovDegrees, lens);
    scene.p1 = mine;
    scene.other = view, scene.otherFor = usable(view) ? frame : 0;
    // First find out where P1's place has to go back to.
    if (!(frame & 1) || !usable(view) || !(scene.copies.found() || scene.copies.searched())) {
        nextPublishScene(&mine);
        scene.copies.learn(scene.data, input->pose.position, plain_memory);
        ears::home(input->pose.position);
        ears::turn(false);
        return;
    }
    scene.view = view;
    scene.viewFor = frame;
    scene.p2 = encode(view.position);
    EngineCameraInput adjusted = *input;
    // People outside this camera's view are not made ready to be drawn, so P2 misses whoever P1 looks away
    // from. P1 also aims by the direction: while he does, it stays his.
    scene.turned = seeEveryone.load() && !busy;
    if (scene.turned) {
        set_pose(adjusted.pose, view);
        adjusted.fovDegrees = view.fov;
        ++scene.whole;
    } else {
        adjusted.pose.position = scene.p2;
    }
    nextPublishScene(&adjusted);
    scene.copies.move(input->pose.position, scene.p2);
    ears::placed(scene.p2, input->pose.position);
    ears::turn(true);
    scene.placedFor = frame;
    scenePlaced = true;
}

void on_build_frame() {
    Inside guard;
    const auto frame = built.fetch_add(1) + 1;
    FramePlan now;
    now.frame = frame;
    if (alternate.load()) {
        const bool p2 = frame & 1;
        {
            std::lock_guard lock(stateMutex);
            now.view = showDecoy.load() ? shared.decoy : shared.p2;
            now.widening = widening(shared.layout) * shared.p1Lens;
        }
        now.p2 = p2 && usable(now.view);
        static std::atomic<bool> tried{false};
        if (now.p2 && !tried.exchange(true)) log("split screen: first use of P2's own frame");
    }
    bool placed = false;
    const auto mode = static_cast<coop_scene::Mode>(sceneMode.load());
    const bool handing = mode != coop_scene::Mode::Off || seeEveryone.load();
    if (handing) {
        std::lock_guard lock(scene.mutex);
        const double start = clock_ms();
        if (scene.publishedMs > 0.0) scene.before += start - scene.publishedMs;
        if (scene.placedFor && (scene.placedFor != frame || !now.p2)) {
            restore_scene(); // Meant for another frame.
            ++scene.early;
        }
        placed = scene.placedFor == frame;
        if (now.p2 && scene.viewFor == frame) now.view = scene.view; // One camera for everything in the frame.
        if (now.p2 && status.load() == Status::Live) {
            ++scene.builtForP2;
            scene.placed += placed;
            if (scene.builtForP2 == 300 && !std::exchange(scene.logged, true)) {
                const double frames = std::max(scene.timed, 1);
                log("split screen: P2's place in the world, way %s: %d of %d frames, %d with his direction, %d spots, %d early, threads %lu and %lu",
                    coop_scene::keys[static_cast<std::size_t>(mode)], scene.placed, scene.builtForP2, scene.whole, scene.copies.found(),
                    scene.early, scene.publishThread, GetCurrentThreadId());
                log("split screen: a frame: %.1f ms from the camera to the build, %.1f ms building, %.1f ms until the next camera",
                    scene.before / frames, scene.building / frames, scene.after / frames);
                int lines = 0;
                scene.copies.each(image, [&](std::uintptr_t at, bool packed) {
                    if (++lines <= 12) log("split screen: spot %llX%s", static_cast<unsigned long long>(at), packed ? "" : " (world)");
                });
            }
        }
    }
    if (now.p2) sharp::built_for_p2(now.view);
    auto* before = plan;
    plan = now.p2 || now.widening > 1.0f || alternate.load() ? &now : nullptr;
    const double start = clock_ms();
    nextBuildFrame();
    plan = before;
    if (handing) {
        std::lock_guard lock(scene.mutex);
        scene.builtMs = clock_ms();
        scene.builtP2 = now.p2;
        lastBuilt = scene.builtMs;
        scene.building += scene.builtMs - start;
        ++scene.timed;
        // What gets how much detail in the next frame is decided from here on.
        if (alternate.load() && !showDecoy.load() && status.load() == Status::Live && usable(now.view) && scene.publishedMs > 0.0) {
            const bool p2Next = (frame + 1) & 1;
            far_detail::expect(p2Next, p2Next ? encode(now.view.position) : scene.p1.pose.position);
            const auto& ahead = scene.p1.pose.axes[1];
            same::frame(scene.p1.pose.position, {ahead[0], ahead[1], ahead[2]}, encode(now.view.position), now.view.forward);
        } else {
            same::rest();
        }
        if (!placed || scene.placedFor != frame) return;
        // P1's next update steers by the direction, so that goes back at once.
        if (scene.turned && mode != coop_scene::Mode::Off) {
            scene.turned = false;
            EngineCameraInput back = scene.p1;
            back.pose.position = scene.p2;
            nextPublishScene(&back);
            ears::placed(scene.p2, scene.p1.pose.position);
        }
        const double hold = coop_scene::hold_ms(mode, scene.usual, scene.last);
        if (mode == coop_scene::Mode::Off || !scene.copies.found() || (hold > 0.0 && !keeper.after(frame, hold))) restore_scene();
    }
}

void on_prepare_scene(const EnginePose* pose, float fov, float lensScale, const Vector* focus) {
    Inside guard;
    if (!plan || !pose || !from_engine(COOP_RETURN_ADDRESS(), kPrepareSceneCallRva)) {
        nextPrepareScene(pose, fov, lensScale, focus);
        return;
    }
    EnginePose adjusted = *pose;
    if (plan->p2) set_pose(adjusted, plan->view);
    fov = plan->p2 ? plan->view.fov : widen(fov, plan->widening);
    plan->lens = fov;
    if (lensScale != 1.0f) lensScale = reinterpret_cast<float (*)(float)>(image + kSceneLensScaleRva)(fov);
    nextPrepareScene(&adjusted, fov, lensScale, focus);
}

void on_build_frustum(void* output, const FrustumTransform* transform, const Vector* horizontal, const Vector* vertical,
                      const Vector* nearPlane, const Vector* options) {
    Inside guard;
    if (!plan || !transform || !horizontal || !vertical || !from_engine(COOP_RETURN_ADDRESS(), kBuildFrustumCallRva) ||
        !(vertical->lane[0] > 0.0f) || !std::isfinite(vertical->lane[0]) || !std::isfinite(horizontal->lane[0])) {
        nextBuildFrustum(output, transform, horizontal, vertical, nearPlane, options);
        return;
    }
    // The engine's pass uses 70% of the vertical angle and its own horizontal scale.
    const float lens = plan->p2 ? plan->view.fov : plan->lens;
    float tangent = std::tan(lens * 0.00610865233f);
    // P1's lens only grew: never cull with less than the engine asked for.
    if (!plan->p2) tangent = std::isfinite(tangent) ? std::max(tangent, vertical->lane[0]) : vertical->lane[0];
    const float across = tangent * horizontal->lane[0] / vertical->lane[0];
    const Vector tall{{tangent, tangent, tangent, tangent}}, wide{{across, across, across, across}};
    if (!plan->p2) {
        nextBuildFrustum(output, transform, &wide, &tall, nearPlane, options);
        return;
    }
    FrustumTransform adjusted = *transform;
    const View& view = plan->view;
    const auto set = [](Vector& out, Point3 value, float sign) {
        out.lane[0] = value.x * sign;
        out.lane[1] = value.y * sign;
        out.lane[2] = value.z * sign;
    };
    set(adjusted.right, view.right, 1.0f);
    set(adjusted.up, view.up, 1.0f);
    set(adjusted.backward, view.forward, -1.0f);
    set(adjusted.origin, view.position, 1.0f);
    nextBuildFrustum(output, &adjusted, &wide, &tall, nearPlane, options);
}

// Whether the game now takes `mine` for the last frame's camera. If not, nothing is built on it. `now` is the camera it
// was just given. The game has a record per frame under way, and which one it uses depends on the thread, so the ones
// that hold this camera are looked at.
void check_last_camera(const PackedPosition& now, const PackedPosition& mine, const PackedPosition& others) {
    constexpr std::uintptr_t kTable = 0xA94BBB0, kSize = 0x730, kIndex = 0xA210D10, kNow = 0xF0, kLast = 0x1F0;
    constexpr int kRecords = 16;
    static const bool there = readable(image + kIndex, 8) && readable(image + kTable, 16) && readable(image + kTable + kSize * kRecords - 16, 16);
    if (!there) return;
    const auto off = [](const float (&at)[3], const PackedPosition& p) {
        return std::max({std::fabs(at[0] - p.world(0)), std::fabs(at[1] - p.world(1)), std::fabs(at[2] - p.world(2))});
    };
    float at[3]{}, best = 1e9f, other = 1e9f;
    int found = 0, which = -1;
    for (int i = 0; i < kRecords; ++i) {
        const auto record = image + kTable + static_cast<std::uintptr_t>(i) * kSize;
        float current[3], last[3];
        std::memcpy(current, reinterpret_cast<const void*>(record + kNow), sizeof(current));
        if (!(off(current, now) < 0.02f)) continue;
        std::memcpy(last, reinterpret_cast<const void*>(record + kLast), sizeof(last));
        ++found;
        if (const float away = off(last, mine); away < best) best = away, other = off(last, others), which = i, std::memcpy(at, last, sizeof(at));
    }
    static int unknown = 0;
    if (!found) {
        if (++unknown == 60) log("split screen: the game's record of the last camera was not found, so separate shadows go by their looks alone");
        return;
    }
    if (best < 0.05f) {
        if (++past::cameraTrust == 60) log("split screen: the game measures from the same player's last camera now (record %d of %d)", which, found);
        return;
    }
    if (best > other) past::cameraTrust -= 20;
    else past::cameraTrust -= 1; // Close together the two are hard to tell apart.
    if (past::cameraTrust.load() < -60) {
        past::ownCamera = false;
        past::camera_failed();
        std::int32_t index[2];
        std::memcpy(index, reinterpret_cast<const void*>(image + kIndex), sizeof(index));
        log("split screen: separate shadows rest (the last camera did not change: %.2f %.2f %.2f, his %.2f %.2f %.2f, the other's %.2f %.2f %.2f, record %d of %d, index %d and %d)", at[0], at[1], at[2],
            mine.world(0), mine.world(1), mine.world(2), others.world(0), others.world(1), others.world(2), which, found, index[0], index[1]);
    }
}

// Where both players look from in this frame, for the frames in between.
void note_both(const EngineCameraInput& input, const EngineCameraInput& adjusted, bool own) {
    const auto eye_from = [](const Point3 (&rows)[4], float fov) {
        coop_dlss::Camera c{};
        for (int r = 0; r < 4; ++r) c.rows[r][0] = rows[r].x, c.rows[r][1] = rows[r].y, c.rows[r][2] = rows[r].z;
        c.nearPlane = 0.1f, c.farPlane = 1000.0f, c.fovDegrees = fov, c.aspect = 16.0f / 9.0f; // Only compared with one another.
        return coop_dlss::Eye::from(c);
    };
    const auto from_engine_input = [&](const EngineCameraInput& in) {
        const auto axis = [&](int r, float sign) { return Point3{in.pose.axes[r][0] * sign, in.pose.axes[r][1] * sign, in.pose.axes[r][2] * sign}; };
        return eye_from({axis(0, 1), axis(2, 1), axis(1, -1), {in.pose.position.world(0), in.pose.position.world(1), in.pose.position.world(2)}}, in.fovDegrees);
    };
    EngineCameraInput p1 = plan->p2 ? input : adjusted;
    if (plan->p2) p1.fovDegrees = widen(input.fovDegrees, plan->widening);
    View p2 = plan->view;
    {
        std::lock_guard lock(scene.mutex);
        // In P2's frames the game may hold P2's place for P1's.
        if (scene.otherFor == plan->frame) {
            if (plan->p2) p1 = scene.p1;
            else p2 = scene.other;
        }
    }
    if (!usable(p2)) return;
    const auto one = from_engine_input(p1);
    const auto two = eye_from({p2.right, p2.up, {-p2.forward.x, -p2.forward.y, -p2.forward.z}, p2.position}, p2.fov);
    if (!one || !two) return;
    std::vector<coop_movers::Mover> movers;
    {
        std::lock_guard state(stateMutex);
        movers = shared.movers;
    }
    sharp::note_cameras(plan->frame, *one, *two, own, tickSeconds.load(), std::move(movers));
}

#include "coop_split_lens.inl"

void on_apply_view(void* owner, const EngineCameraInput* input) {
    Inside guard;
    if (!plan || !owner || !input || !from_engine(COOP_RETURN_ADDRESS(), kPublishCallRva) ||
        owner != *reinterpret_cast<void* const*>(image + kMainViewportOwnerRva)) {
        nextApplyView(owner, input);
        return;
    }
    EngineCameraInput adjusted = *input;
    if (plan->p2) set_pose(adjusted.pose, plan->view);
    adjusted.fovDegrees = plan->p2 ? plan->view.fov : widen(input->fovDegrees, plan->widening);
    // The viewport also keeps the camera of the frame before, the other player's. The game measures how everything
    // moved from it, and coop_dlss.h takes that camera out again. When each player has his own last frame
    // (coop_split_past.inl), it has to be his own last camera: showing the viewport that one first makes it the last.
    static std::array<EngineCameraInput, 2> last{};
    static std::array<std::uint64_t, 2> lastFrame{};
    static std::array<float, 2> lastSqueeze{1.0f, 1.0f};
    const std::size_t who = plan->p2 ? 1 : 0;
    const bool own = alternate.load() && past::ownCamera.load() && lastFrame[who] && plan->frame - lastFrame[who] <= 6;
    if (alternate.load() && !showDecoy.load()) note_both(*input, adjusted, own);
    const bool real = alternate.load() && !showDecoy.load() && status.load() == Status::Live;
    const float squeeze = lens::before_apply(owner, adjusted, static_cast<int>(who), real);
    if (own) lens::give(owner, last[who], lastSqueeze[who]);
    lens::give(owner, adjusted, squeeze);
    lens::check(adjusted, squeeze);
    lens::built_with(plan->frame, squeeze);
    lastSqueeze[who] = squeeze;
    if (own && past::cameraTrust.load() < 60) check_last_camera(adjusted.pose.position, last[who].pose.position, last[1 - who].pose.position);
    last[who] = adjusted;
    lastFrame[who] = plan->frame;
    static std::atomic<bool> said{false};
    if (plan->p2 && !said.exchange(true)) log("split screen: the engine accepted P2's view");
}

// The camera bridge recognises the engine's own calls by their return address. Entries that jump
// keep it intact, so with split screen off the bridge works exactly as if nothing was here.
struct Gate {
    volatile std::uint32_t* engaged = nullptr;
    void** targets = nullptr; // Per hook: ours, then the bridge's.
    std::uint8_t* entries = nullptr;
    static constexpr std::size_t kEntry = 32, kPage = 4096;

    bool make() {
        if (entries) return true;
        auto* memory = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, kPage * 2, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (!memory) return false;
        engaged = reinterpret_cast<std::uint32_t*>(memory + kPage);
        targets = reinterpret_cast<void**>(memory + kPage + 16);
        for (std::size_t i = 0; i < patches.size(); ++i) {
            std::uint8_t* code = memory + i * kEntry;
            const auto relative = [&](std::uint8_t* field, const volatile void* to, int after) {
                const auto distance = static_cast<std::int32_t>(reinterpret_cast<std::intptr_t>(to) -
                                                               reinterpret_cast<std::intptr_t>(field + 4 + after));
                std::memcpy(field, &distance, 4);
            };
            code[0] = 0x83, code[1] = 0x3D, code[6] = 0x00; // cmp dword [engaged], 0
            relative(code + 2, engaged, 1);
            code[7] = 0x74, code[8] = 0x06;                 // je +6
            code[9] = 0xFF, code[10] = 0x25;                // jmp [ours]
            relative(code + 11, &targets[i * 2], 0);
            code[15] = 0xFF, code[16] = 0x25;               // jmp [the bridge's]
            relative(code + 17, &targets[i * 2 + 1], 0);
        }
        DWORD old = 0;
        if (!VirtualProtect(memory, kPage, PAGE_EXECUTE_READ, &old)) return false;
        FlushInstructionCache(GetCurrentProcess(), memory, kPage);
        entries = memory;
        return true;
    }
} gate; // Never freed: a call may be on its way through at any time.

namespace far_detail { void done(); }
void engage(bool on) {
    if (!on) far_detail::done(), same::rest();
    if (gate.engaged) InterlockedExchange(reinterpret_cast<volatile LONG*>(gate.engaged), on ? 1 : 0);
}

bool bytes_are(std::uintptr_t at, std::initializer_list<int> want) {
    if (!readable(at, want.size())) return false;
    const auto* have = reinterpret_cast<const std::uint8_t*>(at);
    for (const int byte : want)
        if (*have++ != byte) return false;
    return true;
}

// The calls the hooks rely on. Other hooks change the functions' first bytes, never these.
bool is_game(std::uintptr_t base) {
    return bytes_are(base + kPrepareSceneCallRva, {0xE8, 0x0A, 0x4E, 0x74, 0x00}) &&
        bytes_are(base + kBuildFrustumCallRva, {0xE8, 0x67, 0x00, 0x00, 0x00}) &&
        bytes_are(base + kPublishCallRva, {0xE8, 0xE5, 0x05, 0xE5, 0xFB}) &&
        bytes_are(base + kPublishSceneCallRva, {0xE8, 0x8B, 0x51, 0x2E, 0x00}) &&
        bytes_are(base + kSceneLensScaleRva, {0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x59, 0x05}) &&
        readable(base + kMainViewportOwnerRva, sizeof(void*));
}

std::uintptr_t find_game() {
    MEMORY_BASIC_INFORMATION info{};
    std::uintptr_t last = 0;
    for (std::uintptr_t at = 0; VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info));) {
        const auto base = reinterpret_cast<std::uintptr_t>(info.AllocationBase);
        if (info.State != MEM_FREE && base && base != last) {
            last = base;
            if (is_game(base)) return base;
        }
        const auto next = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (next <= at) break;
        at = next;
    }
    return 0;
}

constexpr std::uintptr_t kHookedRvas[]{kBuildFrameRva, kPrepareSceneRva, kBuildFrustumRva, kApplyViewRva, kPublishSceneRva};

void wait_for_hooks() {
    for (int wait = 0; insideHooks.load() && wait < 100; ++wait) Sleep(5);
    Sleep(20); // A call may still be on its way in or out.
}

// Only these: the DLSS hooks are separate.
void drop_engine_hooks() {
    for (const auto rva : kHookedRvas) MH_DisableHook(reinterpret_cast<void*>(image + rva));
    wait_for_hooks();
    for (const auto rva : kHookedRvas) MH_RemoveHook(reinterpret_cast<void*>(image + rva));
}

bool install_hooks(std::string& why) {
    if (hooked) return true;
    image = find_game();
    if (!image) {
        why = "This game version is not supported";
        return false;
    }
    // The camera bridge hooks these first. Without its jump there, something else is wrong.
    for (const auto& patch : patches) {
        if (!bytes_are(image + patch.rva, {0xE9})) {
            log("split screen: the shared camera is not installed at %llX", static_cast<unsigned long long>(patch.rva));
            why = "The shared camera is not available";
            return false;
        }
    }
    // Written ahead of each step, so a crash log names the last thing tried.
    log("split screen: first use of the engine hooks");
    if (!gate.make()) {
        why = "Could not hook the game's camera";
        return false;
    }
    auto result = MH_Initialize();
    if (result == MH_ERROR_ALREADY_INITIALIZED) result = MH_OK;
    std::size_t entry = 0;
    const auto create = [&](std::uintptr_t rva, auto detour, auto& next) {
        if (result != MH_OK) return;
        void* original = nullptr;
        result = MH_CreateHook(reinterpret_cast<void*>(image + rva), gate.entries + entry * Gate::kEntry, &original);
        gate.targets[entry * 2] = reinterpret_cast<void*>(detour);
        gate.targets[entry * 2 + 1] = original;
        ++entry;
        next = reinterpret_cast<std::decay_t<decltype(next)>>(original);
    };
    create(kBuildFrameRva, &on_build_frame, nextBuildFrame);
    create(kPrepareSceneRva, &on_prepare_scene, nextPrepareScene);
    create(kBuildFrustumRva, &on_build_frustum, nextBuildFrustum);
    create(kApplyViewRva, &on_apply_view, nextApplyView);
    create(kPublishSceneRva, &on_publish_scene, nextPublishScene);
    for (const auto rva : kHookedRvas)
        if (result == MH_OK) result = MH_EnableHook(reinterpret_cast<void*>(image + rva));
    if (result != MH_OK) {
        log("split screen: could not hook the engine (%s)", MH_StatusToString(result));
        drop_engine_hooks();
        why = "Could not hook the game's camera";
        return false;
    }
    for (auto& patch : patches) std::memcpy(patch.bytes, reinterpret_cast<const void*>(image + patch.rva), sizeof(patch.bytes));
    hooked = true;
    log("split screen: hooks installed");
    return true;
}

void remove_hooks() {
    if (!hooked) return;
    // Someone else rewrote these since: putting our old bytes back would break their change.
    bool ours = true;
    for (const auto& patch : patches) {
        ours = ours && readable(image + patch.rva, 5) &&
            !std::memcmp(patch.bytes, reinterpret_cast<const void*>(image + patch.rva), 5);
    }
    if (!ours) return;
    drop_engine_hooks();
    keeper.stop();
    hooked = false;
}

// ------------------------------------------------------------------ text

struct Glyph {
    float left = 0, top = 0, width = 0; // Pixels in the atlas.
};
struct Atlas {
    static constexpr int kWidth = 1024, kHeight = 512, kCell = 48;
    std::vector<std::uint8_t> pixels;
    std::array<std::array<Glyph, 95>, 2> glyphs{};
    bool ready = false;

    void build() {
        if (ready) return;
        pixels.assign(kWidth * kHeight, 0);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = kWidth;
        info.bmiHeader.biHeight = -kHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        const HDC dc = CreateCompatibleDC(nullptr);
        const HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (bitmap && bits) {
            const auto oldBitmap = SelectObject(dc, bitmap);
            SetTextColor(dc, RGB(255, 255, 255));
            SetBkMode(dc, TRANSPARENT);
            SetTextAlign(dc, TA_LEFT | TA_TOP);
            int x = 2, y = 0;
            for (int face = 0; face < 2; ++face) {
                const HFONT font = CreateFontW(kCell, 0, 0, 0, face ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
                const auto oldFont = SelectObject(dc, font);
                for (int i = 0; i < 95; ++i) {
                    const wchar_t letter = static_cast<wchar_t>(32 + i);
                    SIZE size{};
                    GetTextExtentPoint32W(dc, &letter, 1, &size);
                    if (x + size.cx + 4 > kWidth) {
                        x = 2;
                        y += kCell + 2;
                    }
                    if (y + kCell > kHeight) break;
                    TextOutW(dc, x, y, &letter, 1);
                    glyphs[face][i] = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(size.cx)};
                    x += size.cx + 4;
                }
                SelectObject(dc, oldFont);
                DeleteObject(font);
            }
            GdiFlush();
            const auto* source = static_cast<const std::uint8_t*>(bits);
            for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = source[i * 4 + 1];
            SelectObject(dc, oldBitmap);
        }
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        ready = true;
    }
};
Atlas atlas;

// ------------------------------------------------------------------ graphics

template <typename T>
class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    Com(Com&& other) noexcept : p_(std::exchange(other.p_, nullptr)) {}
    Com& operator=(Com&& other) noexcept {
        if (this != &other) {
            reset();
            p_ = std::exchange(other.p_, nullptr);
        }
        return *this;
    }
    ~Com() { reset(); }
    void reset() {
        if (p_) std::exchange(p_, nullptr)->Release();
    }
    void hold(T* p) {
        if (p) p->AddRef();
        reset();
        p_ = p;
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    void** out() {
        reset();
        return reinterpret_cast<void**>(&p_);
    }

private:
    T* p_ = nullptr;
};

struct Vertex {
    float x, y, u, v;
    float color[4];
    float mode; // 0 solid, 1 P1's frame, 2 P2's frame, 3 letter, 4 small copy of the new frame, 5 P1's frame with round corners, 6 P1's out of focus.
};

constexpr char kShader[] = R"(
Texture2D frames[2] : register(t0);
Texture2D letters : register(t2);
Texture2D<float4> kept[2] : register(t3);
Texture2D earlier[2] : register(t5); // Each player's picture before this one.
cbuffer Onward : register(b0) {
    float4 rows1[3], rows2[3]; // From a player's last picture to where he is now.
    float4 lens1, lens2;
    float4 used;
    float2 since;              // How many frames ago it was. 0 leaves it alone, and -1 is a picture that FSR made.
    float dot_;                // How far around the middle P1's crosshair reaches, in pixels at 1080. It is in P2's picture too.
    float spare_;
    float2 squeezed;           // How much closer the lines of each picture are than those of the screen (coop_lens.h).
};
SamplerState smooth : register(s0);
struct V { float2 at : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR0; float mode : TEXCOORD1; };
struct P { float4 at : SV_Position; float2 uv : TEXCOORD0; float4 color : COLOR0; nointerpolation float mode : TEXCOORD1; };
P vs(V v) {
    P p;
    p.at = float4(v.at.x * 2 - 1, 1 - v.at.y * 2, 0, 1);
    p.uv = v.uv; p.color = v.color; p.mode = v.mode;
    return p;
}
float3 picture(bool second, float2 uv) {
    return second ? frames[1].SampleLevel(smooth, uv, 0).rgb : frames[0].SampleLevel(smooth, uv, 0).rgb;
}
// One of the frames in between. The game draws the two players in turn, so every other time a player's picture is one
// frame old. It is moved on: by his camera, which is known, with the depth of everything in it, and by what moves by itself.
float2 way(bool second, float2 uv, out float far) {
    const float2 size = second ? used.zw : used.xy;
    const int3 at = int3(clamp(uv * size, 0, size - 1), 0);
    const float4 k = second ? kept[1].Load(at) : kept[0].Load(at);
    const float4 lens = second ? lens2 : lens1;
    far = k.z;
    const float4 p = float4((uv * 2 - 1) * float2(1, -1) * k.z / lens.xy, -k.z, 1);
    const float3 q = second ? float3(dot(rows2[0], p), dot(rows2[1], p), dot(rows2[2], p)) : float3(dot(rows1[0], p), dot(rows1[1], p), dot(rows1[2], p));
    if (q.z > -0.05) return 0;
    return q.xy * lens.zw / -q.z * float2(0.5, -0.5) + 0.5 - uv + k.xy * (second ? since.y : since.x);
}
// What the game writes over its picture, like a prompt or a number, stays where it is. It shows by a hard edge that did
// not move while everything there should have by several pixels. The edge of something in the world cannot do that: of
// the two sides of it, one is somewhere else by then. Unless it moves along itself, and then it makes no difference.
float3 before(bool second, int2 at) { return second ? earlier[1].Load(int3(at, 0)).rgb : earlier[0].Load(int3(at, 0)).rgb; }
float3 shown(bool second, int2 at) { return second ? frames[1].Load(int3(at, 0)).rgb : frames[0].Load(int3(at, 0)).rgb; }
bool written(bool second, float2 uv, float2 size) {
    const int2 mid = int2(uv * size);
    float3 low = 2, high = -1;
    [loop] for (int i = 0; i < 9; ++i) {
        const int2 at = clamp(mid + int2(i % 3, i / 3) - 1, 0, int2(size) - 1);
        const float3 c = shown(second, at), off = abs(c - before(second, at));
        if (max(off.r, max(off.g, off.b)) > 0.03) continue;
        low = min(low, c), high = max(high, c);
    }
    return high.g - low.g > 0.22 && min(high.r, min(high.g, high.b)) > 0.66; // Bright, as the words of the game are.
}
// Only how his camera turned, which is the same for everything however far away it is.
float2 turned(bool second, float2 uv) {
    const float4 lens = second ? lens2 : lens1;
    const float3 p = float3((uv * 2 - 1) * float2(1, -1) / lens.xy, -1);
    const float3 q = second ? float3(dot(rows2[0].xyz, p), dot(rows2[1].xyz, p), dot(rows2[2].xyz, p)) : float3(dot(rows1[0].xyz, p), dot(rows1[1].xyz, p), dot(rows1[2].xyz, p));
    if (q.z > -0.05) return 0;
    return q.xy * lens.zw / -q.z * float2(0.5, -0.5) + 0.5 - uv;
}
float2 onward(bool second, float2 uv) {
    float2 size;
    frames[0].GetDimensions(size.x, size.y);
    float far, best = 1e9, back = -1, least = 1e9;
    float2 from = uv, open = uv, nearly = uv;
    static const float2 around[17] = {float2(0, 0), float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1), float2(.7, .7), float2(-.7, .7), float2(.7, -.7), float2(-.7, -.7),
                                      float2(4, 0), float2(-4, 0), float2(0, 4), float2(0, -4), float2(2.8, 2.8), float2(-2.8, 2.8), float2(2.8, -2.8), float2(-2.8, -2.8)};
    // Whatever ends up here, the closest of it. It is looked for around here, because something close can move a long
    // way past what is behind it.
    [loop] for (int i = 0; i < 17; ++i) {
        const float2 near = uv + around[i] * 4 / size;
        float2 s = uv - way(second, near, far);
        if (far > back) back = far, open = near;
        s = uv - way(second, s, far);
        const float2 miss = (s + way(second, s, far) - uv) * size;
        const float off = dot(miss, miss);
        if (off < 1.5 && far < best * 0.98) best = far, from = s;
        if (off < least) least = off, nearly = s;
    }
    if (best > 9e8) {
        // Nothing fits. Next to an edge that hardly moves it is only a matter of a few pixels, and the closest guess is
        // right: taking a piece from further away put dots along everything dark in front of the sky. When the camera
        // swings, all of it goes along with that. Otherwise it came into view just now, and what is behind it goes on.
        const float2 swing = turned(second, uv), wide = swing * size;
        from = least < 30 ? nearly : dot(wide, wide) > 60 ? uv - swing : open;
        // What came into view may have been behind somebody, and there he stands in the old picture: he would be there twice
        // as soon as the camera swings around him. What is beside him goes on behind him instead, mirrored at his edge.
        float there;
        way(second, from, there);
        [branch] if (least >= 30 && dot(wide, wide) > 60 && there < back * 0.6) {
            const float2 along = float2(swing.x < 0 ? -1 : 1, 0);
            float2 beside = from;
            bool found = false;
            [loop] for (int n = 1; n <= 14 && !found; ++n) {
                [unroll] for (int side = -1; side <= 1; side += 2) {
                    const float2 at = from + along * side * n * 0.012;
                    if (found || at.x < 0 || at.x > 1) continue;
                    way(second, at, there);
                    if (there > back * 0.6) found = true, beside = at;
                }
            }
            if (found) {
                // Right at his edge, or the steps show as bands.
                float2 inside = beside - along * sign(dot(beside - from, along)) * 0.012;
                [unroll] for (int k = 0; k < 5; ++k) {
                    const float2 middle = (inside + beside) * 0.5;
                    way(second, middle, there);
                    if (there > back * 0.6) beside = middle;
                    else inside = middle;
                }
                beside += along * sign(dot(beside - from, along)) * 2 / size.x;
                const float2 beyond = 2 * beside - from;
                way(second, beyond, there);
                from = beyond.x > 0 && beyond.x < 1 && there > back * 0.6 ? beyond : beside;
            }
        }
    }
    // Past the edge of the old picture there is nothing. Its last column drawn out into stripes is worse than its mirror image.
    from = 1 - abs(1 - abs(from));
    const float2 moved = uv - from, pixels = moved * size;
    if (dot(pixels, pixels) < 0.0025) return uv;
    [branch] if (dot(pixels, pixels) > 4 && (written(second, uv, size) || written(second, from, size))) return uv;
    return from;
}
// Sharp although it lands between pixels.
float3 between(bool second, float2 uv) {
    float2 size;
    frames[0].GetDimensions(size.x, size.y);
    const float2 spot = uv * size, mid = floor(spot - 0.5) + 0.5, f = spot - mid;
    const float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
    const float2 a = (mid - 1) / size, b = (mid + w2 / w12) / size, c = (mid + 2) / size;
    const float3 sum = picture(second, float2(b.x, a.y)) * w12.x * w0.y + picture(second, float2(a.x, b.y)) * w0.x * w12.y + picture(second, b) * w12.x * w12.y +
                       picture(second, float2(c.x, b.y)) * w3.x * w12.y + picture(second, float2(b.x, c.y)) * w12.x * w3.y;
    return max(sum / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y), 0);
}
// Never the one FSR made.
float3 real(bool second, float2 uv) {
    if (second) return since.y < -0.5 ? kept[1].SampleLevel(smooth, uv, 0).rgb : frames[1].SampleLevel(smooth, uv, 0).rgb;
    return since.x < -0.5 ? kept[0].SampleLevel(smooth, uv, 0).rgb : frames[0].SampleLevel(smooth, uv, 0).rgb;
}
// Thin bright marks in the middle of P2's picture are P1's crosshair. Whatever is beside such a line on both sides goes
// over it. P2's own is drawn afterwards.
float3 unmarked(bool second, float3 mid, float2 uv, float2 size) {
    const float unit = size.y / 1080;
    const float2 off = (uv - 0.5) * size / unit;
    if (dot_ <= 0 || dot(off, off) > dot_ * dot_) return mid;
    static const float3 grey = float3(0.3, 0.6, 0.1);
    static const float2 ways[4] = {float2(1, 0), float2(0, 1), float2(.707, .707), float2(.707, -.707)};
    if (max(mid.r, max(mid.g, mid.b)) < 0.4) return mid; // It is never dark.
    const float now = dot(mid, grey);
    float3 best = mid;
    float least = now - 0.035;
    [unroll] for (int i = 0; i < 4; ++i) {
        [unroll] for (int far = 1; far <= 2; ++far) {
            const float2 step = ways[i] * far * 4.5 * unit / size;
            const float3 a = picture(second, uv + step), b = picture(second, uv - step);
            const float lit = max(dot(a, grey), dot(b, grey));
            if (lit < least) least = lit, best = (a + b) * 0.5;
        }
    }
    return best;
}
float4 ps(P p) : SV_Target {
    if (p.mode < 0.5) return p.color;
    if (p.mode < 2.5) {
        // color: how sharp from 0 to 1, the curve that evens out the brightness (1 leaves it alone), how much colour
        // is gone, and how hard he was hit: blurred towards the edges, with the colours apart.
        const bool second = p.mode > 1.5;
        float2 size;
        frames[0].GetDimensions(size.x, size.y);
        const float close = max(second ? squeezed.y : squeezed.x, 1);
        const float2 step = float2(1, close) / size;
        const float2 usual = float2(p.uv.x, 0.5 + (p.uv.y - 0.5) / close); // Where this would be in the usual picture.
        float2 spot = p.uv;
        const float age = second ? since.y : since.x;
        const bool aged = age > 0.5;
        [branch] if (aged) spot = onward(second, p.uv);
        float3 mid = aged ? between(second, spot) : picture(second, spot);
        // Two lines of the picture for each of the screen's. A real picture is read right between them.
        [branch] if (aged && close > 1.5) {
            const float2 half_ = float2(0, (close - 1) * 0.5 / size.y);
            mid = (between(second, spot - half_) + between(second, spot + half_)) * 0.5;
        }
        // FSR's own picture. What the game wrote on the screen was taken out before (coop_split_fsr.inl) and is put back
        // from the real one.
        [branch] if (age < -0.5) {
            const int3 at = int3(clamp(int2(spot * size), 0, int2(size) - 1), 0);
            const bool words = (second ? earlier[1].Load(at).a : earlier[0].Load(at).a) > 0.5;
            if (words) mid = second ? kept[1].Load(at).rgb : kept[0].Load(at).rgb;
        }
        [branch] if (second) mid = unmarked(true, mid, spot, size);
        else if (close > 1.03 && dot_ > 0) {
            // P1's crosshair is written over the squeezed picture, so it would be flat. It is taken out, and what is at its
            // place in the usual picture is it in its own shape.
            mid = unmarked(false, mid, spot, size);
            const float3 there = real(false, usual), under = unmarked(false, there, usual, size);
            if (any(abs(there - under) > 0.001)) mid = there;
        }
        if (p.color.r > 0) {
            // Contrast adaptive: soft detail gains the most, hard edges the least, and nothing rings.
            const float3 a = picture(second, spot - float2(0, step.y)), b = picture(second, spot - float2(step.x, 0)),
                         c = picture(second, spot + float2(step.x, 0)), d = picture(second, spot + float2(0, step.y));
            const float3 low = min(mid, min(min(a, b), min(c, d))), high = max(mid, max(max(a, b), max(c, d)));
            const float3 room = sqrt(saturate(min(low, 1 - high) / max(high, 1e-4)));
            const float3 weight = -room * 0.2 * p.color.r;
            mid = clamp((mid + (a + b + c + d) * weight) / (1 + 4 * weight), low, high);
        }
        if (p.color.a > 0.004) {
            const float2 away = usual - 0.5, tall = float2(1, close);
            const float far = saturate(length(away * float2(1, 0.8)) * 2.2) * p.color.a;
            const float2 reach = away * far * 0.046;
            const float turn = frac(52.9829189 * frac(dot(p.at.xy, float2(0.06711056, 0.00583715)))) - 0.5;
            float3 sum = 0;
            [unroll] for (int i = 0; i < 6; ++i) {
                const float2 at = clamp(spot - reach * tall * ((i + 0.5 + turn) / 6), 0.001, 0.999), split = away * far * 0.010 * tall;
                sum += float3(picture(second, clamp(at + split, 0.001, 0.999)).r, picture(second, at).g, picture(second, clamp(at - split, 0.001, 0.999)).b);
            }
            mid = lerp(mid, sum / 6, saturate(far * 6));
        }
        if (p.color.g != 1) mid = pow(saturate(mid), p.color.g);
        if (p.color.b > 0) {
            const float light = dot(saturate(mid), float3(0.2126, 0.7152, 0.0722));
            const float3 cold = saturate(light + (light - 0.45) * 0.18) * float3(0.97, 0.97, 1.05);
            mid = lerp(mid, cold, p.color.b);
        }
        return float4(mid, 1);
    }
    if (p.mode < 3.5) return float4(p.color.rgb, p.color.a * letters.SampleLevel(smooth, p.uv, 0).r);
    if (p.mode > 5.5) {
        // color.r: how bright. A wide ring of taps, turned a little for every pixel so no pattern shows.
        float turn = frac(52.9829189 * frac(dot(p.at.xy, float2(0.06711056, 0.00583715)))) * 6.2831853;
        float3 sum = 0;
        [unroll] for (int i = 0; i < 20; ++i) {
            float far = sqrt((i + 0.5) / 20) * 0.030, angle = i * 2.3999632 + turn;
            sum += saturate(frames[0].SampleLevel(smooth, clamp(p.uv + float2(cos(angle) * 0.5625, sin(angle)) * far, 0.001, 0.999), 0).rgb);
        }
        return float4(sum / 20 * p.color.r, 1);
    }
    if (p.mode > 4.5) {
        // color: where in the piece, its shape (width / height) and the corner radius, in heights.
        float2 box = float2(p.color.b, 1), at = abs(p.color.rg * 2 - 1) * box * 0.5;
        float2 past = max(at - (box * 0.5 - p.color.a), 0);
        float edge = length(past) - p.color.a;
        return float4(real(false, p.uv), saturate(0.5 - edge / max(fwidth(edge), 1e-5)));
    }
    float3 sum = 0;
    [unroll] for (int y = 0; y < 4; ++y)
        [unroll] for (int x = 0; x < 4; ++x) {
            float2 at = p.uv + (float2(x, y) - 1.5) / 4 / float2(32, 18);
            sum += saturate(real(p.color.r > 0.5, at));
        }
    return float4(sum / 16, 1);
}
)";

constexpr UINT kPictures = 7; // Both players', the letters, what their frames left behind, and both one turn earlier.
struct OnwardConstants {
    float rows[2][12], lens[2][4], used[4], since[2], dot, spare, squeezed[2], more[2];
};

struct Code {
    std::vector<std::uint8_t> vertex, pixel, root;
} code;

// Compiled once, on the script thread, so no frame waits for it.
bool compile(std::string& why) {
    if (!code.root.empty()) return true;
    using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, void*, LPCSTR, LPCSTR, UINT, UINT,
                                       ID3DBlob**, ID3DBlob**);
    using SerializeFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    const HMODULE compiler = LoadLibraryW(L"d3dcompiler_47.dll"), runtime = LoadLibraryW(L"d3d12.dll");
    const auto compileShader = compiler ? reinterpret_cast<CompileFn>(reinterpret_cast<void*>(GetProcAddress(compiler, "D3DCompile"))) : nullptr;
    const auto serialize = runtime ? reinterpret_cast<SerializeFn>(reinterpret_cast<void*>(GetProcAddress(runtime, "D3D12SerializeRootSignature"))) : nullptr;
    if (!compileShader || !serialize) {
        why = "d3dcompiler_47.dll is missing";
        return false;
    }
    const auto keep = [](ID3DBlob* blob) {
        const auto* data = static_cast<const std::uint8_t*>(blob->GetBufferPointer());
        return std::vector<std::uint8_t>(data, data + blob->GetBufferSize());
    };
    for (const bool pixel : {false, true}) {
        Com<ID3DBlob> out, errors;
        const HRESULT hr = compileShader(kShader, sizeof(kShader) - 1, "coop_split", nullptr, nullptr, pixel ? "ps" : "vs",
                                         pixel ? "ps_5_0" : "vs_5_0", 0, 0, reinterpret_cast<ID3DBlob**>(out.out()),
                                         reinterpret_cast<ID3DBlob**>(errors.out()));
        if (FAILED(hr) || !out) {
            log("split screen: shader did not compile: %.180s", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
            why = "The split screen shader did not compile";
            return false;
        }
        (pixel ? code.pixel : code.vertex) = keep(out.get());
    }
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, kPictures, 0, 0, 0};
    D3D12_ROOT_PARAMETER tables[2]{};
    auto& table = tables[0];
    table.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    table.DescriptorTable = {1, &range};
    table.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    tables[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    tables[1].Constants = {0, 0, sizeof(OnwardConstants) / 4};
    tables[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    const D3D12_ROOT_SIGNATURE_DESC desc{2, tables, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    Com<ID3DBlob> out, errors;
    if (FAILED(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, reinterpret_cast<ID3DBlob**>(out.out()),
                         reinterpret_cast<ID3DBlob**>(errors.out()))) || !out) {
        why = "The split screen shader could not be set up";
        return false;
    }
    code.root = keep(out.get());
    return true;
}

constexpr UINT kMaxVertices = 6 * 6000;
constexpr std::size_t kSlots = 8, kReadbacks = 6;
constexpr UINT kThumbPitch = 256;

D3D12_RESOURCE_BARRIER change(ID3D12Resource* resource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER out{};
    out.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    out.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    return out;
}

// Everything made on the game's device. Touched on the present thread, and by Shutdown once
// the callback is gone.
struct Graphics {
    Com<ID3D12Device> device;
    Com<ID3D12CommandQueue> queue;
    Com<ID3D12Fence> fence;
    HANDLE event = nullptr;
    std::uint64_t fenceLast = 0;
    Com<ID3D12RootSignature> root;
    Com<ID3D12PipelineState> screenPass, thumbPass;
    Com<ID3D12DescriptorHeap> srvs, rtvs;
    UINT srvStep = 0, rtvStep = 0;
    std::array<Com<ID3D12Resource>, 2> frames, earlier;
    Com<ID3D12Resource> letters, lettersUpload, thumb;
    struct Buffer {
        Com<ID3D12Resource> resource;
        void* mapped = nullptr;
        std::uint64_t busyUntil = 0;
        std::uint64_t present = 0;
        bool pending = false, settle = false;
    };
    std::array<Buffer, kSlots> vertices;
    std::array<Buffer, kReadbacks> readbacks;
    std::vector<std::pair<std::uint64_t, Com<ID3D12Resource>>> retired;
    UINT width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    bool lettersReady = false;

    ~Graphics() {
        if (event) CloseHandle(event);
    }
    bool done(std::uint64_t value) const { return fence->GetCompletedValue() >= value; }
    void wait(std::uint64_t value, DWORD ms) {
        if (done(value)) return;
        if (SUCCEEDED(fence->SetEventOnCompletion(value, event))) WaitForSingleObject(event, ms);
    }
};
std::unique_ptr<Graphics> gfx;

bool make_buffer(ID3D12Device* device, D3D12_HEAP_TYPE type, UINT64 bytes, Graphics::Buffer& out) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = type;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    const auto state = type == D3D12_HEAP_TYPE_READBACK ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_GENERIC_READ;
    return SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                                     __uuidof(ID3D12Resource), out.resource.out())) &&
        SUCCEEDED(out.resource->Map(0, nullptr, &out.mapped));
}

bool make_texture(ID3D12Device* device, UINT width, UINT height, DXGI_FORMAT format, bool target,
                  D3D12_RESOURCE_STATES state, Com<ID3D12Resource>& out) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = target ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET : D3D12_RESOURCE_FLAG_NONE;
    return SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                                     __uuidof(ID3D12Resource), out.out()));
}

bool make_pass(Graphics& g, DXGI_FORMAT format, bool blend, Com<ID3D12PipelineState>& out) {
    const D3D12_INPUT_ELEMENT_DESC layout[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, x), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, u), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, color), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Vertex, mode), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = g.root.get();
    desc.VS = {code.vertex.data(), code.vertex.size()};
    desc.PS = {code.pixel.data(), code.pixel.size()};
    auto& target = desc.BlendState.RenderTarget[0];
    target.BlendEnable = blend;
    target.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    target.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    target.SrcBlendAlpha = D3D12_BLEND_ONE;
    target.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    target.LogicOp = D3D12_LOGIC_OP_NOOP;
    target.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.SampleMask = ~0u;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable = TRUE;
    desc.InputLayout = {layout, 4};
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = format;
    desc.SampleDesc.Count = 1;
    return SUCCEEDED(g.device->CreateGraphicsPipelineState(&desc, __uuidof(ID3D12PipelineState), out.out()));
}

D3D12_CPU_DESCRIPTOR_HANDLE cpu(ID3D12DescriptorHeap* heap, UINT index, UINT step) {
    auto handle = heap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<SIZE_T>(index) * step;
    return handle;
}

std::unique_ptr<Graphics> make_graphics(ID3D12Device* device, ID3D12CommandQueue* queue) {
    auto g = std::make_unique<Graphics>();
    g->device.hold(device);
    g->queue.hold(queue);
    g->event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g->event || FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), g->fence.out())) ||
        FAILED(device->CreateRootSignature(0, code.root.data(), code.root.size(), __uuidof(ID3D12RootSignature), g->root.out())))
        return {};
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.NumDescriptors = kPictures * static_cast<UINT>(kSlots) * 3; // A set for each frame under way and the two after it, so none in use is rewritten.
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), g->srvs.out()))) return {};
    heap = {};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heap.NumDescriptors = 2; // The window and the small copy.
    if (FAILED(device->CreateDescriptorHeap(&heap, __uuidof(ID3D12DescriptorHeap), g->rtvs.out()))) return {};
    g->srvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    g->rtvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    for (auto& slot : g->vertices)
        if (!make_buffer(device, D3D12_HEAP_TYPE_UPLOAD, sizeof(Vertex) * kMaxVertices, slot)) return {};
    for (auto& slot : g->readbacks)
        if (!make_buffer(device, D3D12_HEAP_TYPE_READBACK, kThumbPitch * kThumbHeight, slot)) return {};
    if (!make_texture(device, kThumbWidth, kThumbHeight, DXGI_FORMAT_R8G8B8A8_UNORM, true, D3D12_RESOURCE_STATE_RENDER_TARGET, g->thumb) ||
        !make_texture(device, Atlas::kWidth, Atlas::kHeight, DXGI_FORMAT_R8_UNORM, false, D3D12_RESOURCE_STATE_COPY_DEST, g->letters) ||
        !make_pass(*g, DXGI_FORMAT_R8G8B8A8_UNORM, false, g->thumbPass)) return {};
    device->CreateRenderTargetView(g->thumb.get(), nullptr, cpu(g->rtvs.get(), 1, g->rtvStep));
    Graphics::Buffer upload;
    if (!make_buffer(device, D3D12_HEAP_TYPE_UPLOAD, Atlas::kWidth * Atlas::kHeight, upload)) return {};
    std::memcpy(upload.mapped, atlas.pixels.data(), atlas.pixels.size());
    g->lettersUpload = std::move(upload.resource);
    return g;
}

bool fit_window(Graphics& g, UINT width, UINT height, DXGI_FORMAT format) {
    if (g.width == width && g.height == height && g.format == format) return true;
    for (auto* some : {&g.frames, &g.earlier})
        for (auto& frame : *some)
            if (frame) g.retired.emplace_back(g.fenceLast + 1, std::move(frame));
    g.width = g.height = 0;
    if (format != g.format) {
        g.wait(g.fenceLast, 1000);
        if (!make_pass(g, format, true, g.screenPass)) return false;
    }
    for (auto* some : {&g.frames, &g.earlier})
        for (auto& frame : *some)
            if (!make_texture(g.device.get(), width, height, format, false, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, frame)) return false;
    g.width = width;
    g.height = height;
    g.format = format;
    log("split screen: %ux%u, format %u", width, height, static_cast<unsigned>(format));
    return true;
}

std::array<float, 2> shownSqueeze{1.0f, 1.0f}; // Of the picture that is kept for each player.

struct Batch {
    Vertex* out;
    UINT count = 0;

    void quad(Rect at, Rect uv, const float (&color)[4], float mode) {
        if (count + 6 > kMaxVertices) return;
        const auto corner = [&](int right, int down) {
            Vertex v{at.x + at.w * right, at.y + at.h * down, uv.x + uv.w * right, uv.y + uv.h * down, {}, mode};
            std::copy(std::begin(color), std::end(color), v.color);
            return v;
        };
        const Vertex a = corner(0, 0), b = corner(1, 0), c = corner(0, 1), d = corner(1, 1);
        for (const Vertex& v : {a, b, c, c, b, d}) out[count++] = v;
    }
    // A color for each corner: left top, right top, left bottom, right bottom.
    void blend(Rect at, Rect uv, const float (&colors)[4][4], float mode) {
        const UINT first = count;
        quad(at, uv, colors[0], mode);
        if (count == first) return;
        constexpr int corners[]{0, 1, 2, 2, 1, 3};
        for (int i = 0; i < 6; ++i) std::copy(std::begin(colors[corners[i]]), std::end(colors[corners[i]]), out[first + i].color);
    }
    // Dark or red, fading inwards from one side of a pane.
    void shade(Rect at, int side, float r, float g, float b, float strength) {
        float c[4][4];
        for (int i = 0; i < 4; ++i) {
            const bool right = i & 1, low = i >= 2;
            const bool strong = side == 0 ? !right : side == 1 ? right : side == 2 ? !low : low;
            c[i][0] = r, c[i][1] = g, c[i][2] = b, c[i][3] = strong ? strength : 0.0f;
        }
        blend(at, {0, 0, 0, 0}, c, 0.0f);
    }
    void rounded(const Pane& pane, float windowAspect, float radius) {
        const float shape = pane.screen.w * windowAspect / pane.screen.h;
        const float c[4][4]{{0, 0, shape, radius}, {1, 0, shape, radius}, {0, 1, shape, radius}, {1, 1, shape, radius}};
        blend(pane.screen, pane.source, c, 5.0f);
    }
    void solid(Rect at, Color color) {
        quad(at, {0, 0, 0, 0}, {color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f}, 0.0f);
    }
    // The part of a squeezed picture that the usual one shows there.
    static Rect squeezed(Rect source, float squeeze) {
        return {source.x, coop_lens::into(source.y, squeeze), source.w, source.h * squeeze};
    }
    void picture(int eye, const Pane& pane, float sharp = 0.0f, float curve = 1.0f, float grey = 0.0f, float punch = 0.0f) {
        quad(pane.screen, squeezed(pane.source, shownSqueeze[static_cast<std::size_t>(eye)]), {sharp, curve, grey, punch}, eye ? 2.0f : 1.0f);
    }
    void letters(const Item& item, float windowAspect) {
        const auto& face = atlas.glyphs[item.bold ? 1 : 0];
        const float scale = item.h / Atlas::kCell; // Window heights per atlas pixel.
        const auto glyph = [&](char c) -> const Glyph& {
            const int i = static_cast<unsigned char>(c) - 32;
            return face[i >= 0 && i < 95 ? i : '?' - 32];
        };
        float width = 0.0f;
        for (const char c : item.words) width += glyph(c).width * scale / windowAspect;
        float x = item.x - (item.align == 1 ? width * 0.5f : item.align == 2 ? width : 0.0f);
        const float color[4]{item.color.r / 255.0f, item.color.g / 255.0f, item.color.b / 255.0f, item.color.a / 255.0f};
        for (const char c : item.words) {
            const Glyph& g = glyph(c);
            const float w = g.width * scale / windowAspect;
            if (c != ' ' && g.width > 0) {
                quad({x, item.y, w, item.h},
                     {g.left / Atlas::kWidth, g.top / Atlas::kHeight, g.width / Atlas::kWidth, float(Atlas::kCell) / Atlas::kHeight},
                     color, 3.0f);
            }
            x += w;
        }
    }
};

struct Session {
    enum class Step { Idle, Settling, Learning, Splitting, Leaving } step = Step::Idle;
    std::uint64_t present = 0, since = 0, splitAt = 0;
    bool haveP1 = false, haveP2 = false, settledThumb = false;
    EyeTracker tracker;
    Evener evener;
    PaceCheck pace;
    int flips = 0;
    int tries = 0;       // Learning again, because the first time did not say enough.
    int swaps = 0, doubts = 0;
    std::uint64_t scaledAt = 0; // The last picture for which the upscaler was heard.
    bool byHand = false, again = false;
    float whole = 0.0f;  // How far P1's half has opened to his whole picture.
    std::uint64_t shownMs = 0;
} session;
EyeCheck eyeCheck;                     // Holds for the whole game session.
std::atomic<int> scaledLast{-1}, scaledCount{0}; // From the upscaler: whom it worked for, and how often since the last picture.

void begin_step(Session::Step step) {
    session.step = step;
    session.since = session.present;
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

// Whether the light starts afresh or goes on (coop_steady_light.h). Only touched where pictures are shown.
coop_light_choice::Steady steadyLight;
std::atomic<bool> storeWanted{false}; // The bounced light's store (coop_past.h) for each player. Never by itself: only as picked.
std::atomic<bool> farApart{false};    // For the count below.
std::atomic<bool> lightAfresh{false}, lightShouldBeAfresh{true}, steadyWanted{true};
// Which way a picture was made: 1 light starts afresh, 2 a store for each, 4 the players are apart, 8 lit by DLSS 5 with one
// memory for both, 16 or with one for each.
coop_light_choice::Flicker<std::tuple_size_v<Thumb>, 32> flicker;
void judge_light(int player, const Thumb& thumb) {
    static std::array<coop_dlss::Eye, 2> eyes{};
    static std::array<int, 32> told{};
    static int lines = 0;
    bool still = false;
    if (const auto now = sharp::newest_eye(player)) {
        auto& last = eyes[static_cast<std::size_t>(player)];
        still = now->distance_to(last) < 0.01 && now->facing(last) > 0.99999987;
        last = *now;
    }
    const std::size_t way = (lightAfresh.load() ? 1u : 0u) | (past::storeOwn.load() ? 2u : 0u) | (farApart.load() ? 4u : 0u);
    flicker.sample(player, thumb, still, way);
    const int count = flicker.count(way, 0) + flicker.count(way, 1);
    if (count < (told[way] ? told[way] * 4 : 60) || lines >= 24) return;
    told[way] = count, ++lines;
    log("split screen: light while a camera stands still, %s, %s, players %s: P1's half flickers %.2f (%d pictures), P2's %.2f (%d)", way & 1 ? "afresh in every frame" : "going on from his own last frame",
        way & 2 ? "a bounced light store for each" : "one bounced light store", way & 4 ? "apart" : "together", flicker.of(way, 0), flicker.count(way, 0), flicker.of(way, 1), flicker.count(way, 1));
}

void read_thumbs(Graphics& g) {
    std::vector<Graphics::Buffer*> ready;
    for (auto& slot : g.readbacks)
        if (slot.pending && g.done(slot.busyUntil)) ready.push_back(&slot);
    std::sort(ready.begin(), ready.end(), [](const auto* a, const auto* b) { return a->present < b->present; });
    for (auto* taken : ready) {
        auto& slot = *taken;
        slot.pending = false;
        Thumb thumb;
        for (int y = 0; y < kThumbHeight; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(slot.mapped) + y * kThumbPitch;
            for (int x = 0; x < kThumbWidth; ++x)
                thumb[y * kThumbWidth + x] = static_cast<std::uint8_t>((row[x * 4] * 2 + row[x * 4 + 1] * 5 + row[x * 4 + 2]) / 8);
        }
        if (slot.settle) {
            if (session.step == Session::Step::Settling || session.step == Session::Step::Learning) {
                session.tracker.settle(thumb);
                session.settledThumb = true;
            }
        } else if (session.step == Session::Step::Learning || session.step == Session::Step::Splitting) {
            session.tracker.sample(slot.present, thumb);
            if (session.step == Session::Step::Splitting) {
                session.evener.sample(session.tracker.eye(slot.present), thumb);
                judge_light(session.tracker.eye(slot.present), thumb);
            }
        }
    }
}

void copy_frame(Graphics& g, ID3D12GraphicsCommandList* list, ID3D12Resource* back, int eye) {
    std::swap(g.frames[eye], g.earlier[eye]);
    auto* into = g.frames[eye].get();
    const D3D12_RESOURCE_BARRIER before[]{change(back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE),
                                          change(into, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST)};
    const D3D12_RESOURCE_BARRIER after[]{change(back, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
                                         change(into, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
    list->ResourceBarrier(2, before);
    list->CopyResource(into, back);
    list->ResourceBarrier(2, after);
}

#include "coop_split_past.inl"
#include "coop_split_quality.inl"
#include "coop_split_ticks.inl"
#include "coop_split_far.inl"
#include "coop_split_same.inl"
#include "coop_split_calls.inl"
#include "coop_split_boom.inl"
#include "coop_split_ears.inl"

#include "coop_split_triple.inl"

// Both halves and everything over them. `made` are the pictures FSR made, and without one it is a player's real one.
void put_together(Graphics& g, ID3D12GraphicsCommandList* list, UINT set, const std::array<ID3D12Resource*, 2>& made, const std::array<ID3D12Resource*, 2>& kept, OnwardConstants constants) {
    list->SetGraphicsRootSignature(g.root.get());
    ID3D12DescriptorHeap* heaps[]{g.srvs.get()};
    list->SetDescriptorHeaps(1, heaps);
    auto table = g.srvs->GetGPUDescriptorHandleForHeapStart();
    table.ptr += static_cast<UINT64>(set) * kPictures * g.srvStep;
    const auto show = [&](UINT i, ID3D12Resource* picture, DXGI_FORMAT as) {
        D3D12_SHADER_RESOURCE_VIEW_DESC none{};
        none.Format = as;
        none.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        none.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        none.Texture2D.MipLevels = 1;
        g.device->CreateShaderResourceView(picture, &none, cpu(g.srvs.get(), set * kPictures + i, g.srvStep));
    };
    for (UINT i = 0; i < 2; ++i) {
        show(i, made[i] ? made[i] : g.frames[i].get(), g.format);
        if (made[i]) show(3 + i, g.frames[i].get(), g.format);
        else show(3 + i, kept[i], DXGI_FORMAT_R16G16B16A16_FLOAT);
        show(5 + i, made[i] ? fsr::without_words(i) : g.earlier[i].get(), g.format);
        if (made[i]) constants.since[i] = -1.0f;
    }
    show(2, g.letters.get(), DXGI_FORMAT_R8_UNORM);
    list->SetGraphicsRoot32BitConstants(1, sizeof(constants) / 4, &constants, 0);
    list->SetGraphicsRootDescriptorTable(0, table);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
void draw_to(Graphics& g, ID3D12GraphicsCommandList* list, UINT index, float width, float height) {
    const auto rtv = cpu(g.rtvs.get(), index, g.rtvStep);
    const D3D12_VIEWPORT viewport{0, 0, width, height, 0, 1};
    const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
}

// One of the two pictures after the game's frame: the same once more, with the next picture in one of the halves.
void present_extra(const shvi_present_info* info, int which) {
    const auto& again = triple::scene;
    if (!gfx || !again.ready) return;
    auto& g = *gfx;
    auto* list = static_cast<ID3D12GraphicsCommandList*>(info->command_list);
    auto* chain = static_cast<IDXGISwapChain3*>(info->swap_chain);
    Com<ID3D12Resource> back;
    if (!list || !chain || FAILED(chain->GetBuffer(info->back_buffer_index, __uuidof(ID3D12Resource), back.out()))) return;
    g.device->CreateRenderTargetView(back.get(), nullptr, cpu(g.rtvs.get(), 0, g.rtvStep));
    const auto slot = static_cast<UINT>(again.present % kSlots);
    put_together(g, list, slot + static_cast<UINT>(kSlots) * static_cast<UINT>(which), {triple::pick(which, 0, again.eye), triple::pick(which, 1, again.eye)}, {}, again.constants);
    const D3D12_VERTEX_BUFFER_VIEW view{g.vertices[slot].resource->GetGPUVirtualAddress(), static_cast<UINT>((again.first + again.count) * sizeof(Vertex)), sizeof(Vertex)};
    list->IASetVertexBuffers(0, 1, &view);
    draw_to(g, list, 0, static_cast<float>(info->width), static_cast<float>(info->height));
    list->SetPipelineState(g.screenPass.get());
    list->DrawInstanced(again.count, 1, again.first, 0);
    triple::card.mark(g, list, again.present, which);
    ++triple::went;
}

void present(const shvi_present_info* info, void*) {
    if (const int which = triple::extra()) {
        present_extra(info, which);
        return;
    }
    ++session.present;
    Status now = status.load();
    // The pause menu and the map want the whole screen, at once. The script may not run while they are up.
    if ((now == Status::Starting || now == Status::Live) && GameScreen() == coop_screens::Screen::Menu) {
        log("split screen: a menu of the game's is up, one picture");
        Stop();
        now = status.load();
    }
    // The script stops during loading and some menus. Give the screen back until it returns.
    if ((now == Status::Starting || now == Status::Live) && GetTickCount64() - publishedAt.load() > 700) {
        Stop();
        now = status.load();
    }
    if ((now == Status::Idle || now == Status::Failed) && gfx) past::stop(*gfx), fsr::rest(*gfx);
    if (now == Status::Idle || now == Status::Failed) {
        if (session.step == Session::Step::Idle) return;
        if (session.step != Session::Step::Leaving) {
            // Frames of P2's are still in the queue. Hold P1's last picture until they have passed.
            const bool taking = session.step != Session::Step::Settling;
            begin_step(taking && session.haveP1 ? Session::Step::Leaving : Session::Step::Idle);
        }
        if (session.step == Session::Step::Idle || session.present - session.since > 6) {
            session.step = Session::Step::Idle;
            return;
        }
    } else if (session.step == Session::Step::Idle || session.step == Session::Step::Leaving) {
        if (session.step == Session::Step::Leaving && session.present - session.since <= 6) {
            // Started again at once: finish leaving first.
        } else {
            session = Session{Session::Step::Settling, session.present, session.present};
        }
    }

    auto* device = static_cast<ID3D12Device*>(info->device);
    auto* queue = static_cast<ID3D12CommandQueue*>(info->queue);
    auto* list = static_cast<ID3D12GraphicsCommandList*>(info->command_list);
    auto* chain = static_cast<IDXGISwapChain3*>(info->swap_chain);
    if (!device || !queue || !list || !chain || !info->width || !info->height) return;
    const auto format = static_cast<DXGI_FORMAT>(info->format);

    if (gfx && (gfx->device.get() != device || gfx->queue.get() != queue)) {
        gfx->queue->Signal(gfx->fence.get(), ++gfx->fenceLast);
        gfx->wait(gfx->fenceLast, 1000);
        gfx.reset();
    }
    if (!gfx) {
        log("split screen: first use of the graphics setup");
        gfx = make_graphics(device, queue);
        if (!gfx) {
            fail("the graphics setup failed");
            return;
        }
    }
    auto& g = *gfx;
    // What the last callback recorded has been submitted by now.
    queue->Signal(g.fence.get(), ++g.fenceLast);
    g.retired.erase(std::remove_if(g.retired.begin(), g.retired.end(), [&](const auto& old) { return g.done(old.first); }), g.retired.end());
    const bool resized = g.width != info->width || g.height != info->height || g.format != format;
    if (!fit_window(g, info->width, info->height, format)) {
        fail("not enough video memory");
        return;
    }
    if (resized) {
        session.haveP1 = session.haveP2 = false;
        if (session.step == Session::Step::Leaving) {
            session.step = Session::Step::Idle;
            return;
        }
    }

    using Step = Session::Step;
    Layout layout;
    bool minimap, swap, whole, even, hold;
    float dot;
    float sharpness;
    std::array<coop_feel::Look, 2> look;
    std::vector<Item> overlay;
    {
        std::lock_guard lock(stateMutex);
        layout = shared.layout;
        minimap = shared.minimap;
        whole = shared.wholeP1;
        hold = shared.holdP2;
        dot = shared.p1Dot;
        even = shared.even;
        sharpness = shared.sharpness;
        look = shared.look;
        overlay = shared.overlay;
        swap = std::exchange(swapAsked, false);
    }
    read_thumbs(g);
    if (swap && session.step == Step::Splitting) {
        session.tracker.swap();
        eyeCheck.relearn();
        session.byHand = true;
        log("split screen: pictures swapped by hand");
    }
    if (session.step == Step::Settling && session.present - session.since >= 10 && session.settledThumb && session.haveP1) {
        showDecoy = true;
        alternate = true;
        session.tracker.begin(session.present);
        session.pace.reset();
        begin_step(Step::Learning);
    } else if (session.step == Step::Learning && session.tracker.learned() && showDecoy.load()) {
        // A fade, a dark room or a camera that moved meanwhile can make both look alike. A wrong guess puts P2 on
        // top, so look at P1 again and start over. Only P1's picture is up until then.
        if (!session.tracker.clear() && session.tries < (eyeCheck.knows() ? 2 : 6)) {
            ++session.tries;
            showDecoy = false;
            alternate = false;
            session.again = true;
            begin_step(Step::Learning);
        } else {
            showDecoy = false;
            begin_step(Step::Learning); // Restart the clock: P2's real view needs a few frames to arrive.
            log("split screen: frames told apart (%s, %d more tries)", session.tracker.clear() ? "clearly" : eyeCheck.knows() ? "not clearly, the upscaler will tell" :
                "a guess: use Swap pictures if they are the wrong way round", session.tries);
        }
    } else if (session.step == Step::Learning && session.again) {
        // P1's last picture stays up until P2's frames have left the queue.
        if (session.present - session.since > 6) {
            session.again = session.settledThumb = false;
            begin_step(Step::Settling);
        }
    } else if (session.step == Step::Learning && session.tracker.learned() && session.present - session.since >= 7) {
        begin_step(Step::Splitting);
        log("split screen: first split picture is next");
        session.haveP2 = false;
    }
    if (session.step == Step::Learning || session.step == Step::Splitting) {
        const auto pace = session.pace.update(built.load(), session.present);
        if (pace == PaceCheck::Result::ExtraFrames) {
            fail("extra frames are being shown: turn off Frame generation and Frame warp in VODKA");
            return;
        }
        if (pace == PaceCheck::Result::MissingFrames) {
            fail("the game skips frames");
            return;
        }
        if (session.tracker.flips() != session.flips) {
            session.flips = session.tracker.flips();
            eyeCheck.restart();
            if (session.flips <= 5) log("split screen: a frame went missing, pictures put back in order (%d)", session.flips);
        }
    }
    const int scaledTimes = scaledCount.exchange(0);
    if (scaledTimes > 0) session.scaledAt = session.present;
    // Whose picture this is. The upscaler has just worked on it and knows the camera it was drawn with, so every frame
    // says it for itself. Counting turns goes wrong with each frame that is left out, and it then took a second to see.
    int told = -1;
    bool nothingNew = false;
    if (session.step == Step::Splitting && !session.byHand) {
        told = past::ran_for();
        // Without that there is only what the upscaler was last asked for, and by now it may have been asked for the next
        // frame already. Believed on its own word it swapped the halves for a frame at a time, so it has to insist.
        const int asked = told < 0 && scaledTimes > 0 ? eyeCheck.who(scaledLast.load()) : -1;
        if (asked >= 0 && asked != session.tracker.eye(session.present)) {
            if (++session.doubts >= 6) told = asked;
        } else if (asked >= 0) {
            session.doubts = 0;
            told = asked;
        }
        if (told >= 0) session.doubts = 0;
        // The last picture once more. But only while the upscaler is being listened to at all: that starts when both
        // pictures are up, and waiting for it before that left P1's last picture on the screen for good, every time
        // split screen came back after the map, the menu or another camera.
        nothingNew = told < 0 && scaledTimes == 0 && eyeCheck.knows() && session.haveP2 && session.scaledAt && session.present - session.scaledAt <= 4;
        // Whatever goes wrong with telling them apart, P2's first picture has to come.
        if (!session.haveP2 && session.present - session.since > 40) told = -1;
        session.tracker.hold(told >= 0 || nothingNew || asked >= 0);
        if (told >= 0 && told != session.tracker.eye(session.present)) {
            session.tracker.swap();
            if (++session.swaps <= 8) log("split screen: a frame was left out, pictures put in order at once (%d)", session.swaps);
        }
    }
    if (told >= 0 && eyeCheck.knows()) {
        eyeCheck.restart();
    } else if (session.step == Step::Splitting) {
        const bool trusted = session.byHand || (session.tracker.clear() && !session.flips && !session.swaps);
        const bool knew = eyeCheck.knows();
        if (eyeCheck.update(session.tracker.eye(session.present), scaledTimes == 1 ? scaledLast.load() : -1, trusted)) {
            session.tracker.swap();
            if (++session.swaps <= 8) log("split screen: the pictures were the wrong way round, put right (%d)", session.swaps);
        } else if (!knew && eyeCheck.knows()) {
            log("split screen: the upscaler can tell whose picture is whose from now on");
        }
    } else {
        eyeCheck.restart();
    }

    Com<ID3D12Resource> back;
    if (FAILED(chain->GetBuffer(info->back_buffer_index, __uuidof(ID3D12Resource), back.out()))) return;
    device->CreateRenderTargetView(back.get(), nullptr, cpu(g.rtvs.get(), 0, g.rtvStep));

    if (!g.lettersReady) {
        D3D12_TEXTURE_COPY_LOCATION into{}, from{};
        into.pResource = g.letters.get();
        into.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        from.pResource = g.lettersUpload.get();
        from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        from.PlacedFootprint.Footprint = {DXGI_FORMAT_R8_UNORM, Atlas::kWidth, Atlas::kHeight, 1, Atlas::kWidth};
        list->CopyTextureRegion(&into, 0, 0, 0, &from, nullptr);
        const auto ready = change(g.letters.get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        list->ResourceBarrier(1, &ready);
        g.lettersReady = true;
    }

    // Keep this frame for the player it belongs to.
    int eye = -1;
    if (session.step == Step::Settling) eye = 0;
    else if (session.step == Step::Splitting) eye = nothingNew ? -1 : session.tracker.eye(session.present);
    // While learning, the second texture is only scratch space for the small copy.
    // While P1 picks a gun, the game draws its wheel over every frame. P2's last picture without it stays up.
    const bool held = hold && eye == 1 && session.haveP2;
    const int store = session.step == Step::Learning ? 1 : held ? -1 : eye;
    if (store >= 0) copy_frame(g, list, back.get(), store);
    if (session.step == Step::Splitting && store >= 0 && scaledTimes == 1) shownSqueeze[static_cast<std::size_t>(store)] = lens::drawn.load();
    if (session.step == Step::Settling || session.step == Step::Learning) shownSqueeze = {1.0f, 1.0f};
    if (!nothingNew) past::frame(g, list, session.step == Step::Splitting && session.haveP2 ? eye : -1, info->width, info->height);
    // His picture between the last one and this one. This one follows when it is the other player's turn.
    const bool both = session.step == Step::Splitting && session.haveP1 && session.haveP2;
    const bool three = triple::begin(g, *info, both && fsr::wanted.load() && fsr::ready.load());
    if (eye >= 0) triple::have[static_cast<std::size_t>(eye)] = false;
    auto* const between = both && eye >= 0 && !held ? fsr::frame(g, list, eye, three) : nullptr;
    if (session.step != Step::Splitting) steadyLight.rest();
    else if (!nothingNew) steadyLight.frame(past::handed);
    lightShouldBeAfresh = !steadyWanted.load() || steadyLight.afresh();
    if (!nothingNew) {
        // All of it or nothing: 30 MB, twice.
        static int said = 0;
        static bool refused = false;
        if (!storeWanted.load()) refused = false;
        bool own = storeWanted.load() && !refused;
        if (own && !past::storeOwn.load()) {
            const auto left = room(list);
            if (left >= 0 && left < 250) {
                own = false, refused = true;
                log("split screen: no bounced light for each, only %lld MB of video memory are free", left);
            }
        }
        if (past::storeOwn.exchange(own) != own && said++ < 12) log("split screen: the bounced light is %s", own ? "kept for each player" : "one for both");
    }
    if (eye == 0) session.haveP1 = true;
    if (eye == 1 && !std::exchange(session.haveP2, true)) session.splitAt = GetTickCount64();

    auto& slot = g.vertices[session.present % kSlots];
    g.wait(slot.busyUntil, 200);
    if (!g.done(slot.busyUntil)) return;
    slot.busyUntil = g.fenceLast + 1;
    {
        const auto ms = GetTickCount64();
        const float dt = session.shownMs ? std::min(static_cast<float>(ms - session.shownMs) / 1000.0f, 0.1f) : 0.0f;
        session.shownMs = ms;
        // The whole picture can only come up once P1's is the usual one again.
        if (!(whole && shownSqueeze[0] > 1.0f)) session.whole = std::clamp(session.whole + (whole ? dt : -dt) / 0.22f, 0.0f, 1.0f);
    }
    Batch batch{static_cast<Vertex*>(slot.mapped)};
    batch.quad({0, 0, 1, 1}, {0, 0, 1, 1}, {store == 1 ? 1.0f : 0.0f, 0, 0, 0}, 4.0f); // The small copy.
    const UINT thumbVertices = batch.count;
    const float aspect = static_cast<float>(info->width) / static_cast<float>(info->height);
    if ((session.step == Step::Learning || session.step == Step::Leaving || (session.step == Step::Splitting && !session.haveP2)) &&
        session.haveP1) {
        if (session.step == Step::Leaving && shownSqueeze[0] > 1.0f && session.haveP2) {
            // There is nothing above and below it to fill the window with. Both stay as they are for these few frames.
            for (int player = 0; player < 2; ++player) batch.picture(player, pane(Layout::Stacked, player), sharpness);
        } else {
            batch.picture(0, {{0, 0, 1, 1}, {0, 0, 1, 1}});
        }
    } else if (session.step == Step::Splitting && session.haveP1) {
        batch.solid({0, 0, 1, 1}, {0, 0, 0, 255});
        // Slides in: P1's picture gives way and P2's follows it.
        const float opened = slide(static_cast<float>(GetTickCount64() - session.splitAt) / 1000.0f);
        for (int player = 0; player < 2; ++player) {
            const bool all = player == 0 && opened >= 1.0f && session.whole > 0.0f;
            const float curve = even ? session.evener.curve(player) : 1.0f;
            const auto usual = opening(layout, player, opened);
            if (all && layout != Layout::Whole) {
                // Out of focus and darker around it, instead of black.
                batch.quad(usual.screen, Batch::squeezed(usual.source, shownSqueeze[0]), {0.42f, 1, 1, 1}, 6.0f);
                const auto at = towards_whole(usual, session.whole);
                const float soft = 0.022f * session.whole, dark = 0.55f * session.whole;
                const auto& s = at.screen;
                if (s.x > usual.screen.x + 0.001f) {
                    batch.shade({s.x - soft, s.y, soft, s.h}, 1, 0, 0, 0, dark);
                    batch.shade({s.x + s.w, s.y, soft, s.h}, 0, 0, 0, 0, dark);
                }
                if (s.y > usual.screen.y + 0.001f) {
                    batch.shade({s.x, s.y - soft, s.w, soft}, 3, 0, 0, 0, dark);
                    batch.shade({s.x, s.y + s.h, s.w, soft}, 2, 0, 0, 0, dark);
                }
                batch.picture(player, at, session.whole < 1.0f ? sharpness : 0.0f, curve);
            } else {
                batch.picture(player, usual, sharpness, curve, look[player].grey, look[player].punch);
            }
        }
        if (opened >= 1.0f) {
            for (int player = 0; player < 2; ++player) {
                const auto& at = pane(layout, player).screen;
                const auto edges = [&](const std::array<float, 4>& much, float deep, float r, float g, float b) {
                    const float wide = at.h * deep * 1.5f / aspect, tall = at.h * deep;
                    if (much[0] > 0.01f) batch.shade({at.x, at.y, wide, at.h}, 0, r, g, b, std::min(much[0], 1.0f));
                    if (much[1] > 0.01f) batch.shade({at.x + at.w - wide, at.y, wide, at.h}, 1, r, g, b, std::min(much[1], 1.0f));
                    if (much[2] > 0.01f) batch.shade({at.x, at.y, at.w, tall}, 2, r, g, b, std::min(much[2], 1.0f));
                    if (much[3] > 0.01f) batch.shade({at.x, at.y + at.h - tall, at.w, tall}, 3, r, g, b, std::min(much[3], 1.0f));
                };
                const auto& l = look[player];
                edges({l.dark, l.dark, l.dark * 0.7f, l.dark * 0.7f}, 0.42f, 0, 0, 0);
                edges({l.hurt[0] * 0.52f, l.hurt[1] * 0.52f, l.hurt[2] * 0.44f, l.hurt[3] * 0.44f}, 0.34f, 0.55f, 0.02f, 0.02f);
            }
            if (minimap && session.whole <= 0.0f)
                if (auto inset = map_inset(layout)) {
                    // In the squeezed picture the map can be seen once more, flat, and has to go under this one.
                    if (shownSqueeze[0] > 1.0f) inset->screen = {inset->source.x, 0.4935f - inset->source.h, inset->source.w, inset->source.h};
                    batch.rounded(*inset, aspect, 0.075f);
                }
        }
        // A soft seam between the two instead of a hard line.
        const float seam = 0.014f, line = 0.0022f;
        if (layout == Layout::Stacked) {
            const float y = pane(layout, 1).screen.y + (1.0f - opened) * 0.5f;
            batch.shade({0, y - seam, 1, seam}, 3, 0, 0, 0, 0.55f);
            batch.shade({0, y, 1, seam}, 2, 0, 0, 0, 0.55f);
            batch.solid({0, y - line * 0.5f, 1, line}, {0, 0, 0, 255});
        } else {
            const float x = 0.5f + (1.0f - opened) * 0.5f;
            batch.shade({x - seam / aspect, 0, seam / aspect, 1}, 1, 0, 0, 0, 0.55f);
            batch.shade({x, 0, seam / aspect, 1}, 0, 0, 0, 0, 0.55f);
            batch.solid({x - line * 0.5f / aspect, 0, line / aspect, 1}, {0, 0, 0, 255});
        }
        if (opened >= 1.0f)
        for (const auto& item : overlay) {
            if (item.text) {
                Item shadow = item; // Readable on a bright street too.
                shadow.color = {0, 0, 0, static_cast<unsigned char>(item.color.a * 0.65f)};
                shadow.x += 0.0014f / aspect, shadow.y += 0.0014f;
                batch.letters(shadow, aspect);
                batch.letters(item, aspect);
            }
            else batch.solid({item.x, item.y, item.w, item.h}, item.color);
        }
    }

    std::array<coop_dlss::Onward, 2> way;
    std::array<ID3D12Resource*, 2> kept{}, made{};
    if (session.step == Step::Splitting && eye >= 0) sharp::onwards(eye, way, kept);
    if (between) made[static_cast<std::size_t>(eye)] = between;
    // Nothing new: what the last of the three pictures of the frame before had.
    if (three)
        for (int i = 0; i < 2; ++i) made[static_cast<std::size_t>(i)] = triple::pick(eye >= 0 ? 0 : 2, i, eye >= 0 ? eye : triple::scene.eye);
    OnwardConstants constants{};
    for (std::size_t i = 0; i < 2; ++i) {
        std::memcpy(constants.rows[i], way[i].carry.data(), sizeof(constants.rows[i]));
        std::memcpy(constants.lens[i], way[i].lens, sizeof(constants.lens[i]));
        constants.used[i * 2] = way[i].used[0], constants.used[i * 2 + 1] = way[i].used[1];
        constants.since[i] = i == 1 && hold ? 0.0f : way[i].frames;
    }
    constants.dot = dot;
    constants.squeezed[0] = shownSqueeze[0], constants.squeezed[1] = shownSqueeze[1];
    {
        const bool settled = session.step == Step::Splitting && session.haveP2 && layout == Layout::Stacked && now == Status::Live &&
            GetTickCount64() - session.splitAt > 700 && session.scaledAt && session.present - session.scaledAt <= 6; // It says how each picture was drawn.
        lens::target[0] = settled && !whole && session.whole <= 0.0f ? coop_lens::kMost : 1.0f;
        lens::target[1] = settled ? coop_lens::kMost : 1.0f;
    }
    put_together(g, list, static_cast<UINT>(session.present % kSlots), made, kept, constants); // The set's last frame is over: see the wait above.
    const D3D12_VERTEX_BUFFER_VIEW view{slot.resource->GetGPUVirtualAddress(), static_cast<UINT>(batch.count * sizeof(Vertex)), sizeof(Vertex)};
    list->IASetVertexBuffers(0, 1, &view);

    if (store >= 0) {
        for (auto& read : g.readbacks) {
            if (read.pending) continue;
            draw_to(g, list, 1, static_cast<float>(kThumbWidth), static_cast<float>(kThumbHeight));
            list->SetPipelineState(g.thumbPass.get());
            list->DrawInstanced(thumbVertices, 1, 0, 0);
            const auto toCopy = change(g.thumb.get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
            const auto toDraw = change(g.thumb.get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            D3D12_TEXTURE_COPY_LOCATION into{}, from{};
            into.pResource = read.resource.get();
            into.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            into.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, kThumbWidth, kThumbHeight, 1, kThumbPitch};
            from.pResource = g.thumb.get();
            from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            list->ResourceBarrier(1, &toCopy);
            list->CopyTextureRegion(&into, 0, 0, 0, &from, nullptr);
            list->ResourceBarrier(1, &toDraw);
            read.pending = true;
            read.settle = session.step == Step::Settling;
            read.present = session.present;
            read.busyUntil = g.fenceLast + 1;
            break;
        }
    }
    draw_to(g, list, 0, static_cast<float>(info->width), static_cast<float>(info->height));
    if (batch.count > thumbVertices) {
        list->SetPipelineState(g.screenPass.get());
        list->DrawInstanced(batch.count - thumbVertices, 1, thumbVertices, 0);
    }
    if (three) triple::card.mark(g, list, session.present, 0);
    if (three && eye >= 0) {
        for (auto& since : constants.since) since = 0.0f; // Those are for the game's own frame.
        triple::scene = {true, session.present, eye, thumbVertices, batch.count - thumbVertices, constants};
        triple::end(*info);
    }
    if (session.step == Step::Splitting && session.haveP2 && status.load() == Status::Starting) {
        auto expected = Status::Starting;
        if (status.compare_exchange_strong(expected, Status::Live)) log("split screen: live");
    }
}

#include "coop_split_dlss.inl"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#include "coop_split_fsr.inl"
#pragma GCC diagnostic pop

bool registered = false;

} // namespace

bool Start(const void* api, Log logger, std::string& why) {
    host = static_cast<const shvi_api*>(api);
    logLine = logger;
    const auto now = status.load();
    if (now == Status::Starting || now == Status::Live) return true;
    if (!host || !SHVI_API_HAS(host, present_unregister) || !host->present_register || !host->present_unregister) {
        why = "The overlay is not available";
        return false;
    }
    if (!compile(why)) return false;
    atlas.build();
    if (!install_hooks(why)) return false;
    if (!registered) {
        if (host->present_register(&present, nullptr) != SHVI_OK) {
            why = "The overlay is not available";
            return false;
        }
        registered = true;
    }
    {
        std::lock_guard lock(stateMutex);
        failure.clear();
        swapAsked = false;
    }
    alternate = false;
    showDecoy = false;
    publishedAt = GetTickCount64();
    engage(true);
    status = Status::Starting;
    return true;
}

void Publish(FrameInput input) {
    std::lock_guard lock(stateMutex);
    tickSeconds = input.seconds;
    shared = std::move(input);
    publishedAt = GetTickCount64();
}

void Sharpen(bool on) {
    if (on && status.load() == Status::Live) {
        sharp::check_cameras();
        sharp::attach();
    }
    sharp::wanted = on;
    past::listening = on; // Every frame then says for itself whose it is, from the first one on.
}

namespace {
void start_counting() {
    scene.placed = scene.builtForP2 = scene.early = scene.whole = 0;
    scene.before = scene.building = scene.after = scene.publishedMs = scene.builtMs = 0.0;
    scene.timed = 0;
    scene.logged = false;
    scene.usual = scene.last = 0.0;
}
} // namespace

void PlaceWorld(coop_scene::Mode mode) {
    if (sceneMode.exchange(static_cast<int>(mode)) == static_cast<int>(mode)) return;
    if (mode != coop_scene::Mode::Off) log("split screen: first use of P2's place in the world (%s)", coop_scene::keys[static_cast<std::size_t>(mode)]);
    std::lock_guard lock(scene.mutex);
    start_counting();
}

void SeeEveryone(bool on) {
    if (seeEveryone.exchange(on) == on) return;
    if (on) log("split screen: first use of P2's direction in the world");
    std::lock_guard lock(scene.mutex);
    start_counting();
}

bool WatchReaders() {
    std::uintptr_t spot = 0;
    {
        std::lock_guard lock(scene.mutex);
        if (status.load() != Status::Live) return false;
        scene.copies.each(0, [&](std::uintptr_t at, bool packed) { if (packed && !spot) spot = at; });
    }
    if (!spot || !readable(image, sizeof(IMAGE_DOS_HEADER))) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
    std::uintptr_t end = image + 0x10000000;
    if (readable(reinterpret_cast<std::uintptr_t>(nt), sizeof(*nt)) && nt->OptionalHeader.SizeOfImage) end = image + nt->OptionalHeader.SizeOfImage;
    return coop_watch::start(spot, image, end,
        [] { return static_cast<std::uint32_t>(std::max(0.0, (clock_ms() - lastBuilt.load()) * 1000.0)); },
        [] { return scenePlaced.load(); }, [](const char* line) { log("split screen: %s", line); });
}

// Whether the next frame the engine builds is P2's.
bool NextIsP2() { return alternate.load() && status.load() == Status::Live && ((built.load() + 1) & 1); }

bool DlssLoaded() { return GetModuleHandleW(L"_nvngx.dll") || GetModuleHandleW(L"nvngx.dll"); }

bool StopFrameWarp(Log logger, bool on) {
    if (!logLine) logLine = logger;
    sharp::stopWarp = on;
    return !on || sharp::attach();
}

void SwapPictures() {
    std::lock_guard lock(stateMutex);
    swapAsked = true;
}

const shvi_api* KeepNotes(const shvi_api* api) { return coop_notes::start(api, find_game()); }
void DropNotes() { coop_notes::stop(); }
void NotePeople(const void* p1, const void* p2) {
    coop_notes::state.people[0] = reinterpret_cast<std::uint64_t>(p1);
    coop_notes::state.people[1] = reinterpret_cast<std::uint64_t>(p2);
}

std::uintptr_t GameImage() { return image; }

namespace {
// The game's list of objects, and what turns one into a reference. Build 1794606036.
constexpr std::uintptr_t kObjectPoolRva = 0xABBE2E8, kMakeRefRva = 0x2A6520;
using MakeRefFn = void (*)(const void* object, std::uint64_t* out, int mode);
coop_things::Finder objects;

// Remembers the stretch of memory it saw last, since the answer is mostly the same one.
struct Readable {
    mutable std::uintptr_t begin = 1, end = 0;
    bool operator()(std::uintptr_t at, std::size_t bytes) const {
        while (true) {
            if (at < begin || at >= end) {
                MEMORY_BASIC_INFORMATION info{};
                constexpr DWORD kFine = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
                if (!VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info)) || info.State != MEM_COMMIT || !(info.Protect & kFine) || (info.Protect & PAGE_GUARD)) return false;
                begin = reinterpret_cast<std::uintptr_t>(info.BaseAddress), end = begin + info.RegionSize;
            }
            if (bytes <= end - at) return true;
            bytes -= end - at, at = end;
        }
    }
};
} // namespace

bool LearnObjects(const std::vector<SeenObject>& seen, Log logger) {
    if (objects.learned()) return true;
    char line[240];
    const auto say = [&](const char* words) { if (logger) logger(words); };
    if (!image || !bytes_are(image + kMakeRefRva, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x89, 0xD6, 0x48, 0x89, 0xCF})) {
        say("split screen: things nearby: this is not the game I know");
        return false;
    }
    const Readable readable;
    coop_things::Pool pool;
    if (!coop_things::open(image + kObjectPoolRva, readable, pool)) {
        say("split screen: things nearby: the game's list cannot be read");
        return false;
    }
    std::vector<coop_things::Known> known;
    for (const auto& s : seen) known.push_back({reinterpret_cast<std::uintptr_t>(s.object), {s.at.x, s.at.y, s.at.z}});
    bool ok = objects.learn(known, pool, readable);
    // It has a reference already, so asking again must bring the same one.
    if (ok && !seen.empty()) {
        std::uint64_t again[2]{};
        reinterpret_cast<MakeRefFn>(image + kMakeRefRva)(seen.front().object, again, 2);
        if (again[0] != seen.front().ref[0] || again[1] != seen.front().ref[1]) objects = {}, ok = false, say("split screen: things nearby: the references differ");
    }
    const auto& w = objects.where();
    std::snprintf(line, sizeof(line), "split screen: things nearby: %s, %d of %d where the game says, kept at %d+%d form %d; room for %u, %u bytes each", ok ? "learned" : "not learned",
                  objects.agreed(), objects.asked(), w.through, w.offset, static_cast<int>(w.form), pool.capacity, pool.stride);
    say(line);
    return ok;
}

int ObjectsNear(Point3 at, float from, float to, std::uint64_t* refs, int most) {
    if (!image || !objects.learned() || !refs || most <= 0) return -1;
    const Readable readable;
    coop_things::Pool pool;
    if (!coop_things::open(image + kObjectPoolRva, readable, pool)) return -1;
    const auto& found = objects.near_to(pool, {at.x, at.y, at.z}, from, to, static_cast<std::size_t>(most), readable);
    int n = 0;
    for (const auto& o : found) {
        refs[2 * n] = refs[2 * n + 1] = 0;
        reinterpret_cast<MakeRefFn>(image + kMakeRefRva)(reinterpret_cast<const void*>(o.object), refs + 2 * n, 2);
        if (refs[2 * n] || refs[2 * n + 1]) ++n;
    }
    return n;
}

bool NoteCode(Log logger) {
    static coop_study::CodeNotes notes;
    static bool started = false, counted = false, followed = false;
    static std::uint64_t waitUntil = 0;
    // First what counts the frames in there, so that the search through the code knows what to look for.
    if (!counted) {
        int most = 110;
        std::uint32_t before = 0;
        counted = !ticks::go_on([&](const ticks::Found& f) {
            if (!f.turns) notes.counts(f.rva);
            if (f.rva == 0xABCE29C) notes.counts(0xABCE2A8); // Where the drawing threads' own copy of that one is.
            // Up to here they went to the log on 23 December. Two in a row 0x150 apart are one list of the same thing.
            const bool known = f.rva <= 0x77AE490 || f.rva == 0xABCE29C, listed = f.rva - std::exchange(before, f.rva) == 0x150;
            if (!known && !listed && most-- > 0) notes.look_for({f.rva, f.turns ? coop_study::Use::Reads : coop_study::Use::Turns, f.turns ? 1 : 3});
        });
        return true;
    }
    if (!std::exchange(started, true)) {
        // How much detail something gets, first of all (coop_same.h): the parts that were still missing, and who else asks.
        for (const auto& s : coop_study::detailSought) notes.look_for(s);
        notes.start(image), waitUntil = GetTickCount64() + 90000;
        for (auto p = coop_study::detailWanted.rbegin(); p != coop_study::detailWanted.rend(); ++p) notes.first(*p);
        same::census = true; // Once, together with the notes.
        // How the viewport is given its lens, and how the HUD is drawn, with what those call.
        for (const auto rva : {kApplyViewRva, kPrepareSceneRva}) notes.first({rva, 1});
        for (const auto rva : {lens::kHudRva, lens::kAspectRva}) notes.first({rva, 0});
    }
    if (notes) notes.go_on(logger);
    if (notes) return true;
    // Then the ways to the light's store, as soon as they are known, with what those functions call.
    if (std::exchange(followed, true)) return false;
    const auto places = past::maker_places();
    if (places.empty() && GetTickCount64() < waitUntil) return followed = false, true;
    int nth = 0;
    for (const auto rva : places)
        if (rva != 0x24821E3 && rva != 0x2215ECA) notes.also({rva, nth++ < 14 ? 1 : 0}); // Those two are known.
    return !places.empty();
}

int WatchCalls() { return calls::attach(); }
bool NextCall(const std::uint32_t* p1, const std::uint32_t* p2, std::string& line) {
    std::lock_guard hold(calls::lock);
    if (calls::seen.empty()) return false;
    const auto id = [](const std::uint32_t* from) { return from ? coop_calls::Id{from[0], from[1], from[2], from[3]} : coop_calls::Id{}; };
    line = coop_calls::words(calls::seen.front(), id(p1), id(p2));
    calls::seen.pop_front();
    return true;
}

void FarDetail(coop_far::Way way) { far_detail::choose(status.load() == Status::Live ? way : coop_far::Way::Off); }

void SameDetail(bool on) { same::choose(on && status.load() == Status::Live); }

void SmoothHalves(bool on, bool quick) {
    sharp::quick = quick;
    if (sharp::smooth.exchange(on) == on || !on) return;
    log("split screen: first use of frames in between");
    std::lock_guard lock(sharp::sharpMutex);
    sharp::cameras.clear();
    sharp::drawn.clear();
    for (auto& mine : sharp::left) mine.frame = 0;
}

void FsrHalves(bool on) {
    if (fsr::wanted.exchange(on) == on || !on) return;
    std::lock_guard lock(sharp::sharpMutex);
    for (auto& flow : fsr::flows) flow.count = 0;
}
bool HasFsrHalves() { return fsr::wanted.load() && fsr::ready.load(); }

void FsrThree(bool on) { triple::wanted = on; }
void OwnLens(bool on) { lens::wanted = on; }
bool HasOwnLens() { return lens::working.load() && lens::wanted.load(); }
void OwnHud(bool on) {
    if (on) lens::attach_hud();
    lens::hideHud = on && lens::hudHooked;
}
bool HasFsrThree() { return triple::showing.load(); }

void OwnPast(bool on) { past::wanted = on; }

void MoreDetail(bool on) {
    if (on && (status.load() != Status::Live || !quality::attach())) return;
    quality::wanted = on;
}
bool HasMoreDetail() { return quality::state.load() == 1; }

coop_screens::Screen GameScreen() {
    if (!image) return coop_screens::Screen::World; // Nothing was ever split.
    return coop_screens::look(image, [](std::uint64_t at, void* to, std::size_t bytes) {
        SIZE_T copied = 0;
        return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, bytes, &copied) && copied == bytes;
    });
}

void SteadyLight(bool on) { steadyWanted = on; }
void OwnStore(bool on, bool apart) { storeWanted = on, farApart = apart; }
bool GunPunch(coop_feel::Gun gun, float loud, float pan) {
    if (!(loud > 0.0f) || !boom::start()) return false;
    boom::mixer.add(gun, loud, pan);
    return true;
}
bool ShotBesideP2(coop_feel::Gun gun, float loud, float pan, bool close) {
    if (!(loud > 0.0f) || !boom::start()) return false;
    boom::mixer.add(gun, loud, pan, close);
    return true;
}
SoundNews SteadySound(bool on, bool calm, const std::string& known) {
    static bool told = false;
    SoundNews out;
    if (!on) {
        if (ears::wanted.exchange(false)) ears::stop(), told = false;
        return out;
    }
    if (!ears::wanted.exchange(true)) ears::start(coop_ears::parse(known));
    ears::calm = calm && !ears::done.load() && status.load() == Status::Live && alternate.load() && sceneMode.load() != static_cast<int>(coop_scene::Mode::Off);
    out.toast = ears::news.exchange(nullptr);
    if (ears::done.load() && !std::exchange(told, true)) out.outcome = ears::outcome, out.found = coop_ears::words(ears::result);
    return out;
}
void OwnLighting(bool on) {
    on = on && lightShouldBeAfresh.load();
    static std::mutex mutex;
    static bool now = false, unusable = false;
    std::lock_guard lock(mutex);
    if (on == now || (on && unusable) || (on && status.load() != Status::Live)) return;
    for (const auto& patch : coop_light::patches)
        if (!readable(image + patch.rva, patch.size)) {
            unusable = true;
            return;
        }
    static bool first = true;
    if (on && std::exchange(first, false)) log("split screen: first use of fresh light in every frame");
    const auto result = coop_light::set(image, on);
    if (result == coop_light::Result::Done) {
        now = on;
        lightAfresh = on;
        static int lines = 0;
        if (++lines <= 24) log("split screen: every frame %s", on ? "starts its reflections and bounced light afresh" : "builds on the light of the one before again");
    } else if (on) {
        unusable = true;
        log(result == coop_light::Result::Already ? "split screen: the light already starts afresh" : result == coop_light::Result::Different
            ? "split screen: the light cannot start afresh in this game" : "split screen: Windows did not allow changing how the light builds up");
    }
}

void Stop() {
    OwnLighting(false);
    engage(false);
    alternate = false;
    showDecoy = false;
    ears::rest();
    ears::calm = false;
    if (status.load() != Status::Failed) status = Status::Idle;
}

Status Current() { return status.load(); }

std::string Failure() {
    std::lock_guard lock(stateMutex);
    return failure;
}

void Release() {
    Stop();
    status = Status::Idle;
    triple::stop();
    if (std::exchange(registered, false)) host->present_unregister(&present, nullptr);
    // The callback is gone, so nothing else touches these.
    fsr::stop();
    triple::card.drop();
    triple::nudge = {};
    for (auto& mine : triple::thirds)
        for (auto& one : mine)
            if (one && gfx) gfx->retired.emplace_back(gfx->fenceLast + 1, std::move(one));
    if (gfx) {
        gfx->queue->Signal(gfx->fence.get(), ++gfx->fenceLast);
        gfx->wait(gfx->fenceLast, 2000);
        if (gfx->done(gfx->fenceLast) || FAILED(gfx->device->GetDeviceRemovedReason())) gfx.reset();
        else gfx.release(); // Still in use: losing the memory beats a crash.
    }
    session = {};
}

void Shutdown() {
    coop_watch::stop();
    ears::stop(); // Before the way in that it shares goes.
    if (host) {
        Release();
        remove_hooks();
    }
    lens::detach();
    if (sharp::attached) {
        sharp::wanted = sharp::stopWarp = false;
        if (sharp::evaluateAt) MH_DisableHook(sharp::evaluateAt);
        if (sharp::releaseAt) MH_DisableHook(sharp::releaseAt);
        wait_for_hooks();
    }
    if (past::barrierAt) {
        past::detach();
        wait_for_hooks();
    }
    ticks::detach();
    if (calls::detach()) wait_for_hooks();
    if (far_detail::hookedAt) {
        same::detach();
        far_detail::detach();
        wait_for_hooks();
    }
    boom::stop();
    if (quality::hookedAt) {
        quality::detach();
        wait_for_hooks();
    }
    if (!hooked) MH_Uninitialize();
}

#ifdef COOP_TESTS
void TestOwnCamera(bool on) { past::ownCamera = on, past::cameraTrust = on ? 60 : 0; }
#endif

} // namespace coop_split
