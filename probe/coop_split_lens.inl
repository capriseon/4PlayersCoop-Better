// Included by coop_split.cpp, inside its private namespace, ahead of the hooks. The squeezed lens (coop_lens.h), and P2's
// frames without P1's HUD.
namespace lens {

// The game's own notes of a frame's camera, see coop_split_dlss.inl.
constexpr std::uintptr_t kTable = 0xA94BBB0, kSize = 0x730, kPlace = 0xF0, kLens = 0x6D0, kTangents = 0x6F0;
constexpr int kRecords = 16;
// Where the game asks for the shape of the picture, and the HUD's own update. Found by VI-Ultrawide (MIT, by outcome).
constexpr std::uintptr_t kAspectRva = 0x73C0D0, kHudRva = 0x590C90;
constexpr std::uint8_t kHudEntry[]{0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30};

std::atomic<bool> wanted{false}, failed{false};
std::array<std::atomic<float>, 2> target{1.0f, 1.0f}; // For P1's and P2's frames, as the present callback has it.
std::atomic<float> drawn{1.0f};                       // Of the picture the upscaler worked on last.
std::atomic<float> plainAspect{0.0f};
std::atomic<bool> working{false};
// Where the shape can be changed: in the one function that writes a viewport's lens down (the only one the real game
// takes it by), in the camera it is given, in the viewport itself, or where it asks for it each time.
enum class Way { Unknown, Input, Owner, Asked, None, Setter };
Way way = Way::Unknown; // Only on the thread that builds.
std::size_t offset = 0;
int misses = 0, off = 0;

using AspectFn = float (*)();
AspectFn nextAspect = nullptr;
void* aspectAt = nullptr;
thread_local float asking = 1.0f;
float on_aspect() { return nextAspect() * asking; }

// Writes angle, shape and distances into the viewport's record and works out the rest from them: 51D15D0(record, fov,
// aspect, near, far, whether the last frame's are there already), as the mod noted it down on 25 December. The last
// frame's are at +0x6E0 in the same order. The aspect it is given is one number for the whole game, so it is changed here.
constexpr std::uintptr_t kSetterRva = 0x51D15D0, kSetterCalls[]{0x875B64, 0x87558D};
constexpr std::uint8_t kSetterEntry[]{0x56, 0x48, 0x83, 0xEC, 0x30, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20};
using SetterFn = std::uintptr_t (*)(std::uint8_t* record, float fov, float aspect, float nearPlane, float farPlane, std::uint8_t hasLast);
SetterFn nextSetter = nullptr;
void* setterAt = nullptr;
bool setterRefused = false;
thread_local bool watching = false;
float before = 1.0f; // How much the camera given last was squeezed. Only on the thread that builds.
struct Written { coop_lens::Lens lens; float tangents[2]{}; int times = 0; } written;

std::uintptr_t on_setter(std::uint8_t* record, float fov, float aspect, float nearPlane, float farPlane, std::uint8_t hasLast) {
    if (!watching) return nextSetter(record, fov, aspect, nearPlane, farPlane, hasLast);
    Inside guard;
    if (asking > 1.001f) fov = coop_lens::narrower(fov, asking), aspect *= asking;
    if (hasLast && before > 1.001f) {
        // The viewport remembers the last frame's lens as it was asked for, not as it was.
        float last[2];
        std::memcpy(last, record + kLens + 0x18, sizeof(last));
        last[0] = coop_lens::narrower(last[0], before), last[1] *= before;
        std::memcpy(record + kLens + 0x18, last, sizeof(last));
    }
    const auto answer = nextSetter(record, fov, aspect, nearPlane, farPlane, hasLast);
    std::memcpy(&written.lens, record + kLens, sizeof(written.lens));
    std::memcpy(written.tangents, record + kTangents, sizeof(written.tangents));
    ++written.times;
    return answer;
}

bool attach_setter() {
    if (setterAt || setterRefused) return setterAt;
    setterRefused = true;
    const auto at = image + kSetterRva;
    if (!readable(at, sizeof(kSetterEntry)) || std::memcmp(reinterpret_cast<const void*>(at), kSetterEntry, sizeof(kSetterEntry)) != 0) return false;
    for (const auto call : kSetterCalls) {
        std::int32_t rel;
        if (!readable(image + call, 5) || *reinterpret_cast<const std::uint8_t*>(image + call) != 0xE8) return false;
        std::memcpy(&rel, reinterpret_cast<const void*>(image + call + 1), 4);
        if (call + 5 + rel != kSetterRva) return false;
    }
    void* next = nullptr;
    if (MH_CreateHook(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&on_setter), &next) != MH_OK) return false;
    nextSetter = reinterpret_cast<SetterFn>(next);
    if (MH_EnableHook(reinterpret_cast<void*>(at)) != MH_OK) return false;
    setterAt = reinterpret_cast<void*>(at), setterRefused = false;
    return true;
}
void apply_watched(void* owner, const EngineCameraInput& camera, float squeeze) {
    asking = squeeze, watching = true;
    nextApplyView(owner, &camera);
    asking = 1.0f, watching = false;
    before = squeeze;
}

void give_up(const char* why) {
    way = Way::None, failed = true, working = false;
    log("split screen: the lens stays as it is (%s)", why);
}

// What the game has just noted for this camera. `fov`: which one, when several frames look from there.
bool noted(const EngineCameraInput& camera, float fov, coop_lens::Lens& out, float (&tangents)[2]) {
    static const bool there = readable(image + kTable, 16) && readable(image + kTable + kSize * kRecords - 16, 16);
    if (!there) return false;
    float best = 1e9f;
    for (int i = 0; i < kRecords; ++i) {
        const auto record = image + kTable + static_cast<std::uintptr_t>(i) * kSize;
        float at[3];
        std::memcpy(at, reinterpret_cast<const void*>(record + kPlace), sizeof(at));
        const auto& p = camera.pose.position;
        if (!(std::fabs(at[0] - p.world(0)) < 0.02f && std::fabs(at[1] - p.world(1)) < 0.02f && std::fabs(at[2] - p.world(2)) < 0.02f)) continue;
        coop_lens::Lens l;
        std::memcpy(&l, reinterpret_cast<const void*>(record + kLens), sizeof(l));
        if (!l.sane() || !(std::fabs(l.fov - fov) < best)) continue;
        best = std::fabs(l.fov - fov), out = l;
        std::memcpy(tangents, reinterpret_cast<const void*>(record + kTangents), sizeof(tangents));
    }
    return best < 1e8f;
}

// Hands the viewport a camera whose lens is squeezed that much.
void give(void* owner, const EngineCameraInput& camera, float squeeze) {
    if (way == Way::Setter) return apply_watched(owner, camera, squeeze);
    if (!(squeeze > 1.001f) || way == Way::Unknown || way == Way::None) {
        nextApplyView(owner, &camera);
        return;
    }
    EngineCameraInput mine = camera;
    mine.fovDegrees = coop_lens::narrower(camera.fovDegrees, squeeze);
    const float aspect = plainAspect.load() * squeeze;
    if (way == Way::Input) {
        std::memcpy(reinterpret_cast<std::byte*>(&mine) + offset, &aspect, 4);
        nextApplyView(owner, &mine);
    } else if (way == Way::Owner) {
        auto* field = static_cast<std::byte*>(owner) + offset;
        float before;
        std::memcpy(&before, field, 4);
        std::memcpy(field, &aspect, 4);
        nextApplyView(owner, &mine);
        std::memcpy(field, &before, 4);
    } else {
        asking = squeeze;
        nextApplyView(owner, &mine);
        asking = 1.0f;
    }
}

// Tries which way the game takes it, all within one frame's build. The usual calls come afterwards and put it right.
void learn(void* owner, const EngineCameraInput& camera) {
    constexpr float kTry = 1.5f;
    coop_lens::Lens plain, got;
    float before[2]{}, after[2]{};
    if (attach_setter()) {
        written = {};
        apply_watched(owner, camera, 1.0f);
        const auto usual = written;
        apply_watched(owner, camera, kTry);
        const auto tried = written;
        apply_watched(owner, camera, 1.0f);
        const bool there = usual.times && usual.lens.sane() && std::fabs(usual.lens.fov - camera.fovDegrees) < 0.5f;
        const bool right = there && tried.lens.squeezed_from(usual.lens, kTry) && std::fabs(tried.tangents[0] / usual.tangents[0] - 1.0f) < 0.02f &&
            std::fabs(tried.tangents[1] * kTry / usual.tangents[1] - 1.0f) < 0.02f;
        log("split screen: first use of the squeezed lens, where the game writes it down: %.2f degrees, %.4f wide, half views %.4f %.4f; tried %.2f, %.4f, %.4f %.4f, written %d times: %s", usual.lens.fov,
            usual.lens.aspect, usual.tangents[0], usual.tangents[1], tried.lens.fov, tried.lens.aspect, tried.tangents[0], tried.tangents[1], tried.times, right ? "it takes it" : "no");
        if (right) {
            plainAspect = usual.lens.aspect, way = Way::Setter;
            return;
        }
    }
    nextApplyView(owner, &camera);
    if (!noted(camera, camera.fovDegrees, plain, before) || std::fabs(plain.fov - camera.fovDegrees) > 0.5f) {
        if (++misses == 120) give_up("the game's note of it was not found");
        return;
    }
    plainAspect = plain.aspect;
    log("split screen: first use of the squeezed lens, from %.2f degrees and %.4f wide", plain.fov, plain.aspect);
    const auto works = [&](Way with, std::size_t at) {
        way = with, offset = at;
        give(owner, camera, kTry);
        const bool found = noted(camera, coop_lens::narrower(camera.fovDegrees, kTry), got, after);
        // The width has to stay and the height to shrink, in what the game worked out from it as well.
        const bool known = before[0] > 0.05f && before[1] > 0.05f && std::fabs(before[0] / before[1] / plain.aspect - 1.0f) < 0.02f;
        const bool right = !known || (std::fabs(after[0] / before[0] - 1.0f) < 0.02f && std::fabs(after[1] * kTry / before[1] - 1.0f) < 0.02f);
        log("split screen: the lens by way %d at %zX: %.2f degrees, %.4f wide, half views %.4f %.4f, before %.4f %.4f", static_cast<int>(with), at, got.fov, got.aspect, after[0], after[1], before[0], before[1]);
        return found && got.squeezed_from(plain, kTry) && right;
    };
    const auto same = [&](const void* at) {
        float v;
        std::memcpy(&v, at, 4);
        return std::fabs(v - plain.aspect) < 0.0015f;
    };
    bool found = false;
    for (std::size_t at = 0x40; !found && at + 4 <= sizeof(camera); at += 4)
        if (same(reinterpret_cast<const std::byte*>(&camera) + at)) found = works(Way::Input, at);
    constexpr std::size_t kViewport = 0x900;
    if (!found && plain_memory(reinterpret_cast<std::uintptr_t>(owner), kViewport)) {
        int tries = 0;
        for (std::size_t at = 0; !found && at + 4 <= kViewport && tries < 6; at += 4)
            if (same(static_cast<const std::byte*>(owner) + at)) ++tries, found = works(Way::Owner, at);
    }
    if (!found && !aspectAt && readable(image + kAspectRva, 16)) {
        void *const at = reinterpret_cast<void*>(image + kAspectRva), *next = nullptr;
        if (MH_CreateHook(at, reinterpret_cast<void*>(&on_aspect), &next) == MH_OK) {
            nextAspect = reinterpret_cast<AspectFn>(next);
            if (MH_EnableHook(at) == MH_OK) aspectAt = at;
        }
    }
    if (!found && aspectAt) found = works(Way::Asked, kAspectRva);
    nextApplyView(owner, &camera);
    if (!found) {
        // What it is made of, for the next build of this mod.
        const auto* words = reinterpret_cast<const float*>(&camera);
        for (std::size_t i = 16; i < sizeof(camera) / 4; i += 7) {
            float f[7]{};
            std::memcpy(f, words + i, std::min<std::size_t>(7, sizeof(camera) / 4 - i) * 4);
            log("split screen: camera %02zX: %g %g %g %g %g %g %g", i * 4, f[0], f[1], f[2], f[3], f[4], f[5], f[6]);
        }
        give_up("the game does not take another shape");
    }
}

// Before the viewport is given P1's or P2's camera. Says how much to squeeze it.
float before_apply(void* owner, const EngineCameraInput& camera, int who, bool real) {
    if (!real || !wanted.load() || failed.load()) return 1.0f;
    const float squeeze = target[static_cast<std::size_t>(who)].load();
    if (!(squeeze > 1.001f)) return 1.0f;
    if (way == Way::Unknown) learn(owner, camera);
    return way == Way::Unknown || way == Way::None ? 1.0f : squeeze;
}

// Whether it still is what the game noted.
void check(const EngineCameraInput& camera, float squeeze) {
    if (!(squeeze > 1.001f)) return;
    // What is drawn has to follow, or the halves would show it squashed.
    static int blind = 0;
    if (working.load()) blind = drawn.load() > 1.03f ? 0 : blind + 1;
    if (blind == 60) return give_up("what is drawn does not follow it");
    coop_lens::Lens got;
    float tangents[2];
    const coop_lens::Lens plain{0, 0, camera.fovDegrees, plainAspect.load()};
    const bool right = way == Way::Setter ? (got = written.lens).squeezed_from(plain, squeeze) : noted(camera, coop_lens::narrower(camera.fovDegrees, squeeze), got, tangents) && got.squeezed_from(plain, squeeze);
    if (right) {
        off = std::max(off - 1, 0);
        if (!working.exchange(true)) log("split screen: each half is drawn with the whole picture now (%.2f degrees, %.4f wide)", got.fov, got.aspect);
    } else if (++off == 30) {
        give_up("the game stopped taking it");
    }
}

// How much the frames built last were squeezed. The upscaler works on one a while after it was built, with the next ones
// built already, and what VODKA tells Ray Reconstruction about the lens always has the shape of the window. 5.3 took that
// for the light's own view, gave up the lens for it after three seconds, and showed every fourth picture stretched until then.
struct Built { std::atomic<std::uint64_t> frame{0}; std::atomic<float> squeeze{1.0f}; };
std::array<Built, 64> squeezes;
void built_with(std::uint64_t frame, float squeeze) {
    auto& b = squeezes[frame % squeezes.size()];
    b.frame = 0, b.squeeze = squeeze, b.frame = frame;
}
std::optional<float> squeeze_of(std::uint64_t frame) {
    const auto& b = squeezes[frame % squeezes.size()];
    const float squeeze = b.squeeze.load();
    return frame && b.frame.load() == frame ? std::optional<float>(squeeze) : std::nullopt;
}

// ---- the HUD. Its movies are updated and drawn by one function, once per movie and frame.
std::atomic<bool> hideHud{false};
bool hudHooked = false, hudRefused = false;
std::atomic<int> hudSeen{0}, hudLeftOut{0}, hudBuilds{0};

bool is_hud(const void* movie) {
    const auto at = reinterpret_cast<std::uintptr_t>(movie);
    if (at < 0x10000 || at > 0x7FFFFFFFFFFF) return false;
    std::uintptr_t name;
    std::memcpy(&name, reinterpret_cast<const void*>(at + 0xB0), 8);
    if (name < 0x10000 || name > 0x7FFFFFFFFFFF || (name & 7)) return false;
    std::uint32_t hash;
    std::memcpy(&hash, reinterpret_cast<const void*>(name), 4);
    return hash == 0x944FA9D9 || hash == 0x3D88F3F5; // "hud" and "minimap"
}

} // namespace lens

extern "C" {
void* coop_hud_rest = nullptr;
// Not zero: this one is left out.
int coop_hud_asks(const void* movie);
void coop_hud_ask();
}
__asm__(R"(
    .text
    .balign 32
    .globl coop_hud_ask
coop_hud_ask:
    push %rcx
    push %rdx
    push %r8
    push %r9
    sub $0x68, %rsp
    movups %xmm0, 0x20(%rsp)
    movups %xmm1, 0x30(%rsp)
    movups %xmm2, 0x40(%rsp)
    movups %xmm3, 0x50(%rsp)
    call coop_hud_asks
    movups 0x20(%rsp), %xmm0
    movups 0x30(%rsp), %xmm1
    movups 0x40(%rsp), %xmm2
    movups 0x50(%rsp), %xmm3
    add $0x68, %rsp
    pop %r9
    pop %r8
    pop %rdx
    pop %rcx
    test %eax, %eax
    jnz 1f
    jmp *coop_hud_rest(%rip)
1:
    xor %eax, %eax
    ret
)");
int coop_hud_asks(const void* movie) {
    if (!lens::hideHud.load(std::memory_order_relaxed) || !alternate.load() || showDecoy.load() || status.load() != Status::Live) return 0;
    if (!lens::is_hud(movie)) return 0;
    const auto next = built.load() + 1; // This update is for the next frame that is built.
    const bool leave = next & 1;
    const int seen = ++lens::hudSeen;
    if (leave) ++lens::hudLeftOut;
    if (seen == 1) lens::hudBuilds = static_cast<int>(next);
    if (seen == 400) {
        const int frames = std::max(1, static_cast<int>(next) - lens::hudBuilds.load());
        log("split screen: the HUD and the map are updated %.2f times a frame, %d of 400 left out for P2, thread %lu", 400.0 / frames, lens::hudLeftOut.load(), GetCurrentThreadId());
    }
    return leave;
}

namespace lens {
// False: could not be done.
bool attach_hud() {
    if (hudHooked || hudRefused) return hudHooked;
    void *const at = reinterpret_cast<void*>(image + kHudRva);
    if (!image || !readable(image + kHudRva, 16) || std::memcmp(at, kHudEntry, sizeof(kHudEntry)) != 0) {
        hudRefused = true;
        log("split screen: P1's HUD stays in P2's half (the game's function for it is another one)");
        return false;
    }
    log("split screen: first use of P2's half without P1's HUD");
    void* next = nullptr;
    auto result = MH_CreateHook(at, reinterpret_cast<void*>(&coop_hud_ask), &next);
    coop_hud_rest = next;
    if (result == MH_OK) result = MH_EnableHook(at);
    hudHooked = result == MH_OK, hudRefused = !hudHooked;
    if (hudRefused) log("split screen: P1's HUD stays in P2's half (%s)", MH_StatusToString(result));
    return hudHooked;
}

void detach() {
    hideHud = false, wanted = false;
    for (void* at : {aspectAt, setterAt, hudHooked ? reinterpret_cast<void*>(image + kHudRva) : nullptr})
        if (at) MH_DisableHook(at);
}
} // namespace lens
