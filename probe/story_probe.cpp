#include "trainer.hpp"
#include "coop_camera_view.h"
#include "coop_split.h"
#include "coop_boom.h"
#include "coop_dlss.h"
#include "coop_menu.h"
#include "coop_input_bridge.h"
#include "coop_keyboard.h"
#include "coop_weapons.h"
#include "coop_actions.h"
#include "coop_crew.h"
#include "coop_house.h"
#include "coop_notice.h"
#include "coop_crime.h"
#include "coop_gun_pose.h"
#include "coop_tackle.h"
#include "coop_down.h"
#include "coop_focus.h"
#include "coop_strides.h"
#include "coop_sway.h"
#include "coop_ears.h"
#include "coop_hits.h"
#include "coop_quality.h"
#include "coop_wheel.h"
#include "coop_clean.h"
#include "coop_wanted.h"
#include "coop_breach.h"
#include "coop_decoy.h"
#include "coop_style.h"
#include "coop_driving.h"
#include "coop_fight.h"
#include "coop_magazine.h"
#include "coop_study.h"
#include "coop_side_by_side.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_set>
#include <vector>

extern "C" {
__declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);
__declspec(dllimport) void* __stdcall GetCurrentProcess(void);
__declspec(dllimport) int __stdcall ReadProcessMemory(void* process, const void* from, void* to, unsigned long long bytes, unsigned long long* copied);
__declspec(dllimport) void* __stdcall LoadLibraryA(const char* lpLibFileName);
__declspec(dllimport) void* __stdcall GetProcAddress(void* hModule, const char* lpProcName);
__declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char* name, const char* value);
__declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char* name, char* value, unsigned long size);
}

struct XInputGamepad {
    std::uint16_t wButtons;
    std::uint8_t  bLeftTrigger;
    std::uint8_t  bRightTrigger;
    std::int16_t  sThumbLX;
    std::int16_t  sThumbLY;
    std::int16_t  sThumbRX;
    std::int16_t  sThumbRY;
};

struct XInputState {
    std::uint32_t dwPacketNumber;
    XInputGamepad Gamepad;
};

using XInputGetStateFn = std::uint32_t(__stdcall*)(std::uint32_t dwUserIndex, XInputState* pState);

#pragma pack(push, 1)
struct JoyCapsA {
    std::uint16_t wMid;
    std::uint16_t wPid;
    char szPname[32];
    std::uint32_t wXmin, wXmax, wYmin, wYmax, wZmin, wZmax;
    std::uint32_t wNumButtons, wPeriodMin, wPeriodMax;
    std::uint32_t wRmin, wRmax, wUmin, wUmax, wVmin, wVmax;
    std::uint32_t wCaps, wMaxAxes, wNumAxes, wMaxButtons;
    char szRegKey[32];
    char szOEMVxD[260];
};
#pragma pack(pop)

struct JoyInfoEx {
    std::uint32_t dwSize;
    std::uint32_t dwFlags;
    std::uint32_t dwXpos;
    std::uint32_t dwYpos;
    std::uint32_t dwZpos;
    std::uint32_t dwRpos;
    std::uint32_t dwUpos;
    std::uint32_t dwVpos;
    std::uint32_t dwButtons;
    std::uint32_t dwButtonNumber;
    std::uint32_t dwPOV;
    std::uint32_t dwReserved1;
    std::uint32_t dwReserved2;
};

using JoyGetNumDevsFn  = std::uint32_t(__stdcall*)();
using JoyGetPosExFn    = std::uint32_t(__stdcall*)(std::uint32_t uJoyID, JoyInfoEx* pji);
using JoyGetDevCapsAFn = std::uint32_t(__stdcall*)(std::uintptr_t uJoyID, JoyCapsA* pjc, std::uint32_t cbjc);

constexpr std::uint32_t kJoyReturnAll        = 0xFF;
constexpr std::uint16_t kXInputDpadUp        = 0x0001;
constexpr std::uint16_t kXInputDpadDown      = 0x0002;
constexpr std::uint16_t kXInputDpadLeft      = 0x0004;
constexpr std::uint16_t kXInputDpadRight     = 0x0008;
constexpr std::uint16_t kXInputStart         = 0x0010;
constexpr std::uint16_t kXInputBack          = 0x0020;
constexpr std::uint16_t kXInputLeftThumb     = 0x0040;
constexpr std::uint16_t kXInputRightThumb    = 0x0080;
constexpr std::uint16_t kXInputLeftShoulder  = 0x0100;
constexpr std::uint16_t kXInputRightShoulder = 0x0200;
constexpr std::uint16_t kXInputA             = 0x1000;
constexpr std::uint16_t kXInputB             = 0x2000;
constexpr std::uint16_t kXInputX             = 0x4000;
constexpr std::uint16_t kXInputY             = 0x8000;
constexpr std::int16_t  kXInputLeftDeadzone  = 7849;
constexpr std::int16_t  kXInputRightDeadzone = 8689;
constexpr std::uint8_t  kXInputTriggerThresh = 30;
constexpr int           kMaxClones           = 3;
constexpr int           kMaxWinMmPads        = 4;
constexpr float         kPassengerEntryRadius = 7.5f;

constexpr int kVkLButton = 0x01;
constexpr int kVkRButton = 0x02;
constexpr int kVkTab     = 0x09;
constexpr int kVkShift   = 0x10;
constexpr int kVkEscape  = 0x1B;
constexpr int kVkSpace   = 0x20;
constexpr int kVkAlt     = 0x12;
constexpr int kVkW       = 'W';
constexpr int kVkA       = 'A';
constexpr int kVkS       = 'S';
constexpr int kVkD       = 'D';
constexpr int kVkF       = 'F';
constexpr int kVkC       = 'C';
constexpr int kVkCtrl    = 0x11;

constexpr float kPi    = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

using Vec3 = shvi::nativedb::Vec3;
using Ref = shvi_entity_ref;

// Every native as the game has it, but P2's health is told without the floor that coop_down.inl puts under it: nobody
// else has to know of it. At or below zero, he would be dead without.
struct HealthFloor {
    static constexpr int kDeep = 1500;
    Ref who{};
    bool under(Ref e) const { return (who.lo | who.hi) && e.lo == who.lo && e.hi == who.hi; }
};
inline HealthFloor g_floor;
namespace floored {
using namespace shvi::nativedb::all;
inline std::int32_t GET_ENTITY_HEALTH(Ref e) { return shvi::nativedb::all::GET_ENTITY_HEALTH(e) - (g_floor.under(e) ? HealthFloor::kDeep : 0); }
inline std::int32_t GET_ENTITY_MAX_HEALTH(Ref e, bool b) { return shvi::nativedb::all::GET_ENTITY_MAX_HEALTH(e, b) - (g_floor.under(e) ? HealthFloor::kDeep : 0); }
inline void SET_ENTITY_HEALTH(Ref e, std::int32_t health, Ref by, bool a, bool b) {
    shvi::nativedb::all::SET_ENTITY_HEALTH(e, health > 0 && g_floor.under(e) ? health + HealthFloor::kDeep : health, by, a, b);
}
inline void SET_ENTITY_MAX_HEALTH(Ref e, std::int32_t most) { shvi::nativedb::all::SET_ENTITY_MAX_HEALTH(e, most + (g_floor.under(e) ? HealthFloor::kDeep : 0)); }
} // namespace floored
namespace A = floored;

namespace {

enum class MoveMode { Anim = 0, Direct = 1 };
enum class InputDevice : int {
    None = 0,
    Keyboard = 1,
    Pad1 = 2,   // XInput slot 1
    Pad2 = 3,   // XInput slot 2
    Pad3 = 4,   // XInput slot 3
    Joy0 = 5,   // WinMM connected pad #0 (e.g. PS4/PS5)
    Joy1 = 6,   // WinMM connected pad #1 (e.g. PS5/PS4)
    Joy2 = 7,   // WinMM connected pad #2
    Joy3 = 8,   // WinMM connected pad #3
    Pad0,       // Primary XInput pad, used by the single-controller demo
    Count
};

constexpr std::array kControllerSlots{InputDevice::Pad0, InputDevice::Pad1,
                                      InputDevice::Pad2, InputDevice::Pad3};

XInputGamepad host_gamepad(const coop_input::Snapshot::Pad& pad) {
    const auto buttons = pad.buttonsAndSticks;
    std::uint16_t mapped = 0;
    constexpr std::pair<std::uint16_t, std::uint16_t> kButtons[] = {
        {0x0001, kXInputStart}, {0x0002, kXInputBack},
        {0x0004, kXInputA}, {0x0008, kXInputB}, {0x0010, kXInputX}, {0x0020, kXInputY},
        {0x0040, kXInputDpadUp}, {0x0080, kXInputDpadDown},
        {0x0100, kXInputDpadLeft}, {0x0200, kXInputDpadRight},
        {0x0400, kXInputLeftShoulder}, {0x0800, kXInputRightShoulder},
        {0x1000, kXInputLeftThumb}, {0x2000, kXInputRightThumb}
    };
    for (const auto& [host, xinput] : kButtons) {
        if (buttons & host) mapped |= xinput;
    }
    return {mapped, static_cast<std::uint8_t>(buttons >> 16), static_cast<std::uint8_t>(buttons >> 24),
            static_cast<std::int16_t>(buttons >> 32), static_cast<std::int16_t>(buttons >> 48),
            static_cast<std::int16_t>(pad.look), static_cast<std::int16_t>(pad.look >> 16)};
}

struct WinMmPadInfo {
    bool connected = false;
    std::uint32_t joyId = 0;
    std::uint16_t vid = 0;
    std::uint16_t pid = 0;
    JoyInfoEx state{};
};

struct WinMmLoader {
    JoyGetNumDevsFn  getNumDevs = nullptr;
    JoyGetPosExFn    getPosEx = nullptr;
    JoyGetDevCapsAFn getDevCaps = nullptr;

    void init() {
        if (void* mod = LoadLibraryA("winmm.dll")) {
            getNumDevs = reinterpret_cast<JoyGetNumDevsFn>(GetProcAddress(mod, "joyGetNumDevs"));
            getPosEx   = reinterpret_cast<JoyGetPosExFn>(GetProcAddress(mod, "joyGetPosEx"));
            getDevCaps = reinterpret_cast<JoyGetDevCapsAFn>(GetProcAddress(mod, "joyGetDevCapsA"));
        }
    }

    int scan(WinMmPadInfo out[kMaxWinMmPads]) const {
        for (int i = 0; i < kMaxWinMmPads; ++i) out[i] = {};
        if (!getNumDevs || !getPosEx) return 0;
        std::uint32_t n = getNumDevs();
        if (n > 16) n = 16;
        int found = 0;
        for (std::uint32_t id = 0; id < n && found < kMaxWinMmPads; ++id) {
            JoyInfoEx ji{};
            ji.dwSize = sizeof(JoyInfoEx);
            ji.dwFlags = kJoyReturnAll;
            if (getPosEx(id, &ji) == 0) {
                WinMmPadInfo info{};
                info.connected = true;
                info.joyId = id;
                info.state = ji;
                if (getDevCaps) {
                    JoyCapsA caps{};
                    if (getDevCaps(id, &caps, sizeof(caps)) == 0) {
                        info.vid = caps.wMid;
                        info.pid = caps.wPid;
                    }
                }
                out[found++] = info;
            }
        }
        return found;
    }

    void poll_all(WinMmPadInfo pads[kMaxWinMmPads]) const {
        if (!getPosEx) return;
        for (int i = 0; i < kMaxWinMmPads; ++i) {
            if (!pads[i].connected) continue;
            JoyInfoEx ji{};
            ji.dwSize = sizeof(JoyInfoEx);
            ji.dwFlags = kJoyReturnAll;
            if (getPosEx(pads[i].joyId, &ji) == 0) {
                pads[i].state = ji;
            } else {
                pads[i].connected = false;
            }
        }
    }
};

const char* device_name(InputDevice dev, const WinMmPadInfo winmm[kMaxWinMmPads] = nullptr) {
    switch (dev) {
        case InputDevice::Keyboard: return "KB";
        case InputDevice::Pad0:     return "XPAD0";
        case InputDevice::Pad1:     return "XPAD1";
        case InputDevice::Pad2:     return "XPAD2";
        case InputDevice::Pad3:     return "XPAD3";
        case InputDevice::Joy0:
        case InputDevice::Joy1:
        case InputDevice::Joy2:
        case InputDevice::Joy3: {
            int j = static_cast<int>(dev) - static_cast<int>(InputDevice::Joy0);
            if (winmm && winmm[j].connected && winmm[j].vid == 0x054C) {
                if (winmm[j].pid == 0x0CE6 || winmm[j].pid == 0x0DF2) return "PS5";
                if (winmm[j].pid == 0x09CC || winmm[j].pid == 0x05C4) return "PS4";
            }
            static const char* kJoyNames[4] = {"JOY0", "JOY1", "JOY2", "JOY3"};
            return kJoyNames[j];
        }
        default: return "OFF";
    }
}

struct XInputLoader {
    XInputGetStateFn getState = nullptr;

    void init() {
        for (const char* dll : {"xinput1_4.dll", "xinput9_1_0.dll", "xinput1_3.dll"}) {
            if (void* mod = LoadLibraryA(dll)) {
                if (void* fn = GetProcAddress(mod, "XInputGetState")) {
                    getState = reinterpret_cast<XInputGetStateFn>(fn);
                    return;
                }
            }
        }
    }

    bool poll(std::uint32_t slot, XInputState& out) const {
        return getState && getState(slot, &out) == 0;
    }
};

struct CloneInput {
    float moveFwd = 0.0f;
    float moveRight = 0.0f;
    float aimRight = 0.0f;
    float aimUp = 0.0f;
    float throttle = 0.0f;
    float brake = 0.0f;
    float steer = 0.0f;
    bool walk = false;
    bool sprint = false;
    bool aim = false;
    bool fire = false;
    bool weaponCyclePressed = false;
    bool jumpPressed = false, jumpHeld = false;
    bool vehTogglePressed = false;
    bool interactPressed = false;
    bool lookAround = false, eatPressed = false; // Keyboard only.
    int manualSwitchDir = 0;
    // Keyboard and mouse only.
    bool mouseAim = false;
    bool coverPressed = false;
    bool reloadPressed = false;
    coop_keyboard::WeaponSlot weaponSlot = coop_keyboard::WeaponSlot::None;
    int weaponStep = 1; // -1 steps back through the weapons.
    bool lastWeaponPressed = false;
    bool crouchPressed = false;
    bool markPressed = false;
    bool talkPressed = false, insultPressed = false;
    bool grabDown = false;
    bool teamPressed = false, whistlePressed = false, shoulderPressed = false, lightsPressed = false, sitPressed = false;
    bool catchUpHeld = false;
    bool accel = false;
    bool reverse = false;
    bool steerLeft = false;
    bool steerRight = false;
    bool handbrake = false;
    bool boost = false;
};

// One tick of the keyboard. The held keys share the edge detection used by controllers.
struct KeyboardFrame : CloneInput {
    bool jumpDown = false, vehicleDown = false, nextWeaponDown = false, helpHeld = false;
    int wheel = 0;
};

void reserve_menu_buttons(CloneInput& in) {
    in.sprint = in.handbrake = in.interactPressed = in.weaponCyclePressed = false;
}

// Keep the original aim and muzzle while the engine posts the ammo debit.
struct CloneRay {
    Vec3 from{}, aim{};
    int pellets = 1;
    float spread = 0;
    bool ignoreSelf = false, basic = false;
    Ref vehicle{};
    bool omitOwner = false;
};

struct PendingShot {
    std::uint32_t weapon = 0, type = 0;
    int before = -1, immediate = -1;
    bool infinite = false;
    CloneRay ray{};
    Ref target{};
    int health = -1;
    bool hitBefore = false;
    bool refill = false; // Infinite Ammo: the real gun fired, give the round back.
    bool realOnly = false; // No second bullet, see settle_clone_shot.
    int part = 0;          // coop_hits::Part under the crosshair when it was fired.
};

struct DriverSpeed {
    float forward = 0.0f;
    Vec3 position{};
    std::uint64_t positionMs = 0;
    std::uint64_t stillSinceMs = 0;

    float sample(Vec3 nose, std::optional<Vec3> velocity, std::optional<Vec3> coords, std::uint64_t now);
};

coop_gun_pose::Orders g_orders; // What the keyboard player is told to do, counted for the log.

struct AimWalkTask {
    Ref actor{}, target{};
    static constexpr float kChest = 0.45f; // Above the middle of him, where the arms start.
    Vec3 goal{}, point{}, told{}; // Told: the place in the last order.
    std::uint32_t weapon = 0;
    std::uint64_t issuedAt = 0, retryAt = 0;
    bool walking = false, instant = false;
    float pace = 1.0f;
    coop_gun_pose::Settle settle{};
    coop_gun_pose::Lead lead{};

    void update(Ref ped, Vec3 origin, Vec3 aim, Vec3 move, Ref lock, std::uint32_t currentWeapon,
                bool instantAim, std::uint64_t now, std::uint64_t walkRefreshMs, float movePace = 1.0f, bool carried = false, bool exact = false, bool shoots = false);
    bool forget(Ref ped);
    void release(Ref ped, bool canClear);
};

struct PassengerAimTask {
    Ref vehicle{}, target{};
    int seat = -2;
    Vec3 point{};
    std::uint32_t weapon = 0;
    std::uint64_t releaseAt = 0, nextUpdate = 0;
    bool issued = false;

    void update_seat(Ref car, int passengerSeat);
    void update(Ref actor, Ref lock, Vec3 aim, std::uint32_t currentWeapon,
                bool hasPedAim, bool hasCoordAim, std::uint64_t now);
    void release(Ref actor, bool canClear, std::uint64_t now);
};

struct CloneSlot {
    coop_keyboard::WalkTrial::Mode walkedBy = coop_keyboard::WalkTrial::Mode::Path;
    bool walkedPlain = true; // By P1, not by something that stands still.
    Ref actor{};
    std::size_t slotId = 0;
    std::uint64_t struckMs = 0; // When he last hit somebody with his hands, a blade or his whole weight.
    struct AmmoKept {
        std::uint32_t type;
        int count;
    };
    std::vector<AmmoKept> ammoKept; // Noted while he is alive, for the one who comes after him.
    std::uint64_t ammoAtMs = 0, ammoSeenMs = 0;
    InputDevice device = InputDevice::None;
    bool usesNpcAppearance = false;
    Ref persChar{};
    std::uint64_t customModelKey = 0;
    std::string characterName = "Default";
    std::uint32_t npcRelationship = 0;
    std::uint32_t npcDefaultRelationship = 0;
    bool npcBlockedEvents = false;
    bool wasMoving = false;
    bool wasInVeh = false;
    bool wasAiming = false;
    PassengerAimTask passengerAimTask{};
    AimWalkTask footAimTask{};
    bool meleeTaskIssued = false;
    Ref driveTaskVehicle{};
    bool armed = false;
    float lastTaskHdgRad = -10.0f;
    float lastWalkPace = 0.0f;
    float smoothedPace = 0.0f;
    std::uint64_t stopDecelUntilMs = 0;
    int lastDriveAction = -1;
    float currentSteerBias = 0.0f;
    coop_driving::Wheel wheel{};
    coop_driving::Stall stall{};
    coop_driving::SteerStudy steerStudy{};
    float carBase = 2.8f, lastCarHeading = 0.0f, carTurning = NAN, gasSeconds = 0.0f;
    std::uint64_t carHeadingMs = 0, steerSaidMs = 0;
    std::uint64_t flipCheckMs = 0;
    DriverSpeed driveSpeed{};
    bool pedalWritten = false;
    Ref boostedCar{};
    float fastest = 0.0f, carLimit = 0.0f;
    std::uint64_t deadSinceMs = 0;
    std::uint64_t nextReviveAttemptMs = 0;
    std::uint64_t reviveGraceUntilMs = 0;
    std::uint64_t enteredVehAtMs = 0;
    std::uint64_t lastWalkTaskMs = 0;
    std::uint64_t lastVehActionMs = 0;
    std::uint64_t lastVehToggleMs = 0;
    std::uint64_t leavePendingUntilMs = 0;
    std::uint64_t lastJumpMs = 0;
    std::uint64_t lastBreakFreeMs = 0;
    std::uint64_t lastAiLockMs = 0;
    bool underCloseAttack = false, fistFight = false;
    bool prevDriverDpadLeft = false, prevDriverDpadRight = false;
    // Combat & weapon state
    int weaponIdx = -1; // -1 = unarmed
    std::uint32_t lastEquippedWeapon = 0;
    std::uint32_t pendingEquipWeapon = 0;
    std::uint64_t pendingEquipUntilMs = 0;
    struct ArsenalWeapon { std::uint32_t loadoutHash, weaponHash; };
    std::vector<ArsenalWeapon> arsenal;
    std::uint32_t activeLoadout = 0;
    // Post-swap position settle (prevents ambient NPC tasks from pulling a newly borrowed ped back)
    Vec3 settlePos{};
    float settleHeading = 0.0f;
    bool settleHasHeading = false;
    bool settlePosActive = false;
    std::uint64_t settlePosUntilMs = 0;
    coop_magazine::Magazine magazine{};
    PendingShot pendingShot{}, checkShot{};
    int silentTriggers = 0; // Trigger pulls in a row that the engine never charged for.
    coop_magazine::QuickExit quickExit{};
    Ref leftCar{};
    std::uint64_t doorProbeMs = 0, doorMs = 0;
    std::uint64_t lastShotMs = 0;
    std::uint64_t firedMs = 0; // When the gun really went off, a frame or two after it was asked to.
    coop_aim::Track aimedAt{};
    struct LateHit { // A hit that was helped along, and the health it left: does the real one still come?
        Ref who{};
        int health = 0;
        std::uint64_t ms = 0;
    } lateHit{};
    std::uint64_t lastMeleeTaskMs = 0, lastDriveWeaponAttemptMs = 0;
    bool retriedAssignedSeat = false;
    bool aimStickHeld = false;
    std::uint64_t lastPickupCheckMs = 0;
    Ref lastAimLock{};
    Ref targetVeh{};
    int targetSeat = -2;
    std::uint64_t targetVehUntilMs = 0;
    std::uint64_t enterAtMs = 0; // When to start getting in, once he has stopped running.
    int enterFlags = 0;
    // Keep a short driver reservation across a transient empty seat report.
    Ref recentDriverVeh{};
    std::uint64_t recentDriverUntilMs = 0;
    Ref assignedVeh{};
    int assignedSeat = -2;
    std::uint64_t assignedVehUntilMs = 0;
    std::uint64_t retryAssignedSeatAtMs = 0;
    bool prevPassengerAccel = false;
    bool cancelledAllyJack = false;
    struct SeatLater {
        Ref vehicle{};
        std::uint64_t sinceMs = 0;
    } seatLater{};
    bool walkedIn = false; // Getting in by himself, as a character whose own mind may want out again.
    bool clearedIdleAi = false;
    std::uint64_t shuffleUntilMs = 0;
    // Keyboard and mouse
    coop_keyboard::Traversal traversal{};
    coop_keyboard::PushDetector push{};
    coop_keyboard::Squeeze squeeze{};
    coop_keyboard::Cover cover{};
    Vec3 coverPos{};
    coop_keyboard::SprintBoost sprintBoost{};
    coop_actions::SteadyPace steady{};
    float moveRate = 1.0f;
    coop_tackle::Tackle tackle{};
    Ref tackled{};
    coop_actions::Snacks snacks{};
    coop_tactics::Heal heal{};
    coop_actions::Sit sit{};
    coop_actions::Workout workout{};
    coop_actions::Rejoin rejoin{};
    bool lightsOff = false;
    std::uint64_t flippedMs = 0;
    coop_actions::FarAway away{};
    Ref farCar{};
    coop_keyboard::ManualTarget manualTarget{};
    std::uint64_t nextMouseScanMs = 0;
    std::array<std::uint32_t, 10> slotWeapon{}; // Last weapon used from each number key.
    std::uint32_t previousWeapon = 0; // Zero is unarmed.
    struct Equip { // A weapon change that is checked against what the character really holds.
        bool active = false;
        std::uint32_t target = 0, loadout = 0;
        coop_keyboard::WeaponSlot slot = coop_keyboard::WeaponSlot::None;
        std::uint64_t startedMs = 0, nextMs = 0;
        int tries = 0;
        bool shown = false; // Asked for without forcing it into his hand, so that the game shows him drawing it.
    } equip{};
    coop_keyboard::Footwork feet{};
    struct Swim { // In deep water.
        bool on = false;
        std::uint64_t lookMs = 0, wrongSinceMs = 0, forcedMs = 0, moveUntilMs = 0;
        float way = 0.0f; // Down or up.
        int tries = 0;
    } swim{};
    coop_gun_pose::Level level{}; // How much higher he has to aim for his gun to point there.
    std::uint64_t levelMs = 0;
    bool levelSaid = false;
    coop_gun_pose::Look look{};
    coop_gun_pose::Hips hips{};
    int poseHealth = 0;
    bool hipShot = false; // His last shot was from the hip.
    bool triggerHeld = false;
    std::uint64_t clickUntilMs = 0; // A click that came before the gun was ready counts a moment longer.
    std::uint64_t aimedMs = 0;      // Since when he aims, for the crosshair.
    bool fists = false; // Chosen on purpose: aiming and firing must not draw a gun.
    struct Brawl {
        Ref target{};
        std::uint64_t untilMs = 0, swungMs = 0;
        int health = 0;
        bool landed = false;
        std::uint64_t shownMs = 0; // When the game began to show the punch.
    } brawl{};
    struct Fight { // Somebody goes for him with his hands.
        Ref foe{};
        coop_fight::Dodge dodge{};
        bool guards = false, hurt = false;
        std::uint64_t guardMs = 0; // Since when his arms are up.
        std::uint64_t lookMs = 0, hintMs = 0;
        int health = 0, hints = 0;
        coop_fight::Leash leash{};
    } fight{};
    bool wantsPickedUpGun = false; // Draw the next new weapon the team gets.
    coop_keyboard::Crouch crouch{};
    std::uint64_t vehicleEntryMs = 0;
    std::uint64_t entryWatchedMs = 0, entryStillMs = 0;
    Vec3 entrySpot{};
    std::optional<Vec3> aimPoint;     // Set while mouse aim picks a body part.
    coop_keyboard::HitMarker hitMarker{};
    coop_keyboard::HoldKey catchUp{};
    std::string notice;
    std::uint64_t noticeUntilMs = 0;
};

struct ProtagonistCombatState {
    std::uint64_t freeAimUntil = 0;
    bool holdFreeAim(std::uint64_t now) const {
        return wasAiming && now < freeAimUntil;
    }
    Ref aimLock{};
    std::uint64_t lastShotMs = 0;
    bool aimStickHeld = false;
    AimWalkTask footAimTask{};
    bool wasAiming = false;
    bool passengerAim = false;
    std::uint32_t lastFirearm = 0;
    bool prevSwitchLeft = false;
    bool prevSwitchRight = false;
    bool usingKeyboard = false;
    bool targetingModeSet = false;
    bool aimAtHead = false, prevHeadToggle = false;
    std::optional<Vec3> aimPoint; // Set while the head is the target.
    // Look aim: the camera points the gun, and the right stick only turns the camera.
    std::optional<coop_input::Cursor> lookCursor;
    std::uint64_t nextLookScanMs = 0;
    coop_marks::TapOrHold markButton{};
    coop_aim::Magnet magnet{};
    coop_aim::Glide glide{};
    bool aimHeld = false;
    coop_keyboard::HitMarker hitMarker{};
};

std::atomic<bool> g_reqSpawn{false};
std::atomic<bool> g_reqBring{false};
std::atomic<bool> g_reqDelete{false};
std::atomic<bool> g_reqToggleCam{false};
std::atomic<bool> g_reqToggleMenu{false};
std::atomic<bool> g_reqP1Prompts{false};
std::atomic<bool> g_reqTogether{false};
std::atomic<bool> g_menuAvailable{false};
std::atomic<bool> g_menuOpen{false};
std::atomic<bool> g_appearancePromptOpen{false};
std::atomic<bool> g_appKeyConfirm{false};
std::atomic<bool> g_appKeyCancel{false};
std::atomic<bool> g_appKeyPrev{false};
std::atomic<bool> g_appKeyNext{false};

void clear_appearance_key_events() {
    g_appKeyConfirm.store(false);
    g_appKeyCancel.store(false);
    g_appKeyPrev.store(false);
    g_appKeyNext.store(false);
}

void publish_menu_open(bool open) {
    if (g_menuOpen.exchange(open) != open)
        SetEnvironmentVariableA("LARP_COOP_MENU_OPEN", open ? "1" : "0");
}

bool take_host_request(const char* name) {
    char value[2]{};
    return GetEnvironmentVariableA(name, value, sizeof(value)) == 1 && value[0] == '1' &&
           SetEnvironmentVariableA(name, "0") != 0;
}
shvi::ui::InputQueue g_menuInput(shvi::ui::KeyMap{{}});
std::atomic<bool> g_reqCycleDemo{false};
std::atomic<bool> g_reqCycleDev1{false};
std::atomic<bool> g_reqCycleDev2{false};
std::atomic<bool> g_reqCycleDev3{false};
std::atomic<bool> g_reqStealSkin1{false};
std::atomic<bool> g_reqStealSkin2{false};
std::atomic<bool> g_reqStealSkin3{false};
bool g_keyboardRegistered = false;

constexpr std::uint32_t kVkF8 = 0x77u, kVkF3 = 0x72u, kVkF11 = 0x7Au;

struct CoopHotkey {
    std::uint32_t key;
    std::atomic<bool>& request;
    bool requireCtrl = true;
    std::atomic<bool> armed{false};
    bool held = false;
};
CoopHotkey g_hotkeys[]{
    {'0', g_reqCycleDemo, true},
    {'1', g_reqSpawn, true},
    {'2', g_reqBring, true},
    {'3', g_reqDelete, true},
    {'6', g_reqToggleCam, true},
    {kVkF8, g_reqToggleMenu, false},
    {kVkF3, g_reqP1Prompts, false},
    {kVkF11, g_reqTogether, false},
    {'7', g_reqCycleDev1, true},
    {'8', g_reqCycleDev2, true},
    {'9', g_reqCycleDev3, true},
    {'Q', g_reqStealSkin1, true},
    {'E', g_reqStealSkin2, true},
    {'R', g_reqStealSkin3, true},
};

std::string g_statusPath;
bool g_overlayDisabled = false;
bool g_demoEnabled = false;
std::size_t g_demoTarget = 0; // Protagonist (0) or the selected clone.

template <typename Clones>
auto find_active_clone(Clones& clones, std::size_t slotId) {
    return std::find_if(clones.begin(), clones.end(), [slotId](const auto& clone) {
        return clone.slotId == slotId;
    });
}

struct ClonePreferences {
    InputDevice device = InputDevice::None;
    bool autoAssignDevice = true;
};

// Stable file values: -1 automatic, 0 unassigned, 1 keyboard, 2-5 controller.
int input_preference_value(InputDevice device, bool automatic) {
    if (automatic) return -1;
    if (device == InputDevice::Keyboard) return 1;
    const auto slot = std::find(kControllerSlots.begin(), kControllerSlots.end(), device);
    return slot == kControllerSlots.end() ? 0 : 2 + static_cast<int>(slot - kControllerSlots.begin());
}

InputDevice input_preference_device(int value) {
    if (value == 1) return InputDevice::Keyboard;
    return value >= 2 && value <= 5 ? kControllerSlots[value - 2] : InputDevice::None;
}

void read_input_preferences(InputDevice& protagonist, std::array<ClonePreferences, kMaxClones>& clones) {
    std::ifstream file(coop_input::PreferencesPath());
    std::string version;
    int main = -1;
    std::array<int, kMaxClones> devices{};
    if (!(file >> version >> main) || version != "coop-input-v1") return;
    for (int& device : devices) {
        if (!(file >> device) || device < -1 || device > 5) return;
    }
    protagonist = input_preference_device(main);
    bool used[static_cast<int>(InputDevice::Count)]{};
    used[static_cast<int>(protagonist)] = protagonist != InputDevice::None;
    for (std::size_t slot = 0; slot < clones.size(); ++slot) {
        const auto device = input_preference_device(devices[slot]);
        const auto id = static_cast<int>(device);
        if (device != InputDevice::None && used[id]) continue;
        clones[slot] = {device, devices[slot] == -1};
        used[id] = device != InputDevice::None;
    }
}

bool save_input_preferences(InputDevice protagonist, const std::array<ClonePreferences, kMaxClones>& clones) {
    auto encode = [](InputDevice device, bool automatic) {
        return std::to_string(input_preference_value(device, automatic)) + "\n";
    };
    std::string contents = "coop-input-v1\n" + encode(protagonist, protagonist == InputDevice::None);
    for (const auto& clone : clones) contents += encode(clone.device, clone.autoAssignDevice);
    return coop_input::SavePreferences(coop_input::PreferencesPath(), contents);
}

bool set_clone_preference(std::array<ClonePreferences, kMaxClones>& preferences, std::size_t slot,
                          ClonePreferences preference, InputDevice protagonist, bool persist) {
    preferences[slot] = preference;
    return !persist || save_input_preferences(protagonist, preferences);
}

std::size_t next_demo_target(std::size_t current, const std::vector<CloneSlot>& clones) {
    for (std::size_t slot = current; slot < kMaxClones; ++slot) {
        if (find_active_clone(clones, slot) != clones.end()) return slot + 1;
    }
    return 0;
}

InputDevice demo_device(std::size_t slotId, std::size_t target, InputDevice primaryPad,
                        const std::vector<CloneSlot>& clones) {
    if (slotId + 1 == target) return primaryPad;
    for (std::size_t slot = 0; slot < kMaxClones; ++slot) {
        if (slot + 1 != target && find_active_clone(clones, slot) != clones.end()) {
            return slot == slotId ? InputDevice::Keyboard : InputDevice::None;
        }
    }
    return InputDevice::None;
}

InputDevice clone_gameplay_device(const CloneSlot& clone, std::size_t testingTarget, InputDevice primary) {
    return testingTarget == clone.slotId + 1 ? primary : clone.device;
}

bool set_demo_target(std::size_t target) {
    if (target == g_demoTarget) return true;
    if (!SetEnvironmentVariableA("LARP_COOP_DEMO_REDIRECT", target ? "1" : "0")) {
        shvi::api()->log("story_probe: demo controller handoff failed");
        return false;
    }
    g_demoTarget = target;
    return true;
}

std::filesystem::path coop_ini_path() {
    const auto* dir = _wgetenv(L"VICTORY_SCRIPTHOOK_DIR");
    return std::filesystem::path(dir && *dir ? dir : L".") / "shvi" / "coop.ini";
}

// Locate the last assignment so saving can leave other keys and inline comments intact.
std::string_view coop_ini_value(std::string_view ini, std::string_view key) {
    if (ini.substr(0, 3) == "\xEF\xBB\xBF") ini.remove_prefix(3);
    constexpr std::string_view whitespace = " \t\r";
    const auto trim = [whitespace](std::string_view value) {
        const auto start = value.find_first_not_of(whitespace);
        if (start == std::string_view::npos) return value.substr(value.size());
        return value.substr(start, value.find_last_not_of(whitespace) - start + 1);
    };
    std::string_view value;
    while (!ini.empty()) {
        const auto end = ini.find('\n');
        auto line = ini.substr(0, end);
        line = line.substr(0, line.find_first_of("#;"));
        const auto equals = line.find('=');
        if (equals != std::string_view::npos && trim(line.substr(0, equals)) == key) {
            value = trim(line.substr(equals + 1));
        }
        if (end == std::string_view::npos) break;
        ini.remove_prefix(end + 1);
    }
    return value;
}

// Marks a feature on disk while it is new to this session. A mark still there at the next
// start means the game went down with it, so the caller can leave that feature off.
class TrialMark {
public:
    static constexpr std::uint64_t kSurvivedMs = 8000;

    explicit TrialMark(std::filesystem::path path) : path_(std::move(path)) {}
    ~TrialMark() { clear(); }
    TrialMark(const TrialMark&) = delete;
    TrialMark& operator=(const TrialMark&) = delete;

    // The feature that was starting when the game last went down, if any.
    std::string take_last() {
        std::string name;
        {
            std::ifstream file(path_);
            std::getline(file, name);
        }
        wipe();
        return name;
    }

    void begin(const char* name, std::uint64_t now) {
        std::ofstream file(path_, std::ios::trunc);
        file << name << '\n';
        file.flush();
        untilMs_ = now + kSurvivedMs;
    }

    void update(std::uint64_t now) {
        if (untilMs_ && now >= untilMs_) clear();
    }

    bool active() const { return untilMs_ != 0; }

    void clear() {
        if (!std::exchange(untilMs_, 0)) return;
        wipe();
    }

private:
    // Taking the file away failed without a word on one PC, and the last new thing of every session got the blame for
    // a crash that never was. An empty file blames nobody.
    void wipe() {
        std::error_code error;
        std::filesystem::remove(path_, error);
        if (!std::filesystem::exists(path_, error)) return;
        std::ofstream(path_, std::ios::trunc).flush();
        const auto left = std::filesystem::file_size(path_, error);
        if (!std::exchange(said_, true)) shvi::api()->log(left ? "story_probe: the crash mark could not be taken away" : "story_probe: the crash mark was emptied, since it could not be taken away");
    }
    std::filesystem::path path_;
    std::uint64_t untilMs_ = 0;
    bool said_ = false;
};

// One log line ahead of the first use of an engine call, so a crash log names the last thing tried.
void log_first_use(const char* what) {
    static std::vector<std::string_view> seen;
    if (std::find(seen.begin(), seen.end(), std::string_view(what)) != seen.end()) return;
    seen.emplace_back(what);
    char line[96];
    std::snprintf(line, sizeof(line), "story_probe: first use of %s", what);
    shvi::api()->log(line);
}

coop_health::Mode load_health_bars(const std::filesystem::path& path) {
    std::ifstream file(path);
    const std::string ini((std::istreambuf_iterator<char>(file)), {});
    return coop_health::parse(coop_ini_value(ini, "health_bars"));
}

std::string load_coop_setting(const std::filesystem::path& path, std::string_view key) {
    std::ifstream file(path);
    const std::string ini((std::istreambuf_iterator<char>(file)), {});
    return std::string(coop_ini_value(ini, key));
}

bool coop_setting_is(const std::filesystem::path& path, std::string_view key, std::string_view value) {
    return load_coop_setting(path, key) == value;
}

bool save_coop_setting(const std::filesystem::path& path, std::string_view key, std::string_view setting) {
    std::ifstream file(path);
    std::error_code error;
    if (!file && (std::filesystem::exists(path, error) || error)) return false;
    std::string ini((std::istreambuf_iterator<char>(file)), {});
    if (file.bad()) return false;
    file.close();

    const auto value = coop_ini_value(ini, key);
    if (value.data()) {
        ini.replace(value.data() - ini.data(), value.size(), setting);
    } else {
        if (!ini.empty() && ini.back() != '\n') ini += '\n';
        ini += key;
        ini += " = ";
        ini += setting;
        ini += '\n';
    }
    return coop_input::SavePreferences(path, ini);
}

void init_paths() {
    const char* dir = std::getenv("VICTORY_SCRIPTHOOK_DIR");
    std::string base = (dir && dir[0]) ? (std::string(dir) + "\\shvi\\") : std::string("shvi\\");
    g_statusPath = base + "probe_status.txt";
    if (auto* marker = std::fopen((base + "overlay.off").c_str(), "rb")) {
        g_overlayDisabled = true;
        std::fclose(marker);
    }

}

void set_status(const char* text) {
    if (g_statusPath.empty()) return;
    std::FILE* f = std::fopen(g_statusPath.c_str(), "wb");
    if (!f) return;
    std::fputs(text, f);
    std::fclose(f);
}

std::uint64_t now_ms() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

bool valid(Ref ref) { return ref.lo || ref.hi; }
bool same(Ref a, Ref b) { return a.lo == b.lo && a.hi == b.hi; }
bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// The objects between `from` and `to` metres of a place, the nearest first. Every reference the game hands out takes
// a slot in a table its own scripts need, so only as many as asked for, and never the whole world: 2048 at once filled
// it and took the game down twice. Until the places are known it is the first few of the game's list, in no order.
int objects_near(Vec3 at, float from, float to, Ref* out, int most) {
    static_assert(sizeof(Ref) == 16);
    static std::uint64_t askedMs = 0;
    static int tries = 0;
    static bool learned = false;
    if (!finite(at) || most <= 0) return 0;
    const auto now = now_ms();
    if (!learned && tries < 6 && now - askedMs > 4000 && coop_split::GameImage()) {
        askedMs = now, ++tries;
        std::array<Ref, 48> some{};
        const int n = std::clamp(shvi::world_get_all(SHVI_ENTITY_OBJECT, some.data(), static_cast<int>(some.size())), 0, static_cast<int>(some.size()));
        std::vector<coop_split::SeenObject> seen;
        for (int i = 0; i < n; ++i) {
            const Ref o = some[static_cast<std::size_t>(i)];
            if (!valid(o) || !A::DOES_ENTITY_EXIST(o)) continue;
            const Vec3 there = A::GET_ENTITY_COORDS(o, true);
            if (const void* object = finite(there) ? shvi::entity_ptr(o) : nullptr) seen.push_back({object, {o.lo, o.hi}, {there.x, there.y, there.z}});
        }
        learned = coop_split::LearnObjects(seen, shvi::api()->log);
    }
    if (learned) {
        std::array<std::uint64_t, 512> refs{};
        const int n = coop_split::ObjectsNear({at.x, at.y, at.z}, from, to, refs.data(), std::min(most, 256));
        for (int i = 0; i < n; ++i) out[i] = {refs[static_cast<std::size_t>(2 * i)], refs[static_cast<std::size_t>(2 * i + 1)]};
        if (n >= 0) return n;
    }
    most = std::min(most, 128);
    return std::clamp(shvi::world_get_all(SHVI_ENTITY_OBJECT, out, most), 0, most);
}

bool key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float dist_sq(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

float wrap_rad(float r) {
    r = std::fmod(r, kTwoPi);
    if (r < 0.0f) r += kTwoPi;
    return r;
}

float angle_diff_rad(float a, float b) {
    float d = std::fmod(a - b + kPi * 3.0f, kTwoPi) - kPi;
    return std::fabs(d);
}

Vec3 lerp_vec3(Vec3 a, Vec3 b, float t) {
    return Vec3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

void log_pos(const char* label, Vec3 v) {
    char line[160];
    std::snprintf(line, sizeof(line), "story_probe: %s %.3f %.3f %.3f", label, v.x, v.y, v.z);
    shvi::api()->log(line);
}

bool accepts_hotkey(std::uint32_t key) {
    return key == '6' || key == kVkF8 || !g_menuAvailable.load();
}

void on_key(std::uint32_t vk, int isDown, void*) {
    if (g_menuOpen.load()) {
        shvi::ui::InputQueue::OnKey(vk, isDown, &g_menuInput);
    } else if (isDown && g_appearancePromptOpen.load()) {
        if (vk == shvi::ui::vk::Return) g_appKeyConfirm.store(true);
        else if (vk == shvi::ui::vk::Back) g_appKeyCancel.store(true);
        else if (vk == shvi::ui::vk::Left) g_appKeyPrev.store(true);
        else if (vk == shvi::ui::vk::Right) g_appKeyNext.store(true);
    }
    for (auto& hotkey : g_hotkeys) {
        if (vk != hotkey.key || !accepts_hotkey(vk)) continue;
        if (isDown) hotkey.armed.store(!hotkey.requireCtrl || key_down(kVkCtrl));
        else if (hotkey.armed.exchange(false)) hotkey.request.store(true);
        break;
    }
}

void poll_hotkeys() {
    const bool ctrl = key_down(kVkCtrl);
    for (auto& hotkey : g_hotkeys) {
        if (!accepts_hotkey(hotkey.key)) continue;
        const bool held = (!hotkey.requireCtrl || ctrl) && key_down(static_cast<int>(hotkey.key));
        if (held && !hotkey.held) hotkey.request.store(true);
        hotkey.held = held;
    }
}

struct KeyEdge {
    int vk;
    bool wasDown = false;
    bool pressed() {
        bool down = key_down(vk);
        bool edge = down && !wasDown;
        wasDown = down;
        return edge;
    }
};

Vec3 spot_in_front(Ref player, bool hasForward, float dist) {
    Vec3 pos = A::GET_ENTITY_COORDS(player, true);
    if (!finite(pos)) return pos;
    if (hasForward) {
        Vec3 fwd = A::GET_ENTITY_FORWARD_VECTOR(player);
        float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
        if (finite(fwd) && len > 0.001f) {
            pos.x += (fwd.x / len) * dist;
            pos.y += (fwd.y / len) * dist;
            return pos;
        }
    }
    pos.x += dist;
    return pos;
}

bool build_cam_basis_3d(Vec3 camPos, Vec3 lookTarget, Vec3& outFwd, Vec3& outRight, Vec3& outUp);

// In split screen the engine's own projection belongs to whichever player's frame came last.
// While set, positions are projected through this view instead.
std::optional<coop_split::View> g_frameView;

bool screen_coord(Vec3 at, std::uint64_t x, std::uint64_t y) {
    if (!g_frameView) return A::GET_SCREEN_COORD_FROM_WORLD_COORD(at, x, y);
    return g_frameView->project({at.x, at.y, at.z}, *reinterpret_cast<float*>(x), *reinterpret_cast<float*>(y));
}

constexpr auto kPublishCoopView = shvi::sdk::EngineHash("VI_COOP_SCENE_CAMERA");
constexpr auto kPublishMovingCoopView = shvi::sdk::EngineHash("VI_COOP_SCENE_CAMERA_MOVING");
constexpr auto kGetEntityVelocity = shvi::sdk::EngineHash("GET_ENTITY_VELOCITY");
constexpr auto kGetEntitySpeedVector = shvi::sdk::EngineHash("GET_ENTITY_SPEED_VECTOR");
constexpr auto kPhoneState = shvi::sdk::EngineHash("VI_COOP_PHONE_STATE");
constexpr auto kPhoneOverlayMode = shvi::sdk::EngineHash("VI_COOP_PHONE_OVERLAY_MODE");

void release_coop_view() {
    shvi::invoke<std::int32_t>(kPublishCoopView, static_cast<const CoopCameraView*>(nullptr),
                              static_cast<CoopCameraView*>(nullptr));
}

std::optional<Vec3> horizontal_vehicle_forward(Vec3 forward) {
    const float length = std::hypot(forward.x, forward.y);
    if (!std::isfinite(length) || length < 0.001f) return std::nullopt;
    return Vec3{forward.x / length, forward.y / length, 0.0f};
}

struct VehicleChasePose {
    float back, right, height, relativeYaw, lookAhead, lookAheadHeight, roll, fov;
    float orbitYaw = 0.0f, orbitPitch = 0.0f, rearYaw = 0.0f;

    void update_orbit(float x, float y, float dt, bool moving, bool lookBehind) {
        dt = clampf(dt, 0.0f, 0.1f);
        if (std::hypot(x, y) > 0.01f) {
            orbitYaw = std::remainder(orbitYaw - x * 2.4f * dt, kTwoPi);
            orbitPitch = clampf(orbitPitch - y * 1.55f * dt, -0.28f, 0.60f);
        } else if (moving && !lookBehind) {
            const float decay = std::exp(-0.85f * dt);
            orbitYaw *= decay;
            orbitPitch *= decay;
        }
        rearYaw += ((lookBehind ? kPi : 0.0f) - rearYaw) * (1.0f - std::exp(-12.0f * dt));
    }

    static std::optional<VehicleChasePose> capture(Vec3 vehicle, Vec3 forward, Vec3 camera, Vec3 rotation, float fov) {
        const auto axis = horizontal_vehicle_forward(forward);
        if (!axis || !finite(vehicle) || !finite(camera) || !finite(rotation) || !(fov >= 30.0f && fov <= 90.0f))
            return std::nullopt;
        const float dx = camera.x - vehicle.x, dy = camera.y - vehicle.y;
        const float ahead = std::hypot(dx, dy);
        // The native camera can start closing in before the phone state changes.
        if (ahead < 3.5f) return std::nullopt;
        return VehicleChasePose{-(dx * axis->x + dy * axis->y), dx * axis->y - dy * axis->x,
            camera.z - vehicle.z, wrap_rad(rotation.z - std::atan2(-axis->x, axis->y)), ahead,
            ahead * std::tan(rotation.x), rotation.y, fov};
    }

    std::optional<CoopCameraView> track(Vec3 vehicle, Vec3 forward) const {
        const auto axis = horizontal_vehicle_forward(forward);
        if (!axis || !finite(vehicle)) return std::nullopt;
        const float yawOffset = orbitYaw + rearYaw;
        const float heading = std::atan2(-axis->x, axis->y) + yawOffset;
        const float distance = std::hypot(back, right);
        const float elevation = std::atan2(height, distance);
        const float radius = std::hypot(distance, height);
        const float scale = radius * std::cos(elevation + orbitPitch) / distance;
        const Vec3 camera{vehicle.x + scale * (back * std::sin(heading) + right * std::cos(heading)),
                          vehicle.y + scale * (-back * std::cos(heading) + right * std::sin(heading)),
                          vehicle.z + radius * std::sin(elevation + orbitPitch)};
        const float yaw = heading + relativeYaw;
        const float pitch = std::atan2(lookAheadHeight, lookAhead) - orbitPitch;
        const Vec3 fwd{-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
        const Vec3 levelRight{std::cos(yaw), std::sin(yaw), 0.0f};
        const Vec3 levelUp{levelRight.y * fwd.z, -levelRight.x * fwd.z, std::cos(pitch)};
        const float cr = std::cos(roll), sr = std::sin(roll);
        return CoopCameraView{{{levelRight.x * cr - levelUp.x * sr, levelRight.y * cr - levelUp.y * sr, -levelUp.z * sr, 0.0f},
                               {fwd.x, fwd.y, fwd.z, 0.0f},
                               {levelUp.x * cr + levelRight.x * sr, levelUp.y * cr + levelRight.y * sr, levelUp.z * cr, 0.0f},
                               {camera.x, camera.y, camera.z, 1.0f}}, fov};
    }
};

// Shared camera for the story player and the clone.
struct CoopCamera {
    bool supported = false;
    bool selected = false;
    bool soloSelected = false;
    bool active = false;
    bool hasPose = false;
    bool pausedForVehicle = false;
    bool pausedForPhone = false;
    std::uint64_t nextAttemptMs = 0;
    float yawRad = 0.0f;
    float fov = 56.0f;
    float currentRadius = 6.3f;
    float currentPitch = 0.40f;
    float userPitchOffset = 0.0f;
    Vec3 camPos{0, 0, 0};
    Vec3 lookAt{0, 0, 0};
    Vec3 groupCenter{0, 0, 0};
    float groupSpread = 0.0f;
    float timeWithoutViewport = 0.0f;
    bool renderConfirmed = false;
    CoopCameraView renderedView{};


    void enable(const std::vector<Vec3>& positions, Vec3 gameplayCamPos, float gameplayFov,
                bool hasGameplayRot, Vec3 gameplayRotRad) {
        update_group(positions);
        if (hasGameplayRot && finite(gameplayRotRad)) {
            yawRad = wrap_rad(gameplayRotRad.z);
            userPitchOffset = clampf(-gameplayRotRad.x - 0.20f, -0.30f, 0.55f);
        } else {
            float dx = groupCenter.x - gameplayCamPos.x;
            float dy = groupCenter.y - gameplayCamPos.y;
            yawRad = dx * dx + dy * dy > 0.01f ? wrap_rad(std::atan2(-dx, dy)) : 0.0f;
            userPitchOffset = 0.0f;
        }
        lookAt = Vec3{groupCenter.x, groupCenter.y, groupCenter.z + 0.65f};
        float dx0 = lookAt.x - gameplayCamPos.x;
        float dy0 = lookAt.y - gameplayCamPos.y;
        float horiz0 = clampf(std::hypot(dx0, dy0), 4.5f, 34.0f);
        float vert0 = clampf(gameplayCamPos.z - lookAt.z, 1.5f, 19.5f);
        currentRadius = std::hypot(horiz0, vert0);
        currentPitch = clampf(std::atan2(vert0, horiz0), 0.10f, 1.15f);
        float fx = -std::sin(yawRad);
        float fy =  std::cos(yawRad);
        float horiz = currentRadius * std::cos(currentPitch);
        float vert  = currentRadius * std::sin(currentPitch);
        camPos = Vec3{
            lookAt.x - fx * horiz,
            lookAt.y - fy * horiz,
            lookAt.z + vert
        };
        fov = std::isfinite(gameplayFov) ? clampf(gameplayFov, 40.0f, 85.0f) : 56.0f;
        hasPose = true;
        resume();
    }

    void resume() {
        timeWithoutViewport = 0.0f;
        active = true;
        renderConfirmed = false;
    }

    void disable() {
        release_coop_view();
        active = false;
        renderConfirmed = false;
        shvi::api()->log("story_probe: coop camera released to gameplay");
    }

    void set_selected(bool enabled) {
        selected = enabled;
        nextAttemptMs = 0;
        if (!enabled) {
            hasPose = false;
            pausedForVehicle = false;
            pausedForPhone = false;
            if (active) disable();
        }
    }

    void update_clone_session(bool hadClones, bool hasClones) {
        if (hadClones == hasClones) return;
        if (hasClones) soloSelected = selected;
        set_selected(supported && (hasClones || soloSelected));
    }

    void update_group(const std::vector<Vec3>& positions) {
        if (positions.empty()) return;
        float minX = positions[0].x, maxX = positions[0].x;
        float minY = positions[0].y, maxY = positions[0].y;
        float minZ = positions[0].z, maxZ = positions[0].z;
        for (std::size_t i = 1; i < positions.size(); ++i) {
            minX = std::min(minX, positions[i].x);
            maxX = std::max(maxX, positions[i].x);
            minY = std::min(minY, positions[i].y);
            maxY = std::max(maxY, positions[i].y);
            minZ = std::min(minZ, positions[i].z);
            maxZ = std::max(maxZ, positions[i].z);
        }
        groupCenter = Vec3{(minX + maxX) * 0.5f, (minY + maxY) * 0.5f, (minZ + maxZ) * 0.5f};
        float maxD2 = 0.0f;
        for (const Vec3& p : positions) {
            maxD2 = std::max(maxD2, dist_sq(groupCenter, p));
        }
        groupSpread = std::sqrt(maxD2);
    }

    void update(const std::vector<Vec3>& positions, float dt,
                bool hasGameplayRot, Vec3 gameplayRotRad, bool lookingBehind) {
        update_group(positions);
        if (hasGameplayRot && finite(gameplayRotRad) && !lookingBehind) {
            yawRad = wrap_rad(gameplayRotRad.z);
            userPitchOffset = clampf(-gameplayRotRad.x - 0.20f, -0.30f, 0.55f);
        }

        // San Andreas Co-Op style zoom & elevation curve, orbited by the protagonist's camera
        float effSpread = clampf(groupSpread, 0.0f, 24.0f);
        float baseDist   = clampf(5.8f + effSpread * 1.45f, 5.8f, 34.0f);
        float baseHeight = clampf(2.5f + effSpread * 0.72f, 2.5f, 19.5f);
        float targetFov  = clampf(55.0f + effSpread * 0.45f, 55.0f, 68.0f);

        float targetRadius = std::hypot(baseDist, baseHeight);
        float basePitch    = std::atan2(baseHeight, baseDist);
        float targetPitch  = clampf(basePitch + userPitchOffset, 0.10f, 1.15f);

        Vec3 desiredLook{groupCenter.x, groupCenter.y, groupCenter.z + 0.65f};

        if (dist_sq(lookAt, desiredLook) > 35.0f * 35.0f) {
            lookAt = desiredLook;
            currentRadius = targetRadius;
            currentPitch = targetPitch;
            fov = targetFov;
        } else {
            float lookAlpha  = 1.0f - std::exp(-11.0f * dt);
            float zoomAlpha  = 1.0f - std::exp(-4.5f * dt);
            float pitchAlpha = 1.0f - std::exp(-12.0f * dt);
            lookAt = lerp_vec3(lookAt, desiredLook, lookAlpha);
            currentRadius = currentRadius + (targetRadius - currentRadius) * zoomAlpha;
            currentPitch  = currentPitch  + (targetPitch  - currentPitch)  * pitchAlpha;
            fov = fov + (targetFov - fov) * zoomAlpha;
        }

        float fx = -std::sin(yawRad);
        float fy =  std::cos(yawRad);
        float horiz = currentRadius * std::cos(currentPitch);
        float vert  = currentRadius * std::sin(currentPitch);
        camPos = Vec3{
            lookAt.x - fx * horiz,
            lookAt.y - fy * horiz,
            lookAt.z + vert
        };

        publish_view(dt);
    }

    void publish_view(float dt) {
        Vec3 forward, right, up;
        if (build_cam_basis_3d(camPos, lookAt, forward, right, up)) {
            const CoopCameraView view{{{right.x, right.y, right.z, 0.0f},
                                       {forward.x, forward.y, forward.z, 0.0f},
                                       {up.x, up.y, up.z, 0.0f},
                                       {camPos.x, camPos.y, camPos.z, 1.0f}}, fov};
            if (shvi::invoke<std::int32_t>(kPublishCoopView, &view, &renderedView) == kCoopViewApplied) {
                if (!renderConfirmed) shvi::api()->log("story_probe: coop gameplay viewport updated");
                renderConfirmed = true;
                timeWithoutViewport = 0.0f;
                return;
            }
        }
        // dt is capped by the script loop; a suspended or stalled frame
        // does not spend the camera's retry window.
        timeWithoutViewport += dt;
        if (timeWithoutViewport >= 1.5f) {
            shvi::api()->log("story_probe: no gameplay viewport accepted the coop view");
            disable();
            set_status("CAM COOP: esperando que vuelva la vista compartida");
        }
    }

    void get_movement_basis(float& fx, float& fy, float& rx, float& ry) const {
        const auto& forward = renderedView.pose[1];
        const float length = std::hypot(forward[0], forward[1]);
        if (length > 0.001f && std::isfinite(length)) {
            fx = forward[0] / length;
            fy = forward[1] / length;
        } else {
            fx = -std::sin(yawRad);
            fy =  std::cos(yawRad);
        }
        rx = fy;
        ry = -fx;
    }
};

// Build exact 3D camera basis from (lookTarget - camPos)
bool build_cam_basis_3d(Vec3 camPos, Vec3 lookTarget, Vec3& outFwd, Vec3& outRight, Vec3& outUp) {
    Vec3 look{lookTarget.x - camPos.x, lookTarget.y - camPos.y, lookTarget.z - camPos.z};
    float len3 = std::sqrt(look.x * look.x + look.y * look.y + look.z * look.z);
    if (len3 < 0.1f) return false;
    outFwd = Vec3{look.x / len3, look.y / len3, look.z / len3};

    float rlen = std::sqrt(outFwd.x * outFwd.x + outFwd.y * outFwd.y);
    if (rlen < 0.001f) return false;
    outRight = Vec3{outFwd.y / rlen, -outFwd.x / rlen, 0.0f};

    outUp = Vec3{
        outRight.y * outFwd.z - outRight.z * outFwd.y,
        outRight.z * outFwd.x - outRight.x * outFwd.z,
        outRight.x * outFwd.y - outRight.y * outFwd.x
    };
    return true;
}

bool get_cam_rot_basis_2d(Vec3 rotRad, float& fx, float& fy, float& rx, float& ry) {
    if (!finite(rotRad)) return false;
    float yaw = rotRad.z;
    fx = -std::sin(yaw);
    fy =  std::cos(yaw);
    rx =  fy;
    ry = -fx;
    return true;
}

void get_screen_2d_basis_from_view(Vec3 camPos, Vec3 lookTarget, Ref player, bool hasForward,
                                   float& fx, float& fy, float& rx, float& ry) {
    if (finite(camPos) && finite(lookTarget)) {
        float dx = lookTarget.x - camPos.x;
        float dy = lookTarget.y - camPos.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len > 0.05f) {
            fx = dx / len;
            fy = dy / len;
            rx = fy;
            ry = -fx;
            return;
        }
    }
    if (hasForward) {
        Vec3 fwd = A::GET_ENTITY_FORWARD_VECTOR(player);
        float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
        if (finite(fwd) && len > 0.001f) {
            fx = fwd.x / len;
            fy = fwd.y / len;
            rx = fy;
            ry = -fx;
            return;
        }
    }
    fx = 0.0f; fy = 1.0f; rx = 1.0f; ry = 0.0f;
}

bool is_owned_clone(Ref actor, Ref player) {
    return valid(actor) && !same(actor, player) && !same(actor, A::PLAYER_PED_ID()) && A::DOES_ENTITY_EXIST(actor);
}

// Only the serialized script loop touches this queue. World enumeration can
// still return a detached actor, including after a timeout.
enum class Cleanup { Remove, Replace, Reset };
struct Removal {
    explicit Removal(const CloneSlot& c, Cleanup kind, std::uint64_t now)
        : actor(c.actor), persChar(c.persChar), slotId(c.slotId), usesNpcAppearance(c.usesNpcAppearance),
          npcRelationship(c.npcRelationship), npcDefaultRelationship(c.npcDefaultRelationship),
          npcBlockedEvents(c.npcBlockedEvents), wasMoving(c.wasMoving), wasInVeh(c.wasInVeh),
          wasAiming(c.wasAiming), action(kind) { start(now); }

    Ref actor, persChar;
    std::size_t slotId;
    bool usesNpcAppearance;
    std::uint32_t npcRelationship, npcDefaultRelationship;
    bool npcBlockedEvents, wasMoving, wasInVeh, wasAiming;
    std::uint64_t removalDeadlineMs = 0, nextRemovalAttemptMs = 0;
    bool removalFailed = false;
    Cleanup action = Cleanup::Remove;
    std::uint64_t started = 0;
    unsigned attempts = 0, contextMisses = 0, ownerMisses = 0, faults = 0;
    bool prepared = false, claimTried = false, returned = false;
    int mission = -1, owner = -1;
    const char* reason = "queued";

    void start(std::uint64_t now) {
        started = nextRemovalAttemptMs = now;
        mission = owner = -1;
        removalDeadlineMs = now + 5000;
        removalFailed = false;
        attempts = contextMisses = ownerMisses = faults = 0;
        reason = "queued";
    }
};
std::vector<Removal> removals;

bool cleaning(std::size_t slot) {
    return find_active_clone(removals, slot) != removals.end();
}

bool detaching(Ref actor) {
    return std::any_of(removals.begin(), removals.end(),
        [actor](const Removal& r) { return same(actor, r.actor); });
}

struct RemovalSupport {
    bool context, mission, owner, claim, despawn, release;
    bool keep, tasks, secondary, relationship, defaultGroup, blocked, ambient;
};

void log_removal(const Removal& r, const char* event, std::uint64_t now) {
    char line[448];
    std::snprintf(line, sizeof(line),
        "story_probe: cleanup %s P%zu actor=%llX:%llX type=%s action=%s elapsed=%llums attempts=%u "
        "contextMisses=%u ownerMisses=%u dispatchErrors=%u mission=%d owner=%d claimTried=%d vehicle=%d moving=%d aiming=%d last=%s",
        event, r.slotId + 2, r.actor.lo, r.actor.hi,
        r.usesNpcAppearance ? "npc" : valid(r.persChar) ? "persistent" : "clone",
        r.action == Cleanup::Replace ? "replace" : r.action == Cleanup::Reset ? "reset" : "remove",
        now - r.started, r.attempts, r.contextMisses, r.ownerMisses, r.faults, r.mission, r.owner, r.claimTried,
        r.wasInVeh, r.wasMoving, r.wasAiming, r.reason);
    shvi::api()->log(line);
}

bool dispatched() {
    return shvi::api()->native_call_succeeded() != 0;
}

// Compare the original two-cell identity even if a pointer-taking native
// clears its argument. A timeout stops writes, never observation.
bool poll_removal(Removal& r, Ref player, const RemovalSupport& cap, std::uint64_t now) {
    const Ref actor = r.actor;
    const auto ok = [&](const char* failure) {
        if (dispatched()) return true;
        ++r.faults;
        r.reason = failure;
        return false;
    };
    const auto gone = [&] {
        const bool exists = A::DOES_ENTITY_EXIST(actor);
        return ok("existence-query-failed") && !exists;
    };
    const auto released = [&] {
        const bool mission = A::IS_ENTITY_A_MISSION_ENTITY(actor);
        return ok("mission-query-failed") && !mission;
    };
    if (now >= r.removalDeadlineMs) r.removalFailed = true;
    if (!valid(actor)) { r.reason = "invalid-ref"; return false; }
    if (gone()) return true;
    if (!dispatched()) return false;
    const Ref current = A::PLAYER_PED_ID();
    if (!ok("player-query-failed") || !valid(current) || same(actor, player) || same(actor, current)) {
        r.reason = "protected-or-unknown-player";
        return false;
    }
    if (r.returned && cap.mission) {
        if (released()) return true;
        if (!dispatched()) return false;
    }
    if (r.removalFailed || now < r.nextRemovalAttemptMs) return false;
    const bool persistent = valid(r.persChar);
    if (persistent && (!cap.despawn || !A::_IS_PERSISTENT_CHARACTER_VALID(r.persChar) ||
                       !same(A::_GET_PERSCHAR_PED_INDEX(r.persChar), actor))) {
        r.reason = "persistent-unavailable-or-mismatch";
        return false;
    }
    if (r.usesNpcAppearance && (!cap.release || !cap.mission)) {
        r.reason = "return-unavailable";
        return false;
    }
    if (!cap.context || !shvi::invoke<std::int32_t>(shvi_engine_hash("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT"))) {
        ++r.contextMisses;
        r.reason = cap.context ? "waiting-context" : "missing-bridge";
        if (cap.context) ok("context-query-failed");
        return false;
    }
    r.mission = cap.mission ? int(A::IS_ENTITY_A_MISSION_ENTITY(actor)) : -1;
    if (cap.mission && !ok("mission-query-failed")) return false;
    r.owner = cap.owner ? int(A::DOES_ENTITY_BELONG_TO_THIS_SCRIPT(actor)) : -1;
    if (cap.owner && !ok("owner-query-failed")) return false;
    // A non-null mission context can belong to an unrelated script.
    // Do not spend a retry window or mutate that script's mission ped.
    if (!persistent && r.mission == 1 && r.owner != 1) {
        ++r.ownerMisses;
        r.reason = "waiting-mission-owner";
        return false;
    }
    r.nextRemovalAttemptMs = now + 250;
    if (!r.prepared) {
        if (cap.keep) A::SET_PED_KEEP_TASK(actor, false);
        if (cap.keep && !ok("prepare-keep-failed")) return false;
        if (cap.tasks) A::CLEAR_PED_TASKS(actor, false, false);
        if (cap.tasks && !ok("prepare-tasks-failed")) return false;
        if (cap.secondary) A::CLEAR_PED_SECONDARY_TASK(actor);
        if (cap.secondary && !ok("prepare-secondary-failed")) return false;
        if (r.usesNpcAppearance) {
            if (cap.relationship) A::SET_PED_RELATIONSHIP_GROUP_HASH(actor, r.npcRelationship);
            if (cap.relationship && !ok("prepare-relationship-failed")) return false;
            if (cap.defaultGroup) A::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(actor, r.npcDefaultRelationship);
            if (cap.defaultGroup && !ok("prepare-defaultGroup-failed")) return false;
            if (cap.blocked) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(actor, r.npcBlockedEvents);
            if (cap.blocked && !ok("prepare-blocked-failed")) return false;
            if (cap.ambient) A::SET_PED_CAN_PLAY_AMBIENT_ANIMS(actor, true);
            if (cap.ambient && !ok("prepare-ambient-failed")) return false;
        }
        r.prepared = true;
    }
    // A missed context arms extra ticks in the core. Only back off
    // after an actual request, never skip a newly eligible tick.
    ++r.attempts;
    r.nextRemovalAttemptMs = now + (r.attempts == 1 ? 250 : r.attempts == 2 ? 500 : 1000);
    Ref copy = actor;
    if (r.usesNpcAppearance) {
        A::SET_ENTITY_AS_NO_LONGER_NEEDED(shvi_p2u(&copy));
        if (!ok("return-dispatch-failed")) return false;
        r.returned = true;
        r.reason = "return-requested";
        return gone() || (dispatched() && released());
    }
    if (persistent) {
        A::_FORCE_DESPAWN_PERSCHAR(r.persChar);
        if (!ok("despawn-dispatch-failed")) return false;
        r.reason = "despawn-requested";
    } else {
        // Never transfer a mission entity from another script. Only claim
        // a known, non-mission clone once after a direct attempt.
        if (r.attempts > 1 && !r.claimTried && cap.claim && r.mission == 0 && r.owner == 0) {
            r.claimTried = true;
            A::SET_ENTITY_AS_MISSION_ENTITY(actor, true, false);
            if (!ok("claim-dispatch-failed")) return false;
        }
        A::DELETE_PED(shvi_p2u(&copy));
        if (!ok("delete-dispatch-failed")) return false;
        r.reason = valid(copy) ? "delete-ref-kept" : "delete-ref-cleared";
    }
    return gone();
}

// A replacement already has a live successor. Only explicit removal frees
// preferences, and resetting queues a spawn after retiring the old identity.
template<class FreeDevice, class Create>
auto advance_cleanup(std::vector<Removal>::iterator it, Ref player, const RemovalSupport& cap,
                     std::uint64_t now, FreeDevice freeDevice, Create create) {
    const bool failed = it->removalFailed;
    const auto attempts = it->attempts;
    if (poll_removal(*it, player, cap, now)) {
        log_removal(*it, "confirmed", now);
        const auto slot = it->slotId;
        const auto action = it->action;
        const auto next = removals.erase(it);
        if (action == Cleanup::Remove) {
            freeDevice(slot);
            shvi::api()->log("story_probe: clone removal confirmed");
        } else if (action == Cleanup::Reset && !create(slot)) {
            shvi::api()->log("story_probe: reset failed to queue default appearance");
        }
        return next;
    }
    if (it->attempts != attempts) log_removal(*it, "attempt", now);
    if (!failed && it->removalFailed) {
        log_removal(*it, "timeout", now);
        set_status("Actor cleanup timed out - retry in player menu");
    }
    return std::next(it);
}

Ref find_nearest_vehicle(Vec3 pos, float maxDist) {
    std::vector<Ref> vehs(256);
    int n = shvi::world_get_all(SHVI_ENTITY_VEHICLE, vehs.data(), static_cast<int>(vehs.size()));
    Ref best{};
    float bestD2 = maxDist * maxDist;
    for (int i = 0; i < n && i < static_cast<int>(vehs.size()); ++i) {
        if (!valid(vehs[i]) || !A::DOES_ENTITY_EXIST(vehs[i])) continue;
        Vec3 vp = A::GET_ENTITY_COORDS(vehs[i], true);
        if (!finite(vp)) continue;
        float d2 = dist_sq(pos, vp);
        if (d2 < bestD2) {
            bestD2 = d2;
            best = vehs[i];
        }
    }
    return best;
}

template <typename CanUse>
Ref find_nearest_skin_source(Vec3 pos, float maxDist, const CanUse& canUse) {
    const auto count = shvi::world_get_all(SHVI_ENTITY_PED, nullptr, 0);
    if (count <= 0) return {};
    std::vector<Ref> peds(static_cast<std::size_t>(count) + 16);
    const int read = shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size()));
    Ref best{};
    float bestD2 = maxDist * maxDist;
    for (int i = 0; i < read && i < static_cast<int>(peds.size()); ++i) {
        const Ref ped = peds[i];
        if (!canUse(ped)) continue;
        const Vec3 position = A::GET_ENTITY_COORDS(ped, true);
        if (!finite(position)) continue;
        const float distance = dist_sq(pos, position);
        if (distance < bestD2) {
            bestD2 = distance;
            best = ped;
        }
    }
    return best;
}

struct PendingSpawn {
    std::unique_ptr<trainer::Trainer> sample;
    std::uint64_t startMs = 0;
    std::uint64_t waitingSinceMs = 0;
    std::size_t slotId = 0;
    int retriesLeft = 3;
    bool slowReported = false;
    std::uint64_t model = 0;         // For somebody who comes back: how he looked,
    std::unique_ptr<CloneSlot> keep; // and what he had.

    coop_menu::SlotState state() const {
        if (sample && sample->SpawnPinLost()) return coop_menu::SlotState::Untracked;
        if (sample && (sample->SpawnUncertain() || slowReported)) return coop_menu::SlotState::Waiting;
        return coop_menu::SlotState::Creating;
    }
    bool queueRetry() {
        if (!endedWithoutActor() || retriesLeft <= 0) return false;
        sample.reset();
        --retriesLeft;
        waitingSinceMs = 0;
        slowReported = false;
        return true;
    }
    bool endedWithoutActor() const {
        return sample && !sample->SpawnUncertain() && !sample->SpawnPending() &&
               !valid(sample->ConfirmedSpawn());
    }
};

auto next_spawn(std::vector<PendingSpawn>& queue) {
    // An uncertain or slow request still owns its slot. Other slots can
    // proceed independently because each accepts only its own task result.
    for (auto& spawn : queue) {
        if (spawn.sample && spawn.state() == coop_menu::SlotState::Creating) return queue.end();
    }
    return std::find_if(queue.begin(), queue.end(), [](const PendingSpawn& spawn) { return !spawn.sample; });
}

Vec3 spot_near_player(Ref player, bool hasForward, int cloneIdx);

// Place each clone in formation in the creation request. Teleporting a newly
// confirmed actor from the script tick can block the game thread on VODKA.
trainer::Trainer::ScriptCall clone_creation(std::size_t slot, trainer::Trainer::ScriptCall call,
                                            std::uint64_t modelOverride = 0,
                                            std::optional<Vec3> fixedPos = std::nullopt) {
    return [slot, call, modelOverride, fixedPos](std::uint32_t program, std::uint32_t offset, const std::uint64_t* args,
                        std::uint32_t count, std::uint64_t* result, std::uint32_t results) -> int {
        // Only the pinned trainer's CreatePed wrapper has this argument layout.
        if (program != 0x48391B87u || offset != 0x18247u)
            return call(program, offset, args, count, result, results);
        std::array<std::uint64_t, 13> request{};
        if (!args || count != request.size() || slot >= kMaxClones) return SHVI_E_INVALID_ARG;
        // Re-read P1 on every refused attempt rather than retaining a stale reference.
        const Ref player = A::PLAYER_PED_ID();
        if (!dispatched() || !valid(player)) return SHVI_E_NOT_READY;
        const Vec3 target = (fixedPos && finite(*fixedPos)) ? *fixedPos : spot_near_player(player, true, static_cast<int>(slot));
        if (!finite(target)) return SHVI_E_NOT_READY;
        std::copy_n(args, count, request.begin());
        if (modelOverride != 0) request[0] = modelOverride;
        request[1] = shvi_f2u(target.x) | (shvi_f2u(target.y) << 32);
        request[2] = shvi_f2u(target.z);
        return call(program, offset, request.data(), count, result, results);
    };
}

bool start_spawn(std::unique_ptr<trainer::Trainer>& sample, Ref player, std::size_t slot, const char* tag,
                 std::uint64_t modelOverride = 0, std::optional<Vec3> fixedPos = std::nullopt) {
    const auto* api = shvi::api();
    if (!SHVI_API_HAS(api, script_object_unpin) || !api->script_object_pin || !api->script_object_unpin) {
        api->log("story_probe: clone creation requires ScriptHook VI task pins");
        return false;
    }
    sample = std::make_unique<trainer::Trainer>();
    sample->SetScriptCall([] { return SHVI_API_HAS(shvi::api(), script_function_call); },
                          clone_creation(slot, shvi::script_function_call, modelOverride, fixedPos));
    sample->settings.requireSpawnTaskResult = true;
    sample->settings.showStatus = false;
    sample->Refresh();
    sample->Tick();
    auto feat = sample->Find("spawn.clone");
    if (!feat || !sample->Activate(*feat)) {
        api->log("story_probe: spawn.clone unavailable");
        sample.reset();
        return false;
    }
    log_pos(tag, A::GET_ENTITY_COORDS(player, true));
    return true;
}

constexpr std::uint32_t kPersCharPlayerJason = 0x072B3FF4u;
constexpr std::uint32_t kPersCharPlayerLucia = 0xD058819Fu;
constexpr std::uint32_t kPersCharStoryLucia  = 0x2FE5AF54u;
constexpr std::uint64_t kModelPlayerLucia    = 0x6B13B6B43F959856ull; // player_story000_00 (Lucia)
constexpr std::uint64_t kModelPlayerJason    = 0xFBF1DAE41545B75Dull; // player_story000_01 (Jason)
constexpr std::uint64_t kPersCharSpawnTimeoutMs = 3000;

struct StorySkinDef {
    std::uint32_t hash;
    const char* name;
    std::uint64_t fallbackModel;
};

constexpr StorySkinDef kStorySkins[] = {
    {kPersCharPlayerJason, "Jason",          kModelPlayerJason},
    {kPersCharPlayerLucia, "Lucia",          kModelPlayerLucia},
    {kPersCharStoryLucia,  "Lucia (Story)",  kModelPlayerLucia},
    {0x89F3B0F2u,          "Chester",        0x979140B54D3C357Bull},
    {0xBF1039AFu,          "Shanese",        0xE4D48E328CA57B92ull},
    {0xE71C90BBu,          "Vicki",          0x63073D1EE4A0783Aull},
    {0x01D27A98u,          "Wyman",          0x76596606902DA9B0ull},
    {0x0C5B75FBu,          "Nate",           0x51BB15FE764813B4ull},
    {0x025ABBB7u,          "Lori",           0x02DF496E0482EB58ull},
    {0x3A0E525Du,          "Marv",           0x514AC8CD0E5A255Bull},
    {0x0F8E1A9Bu,          "Jojo",           0ull},
    {0x05CB9F45u,          "Glasses",        0ull},
    {0x03114189u,          "Cop",            0ull},
    {0x0DAA44C8u,          "Security Guard", 0ull},
    {0x0ABDACB9u,          "Bouncer",        0ull},
    {0x0C5999DFu,          "Bartender",      0ull},
    {0x032E1164u,          "Club Dancer",    0ull},
};

bool is_bare_ambient_body_model(std::uint64_t modelKey) {
    return modelKey == 0x64C136F030398043ull || // ambient_malebody
           modelKey == 0xC9888B65009B33B7ull || // ambient_femalebody
           modelKey == 0xCE84EA910DEF056Bull || // ambient_femalebb
           modelKey == 0x358D8C4361A025E3ull;   // ambient_malexxl
}

bool is_protagonist_character_hash(std::uint32_t hash) {
    return hash == kPersCharPlayerJason || hash == kPersCharPlayerLucia;
}

const char* default_character_name_for_model(std::uint64_t modelKey) {
    if (modelKey == kModelPlayerLucia) return "Lucia";
    if (modelKey == kModelPlayerJason) return "Jason";
    return "Default";
}

const StorySkinDef* find_story_skin_def(std::uint32_t hash) {
    for (const auto& def : kStorySkins) {
        if (def.hash == hash) return &def;
    }
    return nullptr;
}

enum class CharacterSwapMode { PersChar, ModelSpawn };

struct CharacterSwapPlan {
    CharacterSwapMode mode = CharacterSwapMode::ModelSpawn;
    std::uint64_t modelKey = 0;
    std::uint64_t fallbackModelKey = 0;
    Ref persChar{};
};

// Choose how to swap a clone's character:
// - Default (0) and protagonists (Jason/Lucia) spawn an independent ped via their 64-bit ModelKey
//   so they work at any story point without stealing a mission persistent character.
// - Story NPCs try async _FORCE_SPAWN_PERSCHAR first (preserving full story outfits) and fall back
//   to spawning their resolved non-bare 64-bit ModelKey if perschar is busy, unregistered, or times out.
std::optional<CharacterSwapPlan> plan_character_swap(std::uint32_t hash, std::uint64_t protagonistModel,
                                                     bool hasPersChar, bool hasDespawnPers,
                                                     Ref persChar, bool persCharBusy,
                                                     std::uint64_t validModelKey) {
    if (hash == 0u) {
        if (protagonistModel == 0) return std::nullopt;
        return CharacterSwapPlan{CharacterSwapMode::ModelSpawn, protagonistModel, 0, {}};
    }
    const bool usableModel = validModelKey != 0 && !is_bare_ambient_body_model(validModelKey);
    const bool usablePers = hasPersChar && hasDespawnPers && valid(persChar) && !persCharBusy;
    if (is_protagonist_character_hash(hash)) {
        if (usableModel) return CharacterSwapPlan{CharacterSwapMode::ModelSpawn, validModelKey, 0, {}};
        if (usablePers) return CharacterSwapPlan{CharacterSwapMode::PersChar, 0, 0, persChar};
        return std::nullopt;
    }
    if (usablePers) {
        return CharacterSwapPlan{CharacterSwapMode::PersChar, 0, usableModel ? validModelKey : 0, persChar};
    }
    if (usableModel) {
        return CharacterSwapPlan{CharacterSwapMode::ModelSpawn, validModelKey, 0, {}};
    }
    return std::nullopt;
}

struct PendingCharacterSwap {
    std::size_t slotId = 0;
    Ref recipient{};
    std::uint32_t persCharHash = 0;
    Ref persChar{};
    std::uint64_t modelKey = 0;
    std::uint64_t fallbackModelKey = 0;
    std::string name;
    CharacterSwapMode mode = CharacterSwapMode::ModelSpawn;
    bool persCharForced = false;
    std::uint64_t startedAtMs = 0;
    std::uint64_t deadlineMs = 0;
    std::uint64_t waitingSinceMs = 0;
    Vec3 spawnPos{};
    bool hasSpawnPos = false;
    std::unique_ptr<trainer::Trainer> sample;
    int retriesLeft = 3;
    bool slowReported = false;

    bool endedWithoutActor() const {
        return sample && !sample->SpawnUncertain() && !sample->SpawnPending() &&
               !valid(sample->ConfirmedSpawn());
    }
    bool queueRetry() {
        if (!endedWithoutActor() || retriesLeft <= 0) return false;
        sample.reset();
        --retriesLeft;
        waitingSinceMs = 0;
        slowReported = false;
        return true;
    }
};

float normalize_stick(std::int16_t raw, std::int16_t deadzone) {
    float v = static_cast<float>(raw);
    float dz = static_cast<float>(deadzone);
    if (std::fabs(v) <= dz) return 0.0f;
    float sign = v > 0.0f ? 1.0f : -1.0f;
    float norm = (std::fabs(v) - dz) / (32767.0f - dz);
    return clampf(norm, 0.0f, 1.0f) * sign;
}

float normalize_u16_axis(std::uint32_t raw, float deadzone) {
    float v = (static_cast<float>(raw) - 32767.5f) / 32767.5f;
    if (std::fabs(v) <= deadzone) return 0.0f;
    float sign = v > 0.0f ? 1.0f : -1.0f;
    float norm = (std::fabs(v) - deadzone) / (1.0f - deadzone);
    return clampf(norm, 0.0f, 1.0f) * sign;
}

bool device_in_use(const std::vector<CloneSlot>& clones, InputDevice dev, int ignoreIdx = -1) {
    if (dev == InputDevice::None) return false;
    for (int i = 0; i < static_cast<int>(clones.size()); ++i) {
        if (i != ignoreIdx && clones[i].device == dev) return true;
    }
    return false;
}

bool is_device_available(InputDevice dev, const bool padConnected[4], const WinMmPadInfo winmm[kMaxWinMmPads]) {
    switch (dev) {
        case InputDevice::Pad0: return padConnected[0];
        case InputDevice::Pad1: return padConnected[1];
        case InputDevice::Pad2: return padConnected[2];
        case InputDevice::Pad3: return padConnected[3];
        case InputDevice::Joy0: return winmm[0].connected;
        case InputDevice::Joy1: return winmm[1].connected;
        case InputDevice::Joy2: return winmm[2].connected;
        case InputDevice::Joy3: return winmm[3].connected;
        case InputDevice::Keyboard:
        case InputDevice::None: return true;
        default: return false;
    }
}

InputDevice pick_default_device(const std::vector<CloneSlot>& clones, const bool padConnected[4],
                                const WinMmPadInfo winmm[kMaxWinMmPads], InputDevice primary,
                                const std::array<ClonePreferences, kMaxClones>& preferences) {
    constexpr InputDevice kPriority[] = {
        InputDevice::Pad0, InputDevice::Pad1, InputDevice::Pad2, InputDevice::Pad3,
        InputDevice::Joy0, InputDevice::Joy1, InputDevice::Joy2, InputDevice::Joy3,
        InputDevice::Keyboard
    };
    for (InputDevice dev : kPriority) {
        const bool reserved = std::any_of(preferences.begin(), preferences.end(), [dev](const ClonePreferences& preference) {
            return !preference.autoAssignDevice && preference.device == dev;
        });
        if (dev != primary && !reserved && is_device_available(dev, padConnected, winmm) && !device_in_use(clones, dev)) {
            return dev;
        }
    }
    return InputDevice::None;
}

bool can_assign_device(std::size_t slot, InputDevice device, const std::vector<CloneSlot>& clones,
                       const std::array<ClonePreferences, kMaxClones>& preferences,
                       const bool padConnected[4], const WinMmPadInfo winmm[kMaxWinMmPads], InputDevice primary) {
    if (device == InputDevice::None) return true;
    if (device == primary || !is_device_available(device, padConnected, winmm)) return false;
    for (std::size_t other = 0; other < preferences.size(); ++other) {
        if (other == slot) continue;
        const auto actor = find_active_clone(clones, other);
        if ((actor != clones.end() && actor->device == device) ||
            (!preferences[other].autoAssignDevice && preferences[other].device == device)) return false;
    }
    return true;
}

template<class CanAssign>
InputDevice cycle_device_for_clone(const CloneSlot& clone, CanAssign canAssign) {
    constexpr InputDevice kOrder[] = {
        InputDevice::Pad0, InputDevice::Pad1, InputDevice::Pad2, InputDevice::Pad3,
        InputDevice::Joy0, InputDevice::Joy1, InputDevice::Joy2, InputDevice::Joy3,
        InputDevice::Keyboard, InputDevice::None
    };
    constexpr int kCount = static_cast<int>(sizeof(kOrder) / sizeof(kOrder[0]));
    int cur = 0;
    for (int i = 0; i < kCount; ++i) {
        if (kOrder[i] == clone.device) { cur = i; break; }
    }
    for (int step = 1; step <= kCount; ++step) {
        InputDevice cand = kOrder[(cur + step) % kCount];
        if (canAssign(clone.slotId, cand)) return cand;
    }
    return clone.device;
}

struct CloneKeyboardEdges {
    coop_keyboard::Bindings bindings{};
    std::array<bool, static_cast<std::size_t>(coop_keyboard::Action::Count)> held{};
    unsigned digitsHeld = 0;
    bool ctrlHeld = false, ctrlUsed = false;

    template<class Down>
    KeyboardFrame sample(Down down) {
        using Key = coop_keyboard::Action;
        // Track physical presses even across aim, shortcut and menu transitions.
        std::array<bool, static_cast<std::size_t>(Key::Count)> now{}, edge{};
        for (std::size_t i = 0; i < now.size(); ++i) {
            now[i] = down(bindings.keys[i]);
            edge[i] = now[i] && !held[i];
        }
        held = now;
        const auto is = [&](Key key) { return now[static_cast<std::size_t>(key)]; };
        const auto pressed = [&](Key key) { return edge[static_cast<std::size_t>(key)]; };
        unsigned digits = 0;
        for (int digit = 1; digit <= 9; ++digit) {
            if (down('0' + digit)) digits |= 1u << digit;
        }
        const unsigned digitsPressed = digits & ~digitsHeld;
        digitsHeld = digits;

        KeyboardFrame in{};
        const bool w = is(Key::Forward), s = is(Key::Back), a = is(Key::Left), d = is(Key::Right);
        in.moveFwd    = (w ? 1.0f : 0.0f) - (s ? 1.0f : 0.0f);
        in.moveRight  = (d ? 1.0f : 0.0f) - (a ? 1.0f : 0.0f);
        in.throttle   = w ? 1.0f : 0.0f;
        in.brake      = s ? 1.0f : 0.0f;
        in.steer      = in.moveRight;
        in.walk       = is(Key::Walk);
        in.sprint     = is(Key::Sprint);
        in.accel      = w;
        in.reverse    = s;
        in.steerLeft  = a;
        in.steerRight = d;
        in.handbrake  = is(Key::Jump);
        in.boost      = in.sprint;
        in.jumpDown   = is(Key::Jump);
        // Ctrl with another key is a shortcut. Ctrl on its own crouches when released.
        const bool ctrl = down(kVkCtrl), tapped = !ctrl && ctrlHeld && !ctrlUsed;
        if (ctrl) {
            ctrlUsed = (ctrlHeld && ctrlUsed) || digits || down('0') || is(Key::Fire) || is(Key::Aim) ||
                std::any_of(edge.begin(), edge.end(), [](bool e) { return e; });
        }
        ctrlHeld = ctrl;
        if (ctrl) return in;
        in.crouchPressed = tapped || pressed(Key::Crouch);

        // The mouse buttons aim at the cursor. The lock keys keep the automatic target.
        in.mouseAim = is(Key::Aim) || is(Key::Fire);
        in.aim = is(Key::Aim) || is(Key::LockAim);
        in.fire = is(Key::Fire) || is(Key::LockFire);
        in.vehicleDown = is(Key::Vehicle);
        in.nextWeaponDown = is(Key::NextWeapon) && !(bindings[Key::NextWeapon] == kVkTab && down(kVkAlt)); // Not Alt+Tab.
        in.lastWeaponPressed = pressed(Key::LastWeapon);
        in.markPressed = pressed(Key::Mark);
        in.talkPressed = pressed(Key::Talk);
        in.insultPressed = pressed(Key::Insult);
        in.reloadPressed = pressed(Key::Reload);
        in.catchUpHeld = is(Key::CatchUp);
        in.helpHeld = is(Key::Help);
        in.lookAround = is(Key::LookAround);
        in.eatPressed = pressed(Key::Eat);
        in.teamPressed = pressed(Key::Team);
        in.whistlePressed = pressed(Key::Whistle);
        in.shoulderPressed = pressed(Key::Shoulder);
        in.lightsPressed = pressed(Key::Lights);
        in.sitPressed = pressed(Key::Sit);
        in.grabDown = is(Key::Grab);
        for (int digit = 1; digit <= 9; ++digit) {
            if (digitsPressed & (1u << digit)) {
                in.weaponSlot = static_cast<coop_keyboard::WeaponSlot>(digit);
                break;
            }
        }
        if (in.aim) {
            in.manualSwitchDir = pressed(Key::NextTarget) ? 1 : pressed(Key::PreviousTarget) ? -1 : 0;
        } else {
            in.interactPressed = pressed(Key::Interact);
            in.coverPressed = pressed(Key::Cover);
        }
        return in;
    }
};

bool clone_break_free_requested(CloneInput& in, bool underAttack, bool nearby, bool keyboard = false) {
    // On the keyboard E also robs, picks up and shares, so only Space shakes someone off.
    if (keyboard) return underAttack && in.jumpPressed;
    // Aiming E can escape a grab, but proximity alone must not consume a switch.
    if (underAttack && in.manualSwitchDir == 1) {
        in.manualSwitchDir = 0;
        return true;
    }
    return (underAttack && in.jumpPressed) || (in.interactPressed && (underAttack || nearby));
}

CloneInput read_device_input(InputDevice dev, const XInputState padStates[4], const bool padConnected[4],
                             const WinMmPadInfo winmm[kMaxWinMmPads],
                             bool prevJump[static_cast<int>(InputDevice::Count)],
                             bool prevVehToggle[static_cast<int>(InputDevice::Count)],
                             bool prevWeaponCycle[static_cast<int>(InputDevice::Count)],
                             bool prevInteract[static_cast<int>(InputDevice::Count)] = nullptr,
                             const KeyboardFrame& keyboard = {}) {
    CloneInput in{};
    int dIdx = static_cast<int>(dev);
    bool jumpDown = false;
    bool vehDown = false;
    bool wpnDown = false;
    bool interactDown = false;

    if (dev == InputDevice::Keyboard) {
        in = keyboard;
        jumpDown = keyboard.jumpDown;
        vehDown = keyboard.vehicleDown;
        wpnDown = keyboard.nextWeaponDown;
    } else if (dev == InputDevice::Pad0 || dev == InputDevice::Pad1 ||
               dev == InputDevice::Pad2 || dev == InputDevice::Pad3) {
        const int slot = dev == InputDevice::Pad0 ? 0 : dIdx - 1;
        if (padConnected[slot]) {
            const auto& gp = padStates[slot].Gamepad;
            float lx = normalize_stick(gp.sThumbLX, kXInputLeftDeadzone);
            float ly = normalize_stick(gp.sThumbLY, kXInputLeftDeadzone);
            float rx = normalize_stick(gp.sThumbRX, kXInputRightDeadzone);
            float ry = normalize_stick(gp.sThumbRY, kXInputRightDeadzone);
            in.moveRight  = lx;
            in.moveFwd    = ly;
            in.aimRight   = rx;
            in.aimUp      = ry;
            in.throttle   = static_cast<float>(gp.bRightTrigger) / 255.0f;
            in.brake      = static_cast<float>(gp.bLeftTrigger) / 255.0f;
            in.steer      = lx;
            in.sprint     = (gp.wButtons & (kXInputA | kXInputLeftThumb)) != 0;
            in.aim        = gp.bLeftTrigger > 80;
            in.fire       = gp.bRightTrigger > 120;
            in.accel      = gp.bRightTrigger > kXInputTriggerThresh;
            in.reverse    = gp.bLeftTrigger > kXInputTriggerThresh;
            in.steerLeft  = lx < -0.25f;
            in.steerRight = lx > 0.25f;
            in.handbrake  = (gp.wButtons & (kXInputA | kXInputRightShoulder)) != 0;
            in.boost      = gp.bRightTrigger > 225 && !in.handbrake;
            jumpDown      = (gp.wButtons & kXInputX) != 0;
            vehDown       = (gp.wButtons & kXInputY) != 0;
            wpnDown       = (gp.wButtons & kXInputLeftShoulder) != 0;
            interactDown  = (gp.wButtons & kXInputB) != 0;
        }
    } else if (dev == InputDevice::Joy0 || dev == InputDevice::Joy1 ||
               dev == InputDevice::Joy2 || dev == InputDevice::Joy3) {
        int j = dIdx - static_cast<int>(InputDevice::Joy0);
        if (winmm[j].connected) {
            const auto& ji = winmm[j].state;
            float lx = normalize_u16_axis(ji.dwXpos, 0.22f);
            float ly = -normalize_u16_axis(ji.dwYpos, 0.22f);
            float rx = normalize_u16_axis(ji.dwZpos, 0.22f);
            float ry = -normalize_u16_axis(ji.dwRpos, 0.22f);
            std::uint32_t b = ji.dwButtons;
            // Sony DS4/DualSense HID mapping: bit0=Square, bit1=Cross, bit3=Triangle, bit4=L1, bit5=R1, bit6=L2, bit7=R2, bit10=L3
            in.moveRight  = lx;
            in.moveFwd    = ly;
            in.aimRight   = rx;
            in.aimUp      = ry;
            in.throttle   = (b & (1u << 7)) ? 1.0f : 0.0f;
            in.brake      = (b & (1u << 6)) ? 1.0f : 0.0f;
            in.steer      = lx;
            in.sprint     = (b & ((1u << 1) | (1u << 10))) != 0;
            in.aim        = (b & (1u << 6)) != 0;
            in.fire       = (b & (1u << 7)) != 0;
            in.accel      = (b & (1u << 7)) != 0;
            in.reverse    = (b & (1u << 6)) != 0;
            in.steerLeft  = lx < -0.25f;
            in.steerRight = lx > 0.25f;
            in.handbrake  = (b & ((1u << 1) | (1u << 5))) != 0;
            in.boost      = in.accel && !in.handbrake;
            jumpDown      = (b & 1u) != 0;
            vehDown       = (b & (1u << 3)) != 0;
            wpnDown       = (b & (1u << 4)) != 0;
            interactDown  = (b & (1u << 2)) != 0;
        }
    }

    in.jumpPressed        = jumpDown && !prevJump[dIdx];
    in.jumpHeld           = jumpDown;
    in.vehTogglePressed   = vehDown && !prevVehToggle[dIdx];
    in.weaponCyclePressed = wpnDown && !prevWeaponCycle[dIdx];
    if (dev == InputDevice::Keyboard) {
        if (keyboard.wheel) { // Wheel up is the previous weapon, as in most shooters.
            in.weaponCyclePressed = true;
            in.weaponStep = keyboard.wheel > 0 ? -1 : 1;
        }
    } else if (prevInteract) {
        in.interactPressed = interactDown && !prevInteract[dIdx];
        prevInteract[dIdx] = interactDown;
    } else {
        in.interactPressed = interactDown;
    }
    prevJump[dIdx]        = jumpDown;
    prevVehToggle[dIdx]   = vehDown;
    prevWeaponCycle[dIdx] = wpnDown;
    return in;
}

std::uint32_t joaat(const char* s) {
    std::uint32_t h = 0;
    while (s && *s) {
        char c = *s++;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h += static_cast<std::uint8_t>(c);
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

struct CloneWeaponEntry {
    std::uint32_t hash;
    const char* name;
};

// Verified GTA VI WEAPONSPEC_*_DEFAULT hashes from nativedb/db/1794606036/names/weapons.tsv
constexpr CloneWeaponEntry kKnownCloneWeapons[] = {
    {0x5875B5DCu, "Klose K17 (Pistol)"},
    {0x362C337Eu, "Girardi ES9 (Pistol)"},
    {0x63701876u, "Duke 1922 (Pistol)"},
    {0x29EB8AE0u, "Kalinga .50 (Pistol)"},
    {0xA0F6D6A7u, "Nipper .38 (Pistol)"},
    {0x63900E61u, "Mustang .357 (Revolver)"},
    {0x9B877501u, "Vom Feuer VF5 (SMG)"},
    {0x78F78BADu, "AdB PD-90 (SMG)"},
    {0x241C85A2u, "Wortham W-10 (Micro SMG)"},
    {0xF238661Cu, "Moreland 850 (Shotgun)"},
    {0xA4C51AAEu, "Super400 (Combat Shotgun)"},
    {0x62315124u, "KVGA-12 (Auto Shotgun)"},
    {0x298D4E30u, "Duke 556 (Carbine)"},
    {0x5DD5E66Du, "Kozlov KZ-59 (Assault Rifle)"},
    {0xD20C3144u, "AdB FRA (Battle Rifle)"},
    {0xD1882243u, "AdB M350 (LMG)"},
    {0x13A8DC79u, "Laird 350 (Sniper)"},
    {0xED6E6008u, "Machete"},
};

// Verified GTA VI script-used armed loadouts from nativedb/db/1794606036/names/loadouts.tsv
struct CloneLoadoutEntry {
    std::uint32_t loadoutHash;
    std::uint32_t fallbackWeaponHash;
    const char* name;
};

constexpr CloneLoadoutEntry kCloneLoadouts[] = {
    {0x0541F4BDu, 0x298D4E30u, "Jason Loadout (Rifle + Pistol)"}, // LO_BIL_FINAL_JASON
    {0xC9EF4BC7u, 0x5875B5DCu, "Suppressed Pistol (Jason)"},       // LO_AIR_FINAL_JASON_PISTOL_SUPPRESSED
    {0x80F1D872u, 0x362C337Eu, "Pistol (Paradox)"},                // LO_AG_TSS_PARADOX_PISTOL
    {0xA0C88F2Du, 0x63900E61u, "Magnum Revolver"},                 // LO_AIR_FINAL_KORDELL_MAGNUM
    {0xC0F8999Au, 0x9B877501u, "SMG (Domini)"},                    // LO_AG_TSS_DOMINI_SMG
    {0x301C9F50u, 0xA4C51AAEu, "Combat Shotgun"},                  // LO_AG_TSS_COMBAT_SHOTGUN
    {0x652D94E1u, 0xF238661Cu, "SWAT Shotgun"},                    // LO_BAN_FINAL_SWAT_SHOTGUN
    {0x93FDDD81u, 0x298D4E30u, "SWAT Rifle"},                      // LO_BAN_FINAL_SWAT_RIFLE
    {0xB3D00361u, 0x5DD5E66Du, "Assault Rifle (Lucia)"},           // LO_AIR_FINAL_LUCIA_RIFLE
    {0x2D58B65Eu, 0xD1882243u, "Heavy Weapon (Kordell)"},          // LO_AIR_FINAL_KORDELL_HEAVY
    {0x859497C4u, 0xED6E6008u, "Machete (Melee)"},                 // LO_AG_TSS_MACHETE
};

coop_shortcuts::Buttons shortcut_buttons(std::uint16_t b) {
    return {(b & kXInputLeftShoulder) != 0, (b & kXInputRightShoulder) != 0,
            (b & kXInputLeftThumb) != 0, (b & kXInputRightThumb) != 0,
            (b & kXInputDpadLeft) != 0, (b & kXInputDpadDown) != 0,
            (b & kXInputDpadRight) != 0, (b & kXInputB) != 0, (b & kXInputA) != 0};
}

coop_shortcuts::Buttons shortcut_buttons(const JoyInfoEx& ji) {
    const auto b = ji.dwButtons;
    const auto pov = ji.dwPOV;
    return {(b & (1u << 4)) != 0, (b & (1u << 5)) != 0,
            (b & (1u << 10)) != 0, (b & (1u << 11)) != 0,
            pov >= 22500 && pov <= 31500, pov >= 13500 && pov <= 22500,
            pov >= 4500 && pov <= 13500, (b & (1u << 2)) != 0, (b & (1u << 1)) != 0};
}

coop_shortcuts::Buttons device_shortcuts(InputDevice dev, const XInputState pads[4],
                                         const bool connected[4], const WinMmPadInfo winmm[kMaxWinMmPads]) {
    const auto d = static_cast<int>(dev);
    if (dev == InputDevice::Pad0 || (dev >= InputDevice::Pad1 && dev <= InputDevice::Pad3)) {
        const int slot = dev == InputDevice::Pad0 ? 0 : d - 1;
        if (connected[slot]) return shortcut_buttons(pads[slot].Gamepad.wButtons);
    }
    if (dev >= InputDevice::Joy0 && dev <= InputDevice::Joy3) {
        const int slot = d - static_cast<int>(InputDevice::Joy0);
        if (winmm[slot].connected) return shortcut_buttons(winmm[slot].state);
    }
    return {};
}

struct GamepadMenuEvents {
    bool toggleCamera = false;
    bool toggleMenu = false;
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool select = false;
    bool back = false;
};

struct GamepadMenuPoller {
    bool prevCamera = false;
    bool prevToggle = false;
    bool prevUp = false;
    bool prevDown = false;
    bool prevLeft = false;
    bool prevRight = false;
    bool prevSelect = false;
    bool prevBack = false;
    std::uint64_t upRepeatAt = 0;
    std::uint64_t downRepeatAt = 0;

    void reset_edges() {
        prevCamera = prevToggle = prevUp = prevDown = prevLeft = prevRight = prevSelect = prevBack = true;
        upRepeatAt = downRepeatAt = 0;
    }

    GamepadMenuEvents poll(const XInputState padStates[4], const bool padConnected[4],
                           const WinMmPadInfo winmm[kMaxWinMmPads], std::uint64_t now,
                           bool dpadOnlyNav = false, coop_shortcuts::Menu shortcut = coop_shortcuts::Menu::LbLeft) {
        bool camera = false;
        bool toggle = false, up = false, down = false, left = false, right = false, select = false, back = false;
        for (int s = 0; s < 4; ++s) {
            if (!padConnected[s]) continue;
            const auto& gp = padStates[s].Gamepad;
            const std::uint16_t b = gp.wButtons;
            const float lx = normalize_stick(gp.sThumbLX, kXInputLeftDeadzone);
            const float ly = normalize_stick(gp.sThumbLY, kXInputLeftDeadzone);
            const auto buttons = shortcut_buttons(b);
            camera |= buttons.camera();
            toggle |= buttons.menu(shortcut);
            up     |= ((b & kXInputDpadUp) != 0) || (!dpadOnlyNav && ly > 0.55f);
            down   |= ((b & kXInputDpadDown) != 0) || (!dpadOnlyNav && ly < -0.55f);
            left   |= ((b & kXInputDpadLeft) != 0) || ((b & kXInputLeftShoulder) != 0) || (!dpadOnlyNav && lx < -0.55f);
            right  |= ((b & kXInputDpadRight) != 0) || ((b & kXInputRightShoulder) != 0) || (!dpadOnlyNav && lx > 0.55f);
            select |= (b & kXInputA) != 0;
            back   |= (b & kXInputB) != 0;
        }
        for (int j = 0; j < kMaxWinMmPads; ++j) {
            if (!winmm[j].connected) continue;
            const auto& ji = winmm[j].state;
            const std::uint32_t b = ji.dwButtons;
            const float lx = normalize_u16_axis(ji.dwXpos, 0.22f);
            const float ly = -normalize_u16_axis(ji.dwYpos, 0.22f);
            const std::uint32_t pov = ji.dwPOV;
            const bool povActive = pov != 0xFFFFu && pov != 65535u;
            const bool povUp    = povActive && (pov >= 31500 || pov <= 4500);
            const bool povRight = povActive && (pov >= 4500 && pov <= 13500);
            const bool povDown  = povActive && (pov >= 13500 && pov <= 22500);
            const bool povLeft  = povActive && (pov >= 22500 && pov <= 31500);
            const auto buttons = shortcut_buttons(ji);
            camera |= buttons.camera();
            toggle |= buttons.menu(shortcut);
            up     |= povUp || (!dpadOnlyNav && ly > 0.55f);
            down   |= povDown || (!dpadOnlyNav && ly < -0.55f);
            left   |= povLeft || ((b & (1u << 4)) != 0) || (!dpadOnlyNav && lx < -0.55f);
            right  |= povRight || ((b & (1u << 5)) != 0) || (!dpadOnlyNav && lx > 0.55f);
            select |= (b & (1u << 1)) != 0;
            back   |= (b & (1u << 2)) != 0;
        }

        GamepadMenuEvents ev{};
        ev.toggleCamera = camera && !prevCamera;
        ev.toggleMenu = toggle && !prevToggle;
        if (up) {
            if (!prevUp) { ev.up = true; upRepeatAt = now + 320; }
            else if (now >= upRepeatAt) { ev.up = true; upRepeatAt = now + 130; }
        } else {
            upRepeatAt = 0;
        }
        if (down) {
            if (!prevDown) { ev.down = true; downRepeatAt = now + 320; }
            else if (now >= downRepeatAt) { ev.down = true; downRepeatAt = now + 130; }
        } else {
            downRepeatAt = 0;
        }
        ev.left   = left && !prevLeft;
        ev.right  = right && !prevRight;
        ev.select = select && !prevSelect;
        ev.back   = back && !prevBack;

        prevCamera = camera;
        prevToggle = toggle;
        prevUp     = up;
        prevDown   = down;
        prevLeft   = left;
        prevRight  = right;
        prevSelect = select;
        prevBack   = back;
        return ev;
    }
};

template <typename IsDown>
bool keyboard_gameplay_active(const IsDown& isDown) {
    if (isDown(kVkCtrl)) return false;
    using namespace shvi::ui::vk;
    constexpr int keys[] = {
        kVkW, kVkA, kVkS, kVkD, kVkSpace, kVkShift, kVkF, kVkLButton, kVkRButton, kVkTab,
        'C', 'E', 'M', 'P', 'Q', 'R', 'V', Return, kVkEscape, Back, Up, Down, Left, Right,
    };
    return std::any_of(std::begin(keys), std::end(keys), isDown);
}

InputDevice protagonist_gameplay_device(InputDevice primary, bool keyboardAvailable, bool usingKeyboard) {
    if (keyboardAvailable && usingKeyboard) return InputDevice::Keyboard;
    if (!keyboardAvailable && primary == InputDevice::Keyboard) return InputDevice::None;
    return primary;
}

coop_input::Route protagonist_route(InputDevice primary, bool soloAutomatic, bool keyboardAvailable,
                                    bool usingKeyboard, bool blocked = false) {
    using coop_input::Route;
    if (blocked) return Route::Muted;
    if (soloAutomatic) return Route::Legacy;
    const auto active = protagonist_gameplay_device(primary, keyboardAvailable, usingKeyboard);
    if (active == InputDevice::Keyboard) return Route::Keyboard;
    const auto slot = std::find(kControllerSlots.begin(), kControllerSlots.end(), active);
    if (slot == kControllerSlots.end()) return Route::Muted;
    return static_cast<Route>(static_cast<std::uint32_t>(Route::Controller1) + (slot - kControllerSlots.begin()));
}

float DriverSpeed::sample(Vec3 nose, std::optional<Vec3> velocity, std::optional<Vec3> coords,
                          std::uint64_t now) {
    if (velocity) forward = velocity->x * nose.x + velocity->y * nose.y + velocity->z * nose.z;
    if (!coords) {
        stillSinceMs = 0;
        return forward;
    }

    const auto elapsed = now - positionMs;
    if (!velocity && positionMs) {
        if (elapsed < 20) return forward;
        const Vec3 delta{coords->x - position.x, coords->y - position.y, coords->z - position.z};
        if (delta.x == 0.0f && delta.y == 0.0f && delta.z == 0.0f) {
            // The script can sample the same physics frame more than once.
            // Require repeated stationary samples before allowing reverse at speed.
            if (!stillSinceMs) stillSinceMs = now;
            if (now - stillSinceMs < 120) return forward;
            forward = 0.0f;
        } else if (elapsed < 500) {
            forward = (delta.x * nose.x + delta.y * nose.y + delta.z * nose.z) *
                (1000.0f / static_cast<float>(elapsed));
        }
    }
    stillSinceMs = 0;
    position = *coords;
    positionMs = now;
    return forward;
}

float vehicle_steer_bias(float steer, float speedMps = 0.0f) {
    // SET_VEHICLE_STEER_BIAS writes radians directly to the vehicle steering component (0x74D5E091),
    // unlike internal AI helpers that multiply normalized [-1,1] by GetMaxSteerAngle() (~0.65-0.70 rad).
    // Apply a progressive curve in radians with speed-sensitive attenuation matching RAGE player driving.
    const float mag = clampf(std::fabs(steer), 0.0f, 1.0f);
    if (mag <= 0.02f) return 0.0f;
    constexpr float kMaxSteerRad = 0.68f;
    const float curved = mag * (0.45f + 0.55f * mag);
    const float absSpeed = std::fabs(speedMps);
    const float speedScale = 1.0f / (1.0f + 0.11f * std::max(0.0f, absSpeed - 5.0f));
    return -std::copysign(kMaxSteerRad * curved * speedScale, steer);
}

bool driver_released_throttle(int previousAction, int action) {
    return (previousAction == 34 && action == 9) ||
           ((previousAction == 9 || previousAction == 34) && action == 0);
}

float step_vehicle_steer(float currentBias, float targetBias, float dt, bool releasedThrottle = false) {
    // The steering native submits an absolute angle, so do not carry a
    // residual steering command into a lower-throttle task with a centered stick.
    if (releasedThrottle && targetBias == 0.0f) return 0.0f;
    const bool returning = std::fabs(targetBias) < std::fabs(currentBias) ||
                           (targetBias * currentBias < 0.0f);
    const float rate = returning ? 9.0f : 2.6f;
    const float maxDelta = rate * clampf(dt, 0.001f, 0.1f);
    const float delta = targetBias - currentBias;
    if (std::fabs(delta) <= maxDelta) return targetBias;
    return currentBias + std::copysign(maxDelta, delta);
}

coop_input::Route vehicle_camera_route(bool playerInVeh, bool p1WeaponWheelOpen, InputDevice driverDevice,
                                       bool useChase = false) {
    using coop_input::Route;
    if (useChase || !playerInVeh || p1WeaponWheelOpen || driverDevice == InputDevice::None) {
        return Route::Legacy;
    }
    if (driverDevice == InputDevice::Keyboard) return Route::Keyboard;
    const auto slot = std::find(kControllerSlots.begin(), kControllerSlots.end(), driverDevice);
    if (slot == kControllerSlots.end()) return Route::Legacy;
    return static_cast<Route>(static_cast<std::uint32_t>(Route::Controller1) + (slot - kControllerSlots.begin()));
}

bool pad_gameplay_active(InputDevice dev, const XInputState padStates[4], const bool padConnected[4]) {
    if (dev != InputDevice::Pad0 && dev != InputDevice::Pad1 &&
        dev != InputDevice::Pad2 && dev != InputDevice::Pad3) return false;
    const int slot = dev == InputDevice::Pad0 ? 0 : static_cast<int>(dev) - 1;
    if (!padConnected[slot]) return false;
    const auto& gp = padStates[slot].Gamepad;
    return gp.wButtons != 0 || gp.bLeftTrigger > 35 || gp.bRightTrigger > 35 ||
           std::abs(gp.sThumbLX) > kXInputLeftDeadzone || std::abs(gp.sThumbLY) > kXInputLeftDeadzone ||
           std::abs(gp.sThumbRX) > kXInputRightDeadzone || std::abs(gp.sThumbRY) > kXInputRightDeadzone;
}

// Additional verified weapon hashes observed in GTA VI scripts (trainer_data.inc)
constexpr std::uint32_t kExtraKnownWeaponHashes[] = {
    0x5595784Fu, 0x9C7767FEu, 0x9F8BDBF9u, 0x9B877501u, 0x298D4E30u,
    0xEBA4BBDEu, 0xD17E2826u, 0x74FBF8D2u, 0x0555971Du, 0xF238661Cu,
    0x5AAE9333u, 0x13A8DC79u, 0x25EAE03Cu, 0x59AF43D5u, 0xF591E1D5u,
};

const char* weapon_display_name(std::uint32_t hash) {
    const std::uint32_t unarmed = joaat("WEAPON_UNARMED");
    if (hash == 0 || hash == unarmed) return "Unarmed";
    for (const auto& entry : kKnownCloneWeapons) {
        if (entry.hash == hash) return entry.name;
    }
    for (const auto& lo : kCloneLoadouts) {
        if (lo.loadoutHash == hash) return lo.name;
    }
    if (const auto* weapon = coop_weapons::find(hash)) return weapon->name;
    static std::uint32_t told = 0;
    if (std::exchange(told, hash) != hash) {
        char line[80];
        std::snprintf(line, sizeof(line), "story_probe: no name for the weapon %08X", hash);
        shvi::api()->log(line);
    }
    return "Weapon";
}

bool is_firearm_weapon(std::uint32_t hash) {
    const std::uint32_t unarmed = joaat("WEAPON_UNARMED");
    return hash != 0 && hash != unarmed;
}

std::uint32_t clone_current_weapon(Ref ped, bool hasGetCurWpn, bool hasHeldWpn = false,
                                   std::uint32_t* equipped = nullptr) {
    if (!valid(ped)) return 0;
    if (hasGetCurWpn) {
        std::uint32_t w = 0;
        if (A::GET_CURRENT_PED_WEAPON(ped, shvi_p2u(&w), 0, false)) {
            if (equipped && dispatched()) *equipped = w;
            if (is_firearm_weapon(w)) return w;
        }
    }
    if (hasHeldWpn) {
        const std::uint32_t h = A::_GET_PED_CURRENT_HELD_WEAPON(ped);
        if (equipped && !*equipped && dispatched()) *equipped = h;
        if (is_firearm_weapon(h)) return h;
    }
    return 0;
}

std::uint32_t clone_effective_weapon(const CloneSlot& c, bool hasGetCurWpn, bool hasHeldWpn = false) {
    if (c.weaponIdx >= 0 && is_firearm_weapon(c.lastEquippedWeapon)) return c.lastEquippedWeapon;
    const std::uint32_t cur = clone_current_weapon(c.actor, hasGetCurWpn, hasHeldWpn);
    if (is_firearm_weapon(cur)) return cur;
    return 0;
}

void push_unique_weapon(std::vector<std::uint32_t>& list, std::uint32_t hash) {
    if (!is_firearm_weapon(hash)) return;
    if (std::find(list.begin(), list.end(), hash) == list.end()) {
        list.push_back(hash);
    }
}

std::vector<std::uint32_t> collect_ped_weapons(Ref ped, bool hasHasWeapon, bool hasGetCurWpn,
                                               bool hasBestWpn, bool hasHeldWpn = false) {
    std::vector<std::uint32_t> weapons;
    if (!valid(ped) || !A::DOES_ENTITY_EXIST(ped)) return weapons;
    push_unique_weapon(weapons, clone_current_weapon(ped, hasGetCurWpn, hasHeldWpn));
    if (hasBestWpn) {
        push_unique_weapon(weapons, A::GET_BEST_PED_WEAPON(ped, false, true));
    }
    if (hasHasWeapon) {
        for (const auto& entry : kKnownCloneWeapons) {
            if (A::HAS_PED_GOT_WEAPON(ped, entry.hash, 0, false)) {
                push_unique_weapon(weapons, entry.hash);
            }
        }
        for (const std::uint32_t hash : kExtraKnownWeaponHashes) {
            if (A::HAS_PED_GOT_WEAPON(ped, hash, 0, false)) {
                push_unique_weapon(weapons, hash);
            }
        }
    }
    return weapons;
}

// Some builds answer yes for every weapon. Nobody carries all of them.
bool weapon_check_lies(Ref ped) {
    return std::all_of(std::begin(kKnownCloneWeapons), std::end(kKnownCloneWeapons), [&](const auto& entry) {
        return A::HAS_PED_GOT_WEAPON(ped, entry.hash, 0, false) && dispatched();
    });
}

void grant_ammo_to_ped(Ref ped, std::uint32_t weaponHash, bool hasSetAmmoByType, bool hasRecAmmo, bool hasRefill) {
    if (!valid(ped) || !A::DOES_ENTITY_EXIST(ped)) return;
    if (hasSetAmmoByType && hasRecAmmo && is_firearm_weapon(weaponHash)) {
        const std::uint32_t ammoType = A::_GET_AMMO_RECOMMENDED_TYPE_FOR_WEAPON(weaponHash);
        int maximum = 0;
        if (ammoType && dispatched() && A::GET_MAX_AMMO(ped, shvi_p2u(&maximum), weaponHash) &&
            dispatched() && maximum > 0)
            A::SET_PED_AMMO_BY_TYPE(ped, ammoType, maximum, 0);
    }
    if (hasRefill) A::_REFILL_AMMO_IN_CURRENT_PED_WEAPON(ped);
}

void remember_arsenal_weapon(CloneSlot& c, std::uint32_t weapon, std::uint32_t loadout = 0) {
    if (!is_firearm_weapon(weapon)) return;
    const auto entry = std::find_if(c.arsenal.begin(), c.arsenal.end(), [weapon](const auto& item) {
        return item.weaponHash == weapon;
    });
    if (entry == c.arsenal.end()) c.arsenal.push_back({loadout, weapon});
    else if (!entry->loadoutHash && loadout) entry->loadoutHash = loadout;
}

std::vector<std::uint32_t> arsenal_cycle_order(const CloneSlot& c, const std::vector<std::uint32_t>& owned) {
    std::vector<std::uint32_t> order;
    for (const auto& entry : c.arsenal) push_unique_weapon(order, entry.weaponHash);
    for (const auto weapon : owned) push_unique_weapon(order, weapon);
    return order;
}

void arm_clone(CloneSlot& c, bool hasGiveCollection, std::uint32_t loadoutHash = 0x0541F4BDu) {
    if (!valid(c.actor) || !A::DOES_ENTITY_EXIST(c.actor)) return;
    if (hasGiveCollection) {
        // Apply a verified armed loadout from GTA VI scripts (e.g. LO_BIL_FINAL_JASON).
        A::_GIVE_WEAPON_COLLECTION_TO_PED(c.actor, loadoutHash, 0x066532DDu);
        if (dispatched()) c.activeLoadout = loadoutHash;
    }
    for (const auto& entry : kCloneLoadouts) {
        if (entry.loadoutHash == loadoutHash) {
            remember_arsenal_weapon(c, entry.fallbackWeaponHash, loadoutHash);
            break;
        }
    }
    c.armed = true;
}

std::uint32_t loadout_for_weapon_group(std::uint32_t weaponHash, bool hasWpnGroup) {
    for (const auto& entry : kCloneLoadouts) {
        if (entry.fallbackWeaponHash == weaponHash) return entry.loadoutHash;
    }
    if (hasWpnGroup && is_firearm_weapon(weaponHash)) {
        const std::uint32_t grp = A::GET_WEAPONTYPE_GROUP(weaponHash);
        if (grp == joaat("GROUP_PISTOL")) return 0xC9EF4BC7u;  // LO_AIR_FINAL_JASON_PISTOL_SUPPRESSED
        if (grp == joaat("GROUP_SMG"))    return 0xC0F8999Au;  // LO_AG_TSS_DOMINI_SMG
        if (grp == joaat("GROUP_SHOTGUN"))return 0x301C9F50u;  // LO_AG_TSS_COMBAT_SHOTGUN
        if (grp == joaat("GROUP_RIFLE"))  return 0x93FDDD81u;  // LO_BAN_FINAL_SWAT_RIFLE
        if (grp == joaat("GROUP_MG"))     return 0x2D58B65Eu;  // LO_AIR_FINAL_KORDELL_HEAVY
        if (grp == joaat("GROUP_MELEE"))  return 0x859497C4u;  // LO_AG_TSS_MACHETE
    }
    return 0x0541F4BDu; // LO_BIL_FINAL_JASON
}

void set_clone_weapon(CloneSlot& c, std::uint32_t selectedHash, std::uint64_t now,
                      bool hasGiveCollection, bool hasSetWeapon, bool hasBestWpn,
                      bool hasSetAmmoByType, bool hasRecAmmo, bool hasRefill,
                      bool hasHasWeapon, bool hasGetCurWpn, bool hasHeldWpn, bool hasWpnGroup) {
    if (!valid(c.actor)) return;
    const std::uint32_t unarmed = joaat("WEAPON_UNARMED");
    if (!is_firearm_weapon(selectedHash) || selectedHash == 0xAFEF2A99u) {
        c.weaponIdx = -1;
        c.lastEquippedWeapon = 0;
        c.pendingEquipWeapon = 0;
        c.pendingEquipUntilMs = 0;
        if (hasSetWeapon) A::SET_CURRENT_PED_WEAPON(c.actor, unarmed, true, 0, false, false, 4);
        char msg[96];
        std::snprintf(msg, sizeof(msg), "%s: Unarmed", coop_menu::slot_tag(c.slotId));
        set_status(msg);
        return;
    }

    for (const auto weapon : collect_ped_weapons(c.actor, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn)) {
        remember_arsenal_weapon(c, weapon, c.activeLoadout);
    }
    std::uint32_t fallbackWpn = selectedHash;
    const char* label = weapon_display_name(selectedHash);
    for (const auto& lo : kCloneLoadouts) {
        if (lo.loadoutHash == selectedHash) {
            arm_clone(c, hasGiveCollection, lo.loadoutHash);
            fallbackWpn = lo.fallbackWeaponHash;
            label = lo.name;
            break;
        }
    }
    remember_arsenal_weapon(c, fallbackWpn, c.activeLoadout ? c.activeLoadout : loadout_for_weapon_group(fallbackWpn, hasWpnGroup));
    c.weaponIdx = 0;
    c.lastEquippedWeapon = fallbackWpn;
    c.pendingEquipWeapon = fallbackWpn;
    c.pendingEquipUntilMs = now + 6000; // Wait up to 6s for async loadout streaming and auto-equip best weapon
    if (hasSetWeapon) A::SET_CURRENT_PED_WEAPON(c.actor, fallbackWpn, true, 0, false, false, 4);
    grant_ammo_to_ped(c.actor, fallbackWpn, hasSetAmmoByType, hasRecAmmo, hasRefill);
    char msg[96];
    std::snprintf(msg, sizeof(msg), "%s: %s", coop_menu::slot_tag(c.slotId), label);
    set_status(msg);
}

std::vector<coop_menu::WeaponChoice> build_clone_weapon_choices(const CloneSlot&, Ref,
                                                                bool, bool, bool, bool) {
    std::vector<coop_menu::WeaponChoice> choices;
    choices.push_back({joaat("WEAPON_UNARMED"), "Unarmed"});
    for (const auto& lo : kCloneLoadouts) {
        choices.push_back({lo.loadoutHash, lo.name});
    }
    return choices;
}

int copy_weapons_from_protagonist(Ref player, CloneSlot& c, std::uint64_t now,
                                  bool hasGiveCollection, bool hasHasWeapon, bool hasSetWeapon,
                                  bool hasGetCurWpn, bool hasBestWpn, bool hasHeldWpn, bool hasWpnGroup,
                                  bool hasSetAmmoByType, bool hasRecAmmo, bool hasRefill) {
    if (!valid(player) || !valid(c.actor) || !A::DOES_ENTITY_EXIST(c.actor)) return 0;
    const auto protWeapons = collect_ped_weapons(player, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn);
    const std::uint32_t primaryWpn = !protWeapons.empty() ? protWeapons.front() : 0x5875B5DCu;
    const std::uint32_t matchingLoadout = loadout_for_weapon_group(primaryWpn, hasWpnGroup);
    for (const auto weapon : collect_ped_weapons(c.actor, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn)) {
        remember_arsenal_weapon(c, weapon, c.activeLoadout);
    }
    arm_clone(c, hasGiveCollection, matchingLoadout);

    for (const std::uint32_t hash : protWeapons) {
        remember_arsenal_weapon(c, hash, loadout_for_weapon_group(hash, hasWpnGroup));
    }
    remember_arsenal_weapon(c, primaryWpn, matchingLoadout);
    c.lastEquippedWeapon = primaryWpn;
    c.pendingEquipWeapon = primaryWpn;
    c.pendingEquipUntilMs = now + 6000;
    if (c.weaponIdx < 0) c.weaponIdx = 0;
    if (hasSetWeapon) A::SET_CURRENT_PED_WEAPON(c.actor, primaryWpn, true, 0, false, false, 4);
    grant_ammo_to_ped(c.actor, primaryWpn, hasSetAmmoByType, hasRecAmmo, hasRefill);
    return static_cast<int>(protWeapons.size());
}

// A zero target puts the weapon away.
// Whether the game draws a gun by itself when it is only asked to: P1 puts one away and takes the other, and P2's used to
// jump into his hand. If it never comes that way it is forced as before.
struct DrawTry {
    static constexpr std::uint64_t kWaitMs = 1100;
    int works = 0, fails = 0;
    bool use() const { return fails < 3 || fails <= works; }
};
DrawTry g_draws;
bool draws_shown(const CloneSlot& c) { return c.device == InputDevice::Keyboard && g_draws.use() && !valid(c.brawl.target); }

void equip_arsenal_weapon(CloneSlot& c, std::uint32_t target, int index, const std::vector<std::uint32_t>& owned,
                          bool hasGiveCollection, bool hasSetWeapon, bool hasWpnGroup, std::uint64_t now) {
    if (c.lastEquippedWeapon != target) c.previousWeapon = c.lastEquippedWeapon;
    c.weaponIdx = index;
    c.lastEquippedWeapon = target;
    c.pendingEquipWeapon = target;
    c.pendingEquipUntilMs = 0;
    if (target && std::find(owned.begin(), owned.end(), target) == owned.end()) {
        const auto saved = std::find_if(c.arsenal.begin(), c.arsenal.end(), [target](const auto& entry) {
            return entry.weaponHash == target;
        });
        const auto loadout = saved != c.arsenal.end() && saved->loadoutHash ?
            saved->loadoutHash : loadout_for_weapon_group(target, hasWpnGroup);
        if (c.activeLoadout != loadout) arm_clone(c, hasGiveCollection, loadout);
        c.pendingEquipUntilMs = now + 6000;
    }
    if (hasSetWeapon) {
        A::SET_CURRENT_PED_WEAPON(c.actor, target ? target : joaat("WEAPON_UNARMED"), !draws_shown(c), 0, false, false, draws_shown(c) ? 0 : 4);
    }

    char msg[96];
    std::snprintf(msg, sizeof(msg), "%s: %s", coop_menu::slot_tag(c.slotId), weapon_display_name(target));
    set_status(msg);
}

void cycle_clone_weapon(CloneSlot& c, bool hasGiveCollection,
                        bool hasHasWeapon, bool hasSetWeapon, bool hasGetCurWpn,
                        bool hasBestWpn, bool hasHeldWpn, bool driverFirearms = false, bool hasWpnGroup = false,
                        std::uint64_t now = 0, int step = 1) {
    if (!valid(c.actor)) return;
    if (!c.armed) arm_clone(c, hasGiveCollection);

    const auto owned = collect_ped_weapons(c.actor, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn);
    for (const auto weapon : owned) remember_arsenal_weapon(c, weapon, c.activeLoadout);
    auto choices = arsenal_cycle_order(c, owned);

    if (driverFirearms && hasWpnGroup) {
        std::vector<std::uint32_t> firearms, sidearms;
        for (const auto weapon : choices) {
            const auto group = A::GET_WEAPONTYPE_GROUP(weapon);
            if (group == joaat("GROUP_MELEE") || group == joaat("GROUP_THROWN")) continue;
            firearms.push_back(weapon);
            if (group == joaat("GROUP_PISTOL") || group == joaat("GROUP_SMG")) sidearms.push_back(weapon);
        }
        choices = sidearms.empty() ? std::move(firearms) : std::move(sidearms);
    }
    if (choices.empty()) {
        set_status("Loading clone weapons");
        return;
    }

    const auto current = c.weaponIdx >= 0 && is_firearm_weapon(c.lastEquippedWeapon) ?
        c.lastEquippedWeapon : clone_current_weapon(c.actor, hasGetCurWpn, hasHeldWpn);
    const auto it = std::find(choices.begin(), choices.end(), current);
    const int count = static_cast<int>(choices.size());
    int next = it != choices.end() ? static_cast<int>(it - choices.begin()) + step : step > 0 ? 0 : count - 1;
    // Unarmed sits between the last weapon and the first. Drivers skip it.
    if (next >= count) next = driverFirearms ? 0 : -1;
    else if (next < 0 && driverFirearms) next = count - 1;
    equip_arsenal_weapon(c, next < 0 ? 0 : choices[static_cast<std::size_t>(next)], next, owned,
                         hasGiveCollection, hasSetWeapon, hasWpnGroup, now);
}

// Known weapons first, then the engine group for anything else.
coop_keyboard::WeaponSlot weapon_slot(std::uint32_t hash, bool hasWpnGroup) {
    using Slot = coop_keyboard::WeaponSlot;
    if (const auto* weapon = coop_weapons::find(hash)) return weapon->slot;
    if (!hasWpnGroup || !is_firearm_weapon(hash)) return Slot::None;
    static const std::pair<std::uint32_t, Slot> groups[]{
        {joaat("GROUP_PISTOL"), Slot::Pistol}, {joaat("GROUP_REVOLVER"), Slot::Pistol},
        {joaat("GROUP_STUNGUN"), Slot::Pistol}, {joaat("GROUP_SMG"), Slot::Smg},
        {joaat("GROUP_SHOTGUN"), Slot::Shotgun}, {joaat("GROUP_RIFLE"), Slot::Rifle},
        {joaat("GROUP_SNIPER"), Slot::Sniper}, {joaat("GROUP_HEAVY"), Slot::Heavy},
        {joaat("GROUP_LAUNCHER"), Slot::Heavy}, {joaat("GROUP_MG"), Slot::Heavy},
        {joaat("GROUP_MELEE"), Slot::Melee}, {joaat("GROUP_THROWN"), Slot::Thrown},
    };
    const auto group = A::GET_WEAPONTYPE_GROUP(hash);
    for (const auto& [key, slot] : groups) {
        if (key == group) return slot;
    }
    return Slot::None;
}

void show_notice(CloneSlot& c, std::string text, std::uint64_t now) {
    c.notice = std::move(text);
    c.noticeUntilMs = now + 1600;
}

bool seated_firearm_fallback(std::uint32_t current);

// What the character holds right now, fists included.
std::uint32_t real_weapon(Ref ped, bool hasGetCurWpn) {
    std::uint32_t weapon = 0;
    if (!hasGetCurWpn || !A::GET_CURRENT_PED_WEAPON(ped, shvi_p2u(&weapon), 0, false) || !dispatched()) return 0;
    return weapon;
}

bool is_fists(std::uint32_t weapon, bool hasWpnGroup) {
    if (seated_firearm_fallback(weapon)) return true;
    static const std::uint32_t unarmed = joaat("GROUP_UNARMED");
    return !coop_weapons::find(weapon) && hasWpnGroup && A::GET_WEAPONTYPE_GROUP(weapon) == unarmed;
}

std::uint32_t slot_group(coop_keyboard::WeaponSlot slot) {
    using Slot = coop_keyboard::WeaponSlot;
    switch (slot) {
        case Slot::Unarmed: return joaat("GROUP_UNARMED");
        case Slot::Pistol: return joaat("GROUP_PISTOL");
        case Slot::Smg: return joaat("GROUP_SMG");
        case Slot::Shotgun: return joaat("GROUP_SHOTGUN");
        case Slot::Rifle: return joaat("GROUP_RIFLE");
        case Slot::Sniper: return joaat("GROUP_SNIPER");
        case Slot::Heavy: return joaat("GROUP_HEAVY");
        case Slot::Melee: return joaat("GROUP_MELEE");
        case Slot::Thrown: return joaat("GROUP_THROWN");
        default: return 0;
    }
}

struct EquipNatives {
    bool give = false, set = false, current = false, group = false, bestInGroup = false;
};

// The weapon of this kind the character really owns, or zero.
std::uint32_t owned_in_slot(Ref ped, coop_keyboard::WeaponSlot slot, const EquipNatives& natives) {
    const auto group = natives.bestInGroup ? slot_group(slot) : 0;
    if (!group) return 0;
    for (const bool any : {false, true}) {
        const auto weapon = A::_GET_BEST_PED_WEAPON_IN_GROUP(ped, group, any, true);
        if (dispatched() && weapon) return weapon;
    }
    return 0;
}

void begin_equip(CloneSlot& c, bool hasWpnGroup, std::uint64_t now) {
    const auto target = c.lastEquippedWeapon;
    c.equip = {};
    c.equip.active = true;
    c.equip.target = target;
    c.equip.slot = target ? weapon_slot(target, hasWpnGroup) : coop_keyboard::WeaponSlot::Unarmed;
    const auto saved = std::find_if(c.arsenal.begin(), c.arsenal.end(), [target](const auto& entry) {
        return entry.weaponHash == target;
    });
    if (target) c.equip.loadout = saved != c.arsenal.end() && saved->loadoutHash ? saved->loadoutHash
                                                                                 : loadout_for_weapon_group(target, hasWpnGroup);
    c.equip.startedMs = now;
    c.equip.shown = draws_shown(c);
    c.equip.nextMs = now + (c.equip.shown ? 60 : 350);
    c.fists = !target;
    // Repeating the request every tick restarts the draw animation and never lets it finish.
    c.pendingEquipUntilMs = 0;
}

void log_equip(const CloneSlot& c, const char* result, std::uint32_t holding) {
    char line[160];
    std::snprintf(line, sizeof(line), "story_probe: %s equip %s wanted=%08X (%s) holding=%08X tries=%d",
                  coop_menu::slot_tag(c.slotId), result, c.equip.target, coop_keyboard::slot_name(c.equip.slot), holding, c.equip.tries);
    shvi::api()->log(line);
}

void update_equip(CloneSlot& c, const EquipNatives& natives, std::uint64_t now) {
    auto& e = c.equip;
    if (!e.active || now < e.nextMs) return;
    const auto holding = real_weapon(c.actor, natives.current);
    const bool wantsFists = !e.target;
    const bool sameKind = e.slot != coop_keyboard::WeaponSlot::None && weapon_slot(holding, natives.group) == e.slot;
    // After asking for the loadout, any weapon of the right kind is the one it came with.
    if (wantsFists ? is_fists(holding, natives.group) : holding == e.target || (sameKind && e.tries >= 2)) {
        log_equip(c, "ok", holding);
        if (std::exchange(e.shown, false)) {
            ++g_draws.works;
            static int lines = 0;
            if (++lines <= 20) {
                char line[96];
                std::snprintf(line, sizeof(line), "story_probe: P2 drew it by himself, in his hand after %llu ms", static_cast<unsigned long long>(now - e.startedMs));
                shvi::api()->log(line);
            }
        }
        if (!wantsFists && holding != e.target) {
            remember_arsenal_weapon(c, holding, e.loadout);
            c.lastEquippedWeapon = holding;
            show_notice(c, weapon_display_name(holding), now);
        }
        e.active = false;
        return;
    }
    if (e.shown) {
        e.nextMs = now + 40;
        if (now - e.startedMs < (c.wasAiming ? DrawTry::kWaitMs / 2 : DrawTry::kWaitMs)) return;
        e.shown = false;
        ++g_draws.fails;
        shvi::api()->log("story_probe: P2 did not draw it by himself, it is put into his hand");
    }
    if (e.tries >= 9) {
        log_equip(c, "FAILED", holding);
        e.active = false;
        if (wantsFists) return; // The fists flag still keeps the gun from being used.
        show_notice(c, std::string(weapon_display_name(e.target)) + " is not available", now);
        const bool empty = is_fists(holding, natives.group);
        c.lastEquippedWeapon = empty ? 0 : holding;
        c.weaponIdx = empty ? -1 : 0;
        const auto target = e.target;
        c.arsenal.erase(std::remove_if(c.arsenal.begin(), c.arsenal.end(), [target](const auto& entry) {
            return entry.weaponHash == target;
        }), c.arsenal.end());
        return;
    }
    ++e.tries;
    e.nextMs = now + 450;
    if (e.tries == 2 && !wantsFists && natives.give) {
        arm_clone(c, true, e.loadout); // Streams in over the next tries.
        return;
    }
    // The game did not hand out that one. Another set with the same kind of gun, and then the plain one from its missions.
    if (e.tries == 5 && !wantsFists && natives.give) {
        std::uint32_t other = e.slot == coop_keyboard::WeaponSlot::Rifle ? 0x17F4910Cu : 0; // LO_MISSION_DEFAULT_CARBINE
        for (const auto& set : kCloneLoadouts)
            if (set.loadoutHash != e.loadout && weapon_slot(set.fallbackWeaponHash, natives.group) == e.slot) {
                other = set.loadoutHash;
                break;
            }
        if (other) {
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: %s equip: %08X did not bring a %s, trying %08X", coop_menu::slot_tag(c.slotId), e.loadout, coop_keyboard::slot_name(e.slot), other);
            shvi::api()->log(line);
            arm_clone(c, true, other);
            return;
        }
    }
    if (!natives.set) return;
    const auto owned = owned_in_slot(c.actor, e.slot, natives);
    const auto weapon = e.tries > 1 && owned ? owned : wantsFists ? (owned ? owned : joaat("WEAPON_UNARMED")) : e.target;
    A::SET_CURRENT_PED_WEAPON(c.actor, weapon, true, 0, false, false, e.tries % 2 ? 4 : 0);
}

bool is_combat_candidate(Ref target, Ref self, Ref player, const std::vector<CloneSlot>& clones,
                         bool friendlyFireEnabled, bool humansOnly);
std::vector<Ref> combat_candidates(Ref player, const std::vector<CloneSlot>& clones, bool friendlyFireEnabled);

Vec3 level_gun(CloneSlot& c, std::uint32_t weapon, Vec3 from, Vec3 at, bool rests, bool hasWpnEnt, bool bones, std::uint64_t now);

// Remembers which gun nearby people carried, so it can be taken from them once they are down.
struct GunSpotter {
    struct Carrier {
        Ref ped{};
        std::uint32_t weapon = 0;
    };
    std::vector<Carrier> carriers;
    std::vector<Ref> taken;
    std::uint64_t nextMs = 0;
    std::optional<Carrier> offer; // A body in reach with a gun to take.

    void update(Vec3 at, Ref self, Ref player, const std::vector<CloneSlot>& clones, bool humansOnly, std::uint64_t now) {
        if (now < nextMs || !finite(at)) return;
        nextMs = now + 300;
        offer.reset();
        float nearest = 2.2f;
        for (const Ref ped : combat_candidates(player, clones, false)) {
            if (!is_combat_candidate(ped, self, player, clones, false, humansOnly)) continue;
            const Vec3 there = A::GET_ENTITY_COORDS(ped, false);
            const float distance = finite(there) ? std::hypot(there.x - at.x, there.y - at.y) : 1e9f;
            if (distance > 40.0f) continue;
            const auto known = std::find_if(carriers.begin(), carriers.end(), [&](const Carrier& c) { return same(c.ped, ped); });
            const auto held = real_weapon(ped, true);
            const auto* gun = coop_weapons::find(held);
            const bool useful = gun && gun->slot != coop_keyboard::WeaponSlot::Thrown;
            if (known != carriers.end()) {
                if (useful) known->weapon = held;
            } else if (useful) {
                if (carriers.size() >= 48) carriers.erase(carriers.begin());
                carriers.push_back({ped, held});
            }
            if (distance >= nearest || std::fabs(there.z - at.z) > 1.8f || !A::IS_ENTITY_DEAD(ped)) continue;
            const auto carrier = std::find_if(carriers.begin(), carriers.end(), [&](const Carrier& c) { return same(c.ped, ped); });
            if (carrier == carriers.end() || std::any_of(taken.begin(), taken.end(), [&](Ref t) { return same(t, ped); })) continue;
            nearest = distance;
            offer = *carrier;
        }
    }

    std::uint32_t take() {
        if (!offer) return 0;
        const auto weapon = offer->weapon;
        if (taken.size() >= 48) taken.erase(taken.begin());
        taken.push_back(offer->ped);
        offer.reset();
        return weapon;
    }
};

// The gun P1 dropped lies there as a pickup. Take it away, so that there is only one of it.
void remove_dropped_gun(Vec3 at, bool hasPickupObjExist, bool hasIsAttached, bool hasSetMission, bool hasDeleteObj) {
    if (!hasPickupObjExist || !hasDeleteObj) return;
    std::array<Ref, 128> objects{};
    const int n = objects_near(at, 0.0f, 4.0f, objects.data(), 48);
    Ref nearest{};
    float best = 3.0f * 3.0f;
    for (int i = 0; i < n && i < static_cast<int>(objects.size()); ++i) {
        const Ref object = objects[i];
        if (!valid(object) || !A::DOES_ENTITY_EXIST(object) || !A::DOES_PICKUP_OBJECT_EXIST(object)) continue;
        if (hasIsAttached && A::IS_ENTITY_ATTACHED(object)) continue;
        const Vec3 there = A::GET_ENTITY_COORDS(object, true);
        if (!finite(there) || dist_sq(there, at) >= best) continue;
        best = dist_sq(there, at);
        nearest = object;
    }
    if (!valid(nearest)) return;
    if (hasSetMission) A::SET_ENTITY_AS_MISSION_ENTITY(nearest, true, true);
    A::DELETE_OBJECT(shvi_p2u(&nearest));
}

// Lets P2 speak with his character's own voice. How this game wants the request filled in is not
// documented, so it starts with the least and stops at the first form that makes a sound.
class Voice {
public:
    enum class Mood { Friendly, Fighting, Rude };
    static constexpr char setting[] = "p2_voice";
    bool enabled = true, supported = false, proven = false;

    // False when this character has nothing to say. `begin` runs right before the first untested calls.
    template <typename Begin>
    bool say(Ref actor, Mood mood, std::uint64_t now, const Begin& begin) {
        if (!enabled || !supported || now < quietUntilMs_ || listenUntilMs_) return false;
        if (!same(actor, checkedFor_)) check(actor);
        if (form_ >= kForms) { // Words do not work here. A shout may.
            if (mood == Mood::Friendly || !canShout) return false;
            log_first_use("P2's shout");
            A::PLAY_PAIN(actor, mood == Mood::Rude ? 7 : 8, 0.0f, false, false);
            quietUntilMs_ = now + 1200;
            return true;
        }
        const auto& lines = known_[static_cast<std::size_t>(mood)];
        if (lines.empty()) return false;
        if (!proven) begin();
        log_first_use("P2's voice");
        next_ = (next_ + 1 + static_cast<std::size_t>(std::rand()) % lines.size()) % lines.size();
        speaker_ = actor;
        said_ = lines[next_];
        request(now);
        return true;
    }

    // Tries the ways to ask one after the other, so one key press finds out.
    void update(std::uint64_t now) {
        if (!listenUntilMs_) return;
        const bool there = A::DOES_ENTITY_EXIST(speaker_);
        const bool heard = there && A::IS_ANY_SPEECH_PLAYING(speaker_) && dispatched();
        if (!heard && now < listenUntilMs_) return;
        listenUntilMs_ = 0;
        if (proven) return;
        char line[128];
        std::snprintf(line, sizeof(line), "story_probe: P2's voice, form %d, %s: %s, %s", form_, said_,
                      accepted_ ? "accepted" : "turned down", heard ? "heard" : "silent");
        shvi::api()->log(line);
        if (heard) proven = true;
        else if (++form_ < kForms && there) request(now);
    }
    bool gave_up() const { return form_ >= kForms; }
    bool canShout = false, canPrepare = false;

private:
    static constexpr int kForms = 4;
    static constexpr std::array<std::array<const char*, 10>, 3> kLines{{
        {"GENERIC_HI", "GENERIC_HOWS_IT_GOING", "GENERIC_THANKS", "GENERIC_CHEER", "CHAT_STATE", "GENERIC_YES", "CHAT_RESP", "GENERIC_BYE",
         "GENERIC_WHATEVER", "APOLOGY_NO_TROUBLE"},
        {"GENERIC_WAR_CRY", "FIGHT", "CHALLENGE_THREATEN", "GENERIC_CURSE_HIGH", "PROVOKE_GENERIC", "GENERIC_CURSE_MED", "RELOADING", "COVER_ME",
         "TAKE_COVER", "GET_HIM"},
        {"GENERIC_INSULT_HIGH", "GENERIC_INSULT_MED", "GENERIC_FUCK_YOU", "GENERIC_FUCK_OFF", "GENERIC_INSULT", "GENERIC_CURSE_HIGH", "BUMP",
         "PROVOKE_GENERIC", "GENERIC_CURSE_MED", "WON_DISPUTE"},
    }};

    // The layout this engine family uses: line, voice, variation, manner, listener, then three switches.
    void request(std::uint64_t now) {
        // More room than any known layout needs, all zero apart from what is set.
        alignas(16) static std::uint64_t request[32];
        std::fill(std::begin(request), std::end(request), 0);
        request[0] = reinterpret_cast<std::uintptr_t>(said_);
        if (form_ != 2) request[2] = 1;
        request[3] = form_ == 1 ? joaat("SPEECH_PARAMS_FORCE_SHOUTED") : joaat("SPEECH_PARAMS_FORCE");
        request[5] = request[6] = request[7] = 1;
        if (form_ == 3 && canPrepare) { // This game can also get a line ready first and play it by its number.
            const auto id = A::_CREATE_NEW_SCRIPTED_PED_AMBIENT_SPEECH(speaker_, shvi_p2u(&request));
            accepted_ = dispatched() && id != 0 && static_cast<int>(id) != -1;
            if (accepted_) A::_PLAY_SOUND_FROM_SCRIPTED_PED_AMBIENT_SPEECH(static_cast<int>(id));
        } else {
            accepted_ = A::PLAY_PED_AMBIENT_SPEECH_NATIVE(speaker_, shvi_p2u(&request)) && dispatched();
        }
        quietUntilMs_ = now + 900;
        listenUntilMs_ = now + 500;
    }

    void check(Ref actor) {
        checkedFor_ = actor;
        std::size_t found = 0;
        for (std::size_t mood = 0; mood < kLines.size(); ++mood) {
            known_[mood].clear();
            for (const char* name : kLines[mood])
                if (A::DOES_CONTEXT_EXIST_FOR_THIS_PED(actor, joaat(name), false) && dispatched()) known_[mood].push_back(name);
            found += known_[mood].size();
        }
        // An engine that denies everything may just not answer. The common names are worth a try.
        if (!found) for (std::size_t mood = 0; mood < kLines.size(); ++mood) known_[mood].assign(kLines[mood].begin(), kLines[mood].begin() + 2);
        char line[128];
        std::snprintf(line, sizeof(line), "story_probe: P2's voice knows %zu friendly, %zu fighting, %zu rude lines%s",
                      known_[0].size(), known_[1].size(), known_[2].size(), found ? "" : " (guessed)");
        shvi::api()->log(line);
    }

    std::array<std::vector<const char*>, 3> known_;
    Ref checkedFor_{}, speaker_{};
    const char* said_ = "";
    std::size_t next_ = 0;
    int form_ = 0;
    bool accepted_ = false;
    std::uint64_t quietUntilMs_ = 0, listenUntilMs_ = 0;
};

// Puts a gun in the character's hands: this model when a known weapon set has it, otherwise its kind.
void take_gun(CloneSlot& c, std::uint32_t weapon, bool hasGiveCollection, bool hasSetWeapon, bool hasWpnGroup, std::uint64_t now) {
    log_first_use("taking a gun");
    remember_arsenal_weapon(c, weapon, loadout_for_weapon_group(weapon, hasWpnGroup));
    const auto entry = std::find_if(c.arsenal.begin(), c.arsenal.end(), [&](const auto& item) { return item.weaponHash == weapon; });
    if (entry == c.arsenal.end()) return;
    equip_arsenal_weapon(c, weapon, static_cast<int>(entry - c.arsenal.begin()), {}, hasGiveCollection, hasSetWeapon, hasWpnGroup, now);
    begin_equip(c, hasWpnGroup, now);
}

// Number keys: go straight to a kind of weapon, and step through that kind when pressed again.
void select_clone_weapon_slot(CloneSlot& c, coop_keyboard::WeaponSlot slot, bool hasGiveCollection,
                              bool hasHasWeapon, bool hasSetWeapon, bool hasGetCurWpn,
                              bool hasBestWpn, bool hasHeldWpn, bool hasWpnGroup, std::uint64_t now,
                              bool hasBestInGroup = false) {
    if (!valid(c.actor) || slot == coop_keyboard::WeaponSlot::None) return;
    if (!c.armed) arm_clone(c, hasGiveCollection);
    auto owned = collect_ped_weapons(c.actor, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn);
    if (hasHasWeapon) {
        // Pickups can be anything, so ask about every weapon of this kind.
        for (const auto& weapon : coop_weapons::catalog) {
            if (weapon.slot == slot && A::HAS_PED_GOT_WEAPON(c.actor, weapon.hash, 0, false)) push_unique_weapon(owned, weapon.hash);
        }
    }
    if (slot != coop_keyboard::WeaponSlot::Unarmed) {
        push_unique_weapon(owned, owned_in_slot(c.actor, slot, {hasGiveCollection, hasSetWeapon, hasGetCurWpn, hasWpnGroup, hasBestInGroup}));
    }
    for (const auto weapon : owned) remember_arsenal_weapon(c, weapon, c.activeLoadout);
    if (slot == coop_keyboard::WeaponSlot::Unarmed) {
        equip_arsenal_weapon(c, 0, -1, owned, hasGiveCollection, hasSetWeapon, hasWpnGroup, now);
        begin_equip(c, hasWpnGroup, now);
        show_notice(c, "Unarmed", now);
        return;
    }
    const auto order = arsenal_cycle_order(c, owned);
    std::vector<std::uint32_t> choices;
    for (const auto weapon : order) {
        if (weapon_slot(weapon, hasWpnGroup) == slot) choices.push_back(weapon);
    }
    if (choices.empty()) {
        show_notice(c, std::string("No ") + coop_keyboard::slot_name(slot), now);
        return;
    }
    // Go by what is really in hand. The last request may not have worked.
    auto current = c.weaponIdx >= 0 ? c.lastEquippedWeapon : 0u;
    if (hasGetCurWpn && !c.equip.active) {
        const auto holding = real_weapon(c.actor, true);
        current = is_fists(holding, hasWpnGroup) ? 0 : holding;
    }
    auto& remembered = c.slotWeapon[static_cast<std::size_t>(slot)];
    std::size_t pick = 0;
    if (const auto held = std::find(choices.begin(), choices.end(), current); held != choices.end()) {
        pick = (static_cast<std::size_t>(held - choices.begin()) + 1) % choices.size();
    } else if (const auto last = std::find(choices.begin(), choices.end(), remembered); last != choices.end()) {
        pick = static_cast<std::size_t>(last - choices.begin());
    }
    remembered = choices[pick];
    show_notice(c, weapon_display_name(remembered), now);
    if (remembered == current) return;
    const auto index = static_cast<int>(std::find(order.begin(), order.end(), remembered) - order.begin());
    equip_arsenal_weapon(c, remembered, index, owned, hasGiveCollection, hasSetWeapon, hasWpnGroup, now);
    begin_equip(c, hasWpnGroup, now);
}

void swap_to_last_weapon(CloneSlot& c, bool hasGiveCollection, bool hasHasWeapon, bool hasSetWeapon, bool hasGetCurWpn,
                         bool hasBestWpn, bool hasHeldWpn, bool hasWpnGroup, std::uint64_t now) {
    if (!valid(c.actor) || c.previousWeapon == c.lastEquippedWeapon) return;
    const auto owned = collect_ped_weapons(c.actor, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn);
    equip_arsenal_weapon(c, c.previousWeapon, c.previousWeapon ? 0 : -1, owned,
                         hasGiveCollection, hasSetWeapon, hasWpnGroup, now);
    begin_equip(c, hasWpnGroup, now);
    show_notice(c, weapon_display_name(c.lastEquippedWeapon), now);
}

bool is_live_clone_target(Ref ped, const std::vector<CloneSlot>& clones) {
    return valid(ped) && std::any_of(clones.begin(), clones.end(), [ped](const CloneSlot& clone) {
        return same(ped, clone.actor) && !detaching(ped);
    });
}

bool team_aim(Ref target, Ref player, const std::vector<CloneSlot>& clones, bool enabled) {
    return enabled && valid(target) && (same(target, player) || is_live_clone_target(target, clones));
}

bool supports_player_aim(std::uint32_t weapon, bool hasGunCheck, bool hasBinocularCheck) {
    return is_firearm_weapon(weapon) && (!hasBinocularCheck || !A::_IS_WEAPON_BINOCULARS(weapon)) &&
           (!hasGunCheck || A::IS_WEAPON_A_GUN(weapon));
}

struct PlayerAimPose {
    std::optional<std::int32_t> active;
    std::uint32_t weapon = 0;
    std::uint64_t nextCheck = 0;

    void update(bool aiming, std::uint32_t current = 0, std::uint64_t now = 0, bool canCheck = false) {
        if (active && (!aiming || current != weapon)) {
            A::SET_PLAYER_SIMULATE_AIMING(*active, false);
            active.reset();
        }
        if (!aiming) return;
        if (!active) {
            active = A::GET_PLAYER_INDEX();
            weapon = current;
        } else {
            if (!canCheck || now < nextCheck) return;
            nextCheck = now + 400;
            if (A::IS_PLAYER_FREE_AIMING(*active)) return;
        }
        // Equipment changes and the initial draw can consume the first aim request.
        A::SET_PLAYER_SIMULATE_AIMING(*active, true);
        nextCheck = now + 400;
    }
};

bool seated_firearm_fallback(std::uint32_t current) {
    return !current || current == joaat("WEAPON_UNARMED") || current == 0xAFEF2A99u;
}

std::uint32_t resolve_passenger_firearm(Ref player, std::uint32_t current, std::uint32_t remembered,
                                       bool hasVehicleWeapon, bool hasBestWeapon, bool hasGunCheck = false) {
    const auto firearm = [hasGunCheck](std::uint32_t weapon) {
        return supports_player_aim(weapon, hasGunCheck, false);
    };
    if (!seated_firearm_fallback(current)) return firearm(current) ? current : 0;
    std::uint32_t vehicleWeapon = 0;
    if (hasVehicleWeapon && A::GET_CURRENT_PED_VEHICLE_WEAPON(player, shvi_p2u(&vehicleWeapon)) &&
        dispatched() && firearm(vehicleWeapon)) return vehicleWeapon;
    if (hasBestWeapon) {
        const auto best = A::GET_BEST_PED_WEAPON(player, false, true);
        if (dispatched() && firearm(best)) return best;
    }
    return firearm(remembered) ? remembered : 0;
}

// Corroborated by the control action table in build 1794606036.
constexpr std::uint32_t kCinematicCamControl = 0x620A6C5Eu;
constexpr std::uint32_t kInspectZoomControl = 0x53296B75u;
constexpr std::uint32_t kPassengerCombatControls[]{
    0xF84FA74Fu, 0x406ADFAEu, 0x07CE1E61u, // AIM, ACCURATE_AIM, ATTACK
    0xF8982F00u, 0x26A18F47u, 0xB3F388BCu, // INTERACT_LOCKON and variants
    0xD7CAFCEFu, 0xF4330038u, 0xEE2804D0u, 0x27AD4433u, // VEH_AIM/ATTACK, VEH_PASSENGER_AIM/ATTACK
    0x5572F386u, 0x1D71D7AAu, // VEH_CAR_ATTACK, VEH_FLY_ATTACK (leave VEH_GUN_LR/UD enabled for driver look)
    0x7ABC6A66u, 0xA5BDCD3Cu, 0x430593AAu, 0x6BE9C207u, 0x8A7B8833u, // SNIPER_ZOOM variants
};
constexpr std::uint32_t kOpenWeaponWheel = 0xAC4BD4F1u; // INPUT_OPEN_WHEEL_MENU

bool target_in_vehicle(Ref target, Ref targetVehicle, bool hasInVehicle) {
    return valid(targetVehicle) || (hasInVehicle && A::IS_PED_IN_ANY_VEHICLE(target, false, false, true));
}

bool is_combat_candidate(Ref target, Ref self, Ref player, const std::vector<CloneSlot>& clones,
                         bool friendlyFireEnabled, bool humansOnly) {
    if (!valid(target) || same(target, self) || detaching(target)) return false;
    if (same(target, player) && !friendlyFireEnabled) return false;
    for (const auto& clone : clones) {
        if (same(target, clone.actor) && !friendlyFireEnabled) return false;
    }
    return A::DOES_ENTITY_EXIST(target) && (!humansOnly || A::IS_PED_HUMAN(target));
}

void resolve_aim_direction(Ref self, float stickRight, float stickUp,
                           float camFx, float camFy, float camRx, float camRy,
                           bool hasForward, float& outDx, float& outDy) {
    if (std::hypot(stickRight, stickUp) > 0.25f) {
        float dx = camFx * stickUp + camRx * stickRight;
        float dy = camFy * stickUp + camRy * stickRight;
        const float len = std::hypot(dx, dy);
        if (len > 0.001f) {
            outDx = dx / len;
            outDy = dy / len;
            return;
        }
    }
    if (hasForward && valid(self)) {
        const Vec3 fwd = A::GET_ENTITY_FORWARD_VECTOR(self);
        if (finite(fwd)) {
            const float len = std::hypot(fwd.x, fwd.y);
            if (len > 0.001f) {
                outDx = fwd.x / len;
                outDy = fwd.y / len;
                return;
            }
        }
    }
    outDx = camFx;
    outDy = camFy;
}

bool is_valid_combat_target(Ref target, Ref self, Vec3 selfPos, float maxRange,
                            Ref player, const std::vector<CloneSlot>& clones, bool hasIsDead,
                            bool friendlyFireEnabled, bool humansOnly = true, Ref selfVehicle = {}) {
    if (!is_combat_candidate(target, self, player, clones, friendlyFireEnabled, humansOnly)) return false;
    if (hasIsDead && A::IS_ENTITY_DEAD(target)) return false;
    const Vec3 tp = A::GET_ENTITY_COORDS(target, true);
    if (!finite(tp)) return false;
    const float d = std::hypot(tp.x - selfPos.x, tp.y - selfPos.y);
    return d >= 0.4f && d <= maxRange &&
        (!valid(selfVehicle) || !same(A::GET_VEHICLE_PED_IS_USING(target, false), selfVehicle));
}

std::vector<Ref> combat_candidates(Ref player, const std::vector<CloneSlot>& clones, bool friendlyFireEnabled) {
    std::vector<Ref> peds(384); // All of them. The first 128 are mostly around P1, and whoever stood near a P2 far away was left out.
    const int count = shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size()));
    peds.resize(std::clamp(count, 0, static_cast<int>(peds.size())));
    if (friendlyFireEnabled) {
        const auto include = [&](Ref actor) {
            if (std::none_of(peds.begin(), peds.end(), [actor](Ref ped) { return same(ped, actor); })) {
                peds.push_back(actor);
            }
        };
        include(player);
        for (const auto& clone : clones) include(clone.actor);
    }
    return peds;
}

// P1's new locks prefer someone who can be hit. Set once the native is known to exist.
bool g_playerPrefersSight = false;

Ref find_combat_target(Ref self, Vec3 selfPos, float aimDx, float aimDy, float maxRange,
                       Ref player, const std::vector<CloneSlot>& clones, bool hasIsDead,
                       bool friendlyFireEnabled, Ref excludeTarget = {}, bool humansOnly = true, Ref selfVehicle = {},
                       bool hasInVehicle = false) {
    Ref best{};
    float bestScore = 1e9f;
    for (const Ref p : combat_candidates(player, clones, friendlyFireEnabled)) {
        if (same(p, excludeTarget) || !is_combat_candidate(p, self, player, clones, friendlyFireEnabled, humansOnly)) continue;
        if (hasIsDead && A::IS_ENTITY_DEAD(p)) continue;
        Vec3 tp = A::GET_ENTITY_COORDS(p, true);
        if (!finite(tp)) continue;
        float ox = tp.x - selfPos.x;
        float oy = tp.y - selfPos.y;
        float d = std::hypot(ox, oy);
        if (d < 0.4f || d > maxRange) continue;
        float dot = clampf((ox * aimDx + oy * aimDy) / d, -1.0f, 1.0f);
        float angDeg = std::acos(dot) * (180.0f / kPi);
        // 50-degree forward cone at range, 360-degree close-range threat lock within 6m
        if (angDeg > 50.0f && d > 6.0f) continue;
        const Ref targetVehicle = valid(selfVehicle) ? A::GET_VEHICLE_PED_IS_USING(p, false) : Ref{};
        if (valid(targetVehicle) && same(targetVehicle, selfVehicle)) continue;
        const bool occupant = valid(selfVehicle) && target_in_vehicle(p, targetVehicle, hasInVehicle);
        float score = angDeg * 1.25f + (d + (occupant ? 12.0f : 0.0f)) * 1.15f;
        if (score < bestScore && g_playerPrefersSight && same(self, player) &&
            !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(self, p, true, true)) score += 30.0f;
        if (score < bestScore) {
            bestScore = score;
            best = p;
        }
    }
    return best;
}

Ref switch_aim_target_directional(Ref currentLock, int dir, Ref self, Vec3 selfPos,
                                  float camRx, float camRy, float maxRange,
                                  Ref player, const std::vector<CloneSlot>& clones, bool hasIsDead,
                                  bool friendlyFireEnabled, bool humansOnly = true, Ref selfVehicle = {},
                                  bool hasScreenCoord = false, bool hasInVehicle = false) {
    struct Candidate { float x; Ref ped; bool occupant; };
    std::vector<Candidate> candidates;
    for (const Ref p : combat_candidates(player, clones, friendlyFireEnabled)) {
        if (!is_combat_candidate(p, self, player, clones, friendlyFireEnabled, humansOnly)) continue;
        if (hasIsDead && A::IS_ENTITY_DEAD(p)) continue;
        const Vec3 tp = A::GET_ENTITY_COORDS(p, true);
        if (!finite(tp)) continue;
        const float ox = tp.x - selfPos.x;
        const float oy = tp.y - selfPos.y;
        const float d = std::hypot(ox, oy);
        if (d < 0.4f || d > maxRange) continue;
        const Ref targetVehicle = valid(selfVehicle) ? A::GET_VEHICLE_PED_IS_USING(p, false) : Ref{};
        if (valid(targetVehicle) && same(targetVehicle, selfVehicle)) continue;
        const bool occupant = valid(selfVehicle) && target_in_vehicle(p, targetVehicle, hasInVehicle);
        float screenX = ox * camRx + oy * camRy;
        if (hasScreenCoord) {
            float screenY = 0.0f;
            const Vec3 point{tp.x, tp.y, tp.z + 0.25f};
            if (!screen_coord(point, shvi_p2u(&screenX), shvi_p2u(&screenY)) ||
                !dispatched() || !(screenX >= 0.02f && screenX <= 0.98f && screenY >= 0.02f && screenY <= 0.98f)) continue;
        }
        candidates.push_back({screenX, p, occupant});
    }
    if (candidates.empty()) return {};
    // Keep vehicle occupants reachable when there is no alternative pedestrian.
    const auto pedestrians = std::count_if(candidates.begin(), candidates.end(), [](const Candidate& p) { return !p.occupant; });
    if (pedestrians >= 2) {
        candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [](const Candidate& p) {
            return p.occupant;
        }), candidates.end());
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.x != b.x) return a.x < b.x;
        return a.ped.lo != b.ped.lo ? a.ped.lo < b.ped.lo : a.ped.hi < b.ped.hi;
    });
    const auto current = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& p) {
        return same(currentLock, p.ped);
    });
    if (current == candidates.end()) {
        const auto onFoot = [](const Candidate& p) { return !p.occupant; };
        if (dir >= 0) {
            const auto first = std::find_if(candidates.begin(), candidates.end(), onFoot);
            return first != candidates.end() ? first->ped : candidates.front().ped;
        }
        const auto last = std::find_if(candidates.rbegin(), candidates.rend(), onFoot);
        return last != candidates.rend() ? last->ped : candidates.back().ped;
    }
    const auto count = static_cast<int>(candidates.size());
    const auto index = static_cast<int>(current - candidates.begin());
    return candidates[(index + (dir >= 0 ? 1 : -1) + count) % count].ped;
}

Ref update_aim_lock(Ref& currentLock, bool& stickHeld, Ref self, Vec3 selfPos,
                    float stickRight, float stickUp, float camFx, float camFy, float camRx, float camRy,
                    float maxRange, Ref player, const std::vector<CloneSlot>& clones,
                    bool hasForward, bool hasIsDead, bool friendlyFireEnabled, bool humansOnly,
                    float& outAimDx, float& outAimDy, int manualSwitchDir = 0, Ref selfVehicle = {},
                    bool hasScreenCoord = false, bool hasInVehicle = false) {
    resolve_aim_direction(self, stickRight, stickUp, camFx, camFy, camRx, camRy, hasForward, outAimDx, outAimDy);
    const bool lockValid = is_valid_combat_target(
        currentLock, self, selfPos, maxRange + 4.0f, player, clones, hasIsDead, friendlyFireEnabled, humansOnly, selfVehicle);
    const float magnitude = std::hypot(stickRight, stickUp);
    if (magnitude < 0.4f) stickHeld = false;
    const bool flick = magnitude > 0.72f && !stickHeld;
    if (flick) stickHeld = true;
    const int switchDir = manualSwitchDir ? manualSwitchDir :
        flick && std::fabs(stickRight) >= 0.55f ? (stickRight >= 0.0f ? 1 : -1) : 0;
    if (valid(selfVehicle) && switchDir) {
        const Ref switched = switch_aim_target_directional(lockValid ? currentLock : Ref{}, switchDir,
            self, selfPos, camRx, camRy, maxRange, player, clones, hasIsDead, friendlyFireEnabled,
            humansOnly, selfVehicle, hasScreenCoord, hasInVehicle);
        if (valid(switched) || lockValid) {
            if (valid(switched)) currentLock = switched;
            return currentLock;
        }
    }
    if (!lockValid) {
        currentLock = find_combat_target(
            self, selfPos, outAimDx, outAimDy, maxRange, player, clones, hasIsDead, friendlyFireEnabled, {}, humansOnly, selfVehicle, hasInVehicle);
        return currentLock;
    }
    if (manualSwitchDir != 0) {
        const Ref switched = switch_aim_target_directional(
            currentLock, manualSwitchDir, self, selfPos, camRx, camRy, maxRange, player, clones,
            hasIsDead, friendlyFireEnabled, humansOnly, selfVehicle);
        if (valid(switched)) {
            currentLock = switched;
        }
        return currentLock;
    }
    // Allow flicking the right stick left/right to switch to another target
    if (flick) {
        const Ref switched = std::fabs(stickRight) >= 0.55f
            ? switch_aim_target_directional(currentLock, stickRight >= 0.0f ? 1 : -1,
                                            self, selfPos, camRx, camRy, maxRange, player, clones,
                                            hasIsDead, friendlyFireEnabled, humansOnly, selfVehicle)
            : find_combat_target(self, selfPos, outAimDx, outAimDy, maxRange, player, clones,
                                 hasIsDead, friendlyFireEnabled, currentLock, humansOnly, selfVehicle, hasInVehicle);
        if (valid(switched)) {
            currentLock = switched;
        }
    }
    return currentLock;
}

struct MouseAim {
    coop_input::Cursor cursor{};
    float dx = 0.0f, dy = 0.0f; // World ground direction from the character to the cursor.
};

std::optional<MouseAim> resolve_mouse_aim(const std::optional<coop_input::Cursor>& cursor, Vec3 pos,
                                          float camFx, float camFy, float camRx, float camRy) {
    if (!cursor) return {};
    if (g_frameView) { // The crosshair is fixed and the camera turns.
        const float length = std::hypot(g_frameView->forward.x, g_frameView->forward.y);
        if (!(length > 0.001f)) return {};
        return MouseAim{*cursor, g_frameView->forward.x / length, g_frameView->forward.y / length};
    }
    const auto project = [](Vec3 at, coop_keyboard::Point& out) {
        return screen_coord(at, shvi_p2u(&out.x), shvi_p2u(&out.y)) && dispatched();
    };
    constexpr float kStep = 0.5f;
    coop_keyboard::GroundProjection screen;
    if (!project(pos, screen.origin) ||
        !project({pos.x + camRx * kStep, pos.y + camRy * kStep, pos.z}, screen.right) ||
        !project({pos.x + camFx * kStep, pos.y + camFy * kStep, pos.z}, screen.forward)) return {};
    const auto ground = coop_keyboard::ground_direction(screen, {cursor->x, cursor->y}, cursor->aspect);
    if (!ground) return {};
    return MouseAim{*cursor, camRx * ground->x + camFx * ground->y, camRy * ground->x + camFy * ground->y};
}

// Lock the person under the cursor, or one the cursor line nearly crosses. No lock
// means free aim along that line, so shots always go where the mouse points.
Ref find_mouse_target(const MouseAim& mouse, Ref currentLock, Ref self, Vec3 selfPos, float maxRange,
                      Ref player, const std::vector<CloneSlot>& clones, bool hasIsDead,
                      bool friendlyFireEnabled, bool humansOnly, bool hasSight,
                      float kCursorRadius = 0.11f, float kLineDegrees = 8.0f) { // Radius: fraction of the screen height.
    if (g_frameView) kCursorRadius = std::min(kCursorRadius, 0.05f); // A camera behind the shoulder can point precisely.
    Ref best{};
    float bestScore = 1e9f;
    for (const Ref ped : combat_candidates(player, clones, friendlyFireEnabled)) {
        if (!is_combat_candidate(ped, self, player, clones, friendlyFireEnabled, humansOnly)) continue;
        if (hasIsDead && A::IS_ENTITY_DEAD(ped)) continue;
        const Vec3 at = A::GET_ENTITY_COORDS(ped, true);
        if (!finite(at)) continue;
        const float ox = at.x - selfPos.x, oy = at.y - selfPos.y;
        const float distance = std::hypot(ox, oy);
        if (distance < 0.4f || distance > maxRange) continue;
        coop_keyboard::Point screen;
        if (!screen_coord(Vec3{at.x, at.y, at.z + 0.25f}, shvi_p2u(&screen.x), shvi_p2u(&screen.y)) ||
            !dispatched()) continue;
        float fromCursor = std::hypot((screen.x - mouse.cursor.x) * mouse.cursor.aspect, screen.y - mouse.cursor.y);
        if (g_frameView) { // Up close the crosshair can rest anywhere on the body.
            for (const float height : {-0.7f, -0.35f, 0.0f, 0.65f, 0.78f}) {
                coop_keyboard::Point part;
                if (g_frameView->project({at.x, at.y, at.z + height}, part.x, part.y))
                    fromCursor = std::min(fromCursor, std::hypot((part.x - mouse.cursor.x) * mouse.cursor.aspect, part.y - mouse.cursor.y));
            }
        }
        const float dot = clampf((ox * mouse.dx + oy * mouse.dy) / distance, -1.0f, 1.0f);
        const float degrees = std::acos(dot) * (180.0f / kPi);
        // People under the cursor always beat people along the line to it.
        float score = fromCursor;
        if (fromCursor > kCursorRadius) {
            if (degrees > kLineDegrees || g_frameView) continue;
            score = 1.0f + degrees / kLineDegrees + distance / maxRange;
        }
        if (same(ped, currentLock)) score -= 0.03f;
        if (score >= bestScore) continue;
        // Prefer someone who can be hit. Being behind a wall never rules a target out.
        if (hasSight && !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(self, ped, true, true)) score += fromCursor > kCursorRadius ? 0.5f : 0.06f;
        if (score < bestScore) {
            bestScore = score;
            best = ped;
        }
    }
    return best;
}

Ref update_mouse_lock(CloneSlot& c, const MouseAim& mouse, int switchDir, Vec3 selfPos, float camRx, float camRy,
                      float maxRange, Ref player, const std::vector<CloneSlot>& clones, bool hasIsDead,
                      bool friendlyFireEnabled, bool humansOnly, std::uint64_t now, bool hasSight = false) {
    const coop_keyboard::Point cursor{mouse.cursor.x, mouse.cursor.y};
    const bool lockValid = is_valid_combat_target(c.lastAimLock, c.actor, selfPos, maxRange + 4.0f, player, clones,
                                                  hasIsDead, friendlyFireEnabled, humansOnly);
    if (!lockValid) c.lastAimLock = {};
    if (switchDir) {
        const Ref switched = switch_aim_target_directional(c.lastAimLock, switchDir, c.actor, selfPos, camRx, camRy,
                                                           maxRange, player, clones, hasIsDead, friendlyFireEnabled, humansOnly);
        if (valid(switched)) {
            c.lastAimLock = switched;
            c.manualTarget.hold(cursor);
        }
        return c.lastAimLock;
    }
    if (c.manualTarget.holds(cursor, mouse.cursor.aspect) && lockValid) return c.lastAimLock;
    // Scanning every pedestrian each frame is wasted work. The aim direction itself is never throttled.
    if (lockValid && now < c.nextMouseScanMs) return c.lastAimLock;
    c.nextMouseScanMs = now + 50;
    c.lastAimLock = find_mouse_target(mouse, c.lastAimLock, c.actor, selfPos, maxRange, player, clones,
                                      hasIsDead, friendlyFireEnabled, humansOnly, hasSight);
    return c.lastAimLock;
}

// Point at the head to aim at the head. Anywhere else on the body keeps the torso.
std::optional<Vec3> mouse_head_point(const MouseAim& mouse, Ref target, Vec3 torso) {
    static const auto head = static_cast<std::int32_t>(joaat("skel_head"));
    const auto bone = A::GET_ENTITY_BONE_INDEX_BY_NAME(target, head);
    if (!dispatched() || bone < 0) return {};
    const Vec3 point = A::GET_WORLD_POSITION_OF_ENTITY_BONE(target, bone);
    if (!dispatched() || !finite(point) || dist_sq(point, torso) > 4.0f) return {};
    const auto from_cursor = [&](Vec3 at) {
        coop_keyboard::Point screen;
        if (!screen_coord(at, shvi_p2u(&screen.x), shvi_p2u(&screen.y)) || !dispatched()) return 1e9f;
        return std::hypot((screen.x - mouse.cursor.x) * mouse.cursor.aspect, screen.y - mouse.cursor.y);
    };
    const float distance = from_cursor(point);
    return distance < 0.05f && distance < from_cursor(torso) ? std::optional{point} : std::nullopt;
}

void update_hit_marker(coop_keyboard::HitMarker& marker, Ref lock, std::uint64_t lastShotMs, bool hasIsDead, std::uint64_t now) {
    const bool shooting = lastShotMs && now - lastShotMs < 700;
    const auto read = [&](Ref ped, int& health, bool& dead) {
        if (!A::DOES_ENTITY_EXIST(ped)) return false;
        health = A::GET_ENTITY_HEALTH(ped);
        if (!dispatched()) return false;
        dead = hasIsDead && A::IS_ENTITY_DEAD(ped);
        return true;
    };
    int health = 0;
    bool dead = false;
    // Finish with the last target first: the lock lets go the moment it dies.
    if (marker.tracking()) {
        if (read({marker.target[0], marker.target[1]}, health, dead)) marker.sample(health, dead, shooting, now);
        else marker.health = -1;
    }
    if (valid(lock) && read(lock, health, dead) && !dead) marker.aim_at(lock.lo, lock.hi, health);
}

void append_hit_marks(shvi::ui::DrawList& out, float x, float y, float aspect,
                      const coop_keyboard::HitMarker& marker, std::uint64_t now) {
    const bool kill = now < marker.killUntilMs;
    if (!kill && now >= marker.hitUntilMs) return;
    const shvi::ui::Color mark = kill ? shvi::ui::Color{255, 60, 50, 255} : shvi::ui::Color{255, 255, 255, 240};
    const float size = kill ? 0.0050f : 0.0036f;
    for (const float side : {-1.0f, 1.0f}) {
        for (const float end : {-1.0f, 1.0f}) {
            for (int step = 1; step <= 2; ++step) { // Two dots per corner read as a diagonal tick.
                const float reach = 0.0085f + size * 1.1f * static_cast<float>(step);
                out.push_back({shvi::ui::DrawCmd::Rect, x + side * reach / aspect - size * 0.5f / aspect,
                               y + end * reach - size * 0.5f, size / aspect, size, mark, {}});
            }
        }
    }
}

void append_mouse_crosshair(shvi::ui::DrawList& out, const CloneSlot& c, const coop_input::Cursor& cursor,
                            const std::string& ammo, std::uint64_t now, float open = 0.0f) {
    if (!c.wasAiming) {
        coop_menu::Menu::AppendDot(out, cursor.x, cursor.y, cursor.aspect);
    } else {
        // Closes in while the gun comes up, and turns red on somebody.
        const float up = c.aimedMs && now >= c.aimedMs ? std::min(static_cast<float>(now - c.aimedMs) / 200.0f, 1.0f) : 1.0f;
        const shvi::ui::Color color = valid(c.lastAimLock) ? shvi::ui::Color{255, 74, 66, 250} : shvi::ui::Color{250, 250, 252, 240};
        coop_menu::Menu::AppendReticle(out, cursor.x, cursor.y, color, ammo.c_str(), std::min(open + (1.0f - up) * (1.0f - up) * 0.8f, 1.2f), cursor.aspect, 0.25f + 0.75f * up);
    }
    append_hit_marks(out, cursor.x, cursor.y, cursor.aspect, c.hitMarker, now);
}

// Every key, in two columns, inside one half of the screen.
void append_key_help(shvi::ui::DrawList& out, const coop_keyboard::Bindings& bindings, shvi::ui::Color accent, coop_split::Rect place = {0.0f, 0.0f, 1.0f, 1.0f}) {
    using namespace shvi::ui;
    std::vector<std::pair<std::string, std::string>> rows;
    for (std::size_t i = 0; i < bindings.keys.size(); ++i) rows.emplace_back(coop_keyboard::key_name(bindings.keys[i]), coop_keyboard::defaults[i].label);
    rows.emplace_back("1 - 5", "Fists, pistol, SMG, shotgun, rifle");
    rows.emplace_back("6 - 9", "Sniper, heavy, melee, throwable");
    const std::size_t each = (rows.size() + 1) / 2;
    const float row = std::min(0.0250f, (place.h - 0.075f) / static_cast<float>(each)), column = 0.205f, width = column * 2.0f + 0.020f;
    const float height = row * static_cast<float>(each) + 0.046f, left = place.x + (place.w - width) * 0.5f, top = place.y + (place.h - height) * 0.5f;
    const float scale = std::min(0.25f, row * 10.4f);
    const coop_style::Painter paint{out};
    paint.round(left, top, width, height, 0.016f, {36, 20, 46, 236}, {13, 10, 21, 236}, 6);
    paint.words("P2 controls", left + 0.014f, top + 0.019f, 0.30f, coop_style::white, font::Bold);
    paint.rect(left + 0.014f + coop_style::width_of("P2 controls", 0.30f, font::Bold) + 0.008f, top + 0.0185f, width - 0.036f - coop_style::width_of("P2 controls", 0.30f, font::Bold), 0.0014f, accent);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const float x = left + 0.014f + column * static_cast<float>(i / each), y = top + 0.036f + row * (static_cast<float>(i % each) + 0.5f);
        paint.words(rows[i].first, x, y, scale, coop_style::mix(coop_style::pink, coop_style::orange, 0.6f), font::Bold);
        paint.words(rows[i].second, x + 0.050f, y, scale, coop_style::white);
    }
}

// P1's look aim. The gameplay camera rests tilted down by this much, which is a level shot.
constexpr float kLevelLookPitch = -0.20f;

Vec3 look_point(Vec3 from, float dx, float dy, float cameraPitch, float distance) {
    const float pitch = clampf(cameraPitch - kLevelLookPitch, -0.45f, 0.70f);
    return {from.x + dx * distance, from.y + dy * distance, from.z + 0.45f + std::tan(pitch) * distance};
}

// Works like the mouse: the crosshair sits where P1 looks and gently takes whoever is near it.
Ref update_look_lock(ProtagonistCombatState& state, Ref player, Vec3 pos, float dx, float dy, float cameraPitch,
                     const std::vector<CloneSlot>& clones, bool hasIsDead, bool friendlyFireEnabled, bool humansOnly,
                     bool hasSight, std::uint64_t now, coop_aim::Assist assist = coop_aim::Assist::Normal) {
    constexpr float kCrosshairDistance = 12.0f, kAspect = 16.0f / 9.0f;
    coop_input::Cursor cursor{0.0f, 0.0f, kAspect};
    const bool shown = screen_coord(look_point(pos, dx, dy, cameraPitch, kCrosshairDistance),
                                                            shvi_p2u(&cursor.x), shvi_p2u(&cursor.y)) && dispatched();
    if (!shown || !std::isfinite(cursor.x) || !std::isfinite(cursor.y)) {
        state.lookCursor.reset();
        state.aimLock = {};
        return {};
    }
    state.lookCursor = cursor;
    const bool lockValid = is_valid_combat_target(state.aimLock, player, pos, 49.0f, player, clones,
                                                  hasIsDead, friendlyFireEnabled, humansOnly);
    // Dropped someone: reach further for a moment to take the next one.
    if (!lockValid && valid(state.aimLock) && hasIsDead && A::DOES_ENTITY_EXIST(state.aimLock) && A::IS_ENTITY_DEAD(state.aimLock))
        state.magnet.snap(now, coop_aim::kNextTargetMs);
    if (lockValid && now < state.nextLookScanMs) return state.aimLock;
    state.nextLookScanMs = now + 50;
    const auto pull = coop_aim::pull(assist);
    const Ref found = find_mouse_target({cursor, dx, dy}, lockValid ? state.aimLock : Ref{}, player, pos, 45.0f, player, clones,
                                        hasIsDead, friendlyFireEnabled, humansOnly, hasSight, pull.radius, state.magnet.reach(pull, now));
    if (valid(found)) {
        state.magnet.found(dx, dy);
        state.aimLock = found;
        return found;
    }
    if (lockValid) {
        const Vec3 at = A::GET_ENTITY_COORDS(state.aimLock, true);
        const float off = finite(at) ? coop_aim::degrees_between(dx, dy, at.x - pos.x, at.y - pos.y) : 180.0f;
        if (state.magnet.keep(pull, dx, dy, off, now)) return state.aimLock;
    }
    state.aimLock = {};
    return {};
}

struct TraversalNatives {
    bool climb = false, jump = false, probe = false, cover = false;
    bool jumping = false, climbing = false, vaulting = false, falling = false;
    bool goingIntoCover = false, walkTo = false;

    bool active(Ref ped) const {
        return (jumping && A::IS_PED_JUMPING(ped)) || (climbing && A::IS_PED_CLIMBING(ped)) ||
               (vaulting && A::IS_PED_VAULTING(ped)) || (falling && A::IS_PED_FALLING(ped));
    }
};

struct Obstacle {
    Vec3 point{}, normal{};
};

// One horizontal line test. Used on key presses only, never every frame.
std::optional<Obstacle> probe_obstacle(Ref ped, Vec3 from, float dx, float dy, float reach) {
    constexpr int kWorldVehiclesObjects = 1 | 2 | 16;
    constexpr int kDefaultOptions = 7;
    const Vec3 to{from.x + dx * reach, from.y + dy * reach, from.z};
    const auto handle = A::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, kWorldVehiclesObjects, ped, kDefaultOptions);
    if (!dispatched() || !handle) return {};
    // Spare room behind each output: the build's metadata gives pointers without sizes.
    struct Output { Vec3 value{}; std::uint64_t spare[4]{}; } end, normal, entity;
    std::uint64_t hit[2]{};
    A::GET_SHAPE_TEST_RESULT(handle, shvi_p2u(&hit), shvi_p2u(&end), shvi_p2u(&normal), shvi_p2u(&entity), false);
    if (!dispatched() || !(hit[0] & 0xFF)) return {};
    Obstacle out{end.value, normal.value};
    if (finite(out.normal) && std::fabs(out.normal.z) > 0.7f) return {}; // A slope or a floor, not a wall.
    const float flat = std::hypot(out.normal.x, out.normal.y);
    out.normal = std::isfinite(flat) && flat > 0.3f ? Vec3{out.normal.x / flat, out.normal.y / flat, 0.0f}
                                                    : Vec3{-dx, -dy, 0.0f};
    if (!finite(out.point) || dist_sq(out.point, from) > (reach + 0.3f) * (reach + 0.3f)) out.point = to;
    return out;
}

// Free fraction of a line, 1 when nothing solid is in the way. For P2's camera and shots.
float probe_free(Ref ignore, coop_split::Point3 from, coop_split::Point3 to, int flags) {
    const auto handle = A::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(Vec3{from.x, from.y, from.z}, Vec3{to.x, to.y, to.z},
                                                                            flags, ignore, 7);
    if (!dispatched() || !handle) return 1.0f;
    struct Output { Vec3 value{}; std::uint64_t spare[4]{}; } end, normal, entity;
    std::uint64_t hit[2]{};
    A::GET_SHAPE_TEST_RESULT(handle, shvi_p2u(&hit), shvi_p2u(&end), shvi_p2u(&normal), shvi_p2u(&entity), false);
    if (!dispatched() || !(hit[0] & 0xFF) || !finite(end.value)) return 1.0f;
    const float whole = std::sqrt(dist_sq({from.x, from.y, from.z}, {to.x, to.y, to.z}));
    const float part = std::sqrt(dist_sq({from.x, from.y, from.z}, end.value));
    return whole > 0.01f && part <= whole ? part / whole : 1.0f;
}

// Whatever thing is straight ahead: doors, crates, bins.
Ref probe_thing(Ref ped, Vec3 from, float dx, float dy, float reach) {
    const auto handle = A::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, Vec3{from.x + dx * reach, from.y + dy * reach, from.z}, 16, ped, 7);
    if (!dispatched() || !handle) return {};
    struct Output { Vec3 value{}; std::uint64_t spare[4]{}; } end, normal;
    struct Who { Ref value{}; std::uint64_t spare[6]{}; } entity;
    std::uint64_t hit[2]{};
    A::GET_SHAPE_TEST_RESULT(handle, shvi_p2u(&hit), shvi_p2u(&end), shvi_p2u(&normal), shvi_p2u(&entity), false);
    return dispatched() && (hit[0] & 0xFF) ? entity.value : Ref{};
}

// Entity positions sit about a metre above the feet: test waist height, then chest height.
std::optional<Obstacle> probe_wall(Ref ped, Vec3 pos, float dx, float dy, float reach) {
    for (const float height : {-0.45f, 0.15f}) {
        if (const auto hit = probe_obstacle(ped, {pos.x, pos.y, pos.z + height}, dx, dy, reach)) return hit;
    }
    return {};
}

// Space: turn to the held direction at once, then climb if something is in the way.
void start_traversal(CloneSlot& c, Vec3 pos, float dx, float dy, bool steering, bool sprinting,
                     const TraversalNatives& natives, bool hasHeading, std::uint64_t now) {
    using Move = coop_keyboard::Traversal::Move;
    if (steering && hasHeading) A::SET_ENTITY_HEADING(c.actor, wrap_rad(std::atan2(-dx, dy)));
    const bool blocked = natives.climb && (c.push.blocked(now) ||
        (natives.probe && probe_wall(c.actor, pos, dx, dy, sprinting ? 2.2f : 1.4f)));
    log_first_use(blocked ? "climbing" : "jumping");
    if (blocked) A::TASK_CLIMB(c.actor, false);
    else if (natives.jump) A::TASK_JUMP(c.actor, false);
    else return;
    if (!dispatched()) return;
    c.traversal.start(blocked ? Move::Climb : Move::Jump, now);
    c.lastJumpMs = now;
    c.push.reset();
}

// The game does not take every wall. He then crouches there on his own, but the next wall gets its chance again. Only
// when it hardly ever works is it no longer asked.
int g_engineCoverFails = 0, g_engineCoverWorks = 0;
bool engine_cover_hopeless() { return g_engineCoverFails >= 3 && g_engineCoverFails > g_engineCoverWorks * 2; }

void enter_cover(CloneSlot& c, Vec3 pos, const TraversalNatives& natives) {
    if (c.cover.manual) {
        if (natives.walkTo && std::hypot(pos.x - c.coverPos.x, pos.y - c.coverPos.y) > 0.4f) {
            A::TASK_GO_TO_COORD_ANY_MEANS(c.actor, Vec3{c.coverPos.x, c.coverPos.y, pos.z}, 2.0f, Ref{}, false, 0, 0.0f);
        }
        return;
    }
    // Stay until told otherwise, and allow peeking.
    log_first_use("taking cover");
    A::TASK_PUT_PED_DIRECTLY_INTO_COVER(c.actor, c.coverPos, -1, true, 0.0f, false, false, 0, false, false, false);
}

// Q: the wall being pushed or faced first, then the closest one around the character.
bool start_cover(CloneSlot& c, Vec3 pos, float dx, float dy, const TraversalNatives& natives, std::uint64_t now) {
    static bool probesWork = false;
    std::optional<Obstacle> wall;
    if (natives.probe) {
        wall = probe_wall(c.actor, pos, dx, dy, 2.0f);
        if (!wall) {
            float closest = 1e9f;
            for (int i = 1; i < 8; ++i) {
                const float turn = static_cast<float>(i) * (kPi / 4.0f);
                const float px = dx * std::cos(turn) - dy * std::sin(turn);
                const float py = dx * std::sin(turn) + dy * std::cos(turn);
                const auto hit = probe_wall(c.actor, pos, px, py, 1.6f);
                if (hit && dist_sq(hit->point, pos) < closest) {
                    closest = dist_sq(hit->point, pos);
                    wall = hit;
                }
            }
        }
        probesWork |= wall.has_value();
    }
    // Until a probe has succeeded once, let the engine look for cover on its own.
    if (!wall && probesWork) {
        show_notice(c, "No cover here", now);
        return false;
    }
    c.coverPos = wall ? Vec3{wall->point.x + wall->normal.x * 0.35f, wall->point.y + wall->normal.y * 0.35f, pos.z - 0.95f}
                      : Vec3{pos.x + dx * 0.4f, pos.y + dy * 0.4f, pos.z - 0.95f};
    c.cover.enter(wall ? coop_keyboard::Point{-wall->normal.x, -wall->normal.y} : coop_keyboard::Point{dx, dy}, now);
    c.cover.manual = engine_cover_hopeless();
    c.cover.startDistance = std::hypot(pos.x - c.coverPos.x, pos.y - c.coverPos.y);
    enter_cover(c, pos, natives);
    char line[128];
    std::snprintf(line, sizeof(line), "story_probe: %s cover requested wall=%d manual=%d at (%.1f,%.1f,%.1f)",
                  coop_menu::slot_tag(c.slotId), int(wall.has_value()), int(c.cover.manual), c.coverPos.x, c.coverPos.y, c.coverPos.z);
    shvi::api()->log(line);
    return true;
}

// Runs before aiming and walking on foot. True means a jump, climb or cover task owns this tick.
bool update_traversal_and_cover(CloneSlot& c, const CloneInput& in, Vec3 pos, float dx, float dy, bool steering,
                                const TraversalNatives& natives, bool hasClearTask, std::uint64_t now, float headHeight = 0.0f) {
    using Move = coop_keyboard::Traversal::Move;
    using Step = coop_keyboard::Traversal::Step;
    const auto leave_cover = [&] {
        if (c.cover.manual) c.crouch.set(false, 0.0f, now);
        c.cover = {};
    };
    const auto drop_tasks = [&] {
        c.footAimTask.forget(c.actor);
        c.meleeTaskIssued = false;
        c.wasMoving = false;
        c.smoothedPace = 0.0f;
        c.lastTaskHdgRad = -10.0f;
    };

    // Let a jump or climb finish. Any new task would cut it short.
    if (c.traversal.move != Move::None) {
        const auto step = c.traversal.update(natives.active(c.actor), now);
        if (step == Step::JumpInstead && natives.jump) {
            A::TASK_JUMP(c.actor, false);
            c.traversal.start(Move::Jump, now);
            return true;
        }
        if (step == Step::Hold) return true;
    }

    // Reuniting the team moves the character away from its wall.
    if (c.cover.active && !c.cover.peeking && dist_sq(pos, c.coverPos) > 25.0f) leave_cover();
    if (!c.cover.active) {
        if (!in.coverPressed || !natives.cover || !finite(pos) || !start_cover(c, pos, dx, dy, natives, now)) return false;
        drop_tasks();
        if (c.cover.manual) c.crouch.set(true, headHeight, now);
        return true;
    }

    if (!c.cover.verified && !c.cover.manual && !c.cover.peeking) {
        // Signs of the engine taking cover: it says so, it walks over, or the character gets down.
        const float distance = std::hypot(pos.x - c.coverPos.x, pos.y - c.coverPos.y);
        c.cover.verified = (natives.goingIntoCover && A::IS_PED_GOING_INTO_COVER(c.actor)) ||
            (c.cover.startDistance > 0.5f && distance < c.cover.startDistance * 0.5f) ||
            (headHeight != 0.0f && headHeight < 0.5f);
        if (!c.cover.verified && now - c.cover.enteredMs >= 800) {
            ++g_engineCoverFails;
            c.cover.manual = true;
            if (static int lines = 0; ++lines <= 12) shvi::api()->log("story_probe: the engine did not take cover, crouching there instead");
            c.crouch.set(true, headHeight, now);
            enter_cover(c, pos, natives);
        } else if (c.cover.verified) {
            ++g_engineCoverWorks;
            if (static int lines = 0; ++lines <= 12) shvi::api()->log("story_probe: the engine took cover");
        }
    }

    const bool movedAway = c.cover.wants_out(steering ? coop_keyboard::Point{dx, dy} : coop_keyboard::Point{}, now);
    if (in.aim || in.fire) {
        c.cover.peeking = true; // Step out to shoot, like any other aim.
        return false;
    }
    if (in.coverPressed || in.jumpPressed || (in.sprint && steering) || movedAway) {
        leave_cover();
        if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, false, false);
        drop_tasks();
        return !in.jumpPressed;
    }
    if (c.cover.peeking) c.cover.lean = 0, c.cover.leanMs = 0;
    if (std::exchange(c.cover.peeking, false)) {
        if (std::hypot(pos.x - c.coverPos.x, pos.y - c.coverPos.y) > 2.5f) {
            leave_cover();
            return false;
        }
        c.wasAiming = false;
        c.lastAimLock = {};
        drop_tasks();
        enter_cover(c, pos, natives);
        if (c.cover.manual) c.crouch.set(true, headHeight, now);
        return true;
    }
    // Keys along the wall: he goes that way, low, for as long as there is a wall.
    const int way = steering && natives.probe ? c.cover.along({dx, dy}) : 0;
    if (way) {
        const auto side = c.cover.side();
        const coop_keyboard::Point go{side.x * static_cast<float>(way), side.y * static_cast<float>(way)};
        if (now - c.cover.probeMs >= 90) {
            c.cover.probeMs = now;
            const auto ahead = probe_obstacle(c.actor, {pos.x + go.x * 0.5f, pos.y + go.y * 0.5f, pos.z - 0.45f}, c.cover.into.x, c.cover.into.y, 1.5f);
            if (!ahead && !c.cover.atEdge) show_notice(c, "The end of the wall. Aim to lean out", now);
            c.cover.atEdge = !ahead;
            // Around a bend, but not around a corner.
            if (ahead && -(ahead->normal.x * c.cover.into.x + ahead->normal.y * c.cover.into.y) > 0.7f) c.cover.into = {-ahead->normal.x, -ahead->normal.y};
        }
        c.cover.sliding = !c.cover.atEdge;
        if (c.cover.sliding) {
            log_first_use("moving along a wall");
            if (!c.cover.manual) {
                c.cover.manual = c.cover.slid = true;
                drop_tasks();
                c.crouch.set(true, headHeight, now);
            }
            // A little towards the wall, so that he does not drift off it.
            c.cover.slide = {go.x + c.cover.into.x * 0.12f, go.y + c.cover.into.y * 0.12f};
            c.coverPos = {pos.x, pos.y, pos.z - 0.95f};
        }
        c.cover.restMs = now;
    } else {
        c.cover.sliding = false;
        if (!steering) c.cover.atEdge = false;
        // He has stopped: the game's own cover again, if it was that before.
        if (c.cover.slid && c.cover.manual && now - c.cover.restMs >= 350) {
            c.cover.slid = false;
            const auto wall = probe_wall(c.actor, pos, c.cover.into.x, c.cover.into.y, 1.5f);
            if (wall && !engine_cover_hopeless()) {
                c.coverPos = {wall->point.x + wall->normal.x * 0.35f, wall->point.y + wall->normal.y * 0.35f, pos.z - 0.95f};
                c.cover.manual = c.cover.verified = false;
                c.cover.enteredMs = now;
                c.cover.startDistance = std::hypot(pos.x - c.coverPos.x, pos.y - c.coverPos.y);
                c.crouch.set(false, 0.0f, now);
                drop_tasks();
                enter_cover(c, pos, natives);
            }
        }
    }
    return true;
}

// Aiming from behind something: he stands up over it, or steps out beside it. Gives back which way to step, or nothing.
std::optional<coop_keyboard::Point> lean_out(CloneSlot& c, Vec3 pos, float aimDx, float aimDy, std::uint64_t now) {
    auto& cover = c.cover;
    const auto side = cover.side();
    const auto blocked = [&](float x, float y) { return probe_obstacle(c.actor, {x, y, pos.z + 0.6f}, aimDx, aimDy, 1.7f).has_value(); };
    if (!cover.leanMs) {
        cover.leanMs = now;
        if (blocked(pos.x, pos.y)) {
            const int first = aimDx * side.x + aimDy * side.y >= 0.0f ? 1 : -1;
            for (const int way : {first, -first}) {
                const float x = side.x * static_cast<float>(way), y = side.y * static_cast<float>(way);
                if (probe_obstacle(c.actor, {pos.x, pos.y, pos.z + 0.1f}, x, y, 0.95f) || blocked(pos.x + x * 0.8f, pos.y + y * 0.8f)) continue;
                cover.lean = way;
                log_first_use("leaning out of cover");
                break;
            }
        }
    }
    if (!cover.lean) return {};
    const float out = ((pos.x - c.coverPos.x) * side.x + (pos.y - c.coverPos.y) * side.y) * static_cast<float>(cover.lean);
    if (out > 0.75f || now - cover.leanMs > 1500) return {};
    return coop_keyboard::Point{side.x * static_cast<float>(cover.lean), side.y * static_cast<float>(cover.lean)};
}

std::optional<Vec3> head_position(Ref ped) {
    static const auto head = static_cast<std::int32_t>(joaat("skel_head"));
    const auto bone = A::GET_ENTITY_BONE_INDEX_BY_NAME(ped, head);
    if (!dispatched() || bone < 0) return {};
    const Vec3 point = A::GET_WORLD_POSITION_OF_ENTITY_BONE(ped, bone);
    return dispatched() && finite(point) ? std::optional{point} : std::nullopt;
}

void apply_crouch(CloneSlot& c, coop_keyboard::Crouch::Method method, bool moving, bool sprinting) {
    using Method = coop_keyboard::Crouch::Method;
    static const std::uint32_t idle = joaat("motionstate_crouch_idle"), walk = joaat("motionstate_crouch_walk"),
        run = joaat("motionstate_crouch_run");
    const auto state = !moving ? idle : sprinting ? run : walk;
    if (method != Method::None) log_first_use(method == Method::MotionState ? "crouch 0" : method == Method::MotionTask ? "crouch 1" : "crouch 2");
    if (method == Method::MotionState) A::FORCE_PED_MOTION_STATE(c.actor, state, true, 0, false);
    else if (method == Method::MotionTask) A::TASK_FORCE_MOTION_STATE(c.actor, state, false);
    else if (method == Method::Duck) A::TASK_DUCK(c.actor, -1);
}

struct BrawlNatives {
    bool combat = false, health = false, damage = false, force = false, heading = false, clear = false;
    bool push = false, shown = false;
};

// Left mouse with empty hands or a melee weapon. The engine plays the fight; a swing that is in reach but
// does nothing still lands, so every click counts. True while the fight owns this tick.
bool update_brawl(CloneSlot& c, bool swing, bool steering, Vec3 pos, float dx, float dy, Ref player,
                  const std::vector<CloneSlot>& clones, bool hasIsDead, bool friendlyFireEnabled, bool humansOnly,
                  const BrawlNatives& natives, std::uint32_t blade, std::uint64_t now) {
    auto& b = c.brawl;
    const auto say = [&](const char* what) {
        static int lines = 0;
        if (++lines > 60) return;
        char line[80];
        std::snprintf(line, sizeof(line), "story_probe: %s fight: %s", coop_menu::slot_tag(c.slotId), what);
        shvi::api()->log(line);
    };
    const auto stop = [&](const char* why) {
        say(why);
        if (valid(b.target) && natives.clear) A::CLEAR_PED_TASKS(c.actor, false, false);
        b = {};
        c.wasMoving = false;
        c.lastTaskHdgRad = -10.0f;
    };
    if (swing && now - b.swungMs >= 450 && natives.combat) {
        const Ref target = is_valid_combat_target(b.target, c.actor, pos, 3.5f, player, clones, hasIsDead, friendlyFireEnabled, humansOnly)
            ? b.target : find_combat_target(c.actor, pos, dx, dy, 3.5f, player, clones, hasIsDead, friendlyFireEnabled, {}, humansOnly);
        if (!valid(target)) {
            if (valid(b.target)) stop("nobody left in reach");
            show_notice(c, "Nobody in reach", now);
            return false;
        }
        const Vec3 at = A::GET_ENTITY_COORDS(target, true);
        if (natives.heading && finite(at)) A::SET_ENTITY_HEADING(c.actor, wrap_rad(std::atan2(-(at.x - pos.x), at.y - pos.y)));
        if (!same(target, b.target)) {
            log_first_use("fist fighting");
            say(valid(b.target) ? "next opponent" : "starts");
            A::TASK_COMBAT_PED(c.actor, target, 0, 0, 0, 0);
            c.footAimTask.forget(c.actor);
            c.wasMoving = false;
        }
        b = {target, now + 1500, now, natives.health ? A::GET_ENTITY_HEALTH(target) : 0, false, 0};
    }
    if (!valid(b.target)) return false;
    // Let a swing play out before its task goes, also when it was the last one needed.
    // One click is one punch: his own mind would go on until one of them is down.
    const bool swings = natives.shown && (A::IS_PED_PERFORMING_MELEE_ACTION(c.actor, 1, 0) || A::IS_PED_PERFORMING_MELEE_ACTION(c.actor, 0x1000, 0)) && dispatched();
    if (natives.shown && b.landed && coop_fight::Leash::punch_over(b.swungMs, b.shownMs, swings, now)) {
        stop("that was the punch");
        return false;
    }
    const bool played = now - b.swungMs >= 700, gone = !A::DOES_ENTITY_EXIST(b.target);
    const bool down = !gone && hasIsDead && A::IS_ENTITY_DEAD(b.target);
    if (now >= b.untilMs || gone || (played && (down || (steering && !swing)))) {
        stop(gone ? "the opponent is gone" : down ? "the opponent is down" : "over");
        return false;
    }
    if (down) return true;
    const Vec3 at = A::GET_ENTITY_COORDS(b.target, true);
    // The game takes its time before it shows the punch. The hit waits for it, but not forever.
    if (!b.shownMs && !b.landed && swings) {
        b.shownMs = now;
        static int lines = 0;
        if (++lines <= 30) {
            char line[96];
            std::snprintf(line, sizeof(line), "story_probe: P2's punch shows %llu ms after the click", static_cast<unsigned long long>(now - b.swungMs));
            shvi::api()->log(line);
        }
    }
    // The last step up to him, as P1 is pulled towards whoever he hits.
    if (natives.push && now - b.swungMs < 240 && finite(at)) {
        const float ox = at.x - pos.x, oy = at.y - pos.y, distance = std::hypot(ox, oy);
        if (distance > 1.15f && distance < 3.2f) A::SET_ENTITY_VELOCITY(c.actor, Vec3{ox / distance * 5.0f, oy / distance * 5.0f, 0.0f});
    }
    if (!b.landed && now - b.swungMs >= 280 && (!natives.shown || (b.shownMs ? now - b.shownMs >= 200 : now - b.swungMs >= 620))) {
        b.landed = true;
        const float ox = at.x - pos.x, oy = at.y - pos.y, distance = std::hypot(ox, oy);
        if (finite(at) && distance <= 2.0f && natives.health && A::GET_ENTITY_HEALTH(b.target) >= b.health) {
            if (natives.damage) A::APPLY_DAMAGE_TO_PED(b.target, blade ? 40 : 18, 0, c.actor, false, blade ? blade : joaat("WEAPON_UNARMED"));
            if (!same(b.target, player)) c.struckMs = now;
            if (natives.force && distance > 0.1f) {
                A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(b.target, 1, Vec3{ox / distance * 2.0f, oy / distance * 2.0f, 0.3f},
                                                       false, false, true, false);
            }
        }
    }
    return true;
}

struct TackleNatives {
    bool jump = false, knockOut = false, force = false, ragdoll = false, damage = false, heading = false, push = false, lies = false, clear = false;
};

// Leaps at whoever is just ahead while running, and takes him down. True while the leap owns this tick. `rise` is how
// fast P2 moves up or down by himself.
template <typename Begin>
bool update_tackle(CloneSlot& c, bool start, bool asked, Vec3 pos, float dx, float dy, float rise, Ref player, const std::vector<CloneSlot>& clones,
                   bool hasIsDead, bool friendlyFireEnabled, bool humansOnly, const TackleNatives& natives, std::uint64_t now,
                   const Begin& begin) {
    using coop_tackle::Tackle;
    using Step = Tackle::Step;
    auto& t = c.tackle;
    static int lines = 0;
    const auto say = [&](const char* what, float away) {
        if (++lines > 40) return;
        char line[128];
        std::snprintf(line, sizeof(line), "story_probe: P2's tackle: %s, %.1f m", what, away);
        shvi::api()->log(line);
    };
    if (start && !t.running()) {
        if (!t.ready(now) || !natives.jump || !(natives.knockOut || natives.force)) return false;
        const Ref target = find_combat_target(c.actor, pos, dx, dy, Tackle::kFrom, player, clones, hasIsDead, friendlyFireEnabled, {}, humansOnly);
        const Vec3 at = valid(target) ? A::GET_ENTITY_COORDS(target, true) : Vec3{NAN, NAN, NAN};
        const float ox = at.x - pos.x, oy = at.y - pos.y, distance = std::hypot(ox, oy);
        const char* const why = !valid(target) || !finite(at) ? "nobody within reach" : (ox * dx + oy * dy) / std::max(distance, 0.1f) < 0.64f ? "he is not ahead"
            : std::fabs(at.z - pos.z) > 1.4f ? "he stands higher or lower" : valid(A::GET_VEHICLE_PED_IS_USING(target, false)) ? "he sits in a car" : nullptr;
        if (why) {
            if (asked) say(why, finite(at) ? distance : -1.0f);
            return false;
        }
        begin();
        log_first_use("a tackle");
        say("he leaps", distance);
        if (natives.heading) A::SET_ENTITY_HEADING(c.actor, wrap_rad(std::atan2(-ox, oy)));
        A::TASK_JUMP(c.actor, false);
        t.start(ox / std::max(distance, 0.1f), oy / std::max(distance, 0.1f), now);
        c.tackled = target;
        c.brawl = {};
        c.footAimTask.forget(c.actor);
        c.wasMoving = false;
        c.smoothedPace = 0.0f;
        c.lastTaskHdgRad = -10.0f;
        return true;
    }
    if (!t.running()) return false;
    const bool there = A::DOES_ENTITY_EXIST(c.tackled) && (t.hitMs || !(hasIsDead && A::IS_ENTITY_DEAD(c.tackled)));
    const Vec3 at = there ? A::GET_ENTITY_COORDS(c.tackled, true) : Vec3{NAN, NAN, NAN};
    const float ox = at.x - pos.x, oy = at.y - pos.y, away = std::hypot(ox, oy);
    switch (t.update(ox, oy, finite(at), t.hitMs && natives.lies && A::IS_PED_RAGDOLL(c.actor), now)) {
    case Step::Flies:
        if (natives.push) {
            const float speed = Tackle::speed(away);
            A::SET_ENTITY_VELOCITY(c.actor, Vec3{t.dx * speed, t.dy * speed, std::clamp(rise, -4.0f, 3.0f)});
        }
        break;
    case Step::Hits: {
        const bool mate = same(c.tackled, player);
        if (natives.ragdoll) A::SET_PED_CAN_RAGDOLL(c.tackled, true);
        if (natives.knockOut) A::TASK_KNOCKED_OUT(c.tackled, mate ? 1200 : 3200, false);
        if (natives.force) A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(c.tackled, 1, Vec3{t.dx * 5.0f, t.dy * 5.0f, 0.6f}, false, false, true, false);
        if (natives.damage) A::APPLY_DAMAGE_TO_PED(c.tackled, 12, 0, c.actor, false, joaat("WEAPON_UNARMED"));
        // He goes down with him, on top, and is up first.
        if (natives.ragdoll && natives.knockOut && natives.lies) {
            A::SET_PED_CAN_RAGDOLL(c.actor, true);
            A::TASK_KNOCKED_OUT(c.actor, static_cast<int>(Tackle::kDownMs), false);
            if (natives.force) A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(c.actor, 1, Vec3{t.dx * 2.5f, t.dy * 2.5f, 0.0f}, false, false, true, false);
        }
        if (!mate) c.struckMs = now;
        show_notice(c, "Tackled!", now);
        say("he has him", away);
        break;
    }
    case Step::Misses: say(there ? "missed" : "the other one is gone", away); break;
    case Step::StuckDown:
        say("he does not get up by himself, so he is helped", away);
        if (natives.clear) A::CLEAR_PED_TASKS(c.actor, false, false);
        break;
    default: break;
    }
    if (t.running()) return true;
    c.wasMoving = false;
    c.lastTaskHdgRad = -10.0f;
    return false;
}

// People told to put their hands up. They stay that way while someone keeps an eye on them.
class Holdups {
public:
    static constexpr std::uint64_t kStayMs = 25000;
    struct Natives {
        bool handsUp = false, block = false, armed = false, combat = false, money = false, pickup = false, clear = false, scenario = false;
    };
    Natives natives{};
    bool enabled = true;

    // Everyone near the one being aimed at. Returns how many gave in, or -1 when that one will not.
    int demand(Ref actor, Vec3 from, Ref aimedAt, Ref player, const std::vector<CloneSlot>& clones, bool hasIsDead, std::uint64_t now) {
        if (!enabled || !natives.handsUp || !valid(aimedAt)) return 0;
        const Vec3 center = A::GET_ENTITY_COORDS(aimedAt, true);
        if (!finite(center) || dist_sq(center, from) > 18.0f * 18.0f) return 0;
        int gaveIn = 0;
        if (!holds(aimedAt) && !scared(aimedAt, actor, player)) return -1;
        for (const Ref person : combat_candidates(player, clones, false)) {
            if (held_.size() >= 8) break;
            if (holds(person) || !is_combat_candidate(person, actor, player, clones, false, true) || !A::DOES_ENTITY_EXIST(person) ||
                (hasIsDead && A::IS_ENTITY_DEAD(person)) || valid(A::GET_VEHICLE_PED_IS_USING(person, false))) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(person, true);
            if (!finite(at) || std::fabs(at.z - center.z) > 2.5f || dist_sq(at, center) > 7.0f * 7.0f || dist_sq(at, from) > 18.0f * 18.0f ||
                !scared(person, actor, player)) continue;
            if (natives.block) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(person, true);
            // Whoever sits or leans somewhere stays there. Pulling people out of a seat by a new task, a whole
            // train car at once, went wrong in the game.
            const bool seated = natives.scenario && A::IS_PED_USING_ANY_SCENARIO(person, false);
            if (!seated) A::TASK_HANDS_UP(person, static_cast<int>(kStayMs), actor, -1, 0);
            held_.push_back({person, now + kStayMs, false, seated});
            ++gaveIn;
        }
        for (auto& h : held_) h.untilMs = now + kStayMs;
        return gaveIn;
    }

    // Someone with his hands up within reach, who is not tied up yet.
    Ref nearest(Vec3 from, float reach) const {
        for (const auto& h : held_) {
            if (h.tied || !A::DOES_ENTITY_EXIST(h.person)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(h.person, true);
            if (finite(at) && dist_sq(at, from) < reach * reach) return h.person;
        }
        return {};
    }
    void keep(Ref person, std::uint64_t now) {
        for (auto& h : held_)
            if (same(h.person, person)) h.untilMs = now + kStayMs, h.watched.seenMs = now;
    }
    void tie(Ref person) {
        for (auto& h : held_)
            if (same(h.person, person)) h.tied = true;
    }
    bool tied(Ref person) const {
        return std::any_of(held_.begin(), held_.end(), [&](const Held& h) { return h.tied && same(h.person, person); });
    }
    void release(Ref person) {
        for (auto& h : held_)
            if (same(h.person, person)) h.untilMs = 0;
    }
    // Who is watched stays, who is not gets ideas. P2 looks along (fx, fy).
    void watch(Vec3 p2, float fx, float fy, Vec3 p1, std::uint64_t now) {
        nervous = false;
        for (auto& h : held_) {
            if (h.tied || !h.untilMs || !A::DOES_ENTITY_EXIST(h.person)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(h.person, true);
            if (!finite(at)) continue;
            const bool seen = (finite(p2) && coop_crew::in_view(at.x - p2.x, at.y - p2.y, fx, fy, 20.0f)) || (finite(p1) && dist_sq(at, p1) < 5.0f * 5.0f);
            const auto mood = h.watched.update(seen, now);
            nervous |= mood == coop_crew::Watched::Mood::Nervous;
            if (mood == coop_crew::Watched::Mood::Runs) h.untilMs = 0, ran = true;
            else if (seen) {
                h.untilMs = now + kStayMs;
                if (canExtend && !h.seated && now - h.extendedMs > 8000) {
                    if (h.extendedMs) A::UPDATE_TASK_HANDS_UP_DURATION(h.person, static_cast<int>(kStayMs));
                    h.extendedMs = now;
                }
            }
        }
    }
    bool nervous = false, ran = false, canExtend = false;

    void update(Vec3 watcher, bool hasIsDead, std::uint64_t now) {
        for (auto it = held_.begin(); it != held_.end();) {
            const bool there = A::DOES_ENTITY_EXIST(it->person), dead = there && hasIsDead && A::IS_ENTITY_DEAD(it->person);
            const Vec3 at = there && !dead ? A::GET_ENTITY_COORDS(it->person, true) : Vec3{NAN, NAN, NAN};
            const float reach = it->tied ? 120.0f : 28.0f;
            const bool left = (!it->tied && now >= it->untilMs) || !now || !finite(watcher) || (finite(at) && dist_sq(at, watcher) > reach * reach);
            if (there && !dead && !left) {
                ++it;
                continue;
            }
            if (there && !dead) {
                // One at a time.
                if (now && now < nextFreeMs_) {
                    ++it;
                    continue;
                }
                nextFreeMs_ = now + 120;
                if (natives.clear && !it->seated) A::CLEAR_PED_TASKS(it->person, true, true);
                if (natives.block) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(it->person, false); // Now he runs for it.
            }
            it = held_.erase(it);
        }
    }
    void release_all(bool hasIsDead) { update(Vec3{NAN, NAN, NAN}, hasIsDead, 0); }

    // Someone within reach whose pockets are still full.
    Ref to_rob(Vec3 from) const {
        for (const auto& h : held_) {
            if (h.robbed || !A::DOES_ENTITY_EXIST(h.person)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(h.person, true);
            if (finite(at) && dist_sq(at, from) < 2.8f * 2.8f) return h.person;
        }
        return {};
    }
    int rob(Ref person) {
        for (auto& h : held_)
            if (same(h.person, person)) h.robbed = true;
        int cash = natives.money ? static_cast<int>(A::GET_PED_MONEY(person)) : 0;
        if (!dispatched() || cash <= 0 || cash > 2000) cash = 12 + std::rand() % 75;
        if (natives.money) A::SET_PED_MONEY(person, 0);
        return cash;
    }
    // The money goes to P1's wallet as something to pick up at his feet. False when the game has no such pickup.
    bool pay(Vec3 at, int cash) {
        static constexpr std::array<const char*, 5> kNames{"PICKUP_MONEY_VARIABLE", "PICKUP_MONEY_WALLET", "PICKUP_MONEY_PURSE",
                                                           "PICKUP_MONEY_DEP_BAG", "PICKUP_MONEY_CASE"};
        if (!natives.pickup || !finite(at)) return false;
        for (; name_ < kNames.size(); ++name_) {
            const Ref pickup = A::CREATE_PICKUP(joaat(kNames[name_]), at, 0, cash, true, 0, 0, 0.0f, Ref{}, 0);
            const bool made = dispatched() && valid(pickup) && A::DOES_PICKUP_EXIST(pickup);
            if (!paid_ || !made) {
                char line[96];
                std::snprintf(line, sizeof(line), "story_probe: cash as %s: %s", kNames[name_], made ? "made" : "not in this game");
                shvi::api()->log(line);
            }
            if (made) lastPaid = pickup;
            if (made) return paid_ = true;
        }
        return false;
    }
    std::size_t count() const { return held_.size(); }
    Ref lastPaid{};

private:
    struct Held {
        Ref person;
        std::uint64_t untilMs;
        bool robbed, seated;
        bool tied = false;
        coop_crew::Watched watched{};
        std::uint64_t extendedMs = 0;
    };
    std::uint64_t nextFreeMs_ = 0;
public:
    bool holds(Ref person) const {
        return std::any_of(held_.begin(), held_.end(), [&](const Held& h) { return same(h.person, person); });
    }
    // Police, guards and whoever already fights do not give in.
    bool scared(Ref person, Ref actor, Ref player) const {
        if (natives.armed && A::IS_PED_ARMED(person, 4)) return false;
        return !natives.combat || (!A::IS_PED_IN_COMBAT(person, actor) && !A::IS_PED_IN_COMBAT(person, player));
    }

private:
    std::vector<Held> held_;
    std::size_t name_ = 0;
    bool paid_ = false;
};

struct Hunger {
    int health = 0, most = 0;
    bool needs() const { return coop_actions::hungry(health, most); }
};
Hunger hunger_of(Ref ped, bool hasMax) {
    Hunger out;
    out.health = A::GET_ENTITY_HEALTH(ped);
    out.most = hasMax ? A::GET_ENTITY_MAX_HEALTH(ped, false) : 200;
    if (!dispatched() || out.most < 50 || out.most > 5000) out.most = 200;
    return out;
}

constexpr std::array<shvi::ui::Color, 4> kPlayerColors{{
    {90, 235, 255, 245}, {95, 245, 130, 245}, {255, 185, 70, 245}, {245, 110, 235, 245}
}};

#include "coop_crew.inl"
#include "coop_house.inl"
#include "coop_presence.inl"
#include "coop_walk.inl"
#include "coop_hits.inl"
#include "coop_track.inl"
#include "coop_contract.inl"
#include "coop_clean.inl"
#include "coop_wanted.inl"
#include "coop_breach.inl"
#include "coop_decoy.inl"
#include "coop_feel.inl"
#include "coop_ears.inl"
#include "coop_notice.inl"
#include "coop_crime.inl"
#include "coop_down.inl"
#include "coop_focus.inl"

// Walks toward a point without using the navigation mesh, or with it as the last resort.
void issue_keyboard_walk(CloneSlot& c, coop_keyboard::WalkTrial::Mode mode, Ref anchor, Vec3 dest, float pace) {
    g_orders.add(coop_gun_pose::Orders::Walk);
    using Mode = coop_keyboard::WalkTrial::Mode;
    if (mode == Mode::Relative) {
        // Straight to a fixed offset from something, the one direct task whose arguments are fully known.
        const Vec3 offset = A::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(anchor, dest);
        if (dispatched() && finite(offset)) {
            log_first_use("direct walking");
            // This is the time before the engine teleports the character to the goal. -1 does it at once.
            constexpr int kTimeBeforeWarpMs = 20000;
            A::TASK_GO_STRAIGHT_TO_COORD_RELATIVE_TO_ENTITY(c.actor, anchor, offset, pace, kTimeBeforeWarpMs, kTimeBeforeWarpMs);
        }
    } else {
        A::TASK_GO_TO_COORD_ANY_MEANS(c.actor, dest, pace, Ref{}, false, 0, 0.0f);
    }
}

void append_teammate_tag(shvi::ui::DrawList& out, coop_locate::Spot at, float distance, shvi::ui::Color color, const char* tag, bool plain = false) {
    using Cmd = shvi::ui::DrawCmd;
    char label[24];
    if (plain) { // Split screen: no box, just the words and a short line in the player's color.
        std::snprintf(label, sizeof(label), "%s  %dm", tag, static_cast<int>(distance + 0.5f));
        out.push_back({Cmd::Rect, at.x - 0.012f, at.y - 0.014f, 0.024f, 0.0026f, color, {}});
        out.push_back({Cmd::Text, at.x, at.y - 0.008f, 0, 0, {244, 245, 249, 235}, label, 0.30f, shvi::ui::font::Bold, shvi::ui::Align::Center});
        return;
    }
    std::snprintf(label, sizeof(label), "%s  %dm", tag, static_cast<int>(distance + 0.5f));
    out.push_back({Cmd::Rect, at.x - 0.030f, at.y - 0.014f, 0.060f, 0.028f, {12, 14, 18, 200}, {}});
    out.push_back({Cmd::Rect, at.x - 0.030f, at.y - 0.014f, 0.060f, 0.003f, color, {}});
    out.push_back({Cmd::Text, at.x - 0.024f, at.y - 0.008f, 0, 0, color, label});
}

// How the job went. `strength` goes to 0 as it leaves.
void append_job_card(shvi::ui::DrawList& out, const coop_crew::Job::Result& r, const std::array<int, 2>& won, const coop_split::Rect& place, float strength) {
    namespace look = coop_style;
    const look::Painter paint{out, std::min(1.0f, strength)};
    constexpr float width = 0.300f;
    const float height = 0.176f + (r.bodies ? 0.0205f : 0.0f);
    const float left = place.x + (place.w - width) * 0.5f, top = place.y + std::max(0.04f, place.h * 0.29f), middle = left + width * 0.5f;
    paint.round(left - 0.0008f, top - 0.0014f, width + 0.0016f, height + 0.0028f, 0.0180f, {255, 255, 255, 40}, {255, 255, 255, 12}, 6);
    paint.round(left, top, width, height, 0.0166f, {40, 22, 50, 238}, {13, 10, 21, 238}, 6);
    paint.sunset(left + 0.010f, top + 0.040f, width - 0.020f, 0.0022f, look::pink, look::orange, 20);
    paint.words("JOB DONE", left + 0.014f, top + 0.021f, 0.36f, look::white, look::font::Bold);
    char words[96];
    std::snprintf(words, sizeof(words), "%d:%02d   %s", r.seconds / 60, r.seconds % 60, r.noticed ? "Noticed" : "Nobody noticed");
    paint.words(words, left + width - 0.014f, top + 0.021f, 0.27f, r.noticed ? look::soft : look::good, look::font::Bold, look::Align::Right);
    // The grade.
    const auto ink = r.grade == 'S' ? look::orange : r.grade == 'A' ? look::good : r.grade == 'B' ? look::blue : r.grade == 'C' ? look::soft : look::bad;
    paint.words(std::string(1, r.grade), left + 0.036f, top + 0.088f, 1.20f, ink, look::font::Display, look::Align::Center);
    paint.words(std::to_string(r.score) + " points", left + 0.036f, top + 0.131f, 0.24f, look::soft, look::font::Regular, look::Align::Center);
    // Side by side.
    const float names = left + 0.080f, one = left + 0.195f, two = left + 0.255f;
    paint.words("P1", one, top + 0.058f, 0.27f, kPlayerColors[0], look::font::Bold, look::Align::Center);
    paint.words("P2", two, top + 0.058f, 0.27f, kPlayerColors[1], look::font::Bold, look::Align::Center);
    const auto row = [&](int i, const char* name, int a, int b) {
        const float y = top + 0.080f + 0.0205f * static_cast<float>(i);
        paint.words(name, names, y, 0.26f, look::soft);
        paint.words(std::to_string(a), one, y, 0.28f, a > b ? look::white : look::soft, a > b ? look::font::Bold : look::font::Regular, look::Align::Center);
        paint.words(std::to_string(b), two, y, 0.28f, b > a ? look::white : look::soft, b > a ? look::font::Bold : look::font::Regular, look::Align::Center);
    };
    row(0, "Down", r.sides[0].kills, r.sides[1].kills);
    row(1, "Quietly", r.sides[0].quiet, r.sides[1].quiet);
    row(2, "Headshots", r.sides[0].heads, r.sides[1].heads);
    if (r.bodies) { // Of both together.
        const std::string how = r.found ? std::to_string(r.found) + " found" : r.hidden ? std::to_string(r.hidden) + " hidden" : "None found";
        paint.words("Bodies", names, top + 0.1415f, 0.26f, look::soft);
        paint.words(how, (one + two) * 0.5f, top + 0.1415f, 0.28f, r.found ? look::bad : look::good, look::font::Bold, look::Align::Center);
    }
    if (r.tied) std::snprintf(words, sizeof(words), "%d tied up   |   ", r.tied);
    else words[0] = 0;
    const std::string verdict = r.carried < 0 ? "Even teamwork" : std::string(r.carried ? "P2" : "P1") + " carried";
    paint.words(words + verdict + "   |   Carries  " + std::to_string(won[0]) + " : " + std::to_string(won[1]), middle, top + height - 0.018f, 0.25f, look::white, look::font::Bold, look::Align::Center);
}

// Marked enemies, through walls: yellow until they notice someone, then red.
// Whoever is on the phone with the police because of P2.
void append_caller(shvi::ui::DrawList& out, Ref who, std::uint64_t now) {
    if (!valid(who) || !A::DOES_ENTITY_EXIST(who)) return;
    const Vec3 at = A::GET_ENTITY_COORDS(who, true);
    float sx = 0.0f, sy = 0.0f;
    if (!finite(at) || !screen_coord(Vec3{at.x, at.y, at.z + 1.2f}, shvi_p2u(&sx), shvi_p2u(&sy)) || !dispatched() || !(sx > 0.02f && sx < 0.98f && sy > 0.05f && sy < 0.97f)) return;
    coop_style::Painter{out, 0.75f + 0.25f * std::sin(static_cast<float>(now % 6283) * 0.006f)}.pill("Calling the police", sx, sy - 0.02f, 0.25f, coop_style::bad);
}

void append_marks(shvi::ui::DrawList& out, const coop_marks::Board& board, float summaryTop = 0.045f) {
    using namespace shvi::ui;
    if (board.marks().empty()) return;
    constexpr float kAspect = 16.0f / 9.0f, kDot = 0.0042f;
    const Color calm{255, 214, 70, 245}, alert{255, 74, 62, 250};
    for (const auto& mark : board.marks()) {
        const Vec3 at = A::GET_ENTITY_COORDS(Ref{mark.lo, mark.hi}, true);
        float sx = 0.0f, sy = 0.0f;
        if (!finite(at) || !screen_coord(Vec3{at.x, at.y, at.z + 1.25f}, shvi_p2u(&sx), shvi_p2u(&sy)) ||
            !dispatched() || !(sx > 0.01f && sx < 0.99f && sy > 0.05f && sy < 0.97f)) continue;
        const Color ink = mark.alert ? alert : calm;
        for (int row = 0; row < 4; ++row) { // An arrow pointing down at them.
            const float width = kDot * static_cast<float>(7 - 2 * row);
            out.push_back({DrawCmd::Rect, sx - width * 0.5f / kAspect, sy - kDot * static_cast<float>(4 - row), width / kAspect, kDot, ink, {}});
        }
        out.push_back({DrawCmd::Text, sx, sy - 0.040f, 0, 0, ink, std::to_string(mark.number), .26f, font::Bold, Align::Center});
    }
    const int total = static_cast<int>(board.marks().size()), noticed = board.alerted();
    const std::string summary = std::to_string(total) + " marked  |  " +
        (noticed ? std::to_string(noticed) + " alerted" : std::string("unnoticed"));
    out.push_back({DrawCmd::Text, 0.5f, summaryTop, 0, 0, noticed ? alert : calm, summary, .28f, font::Bold, Align::Center});
}

// A blip at a position, moved along with the teammate. Unlike an entity blip, every
// argument of these calls is known in this build.
struct TeammateBlip {
    std::int32_t handle = 0;
    int refusals = 0;
    std::uint64_t nextMs = 0;

    void remove() {
        if (!handle) return;
        std::int32_t cell[2]{handle, 0};
        A::REMOVE_BLIP(shvi_p2u(&cell));
        handle = 0;
    }

    void update(bool wanted, Vec3 position, std::uint64_t now) {
        if (!wanted) {
            remove();
            nextMs = 0;
            return;
        }
        if (now < nextMs || !finite(position)) return;
        nextMs = now + 100;
        if (handle && A::DOES_BLIP_EXIST(handle)) {
            A::SET_BLIP_COORDS(handle, position);
            return;
        }
        handle = 0;
        if (refusals >= 4) return;
        static const std::uint32_t style = joaat("blip_style_companion");
        log_first_use("the minimap blip");
        const auto made = A::BLIP_ADD_FOR_COORDS(style, position);
        if (dispatched() && made && A::DOES_BLIP_EXIST(made)) {
            handle = made;
            refusals = 0;
            shvi::api()->log("story_probe: minimap blip added");
        } else {
            nextMs = now + 2000;
            if (++refusals == 4) shvi::api()->log("story_probe: the map refused the teammate blip");
        }
    }
};

// Teammates through walls: dots along the limbs, or a box when the pose cannot be read.
void append_outline(shvi::ui::DrawList& out, Ref ped, Vec3 base, shvi::ui::Color color, bool hasBones) {
    using Cmd = shvi::ui::DrawCmd;
    constexpr float kAspect = 16.0f / 9.0f;
    const auto project = [](Vec3 at, coop_keyboard::Point& screen) {
        return screen_coord(at, shvi_p2u(&screen.x), shvi_p2u(&screen.y)) && dispatched() &&
            std::isfinite(screen.x) && std::isfinite(screen.y);
    };
    const auto on_screen = [](coop_keyboard::Point p) { return p.x > 0.0f && p.x < 1.0f && p.y > 0.0f && p.y < 1.0f; };
    coop_keyboard::Point feet, top;
    if (!project({base.x, base.y, base.z - 0.95f}, feet) || !project({base.x, base.y, base.z + 0.90f}, top) ||
        (!on_screen(feet) && !on_screen(top))) return;
    const float height = std::fabs(feet.y - top.y);
    const float dot = clampf(height * 0.045f, 0.0022f, 0.0080f);

    std::array<std::optional<coop_keyboard::Point>, coop_locate::bones.size()> pose{};
    int found = 0;
    for (std::size_t i = 0; hasBones && i < pose.size(); ++i) {
        const auto bone = A::GET_ENTITY_BONE_INDEX_BY_NAME(ped, static_cast<std::int32_t>(joaat(coop_locate::bones[i])));
        if (!dispatched() || bone < 0) continue;
        const Vec3 at = A::GET_WORLD_POSITION_OF_ENTITY_BONE(ped, bone);
        coop_keyboard::Point screen;
        if (!dispatched() || !finite(at) || dist_sq(at, base) > 6.0f || !project(at, screen)) continue;
        pose[i] = screen;
        ++found;
    }
    if (found < 6) {
        // Corner brackets.
        const float half = height * 0.22f / kAspect, arm = height * 0.10f, thick = 0.0022f;
        for (const float side : {-1.0f, 1.0f}) {
            const float x = top.x + side * half;
            for (const bool upper : {true, false}) {
                const float y = upper ? top.y : feet.y;
                out.push_back({Cmd::Rect, side < 0 ? x : x - arm / kAspect, y, arm / kAspect, thick, color, {}});
                out.push_back({Cmd::Rect, x, upper ? y : y - arm, thick / kAspect, arm, color, {}});
            }
        }
        return;
    }
    const auto mark = [&](float x, float y, float size) {
        out.push_back({Cmd::Rect, x - size * 0.5f / kAspect, y - size * 0.5f, size / kAspect, size, color, {}});
    };
    if (pose[0]) mark(pose[0]->x, pose[0]->y, dot * 2.6f);
    for (const auto& limb : coop_locate::limbs) {
        const auto& from = pose[static_cast<std::size_t>(limb.from)];
        const auto& to = pose[static_cast<std::size_t>(limb.to)];
        if (!from || !to) continue;
        const float length = std::hypot((to->x - from->x) * kAspect, to->y - from->y);
        const int steps = std::clamp(static_cast<int>(length / (dot * 0.9f)), 1, 12);
        for (int step = 1; step <= steps; ++step) {
            const float t = static_cast<float>(step) / static_cast<float>(steps);
            mark(from->x + (to->x - from->x) * t, from->y + (to->y - from->y) * t, dot);
        }
    }
}

// Share one pose sample across shooters, tasks and reticles. Never retain a
// skeleton index across ticks: borrowing an appearance can change the rig.
struct PedAimFrame {
    bool bones;
    bool hasHumanPed = false;
    bool hasInVehicle = false;
    struct Sample { Ref actor; Vec3 point; };
    std::array<Sample, kMaxClones + 1> samples{};
    std::size_t count = 0;

    Vec3 resolve(Ref target) {
        for (std::size_t i = 0; i < count; ++i)
            if (same(samples[i].actor, target)) return samples[i].point;
        const Vec3 base = A::GET_ENTITY_COORDS(target, true);
        if (!finite(base)) return base;
        const bool human = !hasHumanPed || A::IS_PED_HUMAN(target);
        Vec3 point{base.x, base.y, base.z + (human ? 0.25f : 0.0f)};
        if (bones && human) {
            static const std::int32_t torsoBones[]{
                static_cast<std::int32_t>(joaat("skel_spine2")),
                static_cast<std::int32_t>(joaat("skel_spine3")),
                static_cast<std::int32_t>(joaat("skel_pelvis")),
            };
            const auto bone_point = [&](std::int32_t name) -> std::optional<Vec3> {
                const auto index = A::GET_ENTITY_BONE_INDEX_BY_NAME(target, name);
                if (!dispatched() || index < 0) return {};
                const Vec3 p = A::GET_WORLD_POSITION_OF_ENTITY_BONE(target, index);
                if (!dispatched() || !finite(p) || dist_sq(p, base) >= 4.0f ||
                    (p.x == 0 && p.y == 0 && p.z == 0)) return {};
                return p;
            };
            const bool seated = hasInVehicle && A::IS_PED_IN_ANY_VEHICLE(target, false, false, true);
            static const auto head = static_cast<std::int32_t>(joaat("skel_head"));
            const auto headPoint = seated ? bone_point(head) : std::nullopt;
            if (headPoint) {
                point = *headPoint;
            } else {
                for (const auto name : torsoBones) {
                    const auto torso = bone_point(name);
                    if (!torso) continue;
                    point = *torso;
                    if (seated) point.z += 0.26f;
                    break;
                }
            }
        }
        if (count < samples.size()) samples[count++] = {target, point};
        return point;
    }
};

// `away` is how far off it is. A metre is nothing at 25 m, and 15 degrees at 4 m: he then held his gun well below what he hit.
bool aim_task_moved(Vec3 point, Vec3 previous, bool teammate, float away = 25.0f) {
    const float dz = std::fabs(point.z - previous.z);
    // Refresh a posture change without restarting the task for every walking bob.
    return (teammate && dz > 0.15f) ||
        std::fabs(point.x - previous.x) + std::fabs(point.y - previous.y) + dz > std::clamp(away * 0.04f, 0.12f, 1.0f);
}

bool AimWalkTask::forget(Ref ped) {
    return same(std::exchange(actor, {}), ped) && valid(ped);
}

void AimWalkTask::release(Ref ped, bool canClear) {
    if (forget(ped) && canClear) A::CLEAR_PED_TASKS(ped, false, false);
}

void AimWalkTask::update(Ref ped, Vec3 origin, Vec3 aim, Vec3 move, Ref lock, std::uint32_t currentWeapon,
                         bool instantAim, std::uint64_t now, std::uint64_t walkRefreshMs, float movePace, bool carried, bool exact, bool shoots) {
    if (!finite(origin) || !finite(aim)) return;
    if (valid(actor) && !same(actor, ped)) *this = {};
    // Seen from his shoulders. Asked every time, so that it knows when the mouse rests.
    const auto from_chest = [&](Vec3 to) { return coop_gun_pose::V{to.x - origin.x, to.y - origin.y, to.z - origin.z - kChest}; };
    bool turned = exact && settle.again(from_chest(told), from_chest(aim), now);
    if (exact && shoots && valid(actor) && settle.raising(now)) settle.raises(0), turned = true; // No time to raise it nicely.
    if (exact) lead.update(from_chest(aim), now);
    if (now < retryAt) return;

    const float length = std::hypot(move.x, move.y);
    const bool moving = length * length > 0.08f;
    const Vec3 aimOffset{aim.x - origin.x, aim.y - origin.y, aim.z - origin.z};
    const float aimLength = std::max(0.1f, std::hypot(aimOffset.x, aimOffset.y));
    const float reach = movePace > 1.0f ? 8.0f : exact ? 6.0f : 3.0f; // Jogging needs room, or it slows down to arrive.
    const Vec3 go = moving ? Vec3{origin.x + move.x / length * reach, origin.y + move.y / length * reach, origin.z}
                           : Vec3{origin.x + aimOffset.x / aimLength * 20.0f, origin.y + aimOffset.y / aimLength * 20.0f, origin.z};
    const Vec3 aimSample = valid(lock) || moving ? aim : aimOffset;
    const bool goalMoved = moving && (exact ? !coop_gun_pose::walks_on(goal.x - origin.x, goal.y - origin.y, move.x / length, move.y / length)
                                            : std::fabs(go.x - goal.x) + std::fabs(go.y - goal.y) > 1.0f);
    // On a train the place aimed at stays behind, so it has to be told again and again.
    if (!(carried && now - issuedAt >= 200) && valid(actor) && same(target, lock) && walking == moving && weapon == currentWeapon && (exact || instant == instantAim) &&
        (!moving || pace == movePace) &&
        !goalMoved && !(exact ? turned : aim_task_moved(aimSample, point, instantAim && valid(lock), aimLength)) &&
        (!moving || now - issuedAt < walkRefreshMs)) return;

    // Aim, reticles and firing still use the current target each tick. Only the
    // engine task is coalesced when input or a moving target changes every frame.
    retryAt = now + (exact ? 100 : 125);
    // The first time the gun comes up as the game shows it. It was simply there before. From then on the pose goes on
    // from where it is. Whoever shoots from the hip has no time for that.
    const bool comesUp = exact && !valid(actor) && !shoots;
    if (comesUp) settle.raises(now);
    Vec3 told_ = aim;
    if (exact && !comesUp) {
        const auto ahead = lead.ahead(from_chest(aim));
        told_ = {origin.x + ahead.x, origin.y + ahead.y, origin.z + kChest + ahead.z};
    }
    A::TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(ped, go, told_, moving ? movePace : 0.0f, 0.5f, 0,
                                            (exact ? !settle.raising(now) || shoots : instantAim) ? 1 : 0, 0, Ref{});
    if (!dispatched()) return;
    if (exact) g_orders.add(coop_gun_pose::Orders::Aim);
    actor = ped;
    target = lock;
    goal = go;
    point = aimSample;
    told = told_;
    walking = moving;
    pace = movePace;
    instant = instantAim;
    weapon = currentWeapon;
    issuedAt = now;
}

void PassengerAimTask::update_seat(Ref car, int passengerSeat) {
    if (same(vehicle, car) && seat == passengerSeat) return;
    *this = {};
    vehicle = car;
    seat = passengerSeat;
}

void PassengerAimTask::update(Ref actor, Ref lock, Vec3 aim, std::uint32_t currentWeapon,
                              bool hasPedAim, bool hasCoordAim, std::uint64_t now) {
    if (seat < 0 || !valid(vehicle) || !finite(aim)) return;
    const Ref tracked = hasPedAim ? lock : Ref{};
    if (!valid(tracked) && !hasCoordAim) return;
    releaseAt = now + 160;
    if (now < nextUpdate) return;
    // The ped task tracks its target on its own. A coordinate task only needs
    // replacing when its world-space point has actually moved.
    if (issued && weapon == currentWeapon && same(target, tracked) &&
        (valid(tracked) || dist_sq(aim, point) <= 4.0f)) return;
    nextUpdate = now + 200;
    if (valid(tracked)) A::TASK_VEHICLE_AIM_AT_PED(actor, tracked);
    else A::TASK_VEHICLE_AIM_AT_COORD(actor, aim);
    if (!dispatched()) return;
    target = tracked;
    point = aim;
    weapon = currentWeapon;
    issued = true;
}

void PassengerAimTask::release(Ref actor, bool canClear, std::uint64_t now) {
    if (!issued || now < releaseAt) return;
    issued = false;
    if (canClear) A::CLEAR_PED_TASKS(actor, false, false);
}

// Where to tell him to aim so that his gun, not only his shots, points at `at`. While he stands still with it up, the way
// the barrel really points is measured, and what is missing goes on top (coop_gun_pose.h).
Vec3 level_gun(CloneSlot& c, std::uint32_t weapon, Vec3 from, Vec3 at, bool rests, bool hasWpnEnt, bool bones, std::uint64_t now) {
    using namespace coop_gun_pose;
    auto& level = c.level;
    level.take(weapon);
    from.z += AimWalkTask::kChest;
    if (!rests) {
        level.unsettled();
    } else if (!level.done && hasWpnEnt && now - c.levelMs >= 30) {
        c.levelMs = now;
        const Ref gun = A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(c.actor, 0);
        if (valid(gun) && !same(gun, c.actor) && A::DOES_ENTITY_EXIST(gun)) {
            const Vec3 grip = A::GET_ENTITY_COORDS(gun, true), side = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(gun, Vec3{1.0f, 0.0f, 0.0f}), front = A::GET_ENTITY_FORWARD_VECTOR(gun);
            Vec3 muzzle = grip;
            if (static const auto name = static_cast<std::int32_t>(joaat("gun_muzzle")); bones) {
                const auto index = A::GET_ENTITY_BONE_INDEX_BY_NAME(gun, name);
                const Vec3 there = index >= 0 ? A::GET_WORLD_POSITION_OF_ENTITY_BONE(gun, index) : Vec3{NAN, NAN, NAN};
                if (finite(there) && dist_sq(there, grip) < 4.0f) muzzle = there;
            }
            if (dispatched() && finite(grip) && finite(side) && finite(front) && dist_sq(grip, from) < 4.0f && dist_sq(muzzle, at) > 2.25f) {
                const V line{at.x - muzzle.x, at.y - muzzle.y, at.z - muzzle.z};
                const V points = barrel({front.x, front.y, front.z}, {side.x - grip.x, side.y - grip.y, side.z - grip.z}, line);
                const float low = pitch(line) - pitch(points), was = level.lift;
                const bool changed = level.sample(points, line);
                static int lines = 0;
                if ((changed || level.done || !c.levelSaid) && lines < 40) {
                    ++lines, c.levelSaid = true;
                    char text[190];
                    std::snprintf(text, sizeof(text), "story_probe: P2's gun %08X points %.1f degrees %s and %.1f beside where he shoots, %.0f m away: raised by %.1f, before %.1f%s", weapon, std::fabs(low),
                                  low < 0.0f ? "above" : "below", degrees_apart({points.x, points.y, 0.0f}, {line.x, line.y, 0.0f}), length(line), level.lift, was, level.done ? ", done" : "");
                    shvi::api()->log(text);
                }
            }
        }
    }
    const V told = raised({from.x, from.y, from.z}, {at.x, at.y, at.z}, level.lift);
    return {told.x, told.y, told.z};
}

struct PlayerShotOrigin {
    bool weaponEntity;
    bool bones;
    enum class Source { Unknown, Muzzle, Weapon, Hand, Fallback };
    Source last = Source::Unknown;

    Vec3 resolve(Ref actor) {
        const Vec3 base = A::GET_ENTITY_COORDS(actor, true);
        const auto use = [&](Source source, Vec3 point) {
            if (last != source) {
                last = source;
                shvi::api()->log(source == Source::Muzzle ? "story_probe: P1 origin: muzzle" :
                                 source == Source::Weapon ? "story_probe: P1 origin: weapon entity" :
                                 source == Source::Hand ? "story_probe: P1 origin: right hand" :
                                                         "story_probe: P1 origin: attachment unavailable");
            }
            return point;
        };
        const auto nearby = [&](Vec3 pos) {
            return finite(pos) && dist_sq(pos, base) < 6.25f && dist_sq(pos, base) > 0.001f;
        };
        const auto bone = [&](Ref entity, const char* name) -> std::optional<Vec3> {
            if (!bones) return {};
            const auto index = A::GET_ENTITY_BONE_INDEX_BY_NAME(entity, static_cast<std::int32_t>(joaat(name)));
            if (index < 0) return {};
            const auto point = A::GET_WORLD_POSITION_OF_ENTITY_BONE(entity, index);
            if (!nearby(point)) return {};
            return point;
        };
        if (weaponEntity) {
            const auto weapon = A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(actor, 0);
            if (valid(weapon) && !same(actor, weapon) && A::DOES_ENTITY_EXIST(weapon)) {
                if (auto muzzle = bone(weapon, "gun_muzzle")) return use(Source::Muzzle, *muzzle);
                const auto point = A::GET_ENTITY_COORDS(weapon, true);
                if (nearby(point)) return use(Source::Weapon, point);
            }
        }
        if (auto hand = bone(actor, "skel_r_hand")) return use(Source::Hand, *hand);
        return use(Source::Fallback, {base.x, base.y, base.z + 0.55f});
    }
};

// The corners of something's model. The game knows its models by 64 bits: with only the half that GET_ENTITY_MODEL
// is declared to return, it finds nothing and leaves both corners at zero.
bool model_corners(Ref thing, Vec3& lower, Vec3& upper) {
    struct Output { Vec3 value{}; std::uint64_t spare[4]{}; } low, high;
    const auto model = trainer::ModelOf(thing);
    if (!model || !dispatched()) return false;
    static const auto native = shvi_engine_hash("GET_MODEL_DIMENSIONS");
    shvi::invoke<std::uint64_t>(native, static_cast<std::uint64_t>(model), shvi_p2u(&low), shvi_p2u(&high));
    if (!dispatched() || !finite(low.value) || !finite(high.value)) return false;
    lower = low.value, upper = high.value;
    return lower.x < upper.x && lower.y < upper.y && lower.z < upper.z;
}

float vehicle_ray_start(Ref vehicle, Vec3 from, Vec3 aimPos, float length) {
    const float fallback = std::min(1.05f, length * 0.35f);
    Vec3 lower{}, upper{};
    if (!model_corners(vehicle, lower, upper)) return fallback;
    const Vec3 start = A::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(vehicle, from);
    if (!dispatched() || !finite(start)) return fallback;
    const Vec3 end = A::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(vehicle, aimPos);
    if (!dispatched() || !finite(end)) return fallback;
    if (start.x < lower.x || start.x > upper.x || start.y < lower.y || start.y > upper.y ||
        start.z < lower.z || start.z > upper.z) return 0.0f;

    const auto edge = [](float at, float toward, float min, float max) {
        const float direction = toward - at;
        if (std::abs(direction) < 0.001f) return 1.0f;
        return ((direction > 0.0f ? max : min) - at) / direction;
    };
    const float exit = std::min({edge(start.x, end.x, lower.x, upper.x),
                                 edge(start.y, end.y, lower.y, upper.y),
                                 edge(start.z, end.z, lower.z, upper.z)});
    // Keep a close target in the segment even when their pose overlaps the bounds.
    return std::min(exit * length + 0.10f, length * 0.85f);
}

void emit_bullet_ray(Ref shooter, std::uint32_t weaponHash, Vec3 from, Vec3 aimPos,
                     bool hasShootIgnore, bool hasShootBullet, bool attached = false, bool omitOwner = false, Ref vehicle = {}) {
    // Extend ray 1.5m through the target center so it reliably connects with small or moving peds
    float dx = aimPos.x - from.x, dy = aimPos.y - from.y, dz = aimPos.z - from.z;
    float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    Vec3 to = aimPos;
    if (len > 0.05f) {
        const float ux = dx / len, uy = dy / len, uz = dz / len;
        // Clamp start offset proportionally to distance so close-range animals (e.g. dogs <1m) are never skipped
        const float startOff = valid(vehicle) ? vehicle_ray_start(vehicle, from, aimPos, len) :
            attached ? 0.0f : std::min(0.55f, len * 0.25f);
        from = Vec3{from.x + ux * startOff, from.y + uy * startOff, from.z + uz * startOff};
        const float beyond = valid(vehicle) ? 0.0f : 1.5f;
        to = Vec3{aimPos.x + ux * beyond, aimPos.y + uy * beyond, aimPos.z + uz * beyond};
    }
    const Ref owner = omitOwner ? Ref{} : shooter;
    if (hasShootIgnore) {
        A::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY(
            from, to, 35, true, weaponHash, owner, true, 250.0f, false, valid(vehicle) ? vehicle : shooter, valid(vehicle) ? shooter : Ref{});
    } else if (hasShootBullet) {
        A::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(
            from, to, 35, true, weaponHash, owner, false, 250.0f, false);
    }
}

void fire_assisted_bullet(PlayerShotOrigin& origin, Ref shooter, std::uint32_t weaponHash, Vec3 aimPos,
                          std::uint64_t& lastShotMs, std::uint64_t now,
                          bool hasWpnGroup, bool hasShootIgnore, bool hasShootBullet, bool omitOwner = false,
                          Ref vehicle = {}) {
    if ((!hasShootIgnore && !hasShootBullet) || !valid(shooter) || !is_firearm_weapon(weaponHash)) return;
    std::uint64_t intervalMs = 220;
    int pellets = 1;
    float spread = 0.0f;
    if (hasWpnGroup) {
        const std::uint32_t grp = A::GET_WEAPONTYPE_GROUP(weaponHash);
        if (grp == joaat("GROUP_SMG")) { intervalMs = 95; }
        else if (grp == joaat("GROUP_MG")) { intervalMs = 105; }
        else if (grp == joaat("GROUP_RIFLE")) { intervalMs = 135; }
        else if (grp == joaat("GROUP_SHOTGUN")) { intervalMs = 800; pellets = 5; spread = 0.04f; }
        else if (grp == joaat("GROUP_SNIPER")) { intervalMs = 1100; }
        else if (grp == joaat("GROUP_PISTOL")) { intervalMs = 260; }
    }
    if (now - lastShotMs < intervalMs) return;
    lastShotMs = now;

    const Vec3 from = origin.resolve(shooter);
    if (!finite(from)) return;
    for (int i = 0; i < pellets; ++i) {
        Vec3 to = aimPos;
        if (spread > 0.0f) {
            float dist = std::hypot(aimPos.x - from.x, aimPos.y - from.y);
            float r = spread * dist;
            to.x += r * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f);
            to.y += r * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f);
            to.z += r * 0.5f * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f);
        }
        emit_bullet_ray(shooter, weaponHash, from, to, hasShootIgnore, hasShootBullet,
                        origin.last != PlayerShotOrigin::Source::Fallback, omitOwner, vehicle);
    }
}

bool try_clone_ground_pickup(CloneSlot& c, Vec3 cpos, Ref player, Vec3 ppos,
                             std::vector<CloneSlot>& clones, bool shareWithTeam, std::uint64_t now,
                             bool hasPickupObjExist, bool hasIsAttached, bool hasDeleteObj,
                             bool hasSetMission, bool hasSetVisible, bool hasSetHealth,
                             bool hasGiveWpnCol, bool hasSetAmmoByType, bool hasRecAmmo, bool hasRefill,
                             bool& outScheduleWeaponSync, Crew* crew = nullptr, bool toBag = false) {
    if (!hasPickupObjExist || !valid(c.actor) || !finite(cpos)) return false;
    if (now - c.lastPickupCheckMs < 250) return false;
    c.lastPickupCheckMs = now;

    std::array<Ref, 128> objects{};
    const int n = objects_near(cpos, 0.0f, 3.0f, objects.data(), 48);
    Ref bestObj{};
    float bestDist = 1.85f;
    for (int i = 0; i < n && i < static_cast<int>(objects.size()); ++i) {
        const Ref obj = objects[i];
        if (!valid(obj) || !A::DOES_ENTITY_EXIST(obj) || !A::DOES_PICKUP_OBJECT_EXIST(obj)) continue;
        if (hasIsAttached && A::IS_ENTITY_ATTACHED(obj)) continue;
        const Vec3 op = A::GET_ENTITY_COORDS(obj, true);
        if (!finite(op)) continue;
        const float dz = std::fabs(op.z - cpos.z);
        if (dz > 1.8f) continue;
        const float dc = std::hypot(op.x - cpos.x, op.y - cpos.y);
        if (dc > bestDist) continue;
        if (finite(ppos)) {
            const float dp = std::hypot(op.x - ppos.x, op.y - ppos.y);
            if (dp < 1.35f && dp < dc) continue; // Protagonist is already picking this up
        }
        bestDist = dc;
        bestObj = obj;
    }
    if (!valid(bestObj)) return false;

    if (shareWithTeam && toBag && crew) { // P1 cannot take it now: it would be left behind.
        if (crew->stash(bestObj, true, now)) show_notice(c, "In the bag (" + std::to_string(crew->bag.carried()) + ")", now);
        return true;
    }
    if (shareWithTeam && valid(player) && finite(ppos)) {
        // Move the pickup to the protagonist so the game natively awards money/health/ammo/weapons to the team
        A::SET_ENTITY_COORDS(bestObj, ppos, false, false, false, false, -1.0f);
        for (auto& ally : clones) {
            if (!valid(ally.actor) || !A::DOES_ENTITY_EXIST(ally.actor)) continue;
            if (hasSetHealth) A::SET_ENTITY_HEALTH(ally.actor, 200, Ref{}, false, false);
            grant_ammo_to_ped(ally.actor, ally.lastEquippedWeapon, hasSetAmmoByType, hasRecAmmo, hasRefill);
        }
        outScheduleWeaponSync = true;
        char msg[96];
        std::snprintf(msg, sizeof(msg), "%s picked up an item (shared with team)", coop_menu::slot_tag(c.slotId));
        set_status(msg);
        return true;
    }

    // Clone-only mode: grant health/ammo to this clone and consume the pickup object
    if (hasSetHealth) A::SET_ENTITY_HEALTH(c.actor, 200, Ref{}, false, false);
    if (!c.armed && hasGiveWpnCol) arm_clone(c, hasGiveWpnCol);
    grant_ammo_to_ped(c.actor, c.lastEquippedWeapon, hasSetAmmoByType, hasRecAmmo, hasRefill);

    if (hasSetMission) A::SET_ENTITY_AS_MISSION_ENTITY(bestObj, true, true);
    if (hasDeleteObj) {
        Ref toDelete = bestObj;
        A::DELETE_OBJECT(shvi_p2u(&toDelete));
    } else {
        if (hasSetVisible) A::SET_ENTITY_VISIBLE(bestObj, false);
        A::SET_ENTITY_COORDS(bestObj, Vec3{cpos.x, cpos.y, cpos.z - 50.0f}, false, false, false, false, -1.0f);
    }

    char msg[96];
    std::snprintf(msg, sizeof(msg), "%s picked up an item", coop_menu::slot_tag(c.slotId));
    set_status(msg);
    return true;
}

struct AmmoNatives {
    bool read = false;
    bool write = false;
    bool reloadState = false;
    bool trigger = false;
    bool current = false;
    bool held = false;
    bool shooting = false;
    bool damageSource = false;
};

struct AmmoSample {
    std::uint32_t type = 0;
    int total = -1;
};

int ammo_stock(Ref actor, std::uint32_t type) {
    const int total = A::GET_PED_AMMO_BY_TYPE(actor, type);
    return dispatched() && total >= 0 ? total : -1;
}

AmmoSample read_ammo(Ref actor, std::uint32_t weapon) {
    const auto type = A::GET_PED_AMMO_TYPE_FROM_WEAPON(actor, weapon);
    if (!dispatched() || !type) return {};
    const int total = ammo_stock(actor, type);
    if (total < 0) return {};
    return {type, total};
}

Vec3 clone_ray_origin(Ref actor, bool hasWpnEnt) {
    Vec3 from = A::GET_ENTITY_COORDS(actor, true);
    from.z += 0.45f;
    if (hasWpnEnt) {
        Ref gun = A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(actor, 0);
        if (valid(gun) && A::DOES_ENTITY_EXIST(gun)) {
            Vec3 gp = A::GET_ENTITY_COORDS(gun, true);
            if (finite(gp)) from = gp;
        }
    }
    return from;
}

bool emit_clone_ray(Ref actor, std::uint32_t weaponHash, const CloneRay& ray) {
    const auto& [from, aimPos, pellets, spread, hasShootIgnore, hasShootBullet, vehicle, omitOwner] = ray;
    bool emitted = false;
    for (int i = 0; i < pellets; ++i) {
        Vec3 to = aimPos;
        if (spread > 0.0f) {
            float dist = std::hypot(aimPos.x - from.x, aimPos.y - from.y);
            float r = spread * dist;
            to.x += r * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f);
            to.y += r * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f);
            to.z += r * 0.5f * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f);
        }
        emit_bullet_ray(actor, weaponHash, from, to, hasShootIgnore, hasShootBullet, false, omitOwner, vehicle);
        emitted |= dispatched();
    }
    return emitted;
}

bool native_hit(Ref actor, const PendingShot& shot) {
    if (!valid(shot.target)) return false;
    if (!A::DOES_ENTITY_EXIST(shot.target)) return true;
    if (shot.health < 0) return false;
    // Damage attribution can stay set after an earlier shot. An old flag
    // alone must not suppress every subsequent shot from this clone.
    const bool hit = A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(shot.target, actor, true, true);
    if (!dispatched()) return true;
    if (!hit || !shot.hitBefore) return hit;
    const int health = A::GET_ENTITY_HEALTH(shot.target);
    return !dispatched() || health < shot.health;
}

// Did the real bullet reach whoever was right under the crosshair? The game takes a few frames to say so.
// If it missed him at close range all the same, he takes the damage without a second bullet: those were in
// the air during several crashes.
void settle_clone_shot(CloneSlot& c, bool hasDamage, bool hasSightTo, std::uint64_t now) {
    static int real = 0, helped = 0, late = 0, looked = 0;
    // Was the help too early? Then the real hit still comes, and the next ones get more time.
    if (valid(c.lateHit.who) && now - c.lateHit.ms > 350) {
        const auto hit = std::exchange(c.lateHit, {});
        if (A::DOES_ENTITY_EXIST(hit.who) && !A::IS_ENTITY_DEAD(hit.who)) ++looked, late += A::GET_ENTITY_HEALTH(hit.who) < hit.health;
    }
    const std::uint64_t wait = looked >= 4 && late * 2 > looked ? 260 : 130;
    if (!c.checkShot.type || now - c.lastShotMs < wait) return;
    const auto shot = c.checkShot;
    c.checkShot = {};
    if (!hasDamage || !valid(shot.target) || !A::DOES_ENTITY_EXIST(shot.target) || A::IS_ENTITY_DEAD(shot.target) || !dispatched()) return;
    const int health = A::GET_ENTITY_HEALTH(shot.target);
    const bool hit = health < shot.health || (!shot.hitBefore && A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(shot.target, c.actor, true, true));
    if (hit) {
        ++real;
    } else if (health > 0 && (!hasSightTo || A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(c.actor, shot.target, true, true))) {
        ++helped;
        A::APPLY_DAMAGE_TO_PED(shot.target, 35, 0, c.actor, false, shot.weapon);
        c.lateHit = {shot.target, A::GET_ENTITY_HEALTH(shot.target), now};
    }
    if (shot.part && g_hits.size() < 16 && (hit || (health > 0 && (!hasSightTo || A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(c.actor, shot.target, true, true))))) {
        Vec3 way{shot.ray.aim.x - shot.ray.from.x, shot.ray.aim.y - shot.ray.from.y, 0.0f};
        const float length = std::max(std::hypot(way.x, way.y), 0.01f);
        g_hits.push_back({shot.target, c.actor, shot.weapon, static_cast<coop_hits::Part>(shot.part), {way.x / length, way.y / length, 0.0f}});
    }
    if ((real + helped) % 10 == 1) {
        char line[140];
        std::snprintf(line, sizeof(line), "story_probe: P2's shots at people: %d hit by themselves, %d needed help, of %d of those the real one came later in %d", real, helped, looked, late);
        shvi::api()->log(line);
    }
}

void observe_clone_shot(CloneSlot& c, AmmoNatives ammo, bool infinite, std::uint64_t now) {
    const auto shot = c.pendingShot;
    if (!shot.type) return;
    c.pendingShot = {};
    if (shot.infinite != infinite) return;
    const int next = ammo_stock(c.actor, shot.type);
    const char* outcome = "unconfirmed";
    if (next >= 0 && next < shot.before) c.firedMs = now;
    if (shot.refill && next >= 0 && next < shot.before) {
        A::SET_PED_AMMO_BY_TYPE(c.actor, shot.type, shot.before, 0);
        c.silentTriggers = 0;
        if (shot.realOnly || native_hit(c.actor, shot)) {
            outcome = "real gun";
        } else if (emit_clone_ray(c.actor, shot.weapon, shot.ray)) {
            outcome = "real gun, assisted";
            const int after = ammo_stock(c.actor, shot.type);
            if (after >= 0 && after < shot.before) A::SET_PED_AMMO_BY_TYPE(c.actor, shot.type, shot.before, 0);
        }
        if (shot.realOnly) c.checkShot = shot;
    } else if (shot.refill && now - c.lastShotMs < 250) {
        c.pendingShot = shot; // The charge arrives a little later than the shot.
        return;
    } else if (shot.refill) {
        ++c.silentTriggers;
        c.magazine.did_not_fire();
        outcome = "the gun did not fire";
    } else if (infinite) {
        if (ammo.write && next >= 0 && next < shot.before)
            A::SET_PED_AMMO_BY_TYPE(c.actor, shot.type, shot.before, 0);
        outcome = "infinite";
    } else if (next == shot.before - 1 && next >= 0) {
        // Consume the pending request before dispatch. One native debit
        // authorizes one original volley, including the last round at zero.
        if (shot.realOnly) {
            outcome = "real gun";
            c.checkShot = shot;
        } else if (native_hit(c.actor, shot)) {
            outcome = "suppressed";
        } else if (emit_clone_ray(c.actor, shot.weapon, shot.ray)) {
            outcome = "assisted";
            // Some hosts may debit the assisted ray too. Only restore a
            // second debit observed synchronously across this exact volley.
            if (ammo.write && next > 0) {
                const int after = ammo_stock(c.actor, shot.type);
                if (after >= 0 && after < next)
                    A::SET_PED_AMMO_BY_TYPE(c.actor, shot.type, next, 0);
            }
        }
    } else if ((next == shot.before || next < 0) && now - c.lastShotMs < 250) {
        // Most debits arrive later than the next tick. Expiry only cancels
        // an unconfirmed request, never grants a shot or deducts stock.
        c.pendingShot = shot;
        return;
    } else if (!shot.refill && !infinite) {
        c.magazine.did_not_fire();
    }
    char line[200];
    std::snprintf(line, sizeof(line),
        "story_probe: ammo %s weapon=%08X before=%d immediate=%d next=%d damage=%s delay=%llu",
        coop_menu::slot_tag(c.slotId), shot.weapon, shot.before, shot.immediate, next, outcome,
        static_cast<unsigned long long>(now - c.lastShotMs));
    shvi::api()->log(line);
}

// Magazines for teammates: count, reload, and make the game play it.
struct MagazineNatives {
    bool size = false, reload = false, task = false, fill = false, busy = false, group = false;
};
bool g_magazines = true;
bool g_fillsMagazines = false; // SET_AMMO_IN_CLIP and what it needs are there.

// Tells the game how much is in the magazine of the gun in his hand. The database calls the second value the weapon's
// hash, but the game reads it as a pointer to which of his guns it is (four cells): the hash made it trip on 22 December.
// `away`: it is not in his hand any more, so it is the one that was told something last.
bool set_magazine(Ref who, std::uint32_t weapon, int rounds, bool away = false) {
    static int failed = 0, lines = 0;
    static std::array<std::uint64_t, 8> lastGun{};
    static std::uint32_t lastWeapon = 0;
    static Ref lastWho{};
    if (!g_fillsMagazines || failed >= 3) return false;
    const auto* api = shvi::api();
    alignas(16) std::uint64_t gun[8]{};
    const auto address = [](void* at) { return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(at)); };
    const auto call = [&](const char* name, std::uint64_t b, std::uint64_t c, bool four = false) {
        api->native_init(shvi::sdk::EngineHash(name));
        api->native_push64(who.lo);
        api->native_push64(who.hi);
        api->native_push64(b);
        api->native_push64(c);
        if (four) api->native_push64(0);
        const auto* out = api->native_call();
        return dispatched() && out && (*out & 0xFF) != 0;
    };
    if (away && (weapon != lastWeapon || !same(who, lastWho))) return false;
    if (away) std::copy(lastGun.begin(), lastGun.end(), gun);
    const bool found = away || (call("GET_PED_WEAPON_GUID_AT_ATTACH_POINT", address(gun), 0, true) && (gun[0] || gun[1]));
    if (found && !away) std::copy(std::begin(gun), std::end(gun), lastGun.begin()), lastWeapon = weapon, lastWho = who;
    int before = -1, after = -1;
    const auto look = [&](int& to) {
        alignas(16) std::uint64_t cell[2]{};
        if (call("_GET_AMMO_IN_CLIP_BY_INVENTORY_UID", address(cell), address(gun))) to = static_cast<int>(static_cast<std::uint32_t>(cell[0]));
    };
    const bool telling = lines < 12;
    if (found && telling) look(before);
    const bool taken = found && call("SET_AMMO_IN_CLIP", address(gun), static_cast<std::uint32_t>(std::max(rounds, 0)));
    if (taken && telling) look(after);
    failed = taken ? 0 : failed + 1;
    if (telling) {
        ++lines;
        char line[176];
        std::snprintf(line, sizeof(line), "story_probe: magazine of %08X: the game had %d, told it %d, it has %d now%s", weapon, before, rounds, after,
                      !found ? " (which gun it is did not come back)" : !taken ? " (not taken)" : "");
        api->log(line);
    }
    return taken;
}

coop_magazine::Kind magazine_kind(std::uint32_t weapon, bool hasGroup) {
    using coop_magazine::Kind;
    const auto group = hasGroup ? A::GET_WEAPONTYPE_GROUP(weapon) : 0u;
    return group == joaat("GROUP_PISTOL") ? Kind::Pistol : group == joaat("GROUP_SMG") ? Kind::Smg : group == joaat("GROUP_RIFLE") ? Kind::Rifle :
        group == joaat("GROUP_MG") ? Kind::Heavy : group == joaat("GROUP_SHOTGUN") ? Kind::Shotgun : group == joaat("GROUP_SNIPER") ? Kind::Sniper : Kind::Other;
}

void hold_magazine(CloneSlot& c, std::uint32_t weapon, bool hasSize) {
    if (!hasSize || !weapon || weapon == 0xAFEF2A99u) {
        c.magazine.hold(0, 0);
        return;
    }
    if (weapon == c.magazine.weapon() && c.magazine.capacity() > 0) return;
    // Put away in the middle of a reload: the game's own magazine must not stay empty.
    if (c.magazine.reloading()) set_magazine(c.actor, c.magazine.weapon(), std::max(c.magazine.left(), 1), true);
    const int size = A::GET_MAX_AMMO_IN_CLIP(c.actor, weapon);
    c.magazine.hold(weapon, dispatched() && size > 0 && size < 10000 ? size : 0);
}

// Everything he has for the gun in his hands, or -1 when it never runs out.
int magazine_total(const CloneSlot& c, bool infinite, bool read) {
    return infinite || !read ? -1 : read_ammo(c.actor, c.magazine.weapon()).total;
}

// How the game showed the last reload. -1 until it did.
int g_reloadWay = -1;

// The shots are counted here, and the game's own magazine knows nothing about them. It will not reload a full one, so
// it is told first.
bool begin_reload(CloneSlot& c, const MagazineNatives& n, bool infinite, bool canRead, bool riding, std::uint64_t now) {
    using coop_magazine::Magazine;
    const int total = magazine_total(c, infinite, canRead);
    if (!c.magazine.start(now, coop_magazine::reload_ms(magazine_kind(c.magazine.weapon(), n.group)), total,
                          riding || g_reloadWay < 0 ? Magazine::OnHisOwn : g_reloadWay)) return false;
    // With 2 of 15 left it still said no (22 December), and nobody reloads by himself before it is empty. So to the game it
    // is, until he is done. What he has left altogether is counted apart from this.
    if (n.fill) set_magazine(c.actor, c.magazine.weapon(), 0);
    if (n.reload) {
        const bool willing = A::MAKE_PED_RELOAD(c.actor);
        static int lines = 0;
        if (lines++ < 8) shvi::api()->log(willing ? "story_probe: told to reload, and he says yes" : "story_probe: told to reload, and he says no");
    }
    if (c.magazine.way() == Magazine::Asked && n.task) A::TASK_RELOAD_WEAPON(c.actor, true);
    return true;
}

void update_magazine(CloneSlot& c, const MagazineNatives& n, bool infinite, bool canRead, bool riding, std::uint64_t now) {
    using coop_magazine::Magazine;
    using Step = Magazine::Step;
    if (!g_magazines || !c.magazine.capacity()) return;
    if (!c.magazine.reloading() && c.magazine.empty() && !c.pendingShot.type) begin_reload(c, n, infinite, canRead, riding, now);
    const bool busy = n.busy && A::IS_PED_RELOADING(c.actor) && dispatched(), wasShown = c.magazine.shown(), wasRunning = c.magazine.reloading();
    const auto step = c.magazine.update(busy, coop_magazine::reload_ms(magazine_kind(c.magazine.weapon(), n.group)), now);
    static int lines = 0;
    const auto say = [&](const char* what) {
        if (++lines > 24) return;
        char line[144];
        std::snprintf(line, sizeof(line), "story_probe: reload %08X, %d rounds: %s", c.magazine.weapon(), c.magazine.capacity(), what);
        shvi::api()->log(line);
    };
    constexpr const char* ways[]{"on his own", "with the gun up", "as a task"};
    if (step == Step::Look && !riding) {
        if (c.magazine.way() == Magazine::Asked) {
            if (n.task) A::TASK_RELOAD_WEAPON(c.actor, true);
        } else if (n.reload) {
            A::MAKE_PED_RELOAD(c.actor);
        }
        say((std::string("not shown yet, next way: ") + ways[c.magazine.way()]).c_str());
    } else if (wasRunning && !wasShown && c.magazine.shown()) {
        if (!riding) g_reloadWay = c.magazine.way();
        say((std::string("the game shows it, ") + ways[c.magazine.way()]).c_str());
    } else if (step == Step::Done) {
        if (!wasShown && !busy) say("full, but the game never showed it");
        const int total = magazine_total(c, infinite, canRead);
        if (n.fill) set_magazine(c.actor, c.magazine.weapon(), total < 0 ? c.magazine.capacity() : std::min(total, c.magazine.capacity()));
    }
}

void fire_clone_weapon(CloneSlot& c, std::uint32_t weaponHash, Vec3 aimPos, std::uint64_t now,
                       bool hasWpnGroup, bool hasMaxClip, bool hasReload, bool hasWpnEnt,
                       bool hasShootIgnore, bool hasShootBullet, AmmoNatives ammo, bool infinite, Ref target = {},
                       Ref vehicle = {}, bool omitOwner = false, bool realGun = false, bool realOnly = false, const std::optional<Vec3>& sure = std::nullopt) {
    const bool vehicleShot = valid(vehicle);
    if (c.pendingShot.type || !weaponHash || c.magazine.reloading() || !finite(aimPos)) return;
    if ((!hasShootIgnore && !hasShootBullet) || (!infinite && (!ammo.read || !ammo.trigger))) return;

    std::uint64_t intervalMs = 250;
    int pellets = 1;
    float spread = 0.0f;
    if (hasWpnGroup) {
        const std::uint32_t grp = A::GET_WEAPONTYPE_GROUP(weaponHash);
        if (grp == joaat("GROUP_SMG")) { intervalMs = 90; }
        else if (grp == joaat("GROUP_MG")) { intervalMs = 100; }
        else if (grp == joaat("GROUP_RIFLE")) { intervalMs = 130; }
        else if (grp == joaat("GROUP_SHOTGUN")) { intervalMs = 850; pellets = 6; spread = 0.05f; }
        else if (grp == joaat("GROUP_SNIPER")) { intervalMs = 1200; }
        else if (grp == joaat("GROUP_PISTOL")) { intervalMs = now < c.clickUntilMs ? 160 : 300; } // As fast as he clicks.
    }
    if (now - c.lastShotMs < intervalMs) return;

    if (ammo.reloadState && A::IS_PED_RELOADING(c.actor) && dispatched()) return;
    // The menu selection may still be streaming. Sample the weapon the HUD
    // sees rather than charging a cached loadout or a previously held SMG.
    std::uint32_t equipped = 0;
    clone_current_weapon(c.actor, ammo.current, ammo.held, &equipped);
    if (vehicleShot && seated_firearm_fallback(equipped) && c.weaponIdx >= 0 && is_firearm_weapon(c.lastEquippedWeapon)) {
        equipped = c.lastEquippedWeapon;
    }
    if (!is_firearm_weapon(equipped) || equipped == 0xAFEF2A99u) return;
    weaponHash = equipped;
    const auto before = ammo.read ? read_ammo(c.actor, weaponHash) : AmmoSample{};
    if (!infinite && before.total <= 0) return;
    // A bare bullet has no gunshot of its own, so Infinite Ammo pulls the real trigger too when it can.
    constexpr int kGiveUpAfter = 3;
    const bool refill = infinite && realGun && ammo.trigger && ammo.write && before.type && before.total > 0 &&
        c.silentTriggers < kGiveUpAfter;
    if (g_magazines) {
        hold_magazine(c, weaponHash, hasMaxClip);
        if (c.magazine.empty()) {
            begin_reload(c, {hasMaxClip, hasReload, false, g_fillsMagazines, ammo.reloadState, hasWpnGroup}, infinite, ammo.read, vehicleShot, now);
            return;
        }
    }
    if (!infinite || refill) {
        // Let the native trigger debit the active inventory, then fill in a
        // missed projectile only after observing that debit.
        PendingShot shot{weaponHash, before.type, before.total};
        shot.ray = {clone_ray_origin(c.actor, hasWpnEnt), aimPos, pellets, spread,
                    hasShootIgnore, hasShootBullet, vehicle, omitOwner};
        shot.target = target;
        if (valid(target)) shot.part = static_cast<int>(struck_part(target, shot.ray.from, aimPos));
        shot.infinite = shot.refill = refill;
        shot.realOnly = realOnly && !sure;
        if (sure) shot.ray.from = *sure; // The barrel is behind something, or already past him. What he aims at counts.
        if (valid(target) && ammo.damageSource) {
            shot.health = A::GET_ENTITY_HEALTH(target);
            if (!dispatched()) return;
            shot.hitBefore = A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(target, c.actor, true, true);
            if (!dispatched()) return;
        }
        A::_SHOOT_TRIGGER_AT_COORDS(c.actor, aimPos, true, 0.f, 0, 0.f);
        c.lastShotMs = now;
        c.clickUntilMs = 0;
        if (!dispatched()) {
            shvi::api()->log("story_probe: ammo trigger dispatch failed");
            return;
        }
        shot.immediate = ammo_stock(c.actor, before.type);
        c.pendingShot = shot;
        c.magazine.fired();
        return;
    }

    const CloneRay ray{sure ? *sure : clone_ray_origin(c.actor, hasWpnEnt), aimPos, pellets, spread,
                       hasShootIgnore, hasShootBullet, vehicle, omitOwner};
    if (!emit_clone_ray(c.actor, weaponHash, ray)) return;
    c.magazine.fired();
    c.lastShotMs = c.firedMs = now;
    c.clickUntilMs = 0;
    // Restore only an actual debit. Never grant a stockpile, touch P1 or
    // enable the engine's infinite-clip flag (which disables reloads).
    if (before.type) {
        const int after = ammo_stock(c.actor, before.type);
        c.pendingShot = {weaponHash, before.type, before.total, after, true};
        if (ammo.write && after >= 0 && after < before.total)
            A::SET_PED_AMMO_BY_TYPE(c.actor, before.type, before.total, 0);
    }
}

class CoopDamageRules {
public:
    explicit CoopDamageRules(bool supported) : supported_(supported) {}

    void Apply(Ref actor, std::uint32_t group, bool friendlyFireEnabled) {
        if (!supported_ || !valid(actor)) return;
        if (!friendlyFireEnabled && group == 0) return;
        const auto it = Find(actor);
        const bool sameGroup = it != blocked_.end() && it->group == group;
        if (it != blocked_.end() && (friendlyFireEnabled || it->group != group)) {
            Restore(it);
        }
        if (friendlyFireEnabled || !A::DOES_ENTITY_EXIST(actor)) return;
        A::SET_ENTITY_CAN_BE_DAMAGED_BY_RELATIONSHIP_GROUP(actor, false, group);
        if (!sameGroup) blocked_.push_back({actor, group});
    }

    void ApplyProtagonist(Ref actor, std::uint32_t group, bool friendlyFireEnabled) {
        if (!same(protagonist_, actor)) Release(protagonist_);
        protagonist_ = actor;
        Apply(actor, group, friendlyFireEnabled);
    }

    void Release(Ref actor) {
        const auto it = Find(actor);
        if (it != blocked_.end()) Restore(it);
    }

private:
    struct Block {
        Ref actor;
        std::uint32_t group;
    };
    using BlockIterator = std::vector<Block>::iterator;

    BlockIterator Find(Ref actor) {
        return std::find_if(blocked_.begin(), blocked_.end(),
            [actor](const Block& block) { return same(block.actor, actor); });
    }

    void Restore(BlockIterator it) {
        if (A::DOES_ENTITY_EXIST(it->actor)) {
            A::SET_ENTITY_CAN_BE_DAMAGED_BY_RELATIONSHIP_GROUP(it->actor, true, it->group);
        }
        blocked_.erase(it);
    }

    bool supported_;
    Ref protagonist_{};
    std::vector<Block> blocked_;
};

constexpr int kDriverSeat = -1;

struct VehicleEntryLockActions {
    bool unlock;
    bool breakWindow;
};

constexpr VehicleEntryLockActions vehicle_entry_lock_actions(int lockStatus, int seat, bool npcDriverInSeat) {
    return {lockStatus != 0 && lockStatus != 1,
            seat == kDriverSeat && !npcDriverInSeat && (lockStatus == 7 || lockStatus == 2)};
}
constexpr int kFrontPassengerSeat = 0;
constexpr int kVehicleEntryTimeoutMs = 8000;

void clear_clone_veh_target(CloneSlot& c) {
    c.targetVeh = {};
    c.targetSeat = -2;
    c.targetVehUntilMs = 0;
    c.enterAtMs = 0;
}

bool seat_clone(CloneSlot& clone, Ref vehicle, int seat, std::uint64_t now) {
    A::SET_PED_INTO_VEHICLE(clone.actor, vehicle, seat);
    if (!dispatched()) return false;
    clone.footAimTask.forget(clone.actor);
    clone.meleeTaskIssued = false;
    clone.passengerAimTask = {};
    clone.assignedVeh = vehicle;
    clone.assignedSeat = seat;
    clone.assignedVehUntilMs = now + 1800;
    clone.retryAssignedSeatAtMs = now + 200;
    clone.retriedAssignedSeat = false;
    return true;
}

bool assigned_seat_retry_due(const CloneSlot& clone, std::uint64_t now) {
    return clone.usesNpcAppearance && !clone.retriedAssignedSeat && valid(clone.assignedVeh) &&
        now >= clone.retryAssignedSeatAtMs && now < clone.assignedVehUntilMs && now >= clone.leavePendingUntilMs;
}

bool retry_assigned_seat(CloneSlot& clone, int seat) {
    clone.retriedAssignedSeat = true;
    A::SET_PED_INTO_VEHICLE(clone.actor, clone.assignedVeh, seat);
    if (!dispatched()) return false;
    clone.footAimTask.forget(clone.actor);
    clone.meleeTaskIssued = false;
    clone.assignedSeat = seat;
    return true;
}

bool prefer_protagonist_vehicle(float playerDistanceSq, std::optional<float> otherDistanceSq) {
    return playerDistanceSq <= 10.0f * 10.0f &&
        (!otherDistanceSq || *otherDistanceSq > 3.0f * 3.0f);
}

struct PlayerIndicators {
    struct Slot {
        Ref actor{};
        bool inVehicle = false;
        coop_health::Gauge gauge{};
        std::string ammo;
        bool empty = false;
        bool unlimited = false;
        float reloaded = -1.0f; // How far a reload is.
        coop_magazine::Magazine magazine{};
    };
    std::array<Slot, 4> slots{};

    void refresh(Ref player, bool inVehicle, const std::vector<CloneSlot>& clones,
                 const std::vector<bool>& vehicles, bool readHealth, float dt) {
        std::array<Slot, 4> active{};
        for (std::size_t i = 0; i < clones.size(); ++i) {
            const auto& c = clones[i];
            if (c.slotId >= 3 || detaching(c.actor) || !valid(c.actor) || !A::DOES_ENTITY_EXIST(c.actor)) continue;
            active[c.slotId + 1] = {c.actor, i < vehicles.size() && vehicles[i]};
            if (g_magazines) active[c.slotId + 1].magazine = c.magazine;
            active[0] = {player, inVehicle};
        }
        for (std::size_t i = 0; i < slots.size(); ++i) {
            auto& slot = active[i];
            if (!readHealth || !valid(slot.actor)) continue;
            slot.gauge = slots[i].gauge;
            const int current = A::GET_ENTITY_HEALTH(slot.actor);
            const int maximum = A::GET_ENTITY_MAX_HEALTH(slot.actor, false);
            slot.gauge.update(current, maximum, dt, !same(slot.actor, slots[i].actor));
        }
        slots = std::move(active);
    }

    void sample_ammo(std::uint32_t equippedP1, bool deadP1, bool infinite, AmmoNatives natives,
                     bool current, bool held, bool gunCheck, std::uint64_t now,
                     const std::vector<CloneSlot>* clones = nullptr) {
        for (std::size_t i = 0; i < slots.size(); ++i) {
            auto& slot = slots[i];
            if (!valid(slot.actor) || (!i && deadP1)) continue;
            std::uint32_t weapon = i ? 0 : equippedP1;
            if (i) {
                clone_current_weapon(slot.actor, current, held, &weapon);
                if (clones && slot.inVehicle && seated_firearm_fallback(weapon)) {
                    const auto clone = std::find_if(clones->begin(), clones->end(),
                        [&](const CloneSlot& c) { return same(slot.actor, c.actor); });
                    if (clone != clones->end() && clone->weaponIdx >= 0) weapon = clone->lastEquippedWeapon;
                }
            }
            if (!weapon) continue;
            if (weapon == joaat("WEAPON_UNARMED") || weapon == 0xAFEF2A99u) {
                slot.ammo = "UNARMED";
                continue;
            }
            if (gunCheck && (!A::IS_WEAPON_A_GUN(weapon) || !dispatched())) continue;
            slot.unlimited = i && infinite;
            if (!slot.unlimited) {
                if (!natives.read) continue;
                const auto sample = read_ammo(slot.actor, weapon);
                if (sample.total < 0) continue;
                slot.empty = sample.total == 0;
                slot.ammo = slot.empty ? "OUT OF AMMO" : std::to_string(sample.total);
                if (!slot.empty && slot.magazine.counts(weapon)) {
                    const int inside = slot.magazine.left(sample.total);
                    slot.ammo = std::to_string(inside) + " / " + std::to_string(sample.total - inside);
                }
            } else if (slot.magazine.counts(weapon)) {
                slot.ammo = std::to_string(slot.magazine.left()) + " / " + std::to_string(slot.magazine.capacity());
            }
            if (!slot.empty && ((slot.magazine.counts(weapon) && slot.magazine.reloading()) || (natives.reloadState && A::IS_PED_RELOADING(slot.actor)))) {
                slot.ammo = "RELOADING";
                slot.reloaded = slot.magazine.reloading() ? slot.magazine.part(now) : 0.0f;
            }
        }
    }
};


shvi::ui::Color health_color(float fraction) {
    const auto mix = [](int a, int b, float t) { return static_cast<std::uint8_t>(a + (b - a) * t); };
    const float low = std::min(1.f, fraction * 2);
    const float high = std::max(0.f, fraction * 2 - 1);
    return {mix(255, 86, high), mix(75, 222, low), mix(72, 122, high), 255};
}

void append_health_bar(shvi::ui::DrawList& out, const coop_health::Gauge& gauge,
                       float x, float y, float w, float h) {
    using Cmd = shvi::ui::DrawCmd;
    out.push_back({Cmd::Rect, x, y, w, h, {54, 55, 62, 245}, {}});
    if (gauge.fill > 0)
        out.push_back({Cmd::Rect, x, y, w * gauge.fill, h, health_color(gauge.fill), {}});
}

void append_health_hud(shvi::ui::DrawList& out, const PlayerIndicators& players, bool showHealth = true, float top = .275f,
                       int only = -1) {
    using namespace shvi::ui;
    // Right safe margin, below the game's upper-right counters.
    constexpr float width = .130f;
    constexpr float left = 1.f - .030f - width;
    float y = top;
    for (std::size_t i = 0; i < players.slots.size(); ++i) {
        if (only >= 0 && static_cast<int>(i) != only) continue;
        const auto& slot = players.slots[i];
        const auto& gauge = slot.gauge;
        const bool bar = showHealth && gauge.maximum;
        const bool ammo = !slot.ammo.empty() || slot.unlimited;
        if (!bar && !ammo) continue;
        const float height = bar && ammo ? .044f : .026f;
        out.push_back({DrawCmd::Rect, left, y, width, height, {20, 14, 30, 205}, {}});
        out.push_back({DrawCmd::Text, left + .006f, y + .004f, 0, 0, kPlayerColors[i],
                       coop_menu::kPlayerTags[i], .25f, font::Bold, Align::Left});
        if (bar) {
            char percent[8];
            std::snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(std::round(gauge.fraction * 100)));
            append_health_bar(out, gauge, left + .027f, y + .010f, .065f, .006f);
            out.push_back({DrawCmd::Text, left + width - .006f, y + .004f, 0, 0, {242, 243, 247, 255},
                           percent, .24f, font::Bold, Align::Right});
        }
        if (ammo) {
            const float top = y + (bar ? .022f : .004f);
            const Color ink = slot.empty ? Color{255, 75, 72, 255} : Color{242, 243, 247, 255};
            if (!slot.ammo.empty())
                out.push_back({DrawCmd::Text, left + width - (slot.unlimited ? .025f : .006f),
                               top, 0, 0, ink, slot.ammo, .23f, font::Bold, Align::Right});
            // Draw the infinity glyph even on overlay fonts limited to ASCII.
            if (slot.unlimited) {
                constexpr const char* glyph[] = { "011000110", "100101001", "100010001", "100101001", "011000110" };
                for (int r = 0; r < 5; ++r)
                    for (int x = 0; x < 9; ++x)
                        if (glyph[r][x] == '1')
                            out.push_back({DrawCmd::Rect, left + width - .020f + x * .0015f,
                                           top + .002f + r * .0025f, .0016f, .0026f, ink, {}});
            }
        }
        y += height + .003f;
    }
}

// One player's health and ammo in split screen. It fades out while nothing changes.
// The strip at the top of P2's half: where he looks, and where everything is.
struct CompassMark {
    float heading;
    shvi::ui::Color color;
    std::string label;
};
void append_compass(shvi::ui::DrawList& out, const coop_split::Rect& s, float facing, const std::vector<CompassMark>& items) {
    using namespace shvi::ui;
    constexpr float span = 2.6f;
    const float mid = s.x + s.w * 0.5f, half = std::min(s.w * 0.30f, 0.17f), y = s.y + s.h * 0.030f;
    out.push_back({DrawCmd::Rect, mid - half, y + 0.0205f, half * 2.0f, 0.0012f, {240, 242, 246, 70}, {}});
    out.push_back({DrawCmd::Rect, mid - 0.0006f, y + 0.0170f, 0.0012f, 0.0080f, {240, 242, 246, 230}, {}});
    constexpr const char* names[]{"N", "NW", "W", "SW", "S", "SE", "E", "NE"}; // Headings grow to the left.
    for (int i = 0; i < 16; ++i) {
        const auto at = coop_tactics::on_compass(static_cast<float>(i) * coop_tactics::kPi / 8.0f, facing, span, false);
        if (!at) continue;
        const auto fade = static_cast<unsigned char>(210.0f * (1.0f - std::fabs(*at) * 0.75f));
        if (i % 2) out.push_back({DrawCmd::Rect, mid + *at * half - 0.0004f, y + 0.0165f, 0.0008f, 0.0040f, {240, 242, 246, fade}, {}});
        else out.push_back({DrawCmd::Text, mid + *at * half, y, 0, 0, {240, 242, 246, fade}, names[i / 2], i % 4 ? 0.22f : 0.27f, i % 4 ? font::Regular : font::Bold, Align::Center});
    }
    for (const auto& item : items) {
        const auto at = coop_tactics::on_compass(item.heading, facing, span, true);
        if (!at) continue;
        const float x = mid + *at * half;
        for (int row = 0; row < 3; ++row) { // A small arrow under the line.
            const float width = 0.0016f + 0.0022f * static_cast<float>(row);
            out.push_back({DrawCmd::Rect, x - width * 0.5f, y + 0.0235f + 0.0022f * static_cast<float>(row), width, 0.0024f, item.color, {}});
        }
        if (!item.label.empty()) out.push_back({DrawCmd::Text, x, y + 0.0300f, 0, 0, item.color, item.label, 0.21f, font::Bold, Align::Center});
    }
}
void append_ping(shvi::ui::DrawList& out, const coop_tactics::Ping& ping, Vec3 from, std::uint64_t now, bool aiming = false) {
    using namespace shvi::ui;
    if (!ping.shown(now) || !finite(from)) return;
    float sx = 0.0f, sy = 0.0f;
    if (!screen_coord(Vec3{ping.x, ping.y, ping.z + 0.6f}, shvi_p2u(&sx), shvi_p2u(&sy)) || !(sx > 0.0f && sx < 1.0f && sy > 0.0f && sy < 1.0f)) return;
    if (aiming && std::hypot((sx - 0.5f) * 1.78f, sy - 0.5f) < 0.06f) return; // Never over the crosshair.
    const auto alpha = static_cast<unsigned char>(245.0f * ping.strength(now));
    const Color ink{96, 220, 255, alpha};
    constexpr float dot = 0.0036f, aspect = 16.0f / 9.0f;
    for (int row = -3; row <= 3; ++row) {
        const float width = dot * static_cast<float>(7 - 2 * std::abs(row)) / aspect;
        out.push_back({DrawCmd::Rect, sx - width * 0.5f, sy + dot * static_cast<float>(row), width, dot, ink, {}});
    }
    char words[24];
    std::snprintf(words, sizeof(words), "%.0f m", std::sqrt(dist_sq(from, Vec3{ping.x, ping.y, ping.z})));
    out.push_back({DrawCmd::Text, sx, sy + 0.017f, 0, 0, ink, words, 0.25f, font::Bold, Align::Center});
}

// The game picks how much of everything to keep and draw by the distance to P1. This makes up for it
// around P2, and checks what the game thinks can be seen.
struct DetailKeeper {
    struct Natives {
        bool area = false, reach = false, carReach = false, onScreen = false, looks = false, drawable = false;
    } natives;
    std::uint64_t looksMs = 0;

    // Characters choose how detailed they are by the camera, and with two cameras taking turns everybody is far from
    // one of them. Only for the two players: somebody further off who was not loaded for drawing took the game down in
    // build 8. The factor stretches the distances they go by. (The game's own name for this is not certain; it
    // sits right where the one for characters' detail belongs, and is the only one there.)
    static void looks(Ref ped, float factor) { shvi::nativedb::PED::_0x438EF01B6A17C8D7(ped, factor, 0); }
    void both(bool on, Ref player, Ref p2, std::uint64_t now) {
        if (!natives.looks || now < looksMs) return;
        looksMs = now + 2000;
        // The game looks up a part of the character that is only there while he is loaded for drawing.
        const auto loaded = [&](Ref who) { return valid(who) && A::DOES_ENTITY_EXIST(who) && natives.drawable && A::DOES_ENTITY_HAVE_DRAWABLE(who); };
        if (loaded(player)) looks(player, on ? 12.0f : 1.0f);
        if (loaded(p2)) looks(p2, on ? 12.0f : 1.0f);
        if (!on) looksMs = UINT64_MAX;
    }
    // The same for the people next to P2, a few at a time and the nearest first: his half is the one that is always far
    // from where the game looks.
    std::uint64_t peopleMs = 0;
    int peopleTold = 0;
    void people(Vec3 at, bool hasIsDead, std::uint64_t now) {
        if (!natives.looks || !natives.drawable || now < peopleMs || !finite(at)) return;
        peopleMs = now + 1000;
        std::vector<std::pair<float, Ref>> near;
        for (const Ref who : around) {
            if (!valid(who) || !A::DOES_ENTITY_EXIST(who)) continue;
            const Vec3 there = A::GET_ENTITY_COORDS(who, true);
            if (finite(there) && dist_sq(there, at) < 40.0f * 40.0f) near.push_back({dist_sq(there, at), who});
        }
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        int done = 0;
        for (const auto& [away, who] : near) {
            if (done >= 12) break;
            if ((hasIsDead && A::IS_ENTITY_DEAD(who)) || !A::DOES_ENTITY_HAVE_DRAWABLE(who)) continue;
            looks(who, 6.0f);
            ++done;
        }
        if (done && peopleTold++ < 3) {
            char line[96];
            std::snprintf(line, sizeof(line), "story_probe: %d of %zu people near P2 keep their detail further", done, near.size());
            shvi::api()->log(line);
        }
    }
    std::uint64_t nextMs = 0;
    bool areaSet = false, told = false;
    std::vector<Ref> around; // People near P2.
    int seen[2][2]{};        // [before P2's frame][on screen or not], for people only P2 can see.
    bool reported = false;

    void stop() {
        if (std::exchange(areaSet, false) && natives.area) A::CLEAR_HD_AREA();
        around.clear();
    }
    void recount() {
        std::memset(seen, 0, sizeof(seen));
        reported = false;
    }
    void update(bool on, const coop_split::View& p1, const coop_split::View& p2, Vec3 at, Ref self, Ref player, std::uint64_t now) {
        if (now < nextMs || !finite(at)) return;
        nextMs = now + 500;
        const Vec3 eye1{p1.position.x, p1.position.y, p1.position.z}, eye2{p2.position.x, p2.position.y, p2.position.z};
        const bool apart = dist_sq(eye1, eye2) > 14.0f * 14.0f;
        around.clear();
        int changed = 0, first = 0, wanted = 0;
        const auto care = [&](std::uint32_t kind, float radius) {
            std::array<Ref, 384> things{};
            const int count = std::clamp(shvi::world_get_all(kind, things.data(), static_cast<int>(things.size())), 0, static_cast<int>(things.size()));
            for (int i = 0; i < count; ++i) {
                const Ref thing = things[i];
                if (!valid(thing) || same(thing, self) || same(thing, player)) continue;
                const Vec3 there = A::GET_ENTITY_COORDS(thing, true);
                if (!finite(there) || dist_sq(there, at) > radius * radius) continue;
                if (kind == SHVI_ENTITY_PED) around.push_back(thing);
                if (!on || !apart || !natives.reach || changed >= 24) continue;
                const float toP1 = std::sqrt(dist_sq(there, eye1)), toP2 = std::sqrt(dist_sq(there, eye2));
                const int now_ = A::GET_ENTITY_LOD_DIST(thing), want = coop_tactics::detail_reach(toP1, toP2, now_);
                if (dispatched() && now_ >= 0 && now_ < 5000 && want > now_ + 10) {
                    A::SET_ENTITY_LOD_DIST(thing, want);
                    if (!changed++) first = now_, wanted = want;
                }
                if (kind == SHVI_ENTITY_VEHICLE && natives.carReach && toP1 > toP2 + 8.0f)
                    A::SET_VEHICLE_LOD_MULTIPLIER(thing, std::clamp(toP1 / std::max(toP2, 5.0f), 1.0f, 5.0f));
            }
        };
        care(SHVI_ENTITY_PED, 70.0f);
        if (on && apart) care(SHVI_ENTITY_VEHICLE, 110.0f);
        if (natives.area && on && apart) {
            // Both of them when they are close enough for one circle.
            const Vec3 mine = A::GET_ENTITY_COORDS(player, true);
            const float between = finite(mine) ? std::sqrt(dist_sq(mine, at)) : 1e9f;
            if (between < 80.0f) A::SET_HD_AREA(Vec3{(at.x + mine.x) * 0.5f, (at.y + mine.y) * 0.5f, (at.z + mine.z) * 0.5f}, between * 0.5f + 25.0f);
            else A::SET_HD_AREA(at, 45.0f);
            areaSet = true;
        } else if (std::exchange(areaSet, false) && natives.area) {
            A::CLEAR_HD_AREA();
        }
        if (changed && !std::exchange(told, true)) {
            char line[128];
            std::snprintf(line, sizeof(line), "story_probe: detail around P2: %d things reach further now, the first from %d to %d m", changed, first, wanted);
            shvi::api()->log(line);
        }
    }
    // Does the game make people ready to be drawn that only P2 looks at?
    void watch(const coop_split::View& p1, const coop_split::View& p2, bool nextIsP2, bool seesAll) {
        if (reported || !natives.onScreen) return;
        const auto shows = [](const coop_split::View& view, Vec3 at, float left, float right) {
            float x = 0.0f, y = 0.0f;
            return view.project({at.x, at.y, at.z}, x, y) && x > left && x < right && y > 0.02f && y < 0.98f;
        };
        for (const Ref ped : around) {
            const Vec3 at = A::GET_ENTITY_COORDS(ped, true);
            if (!finite(at) || !shows(p2, at, 0.30f, 0.70f) || shows(p1, at, -0.25f, 1.25f)) continue;
            ++seen[nextIsP2][A::IS_ENTITY_ON_SCREEN(ped) ? 1 : 0];
        }
        const int before2 = seen[1][0] + seen[1][1], before1 = seen[0][0] + seen[0][1];
        if (before1 < 300 || before2 < 300) return;
        reported = true;
        char line[160];
        std::snprintf(line, sizeof(line), "story_probe: people only P2 can see count as on screen %d%% of the time after P1's frames and %d%% after his (sees everyone %s)",
                      seen[1][1] * 100 / before2, seen[0][1] * 100 / before1, seesAll ? "on" : "off");
        shvi::api()->log(line);
    }
};
struct QuietHud {
    float shown = 0.0f, last = -1.0f, hurt = 0.0f;
    std::string ammo;
    std::uint64_t untilMs = 0;

    void update(const PlayerIndicators::Slot& slot, bool aiming, float dt, std::uint64_t now) {
        const float health = slot.gauge.maximum ? slot.gauge.fraction : 1.0f;
        if (last >= 0.0f && health < last - 0.004f) hurt = std::min(1.0f, hurt + 0.35f + (last - health) * 2.5f);
        if (last < 0.0f || std::fabs(health - last) > 0.004f || slot.ammo != ammo || aiming || health < 0.5f) untilMs = now + 3500;
        last = health;
        ammo = slot.ammo;
        // Badly hurt: it never quite goes away.
        const float floor = health > 0.0f && health < 0.3f ? 0.30f + 0.08f * std::sin(static_cast<float>(now % 6283) * 0.005f) : 0.0f;
        hurt = std::max(hurt - dt * 1.5f, floor);
        const float goal = now < untilMs ? 1.0f : 0.0f;
        shown += (goal - shown) * (1.0f - std::exp(-(goal > shown ? 14.0f : 4.0f) * dt));
    }

    // Right-aligned to `right`, with the bar's bottom at `bottom`. `unit` is the height of a pane line.
    void draw(shvi::ui::DrawList& out, const PlayerIndicators::Slot& slot, shvi::ui::Color accent, float right, float bottom, bool health, bool showAmmo) const {
        using namespace shvi::ui;
        if (shown < 0.02f) return;
        const auto ink = [&](Color c, float strength = 1.0f) {
            c.a = static_cast<std::uint8_t>(static_cast<float>(c.a) * shown * strength);
            return c;
        };
        const coop_style::Painter paint{out};
        constexpr float width = 0.098f, height = 0.0090f;
        if (health && slot.gauge.maximum) {
            const float left = right - width, top = bottom - height, part = std::clamp(slot.gauge.fraction, 0.0f, 1.0f);
            const bool low = part < 0.3f;
            paint.round(left - 0.0010f, top - 0.0018f, width + 0.0020f, height + 0.0036f, 0.0050f, ink({10, 8, 18, 150}), 2);
            // Four parts, so it can be read at a glance.
            for (int i = 0; i < 4; ++i) {
                constexpr float gap = 0.0010f, each = (width - 3.0f * gap) / 4.0f;
                const float x = left + static_cast<float>(i) * (each + gap), fill = std::clamp(part * 4.0f - static_cast<float>(i), 0.0f, 1.0f);
                paint.rect(x, top, each, height, ink({255, 255, 255, 30}));
                const float from = static_cast<float>(i) / 4.0f;
                paint.sunset(x, top, each * fill, height, ink(low ? coop_style::bad : coop_style::mix(coop_style::white, accent, from * 0.8f)),
                             ink(low ? coop_style::orange : coop_style::mix(coop_style::white, accent, (from + 0.25f * fill) * 0.8f)), 3);
            }
        }
        if (showAmmo && !slot.ammo.empty()) {
            // The clip large, the rest small behind it.
            const auto cut = slot.ammo.find_first_of("/|");
            std::string clip = slot.ammo.substr(0, cut), rest = cut == std::string::npos ? "" : slot.ammo.substr(cut + 1);
            while (!clip.empty() && clip.back() == ' ') clip.pop_back();
            while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
            if (slot.unlimited) rest = rest.empty() ? "+" : rest + " +";
            const float middle = bottom - 0.0300f, behind = rest.empty() ? 0.0f : coop_style::width_of(rest, 0.28f, font::Regular) + 0.006f;
            if (!rest.empty()) paint.shadowed(rest, right, middle + 0.0035f, 0.28f, ink({214, 208, 226, 220}), font::Regular, Align::Right);
            const bool number = !clip.empty() && clip[0] >= '0' && clip[0] <= '9';
            paint.shadowed(clip, right - behind, number ? middle : middle + 0.0030f, number ? 0.46f : 0.29f, ink(slot.empty ? coop_style::bad : coop_style::white), font::Bold, Align::Right);
        }
    }
};

void append_badge(shvi::ui::DrawList& reticles, float sx, float sy, shvi::ui::Color accent,
                  const char* label, const coop_health::Gauge& gauge, coop_health::Mode healthBars) {
    using Cmd = shvi::ui::DrawCmd;
    const std::size_t len = std::strlen(label);
    const float badgeW = std::max(0.024f, 0.012f + static_cast<float>(len) * 0.0056f);
    constexpr float badgeH = 0.022f;
    const float bx = sx - badgeW * 0.5f;
    const bool bar = coop_health::overhead(healthBars) && gauge.maximum;
    const float by = std::max(0.f, sy - badgeH - (bar ? .012f : .004f));
    // Translucent dark pill + colored top accent + centered label + downward head pointer
    reticles.push_back({Cmd::Rect, bx, by, badgeW, badgeH, {12, 14, 18, 195}, {}});
    reticles.push_back({Cmd::Rect, bx, by, badgeW, 0.0024f, accent, {}});
    if (bar) {
        reticles.push_back({Cmd::Rect, bx, by + badgeH, badgeW, .008f, {12, 14, 18, 215}, {}});
        append_health_bar(reticles, gauge, bx + .001f, by + badgeH + .001f, badgeW - .002f, .005f);
    }
    reticles.push_back({Cmd::Rect, sx - .0012f, by + badgeH + (bar ? .008f : 0.f), .0024f, .0045f, accent, {}});
    Cmd txt{};
    txt.kind = Cmd::Text;
    txt.x = sx;
    txt.y = by + 0.0040f;
    txt.scale = 0.24f;
    txt.font = shvi::ui::font::Bold;
    txt.color = accent;
    txt.align = shvi::ui::Align::Center;
    txt.text = label;
    reticles.push_back(std::move(txt));
}

bool ped_is_dead(Ref actor, bool hasIsDead, bool hasPedDead) {
    return (hasIsDead && A::IS_ENTITY_DEAD(actor)) ||
        (hasPedDead && A::IS_PED_DEAD_OR_DYING(actor, true));
}

void move_dead_clones(std::vector<CloneSlot>& clones, std::vector<CloneSlot>& corpses,
                      std::uint64_t now, bool hasIsDead, bool hasPedDead) {
    for (auto it = clones.begin(); it != clones.end();) {
        if (!A::DOES_ENTITY_EXIST(it->actor) || !ped_is_dead(it->actor, hasIsDead, hasPedDead)) {
            ++it;
            continue;
        }
        it->deadSinceMs = now;
        it->nextReviveAttemptMs = 0;
        corpses.push_back(std::move(*it));
        it = clones.erase(it);
    }
}

template<class Erase, class FreeDevice>
void prune_missing_clones(Ref player, std::vector<CloneSlot>& clones, std::vector<CloneSlot>& corpses,
                          const std::vector<PendingSpawn>& pending, Erase erase, FreeDevice freeDevice) {
    for (auto* slots : {&clones, &corpses}) {
        for (auto it = slots->begin(); it != slots->end();) {
            if (!same(it->actor, player) && (A::DOES_ENTITY_EXIST(it->actor) || !dispatched())) {
                ++it;
                continue;
            }
            const auto slot = it->slotId;
            it = erase(*slots, it);
            if (find_active_clone(clones, slot) == clones.end() &&
                find_active_clone(corpses, slot) == corpses.end() &&
                find_active_clone(pending, slot) == pending.end()) freeDevice(slot);
        }
    }
}

constexpr std::uint64_t kAutoReviveDelayMs = 5000;

// Respawning may resume script ticks before the destination has finished loading.
// Keep the game camera during the transition and separate reunion from overdue revives.
struct RespawnRecovery {
    enum class Step { Normal, Waiting, Reunite };
    bool pending = false;
    bool havePosition = false;
    Vec3 previous{};
    std::uint64_t readyAt = 0, reviveAt = 0, cameraAt = 0;

    Step update(bool available, Vec3 position, bool gameplay, std::uint64_t now) {
        if (!available || !finite(position)) {
            pending = true;
            havePosition = false;
            readyAt = 0;
            return Step::Waiting;
        }
        if (havePosition && dist_sq(position, previous) > 35.0f * 35.0f) {
            pending = true;
            readyAt = 0;
        }
        previous = position;
        havePosition = true;
        if (!pending) return Step::Normal;
        if (!gameplay) {
            readyAt = 0;
            return Step::Waiting;
        }
        if (!readyAt) readyAt = now + 1500;
        if (now < readyAt) return Step::Waiting;
        pending = false;
        reviveAt = now + 1000;
        cameraAt = now + 3000;
        return Step::Reunite;
    }
};

bool auto_revive_due(const CloneSlot& corpse, bool enabled, std::uint64_t now) {
    return enabled && !detaching(corpse.actor) &&
        now >= corpse.deadSinceMs + kAutoReviveDelayMs && now >= corpse.nextReviveAttemptMs;
}

bool seat_occupied(Ref vehicle, int seat, Ref except = {}) {
    const Ref occupant = A::GET_PED_IN_VEHICLE_SEAT(vehicle, seat);
    return valid(occupant) && !same(occupant, except) && A::DOES_ENTITY_EXIST(occupant);
}

// The title can report an actor as in the vehicle before assigning a seat.
// Only redirect an unseated rider when a teammate actually owns the wheel.
bool unseated_rider(Ref vehicle, Ref actor, Ref player, const std::vector<CloneSlot>& clones) {
    const Ref driver = A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat);
    if (!valid(driver) || same(driver, actor)) return false;
    if (!same(driver, player) && std::none_of(clones.begin(), clones.end(),
        [&](const CloneSlot& c) { return same(c.actor, driver); })) return false;
    const int count = std::clamp(A::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(vehicle), 0, 16);
    for (int seat = 0; seat < count; ++seat) {
        const Ref occupant = A::GET_PED_IN_VEHICLE_SEAT(vehicle, seat);
        if (!dispatched() || same(occupant, actor)) return false;
    }
    return count > 0;
}

bool seat_free(Ref vehicle, int seat, bool hasSeatFree) {
    return !seat_occupied(vehicle, seat) && (!hasSeatFree || A::IS_VEHICLE_SEAT_FREE(vehicle, seat));
}

std::optional<int> occupied_passenger_seat(Ref vehicle, Ref actor, bool hasMaxPass, int cached) {
    if (cached >= 0) {
        const Ref occupant = A::GET_PED_IN_VEHICLE_SEAT(vehicle, cached);
        if (!dispatched()) return std::nullopt;
        if (same(occupant, actor)) return cached;
    }
    const int count = hasMaxPass ? std::clamp(A::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(vehicle), 0, 16) : 1;
    if (hasMaxPass && !dispatched()) return std::nullopt;
    for (int seat = 0; seat < count; ++seat) {
        if (seat == cached) continue;
        const Ref occupant = A::GET_PED_IN_VEHICLE_SEAT(vehicle, seat);
        if (!dispatched()) return std::nullopt;
        if (same(occupant, actor)) return seat;
    }
    return -2;
}

struct VehicleApproach {
    Ref vehicle{};
    int seat = -2;
};

VehicleApproach get_vehicle_approach(Ref actor, bool hasEntering) {
    if (hasEntering) {
        const Ref vehicle = A::GET_VEHICLE_PED_IS_ENTERING(actor, false);
        if (valid(vehicle) && A::DOES_ENTITY_EXIST(vehicle)) {
            return {vehicle, std::max(kDriverSeat, A::GET_SEAT_PED_IS_TRYING_TO_ENTER(actor))};
        }
    }
    return {};
}

bool seat_reserved(Ref vehicle, int seat, const VehicleApproach& playerApproach,
                   const std::vector<CloneSlot>& clones, Ref actor, std::uint64_t now) {
    if (same(playerApproach.vehicle, vehicle) && playerApproach.seat == seat) return true;
    for (const auto& clone : clones) {
        if (same(clone.actor, actor)) continue;
        if (same(clone.targetVeh, vehicle) && clone.targetSeat == seat && now < clone.targetVehUntilMs) return true;
        if (same(clone.assignedVeh, vehicle) && clone.assignedSeat == seat && now < clone.assignedVehUntilMs) return true;
        if (seat == kDriverSeat && same(clone.recentDriverVeh, vehicle) && now < clone.recentDriverUntilMs)
            return true;
    }
    return false;
}

std::optional<int> free_passenger_seat(Ref vehicle, bool hasSeatFree,
                                       const VehicleApproach& playerApproach,
                                       const std::vector<CloneSlot>& clones, Ref actor, std::uint64_t now) {
    const int count = std::clamp(A::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(vehicle), 0, 16);
    for (int seat = 0; seat < count; ++seat) {
        if (seat_free(vehicle, seat, hasSeatFree) &&
            !seat_reserved(vehicle, seat, playerApproach, clones, actor, now)) return seat;
    }
    return std::nullopt;
}

bool is_ally_ped(Ref ped, Ref player, const std::vector<CloneSlot>& clones, Ref self = {}) {
    if (!valid(ped) || same(ped, self)) return false;
    if (valid(player) && same(ped, player)) return true;
    return std::any_of(clones.begin(), clones.end(),
                       [ped](const CloneSlot& c) { return same(c.actor, ped); });
}

bool driver_seat_can_carjack_npc(Ref vehicle, Ref player, const std::vector<CloneSlot>& clones, Ref actor) {
    const Ref wheel = A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat);
    return valid(wheel) && !same(wheel, actor) && !is_ally_ped(wheel, player, clones, actor);
}

std::optional<int> choose_vehicle_seat(Ref vehicle, bool hasSeatFree,
                                       const VehicleApproach& playerApproach, Ref player,
                                       const std::vector<CloneSlot>& clones, Ref actor, std::uint64_t now,
                                       bool allowCarjack = true, bool ownsDriverGuard = false) {
    // An empty wheel guarded for this actor can be occupied directly even if
    // the engine reports its exclusive reservation as unavailable.
    if (!seat_reserved(vehicle, kDriverSeat, playerApproach, clones, actor, now) &&
        (seat_free(vehicle, kDriverSeat, hasSeatFree && !ownsDriverGuard) ||
         (allowCarjack && driver_seat_can_carjack_npc(vehicle, player, clones, actor)))) {
        return kDriverSeat;
    }
    return free_passenger_seat(vehicle, hasSeatFree, playerApproach, clones, actor, now);
}

// Only a new routed input edge can start a passenger task. Vehicle approach,
// jacking and seat changes can end it, never trigger another entry.
constexpr std::uint64_t kPassengerFallbackDelayMs = 650;

constexpr int kDriveTaskDurationMs = 1500;
constexpr std::uint64_t kDriveTaskRefreshMs = 550;

bool refresh_driver_task(int previousAction, int action, std::uint64_t last, std::uint64_t now) {
    return action != previousAction || now - last >= kDriveTaskRefreshMs;
}

bool teammate_at_wheel(Ref vehicle, const std::vector<CloneSlot>& clones) {
    const Ref driver = A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat);
    return dispatched() && valid(driver) &&
        std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& c) { return same(c.actor, driver); });
}

struct PassengerBoarding {
    VehicleApproach reserved{};
    Ref driver{};
    std::uint64_t started = 0, deadline = 0;
    bool fallbackUsed = false;
    bool observedEntry = false;

    bool pending() const { return valid(reserved.vehicle); }

    bool begin(bool requested, Ref car, int seat, Ref wheel, std::uint64_t now) {
        if (!requested || pending() || !valid(car) || seat < 0 || !valid(wheel)) return false;
        reserved = {car, seat};
        driver = wheel;
        started = now;
        fallbackUsed = observedEntry = false;
        deadline = now + kVehicleEntryTimeoutMs;
        return true;
    }

    enum class Result { Idle, Waiting, FallbackSeat, Seated, Cancel, Ended };

    Result observe(std::uint64_t now, Ref currentCar, bool seated, bool driverPresent, bool jacking, bool approaching = false) {
        if (!pending()) return Result::Idle;
        if (valid(currentCar) && !same(currentCar, reserved.vehicle)) {
            *this = {};
            return Result::Ended;
        }
        if (seated || jacking || !driverPresent || now >= deadline) {
            *this = {};
            if (seated) return Result::Seated;
            return valid(currentCar) ? Result::Ended : Result::Cancel;
        }
        observedEntry |= approaching;
        if (!observedEntry && !fallbackUsed && !valid(currentCar) && now - started >= kPassengerFallbackDelayMs) {
            fallbackUsed = true;
            return Result::FallbackSeat;
        }
        return Result::Waiting;
    }
};

// Verify the driver's identity after the old ejection delay without reseating anyone.
struct PassengerWatch {
    Ref car{}, driver{};
    int seat = -2;
    std::uint64_t startedAt = 0;
    std::uint64_t checkAt = 0;
    bool driverLostLogged = false;
};

// Protect a clone driver's wheel from protagonist takeover without leaving
// permanent exclusive-driver state on any vehicle or touching unrelated cars.
struct ExclusiveDriverGuard {
    struct Entry {
        Ref vehicle{};
        Ref driver{};
    };

    bool supported = false;
    std::vector<Entry> active;

    explicit ExclusiveDriverGuard(bool available = false) : supported(available) {}

    bool active_for(Ref vehicle, Ref driver) const {
        return std::any_of(active.begin(), active.end(), [&](const Entry& e) {
            return same(e.vehicle, vehicle) && same(e.driver, driver);
        });
    }

    Ref driver_for(Ref vehicle) const {
        if (!valid(vehicle)) return {};
        const auto it = std::find_if(active.begin(), active.end(), [&](const Entry& e) {
            return same(e.vehicle, vehicle);
        });
        return it != active.end() ? it->driver : Ref{};
    }

    bool claim_driver(Ref vehicle, Ref driver) {
        if (!supported || !valid(vehicle) || !valid(driver)) return false;
        const auto it = std::find_if(active.begin(), active.end(), [&](const Entry& e) {
            return same(e.vehicle, vehicle);
        });
        if (it != active.end() && same(it->driver, driver)) return true;
        if (!A::DOES_ENTITY_EXIST(vehicle) || !dispatched() ||
            !A::DOES_ENTITY_EXIST(driver) || !dispatched()) {
            if (it != active.end() && release_vehicle(it->vehicle)) active.erase(it);
            return false;
        }
        A::SET_VEHICLE_EXCLUSIVE_DRIVER(vehicle, driver, 0);
        if (dispatched()) {
            if (it != active.end()) it->driver = driver;
            else active.push_back({vehicle, driver});
            log("story_probe: exclusive driver acquired");
            return true;
        }
        // Retain the previous driver until a replacement or release succeeds.
        log("story_probe: exclusive driver acquire failed");
        return false;
    }

    void sync(const std::vector<Entry>& desired) {
        if (!supported) {
            active.clear();
            return;
        }
        for (auto it = active.begin(); it != active.end();) {
            const bool stillDesired = std::any_of(desired.begin(), desired.end(), [&](const Entry& d) {
                return same(d.vehicle, it->vehicle);
            });
            if (stillDesired) {
                ++it;
                continue;
            }
            if (release_vehicle(it->vehicle)) it = active.erase(it);
            else ++it;
        }
        for (const auto& d : desired) {
            claim_driver(d.vehicle, d.driver);
        }
    }

    void release_driver(Ref driver) {
        if (!supported || !valid(driver)) return;
        for (auto it = active.begin(); it != active.end();) {
            if (!same(it->driver, driver)) {
                ++it;
                continue;
            }
            if (release_vehicle(it->vehicle)) it = active.erase(it);
            else ++it;
        }
    }

    bool release_for_vehicle(Ref vehicle) {
        if (!supported || !valid(vehicle)) return true;
        const auto it = std::find_if(active.begin(), active.end(), [&](const Entry& e) {
            return same(e.vehicle, vehicle);
        });
        if (it == active.end()) return true;
        if (release_vehicle(it->vehicle)) {
            active.erase(it);
            return true;
        }
        return false;
    }

    void release_all() { sync({}); }

private:
    static void log(const char* msg) {
        if (const auto* a = shvi::api(); a && a->log) a->log(msg);
    }

    static bool release_vehicle(Ref vehicle) {
        if (!valid(vehicle)) return true;
        const bool exists = A::DOES_ENTITY_EXIST(vehicle);
        if (!dispatched()) return false;
        if (!exists) return true;
        A::SET_VEHICLE_EXCLUSIVE_DRIVER(vehicle, Ref{}, 0);
        const bool released = dispatched();
        log(released ? "story_probe: exclusive driver released"
                     : "story_probe: exclusive driver release failed");
        return released;
    }
};

// Keep the wheel reserved while P1 stays seated as a passenger even after
// the clone driver steps out, so P1 never shoves the departing driver or
// auto-shuffles into the vacant driver seat. Transfer to another clone
// boarding the wheel; release once P1 exits or the held clone is no longer live.
void retain_passenger_driver_guard(bool playerInVeh, Ref playerVehicle, Ref wheelOccupant, Ref player,
                                   const std::vector<CloneSlot>& clones, std::uint64_t now,
                                   const ExclusiveDriverGuard& guard,
                                   std::vector<ExclusiveDriverGuard::Entry>& desired) {
    if (!playerInVeh || !valid(playerVehicle) || same(wheelOccupant, player)) return;
    const bool alreadyProtected = std::any_of(desired.begin(), desired.end(), [&](const ExclusiveDriverGuard::Entry& e) {
        return same(e.vehicle, playerVehicle);
    });
    if (alreadyProtected) return;
    for (const auto& clone : clones) {
        if (!valid(clone.actor)) continue;
        const bool boardingWheel =
            (same(clone.targetVeh, playerVehicle) && clone.targetSeat == kDriverSeat && now < clone.targetVehUntilMs) ||
            (same(clone.assignedVeh, playerVehicle) && clone.assignedSeat == kDriverSeat && now < clone.assignedVehUntilMs);
        if (boardingWheel) {
            desired.push_back({playerVehicle, clone.actor});
            return;
        }
    }
    const Ref holder = guard.driver_for(playerVehicle);
    if (!valid(holder)) return;
    const bool liveHolder = std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& clone) {
        if (!same(clone.actor, holder)) return false;
        // A holder who chose a passenger seat no longer reserves the wheel.
        return !(same(clone.assignedVeh, playerVehicle) && clone.assignedSeat >= 0 && now < clone.assignedVehUntilMs);
    });
    if (liveHolder) {
        desired.push_back({playerVehicle, holder});
    }
}

#include "coop_wheel.inl"

bool read_protagonist_accel(InputDevice dev, bool keyboardAvailable,
                            const XInputState padStates[4], const bool padConnected[4],
                            const WinMmPadInfo winmm[kMaxWinMmPads],
                            bool ctrlDown, bool wDown) {
    if (dev == InputDevice::Keyboard || (dev == InputDevice::None && keyboardAvailable)) {
        return !ctrlDown && wDown;
    }
    if (dev == InputDevice::Pad0 || dev == InputDevice::Pad1 ||
        dev == InputDevice::Pad2 || dev == InputDevice::Pad3) {
        const int slot = dev == InputDevice::Pad0 ? 0 : static_cast<int>(dev) - 1;
        if (!padConnected[slot]) return false;
        const auto& gp = padStates[slot].Gamepad;
        return gp.bLeftTrigger <= 60 && gp.bRightTrigger > kXInputTriggerThresh;
    }
    if (dev == InputDevice::Joy0 || dev == InputDevice::Joy1 ||
        dev == InputDevice::Joy2 || dev == InputDevice::Joy3) {
        const int j = static_cast<int>(dev) - static_cast<int>(InputDevice::Joy0);
        if (!winmm[j].connected) return false;
        const std::uint32_t b = winmm[j].state.dwButtons;
        return (b & (1u << 6)) == 0 && (b & (1u << 7)) != 0;
    }
    return false;
}

bool should_shuffle_to_driver(bool inFrontPassenger, bool driverSeatOpen, bool accelDown,
                              bool& prevAccel, std::uint64_t now, std::uint64_t cooldownUntil) {
    const bool rising = accelDown && !prevAccel;
    prevAccel = accelDown;
    return inFrontPassenger && driverSeatOpen && rising && now >= cooldownUntil;
}

// Pass keepTasks=true (arg 3 / bit 0x10) so SET_ENTITY_COORDS(_NO_OFFSET) skips the synchronous
// task-teardown wait at 0x141C97B40 -> 0x144A3B4BE (build 1794606036), which deadlocks
// the script and main threads on VODKA when borrowing an NPC or teleporting a ped.
void teleport_ped_safe(Ref ped, const Vec3& pos) {
    A::SET_ENTITY_COORDS(ped, pos, true, false, false, false, -1.0f);
}

void teleport_ped_safe_exact(Ref ped, const Vec3& pos, bool hasNoOffset) {
    if (hasNoOffset) {
        A::SET_ENTITY_COORDS_NO_OFFSET(ped, pos, true, false, false, -1.0f);
    } else {
        teleport_ped_safe(ped, pos);
    }
}

struct PassengerEntry {
    bool redirecting = false;
    Ref nearest{};
    std::uint64_t checkAgainMs = 0;

    void redirect(bool enabled) {
        if (enabled != redirecting &&
            SetEnvironmentVariableA("LARP_COOP_PASSENGER_REDIRECT", enabled ? "1" : "0")) {
            redirecting = enabled;
        }
    }

    bool take_request() const {
        return take_host_request("LARP_COOP_PASSENGER_REQUEST");
    }

    Ref nearby_vehicle(Vec3 pos, std::uint64_t now, bool refresh) {
        if (refresh || now >= checkAgainMs) {
            nearest = find_nearest_vehicle(pos, kPassengerEntryRadius);
            checkAgainMs = now + 100;
        }
        return nearest;
    }
};

// Discard per-session input and targeting state even when the game needs
// more time to remove the last entity. Preserve a user-selected solo camera.
void restore_solo(Ref player, bool clearTasks, PlayerAimPose& pose, ProtagonistCombatState& combat,
                  PassengerEntry& passenger, CoopCamera& camera, PlayerIndicators& indicators,
                  shvi::ui::DrawList& reticles) {
    passenger.redirect(false);
    passenger.take_request();
    passenger.nearest = {};
    passenger.checkAgainMs = 0;
    pose.update(false);
    combat.footAimTask.release(player, clearTasks);
    combat = {};
    indicators = {};
    reticles.clear();
    if (g_demoTarget) set_demo_target(0);
    camera.update_clone_session(true, false);
}

float desired_walk_pace(float inputMag, bool sprint, bool walk) {
    if (sprint) return 3.0f;
    if (walk) return 1.0f;
    return clampf(0.25f + clampf(inputMag, 0.0f, 1.0f) * 1.75f, 0.25f, 2.0f);
}

bool refresh_walk_task(const CloneSlot& clone, float heading, float pace, std::uint64_t now) {
    if (!clone.wasMoving || clone.lastTaskHdgRad < 0.0f) return true;
    const auto elapsed = now - clone.lastWalkTaskMs;
    const float turn = angle_diff_rad(heading, clone.lastTaskHdgRad);
    return turn > 0.22f || (elapsed >= 35 && (turn > 0.10f ||
        std::fabs(pace - clone.lastWalkPace) > 0.25f)) || elapsed >= 340;
}

// The engine slows a character down to arrive, so a sprint needs its goal well ahead.
// Walking and jogging keep the short goal, which stays on open ground next to walls and
// cars. So does a sprint that is not getting anywhere.
float keyboard_walk_reach(float pace, bool blocked) {
    return pace > 2.5f && !blocked ? 12.0f : 4.5f;
}

Vec3 spot_near_player(Ref player, bool hasForward, int cloneIdx) {
    Vec3 pos = A::GET_ENTITY_COORDS(player, true);
    if (!dispatched()) return Vec3{NAN, NAN, NAN};
    if (!finite(pos)) return pos;
    float fx = 1.0f, fy = 0.0f;
    if (hasForward) {
        Vec3 fwd = A::GET_ENTITY_FORWARD_VECTOR(player);
        float len = std::hypot(fwd.x, fwd.y);
        if (finite(fwd) && len > 0.001f) {
            fx = fwd.x / len;
            fy = fwd.y / len;
        }
    }
    float rx = fy, ry = -fx;
    float side = (cloneIdx == 0) ? 0.0f : ((cloneIdx == 1) ? 1.6f : -1.6f);
    pos.x += fx * 2.5f + rx * side;
    pos.y += fy * 2.5f + ry * side;
    return pos;
}

void update_hud_ready(const std::vector<CloneSlot>& clones,
                      bool camOn, const WinMmPadInfo winmm[kMaxWinMmPads]) {
    char buf[180];
    std::string devices;
    for (std::size_t slot = 0; slot < kMaxClones; ++slot) {
        if (!devices.empty()) devices += "  ";
        const auto clone = find_active_clone(clones, slot);
        char tag[32];
        const char* label = "Not created";
        if (clone != clones.end()) {
            if (g_demoTarget == slot + 1) {
                label = "Main input";
            } else {
                const auto device = g_demoEnabled && !g_menuAvailable.load()
                    ? demo_device(slot, g_demoTarget, InputDevice::None, clones) : clone->device;
                label = device_name(device, winmm);
            }
        }
        std::snprintf(tag, sizeof(tag), "%s: %s", coop_menu::slot_tag(slot), label);
        devices += tag;
    }
    std::snprintf(buf, sizeof(buf), "%s | %s", camOn ? "Dynamic camera" : "Co-op", devices.c_str());
    set_status(buf);
}

// Older ScriptHook builds expose only the drawing natives. The current core also
// reports whether it actually submitted a frame, including after an overlay fault.
bool menu_can_draw(coop_menu::Menu& menu, bool hasOverlayStatus) {
    if (!hasOverlayStatus || shvi::invoke<std::int32_t>(shvi_engine_hash("VI_COOP_OVERLAY_READY"))) return true;
    menu.SetOpen(false);
    publish_menu_open(false);
    while (g_menuInput.Pop() != shvi::ui::Action::None) {}
    return false;
}

void run(void*) {
    auto api = shvi::api();
    init_paths();
    const auto coopIni = coop_ini_path();
    auto healthBars = load_health_bars(coopIni);
    auto menuShortcut = coop_shortcuts::parse(load_coop_setting(coopIni, coop_shortcuts::setting));
    auto phoneCameraMode = coop_phone::parse(load_coop_setting(coopIni, coop_phone::setting));
    bool ammoDisplay = !coop_setting_is(coopIni, "ammo_display", "off");
    bool infiniteAmmo = coop_setting_is(coopIni, "infinite_ammo", "on");
    bool lookAimSetting = coop_setting_is(coopIni, "p1_look_aim", "on");
    std::uint64_t aimModeNoticeUntilMs = 0;
    coop_marks::Board marks;
    GunSpotter gunSpotter;
    coop_weapons::DropWatch dropWatch;
    Voice voice;
    bool silentSaid = false;
    voice.enabled = !coop_setting_is(coopIni, Voice::setting, "off");
    std::string aimNotice;
    auto aimAssist = coop_aim::parse(load_coop_setting(coopIni, coop_aim::assist_setting));
    bool vibrationSetting = !coop_setting_is(coopIni, coop_aim::vibration_setting, "off");
    coop_aim::Vibration vibration;
    auto teammateTags = coop_locate::parse(load_coop_setting(coopIni, coop_locate::tags_setting));
    bool teammateBlips = coop_setting_is(coopIni, coop_locate::blips_setting, "on");
    bool teammateXray = coop_setting_is(coopIni, coop_locate::xray_setting, "on");
    std::array<TeammateBlip, kMaxClones> blips{};
    struct SplitScreen {
        coop_split::Mode mode = coop_split::Mode::Off;
        coop_split::Layout layout = coop_split::Layout::Sides;
        bool minimap = true;
        bool filming = false;
        int mouseSpeed = 100;
        bool running = false, live = false, used = false, reminded = false;
        std::string problem; // Why it cannot run. Cleared by choosing a mode again.
        std::uint64_t noticeUntilMs = 0;
        coop_split::ApartGate gate;
        coop_split::FollowCamera camera;
        coop_split::View p1, p2, decoy;
        std::array<QuietHud, 2> hud{};
        bool cleanHud = true;
        bool autoAim = false, sameCar = true, sharp = true, stopWarp = true, sharpTried = false, warpReady = false;
        coop_scene::Mode world = coop_scene::Mode::Deep;
        coop_far::Way far = coop_far::Way::First;
        bool farTried = false;
        float carTurning = 0.0f, lastCarHeading = 0.0f; // Of P2's car, for his camera.
        bool carKnown = false;
        Focus::Frame focused{};
        coop_sway::Learner sways;
        coop_sway::Walker walker;
        std::uint64_t swaySaidMs = 0;
        coop_ride::Steps steps;
        coop_ride::Seat seat;
        Ref ride{};
        Vec3 rideGoes{};
        bool rideKnown = false;
        bool earsOn = false;     // The game's ears are kept with P1.
        std::uint64_t earsFromMs = 0;
        std::uint64_t wheelUntilMs = 0; // P2's half stands still until then: P1's weapon wheel is in every picture.
        std::uint64_t thirdMs = 0; // How long FSR 3x has really been on.
        bool storeApart = false; // Far enough for the bounced light to be another one, for the log.
        float rushing = 0.0f; // Seconds that somebody has been driving fast, and then how long it still counts.
        int sharpness = 1, fov = 1;
        coop_split::P1Lens p1Lens;
        float p1Wider = 1.0f;
        coop_prompts::Mode prompts = coop_prompts::Mode::Automatic;
        coop_prompts::Watch promptWatch;
        coop_prompts::inputs::Found inputs;
        std::vector<std::uint8_t> inputGroups;
        coop_prompts::Reason promptSaid = coop_prompts::Reason::None;
        bool promptsTried = false, promptsByKey = false, handSaid = false;
        std::uint64_t inputsMs = 0;
        int promptLines = 0;
        std::uint64_t menuMs = 0; // When a menu of the game's was last up.
        std::uint64_t calmSinceMs = 0;
        std::uint64_t watchAtMs = 0; // When to look for what reads the camera's place.
        bool together = false; // One picture, and both players' controls work P1. For pool, golf and the like.
        std::uint64_t togetherMs = 0;
        bool moreTried = false, smoothTried = false, smoothKnown = false, fsrTried = false, fsrKnown = false, thirdTried = false, lensTried = false, hudTried = false, sameTried = false, thirdKnown = false, thirdMarked = false;
        bool allKnown = false, allSaid = false; // Everything has been through its first time here. Then it starts within seconds.
        coop_tactics::BeforeAfter pace;
        coop_quality::Afford afford;
        std::uint64_t carsMs = 0;
        std::array<Ref, 2> cars{};
        bool facesTried = false, seeTried = false, lightTried = false, shadowsTried = false, detailTried = false, detailOn = false;
        std::uint64_t p1BusyUntilMs = 0;
        coop_actions::Carried carried{}, p1Carried{};
        coop_actions::FreeLook freeLook{};
        bool lookHeld = false;
        std::uint64_t crashSinceMs = 0;
        bool worldTried = false;
        std::uint64_t worldAtMs = 0; // When P2's place in the world starts for the first time.
        std::uint64_t liveSinceMs = 0, liveMs = 0, liveTickMs = 0, slowUntilMs = 0, frames = 0, wheelSinceMs = 0, kickedMs = 0;
        bool slowSaid = false;
    } split;
    split.mode = coop_split::parse_mode(load_coop_setting(coopIni, coop_split::mode_setting));
    split.layout = coop_split::parse_layout(load_coop_setting(coopIni, coop_split::layout_setting));
    split.minimap = !coop_setting_is(coopIni, coop_split::map_setting, "off");
    split.mouseSpeed = coop_split::parse_speed(load_coop_setting(coopIni, coop_split::mouse_setting));
    split.autoAim = coop_setting_is(coopIni, coop_split::aim_setting, "on");
    split.cleanHud = !coop_setting_is(coopIni, coop_split::hud_setting, "off");
    split.sameCar = !coop_setting_is(coopIni, coop_split::car_setting, "off");
    split.prompts = coop_prompts::parse(load_coop_setting(coopIni, coop_prompts::setting));
    split.fov = coop_split::parse_fov(load_coop_setting(coopIni, coop_split::fov_setting));
    split.sharpness = coop_split::parse_sharpness(load_coop_setting(coopIni, coop_split::sharp_setting));
    int frameCap = coop_setting_is(coopIni, coop_tactics::cap_setting, "120") ? 120 : coop_setting_is(coopIni, coop_tactics::cap_setting, "90") ? 90 : 60;
    using coop_tactics::Extra;
    coop_tactics::Switches extras{};
    for (std::size_t i = 0; i < extras.size(); ++i) extras[i] = coop_tactics::switches[i].startsOff ? coop_setting_is(coopIni, coop_tactics::switches[i].setting, "on") : !coop_setting_is(coopIni, coop_tactics::switches[i].setting, "off");
    const auto extra = [&extras](Extra e) { return extras[coop_tactics::at(e)]; };
    coop_tactics::Countdown countdown;
    coop_tactics::SyncShot syncShot;
    coop_tactics::Ping ping;
    coop_tactics::Raid raid;
    coop_tactics::Lure lure;
    Crew crew;
    std::unordered_set<std::string> crewTried;
    for (std::size_t i = 0; i < coop_crew::role_keys.size(); ++i)
        if (coop_setting_is(coopIni, coop_crew::role_setting, coop_crew::role_keys[i])) crew.role = static_cast<coop_crew::Role>(i);
    crew.load(coopIni.parent_path() / "coop_loot.txt");
    House house;
    house.load(coopIni, crew);
    Tracks tracks;
    Contracts contracts;
    contracts.load(coopIni);
    Ref lured{};
    bool whistleTried = false, sitGround = true;
    int owedCash = 0;
    std::uint64_t owedSinceMs = 0;
    struct {
        std::string words;
        std::uint64_t untilMs = 0;
        bool bad = false;
    } toast;
    DetailKeeper detail;
    int carPower = 0;
    for (const int percent : {15, 30, 50})
        if (coop_setting_is(coopIni, "p2_car_power", std::to_string(percent).c_str())) carPower = percent;
    bool realGunfire = !coop_setting_is(coopIni, "real_gunfire", "off");
    split.sharp = !coop_setting_is(coopIni, coop_dlss::setting, "off");
    split.smoothKnown = coop_setting_is(coopIni, "smooth_halves_known", "10");
    split.fsrKnown = coop_setting_is(coopIni, "fsr_halves_known", "1");
    split.thirdKnown = coop_setting_is(coopIni, "fsr_3x_known", "1");
    split.allKnown = split.smoothKnown;
    split.stopWarp = !coop_setting_is(coopIni, coop_split::warp_setting, "off");
    split.world = coop_scene::parse(load_coop_setting(coopIni, coop_scene::setting));
    split.far = coop_far::parse(load_coop_setting(coopIni, coop_far::setting));
    bool mouseAimSetting = !coop_setting_is(coopIni, coop_keyboard::mouse_aim_setting, "off");
    PlayerIndicators indicators;
    auto loggedMode = healthBars;
    int loggedPlayers = -1;
    shvi::ui::DrawList reticles;
    reticles.reserve(64);
    bool friendlyFireEnabled = coop_setting_is(coopIni, "friendly_fire", "on");
    bool autoReviveClones = coop_setting_is(coopIni, "clone_revive", "auto");
    set_status("Waiting for Story Mode...");

    const auto has = [api](const char* name) { return api->native_exists(shvi_engine_hash(name)) != 0; };
    const bool hasEntityHealth = has("GET_ENTITY_HEALTH");
    const bool healthAvailable = hasEntityHealth && has("GET_ENTITY_MAX_HEALTH");
    const bool hasPhoneState = api->native_exists(kPhoneState);
    const bool hasPhoneOverlayMode = api->native_exists(kPhoneOverlayMode);
    const bool hasPhoneTask = has("IS_PED_RUNNING_MOBILE_PHONE_TASK");
    const bool hasVehicleLockStatus = has("GET_VEHICLE_DOOR_LOCK_STATUS");
    const bool hasSetVehicleLock = has("SET_VEHICLE_DOORS_LOCKED");
    const bool hasRemoveVehicleWindow = has("REMOVE_VEHICLE_WINDOW");
    const bool hasRelAffectsWanted = has("SET_RELATIONSHIP_GROUP_AFFECTS_WANTED_LEVEL");
    const bool hasSuppressCrime = has("SUPPRESS_CRIME_THIS_FRAME");
    const bool hasMeleeTarget = has("GET_MELEE_TARGET_FOR_PED");
    const bool hasPedInCombat = has("IS_PED_IN_COMBAT");
    const bool menuAvailable = !g_overlayDisabled && has("UI_DRAW_RECT") && has("UI_DRAW_TEXT");
    const bool hasOverlayStatus = has("VI_COOP_OVERLAY_READY");
    g_menuAvailable.store(menuAvailable);
    coop_menu::Menu menu;
    shvi::vi::EngineBackend menuRenderer;
    const auto requestPedOwner = shvi_engine_hash("VI_COOP_REQUEST_PED_OWNER");
    const bool canWaitForPedOwner = api->native_exists(requestPedOwner);
    api->log(menuAvailable ? "story_probe: F8 opens the Co-op menu" :
                             "story_probe: in-game menu requires the ScriptHook overlay");
    for (const auto name : {"PLAYER_PED_ID", "GET_ENTITY_COORDS", "SET_ENTITY_COORDS",
            "GET_ENTITY_MODEL", "DOES_ENTITY_EXIST", "GET_PLAYER_INDEX", "IS_PLAYER_PLAYING",
            "DELETE_PED"}) {
        if (!has(name)) {
            api->log("story_probe: missing native");
            api->log(name);
            set_status("ERROR: falta native en ScriptHook");
            return;
        }
    }

    const bool hasFrameTime     = has("GET_FRAME_TIME");
    const bool hasForward       = has("GET_ENTITY_FORWARD_VECTOR");
    const bool hasEntityVelocity = api->native_exists(kGetEntityVelocity);
    const bool hasEntitySpeedVector = api->native_exists(kGetEntitySpeedVector);
    const bool hasMovingCamera = api->native_exists(kPublishMovingCoopView);
    const bool hasCamCoord      = has("GET_GAMEPLAY_CAM_COORD");
    const bool hasCamFov        = has("GET_GAMEPLAY_CAM_FOV");
    const bool hasCamRot        = has("GET_GAMEPLAY_CAM_ROT");
    const bool hasFinalCamCoord = has("GET_FINAL_RENDERED_CAM_COORD");
    const bool hasFinalCamRot   = has("GET_FINAL_RENDERED_CAM_ROT");
    const bool hasGameplayView  = has("IS_GAMEPLAY_CAM_RENDERING");
    const bool hasCinematicView = has("IS_CINEMATIC_CAM_RENDERING");
    const bool hasIdleCamera    = has("IS_CINEMATIC_IDLE_CAM_RENDERING");
    const bool hasScreenFade    = has("IS_SCREEN_FADED_IN");
    const bool hasHeading       = has("SET_ENTITY_HEADING");
    const bool hasGetHeading    = has("GET_ENTITY_HEADING");
    const bool hasCoordsNoOff   = has("SET_ENTITY_COORDS_NO_OFFSET"), hasSetRotation = has("SET_ENTITY_ROTATION");
    const bool hasDesHeading    = has("SET_PED_DESIRED_HEADING");
    const bool hasDesBlend      = has("SET_PED_DESIRED_MOVE_BLEND_RATIO");
    const bool hasMoveRate      = has("SET_PED_MOVE_RATE_OVERRIDE");
    const bool hasBlockAI       = has("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS");
    const bool hasAccuracy      = has("SET_PED_ACCURACY");
    const bool hasWaterTime     = has("SET_PED_MAX_TIME_IN_WATER");
    const bool hasBreath        = has("SET_PED_MAX_TIME_UNDERWATER");
    const bool hasIkTarget      = has("SET_IK_TARGET");
    const bool hasPlayerImpact  = has("SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT");
    const bool hasLodDist       = has("SET_ENTITY_LOD_DIST");
    const bool hasGestures      = has("SET_PED_CAN_PLAY_GESTURE_ANIMS");
    const bool hasDriverSkill   = has("SET_DRIVER_ABILITY") && has("SET_DRIVER_AGGRESSIVENESS") && has("SET_DRIVER_RACING_MODIFIER");
    const bool hasTopSpeed      = has("MODIFY_VEHICLE_TOP_SPEED");
    const bool hasEstimatedSpeed = has("GET_VEHICLE_ESTIMATED_MAX_SPEED");
    const bool hasKeepTask      = has("SET_PED_KEEP_TASK");
    const bool hasStand         = has("TASK_STAND_STILL");
    const bool hasClearTask     = has("CLEAR_PED_TASKS");
    const bool hasWalkTask      = has("TASK_GO_TO_COORD_ANY_MEANS");
    const bool hasStraightWalkTask = has("TASK_GO_STRAIGHT_TO_COORD");
    const bool hasJump          = has("TASK_JUMP");
    const TraversalNatives traversalNatives{
        has("TASK_CLIMB"), hasJump,
        has("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && has("GET_SHAPE_TEST_RESULT"),
        has("TASK_PUT_PED_DIRECTLY_INTO_COVER"),
        has("IS_PED_JUMPING"), has("IS_PED_CLIMBING"), has("IS_PED_VAULTING"), has("IS_PED_FALLING"),
        has("IS_PED_GOING_INTO_COVER"), hasWalkTask};
    const bool hasIsSprinting   = has("IS_PED_SPRINTING");
    const bool hasInVeh         = has("IS_PED_IN_ANY_VEHICLE");
    const bool hasGetVehUsing   = has("GET_VEHICLE_PED_IS_USING");
    const bool hasEnterVeh      = has("TASK_ENTER_VEHICLE");
    const bool hasLeaveVeh      = has("TASK_LEAVE_VEHICLE");
    const bool hasVehTempAction = has("TASK_VEHICLE_TEMP_ACTION");
    const bool hasSteerBias     = has("SET_VEHICLE_STEER_BIAS");
    const bool hasVehicleControlFloat = has("_0x67ECBD982B3D09A5");
    const bool hasVehFwdSpeed   = has("SET_VEHICLE_FORWARD_SPEED");
    const bool hasGetSeat       = has("GET_PED_IN_VEHICLE_SEAT");
    const bool hasSeatFree      = has("IS_VEHICLE_SEAT_FREE");
    const bool hasMaxPass       = has("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS");
    const bool hasGettingIn = has("IS_PED_GETTING_INTO_A_VEHICLE");
    const bool hasEntering      = has("GET_VEHICLE_PED_IS_ENTERING") && has("GET_SEAT_PED_IS_TRYING_TO_ENTER");
    const bool hasIsJacking     = has("IS_PED_JACKING");
    const bool hasBeingJacked   = has("IS_PED_BEING_JACKED");
    const bool hasGetJackTarget = has("GET_JACK_TARGET");
    const bool hasGetJacker     = has("GET_PEDS_JACKER");
    const bool hasExclusiveDrv  = has("SET_VEHICLE_EXCLUSIVE_DRIVER");
    const bool hasShuffleSeat   = has("TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT");
    const bool hasBoneIndex     = has("GET_ENTITY_BONE_INDEX_BY_NAME");
    const bool hasBonePos       = has("GET_WORLD_POSITION_OF_ENTITY_BONE");
    const bool canBoardAsPassenger = hasInVeh && hasGetSeat && hasClearTask && hasMaxPass &&
        has("SET_PED_INTO_VEHICLE");
    // Never CLEAR_PED_TASKS_IMMEDIATELY: halfway through a door or a carjacking it breaks the game's own
    // update, which then hangs or crashes.
    const auto cancel_vehicle_entry = [](Ref actor) { A::CLEAR_PED_TASKS(actor, true, true); };
    const bool hasLookBehind    = has("IS_GAMEPLAY_CAM_LOOKING_BEHIND");
    const bool hasIsDead        = has("IS_ENTITY_DEAD");
    const bool hasPedDead       = has("IS_PED_DEAD_OR_DYING");
    const bool hasBeingArrested = has("IS_PED_BEING_ARRESTED");
    const bool hasSetHealth     = has("SET_ENTITY_HEALTH");
    const bool hasGetRelGroup   = has("GET_PED_RELATIONSHIP_GROUP_HASH");
    const bool hasSetRelGroup   = has("SET_PED_RELATIONSHIP_GROUP_HASH");
    const bool hasSetRelDef     = has("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH");
    const bool hasSetRelBetween = has("SET_RELATIONSHIP_BETWEEN_GROUPS");
    CoopDamageRules damageRules(has("SET_ENTITY_CAN_BE_DAMAGED_BY_RELATIONSHIP_GROUP"));
    const bool hasSetVisible    = has("SET_ENTITY_VISIBLE");
    const bool hasAimedEntity   = has("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT") && has("IS_ENTITY_A_PED");
    const bool hasHumanPed      = has("IS_PED_HUMAN");
    const bool hasMissionCheck  = has("IS_ENTITY_A_MISSION_ENTITY");
    const bool hasFleeing       = has("IS_PED_FLEEING");
    const bool hasAmbientAnims  = has("SET_PED_CAN_PLAY_AMBIENT_ANIMS");
    const bool hasSecondaryTask = has("CLEAR_PED_SECONDARY_TASK");
    const bool hasGetBlockAI    = has("_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS");
    const bool hasGiveWpnCol    = has("_GIVE_WEAPON_COLLECTION_TO_PED");
    const bool hasHasWeapon     = has("HAS_PED_GOT_WEAPON");
    const bool hasSetWeapon     = has("SET_CURRENT_PED_WEAPON");
    const bool hasGetCurWpn     = has("GET_CURRENT_PED_WEAPON");
    const bool hasWpnEnt        = has("GET_CURRENT_PED_WEAPON_ENTITY_INDEX");
    const bool hasWpnGroup      = has("GET_WEAPONTYPE_GROUP");
    const bool hasMaxClip       = has("GET_MAX_AMMO_IN_CLIP");
    const bool hasReload        = has("MAKE_PED_RELOAD");
    const bool hasShootBullet   = has("SHOOT_SINGLE_BULLET_BETWEEN_COORDS");
    const bool hasShootIgnore   = has("SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY");
    const bool hasHeldWpn       = has("_GET_PED_CURRENT_HELD_WEAPON");
    const bool hasAimWalkTask   = has("TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD");
    const bool hasCombatPed     = has("TASK_COMBAT_PED");
    const bool hasVehAimCoord   = has("TASK_VEHICLE_AIM_AT_COORD");
    const bool hasVehAimPed     = has("TASK_VEHICLE_AIM_AT_PED");
    const bool hasBestWpn       = has("GET_BEST_PED_WEAPON");
    const bool hasVehicleWeapon = has("GET_CURRENT_PED_VEHICLE_WEAPON");
    const bool hasControlPressed = has("IS_CONTROL_PRESSED");
    const bool hasMeleeCheck = has("IS_PED_IN_MELEE_COMBAT"), hasArmedCheck = has("IS_PED_ARMED"),
        hasTalkTarget = has("GET_PLAYER_INTERACTION_TARGET_ENTITY"), hasScenarioCheck = has("IS_PED_USING_ANY_SCENARIO"),
        hasItemCheck = has("IS_PED_RUNNING_TASK_ITEM_INTERACTION");
    const bool hasSetAmmoByType = has("SET_PED_AMMO_BY_TYPE");
    const AmmoNatives ammoNatives{has("GET_PED_AMMO_TYPE_FROM_WEAPON") && has("GET_PED_AMMO_BY_TYPE"),
                                  hasSetAmmoByType, has("IS_PED_RELOADING"), has("_SHOOT_TRIGGER_AT_COORDS"),
                                  hasGetCurWpn, hasHeldWpn, has("IS_PED_SHOOTING"),
                                  healthAvailable && has("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY")};
    const MagazineNatives magazineNatives{has("GET_MAX_AMMO_IN_CLIP"), has("MAKE_PED_RELOAD"), has("TASK_RELOAD_WEAPON"), has("SET_AMMO_IN_CLIP") && has("GET_PED_WEAPON_GUID_AT_ATTACH_POINT") && has("_GET_AMMO_IN_CLIP_BY_INVENTORY_UID"), ammoNatives.reloadState, has("GET_WEAPONTYPE_GROUP")};
    g_fillsMagazines = magazineNatives.fill;
    api->log(infiniteAmmo ? "story_probe: Infinite Ammo ON" : "story_probe: Infinite Ammo OFF");
    if (!ammoNatives.trigger || !ammoNatives.read)
        api->log("story_probe: finite fire unavailable (trigger or inventory read missing)");
    const bool hasRecAmmo       = has("_GET_AMMO_RECOMMENDED_TYPE_FOR_WEAPON") && has("GET_MAX_AMMO");
    const bool hasRefill        = has("_REFILL_AMMO_IN_CURRENT_PED_WEAPON");
    const bool hasPlayerTarget = has("GET_PLAYER_TARGET_ENTITY");
    const bool hasInteractionTarget = has("GET_PLAYER_INTERACTION_TARGET_ENTITY");
    const bool hasGunCheck = has("IS_WEAPON_A_GUN");
    const bool hasBinocularCheck = has("_IS_WEAPON_BINOCULARS");
    const bool hasFreeAimCheck = has("IS_PLAYER_FREE_AIMING");
    const bool hasSimulatedAim = has("SET_PLAYER_SIMULATE_AIMING");
    PlayerAimPose playerPose;
    PlayerShotOrigin playerOrigin{hasWpnEnt, hasBoneIndex && hasBonePos};
    const bool hasPedShooting   = ammoNatives.shooting;
    const bool hasDisableControl= has("DISABLE_CONTROL_ACTION");
    const bool hasDisableFiring = has("DISABLE_PLAYER_FIRING");
    const bool hasControlNormal = has("GET_CONTROL_NORMAL");
    const bool hasControlShake = has("SET_CONTROL_SHAKE");
    const bool hasEntitySpeed = has("GET_ENTITY_SPEED");
    const bool hasIsRagdoll     = has("IS_PED_RAGDOLL");
    const bool hasInMelee       = has("IS_PED_IN_MELEE_COMBAT");
    const bool hasInCombat      = has("IS_PED_IN_COMBAT");
    const bool hasApplyForce    = has("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS");
    const bool hasApplyDmg      = has("APPLY_DAMAGE_TO_PED");
    const bool hasSetCtrlVal    = has("SET_CONTROL_VALUE_NEXT_FRAME");
    const bool hasWantedLevel   = has("GET_PLAYER_WANTED_LEVEL");
    const bool hasScreenCoord   = has("GET_SCREEN_COORD_FROM_WORLD_COORD");
    const bool hasPickupObjExist= has("DOES_PICKUP_OBJECT_EXIST");
    const bool hasIsAttached    = has("IS_ENTITY_ATTACHED");
    const bool hasDeleteObj     = has("DELETE_OBJECT");
    const bool hasSetMission    = has("SET_ENTITY_AS_MISSION_ENTITY");
    const bool hasNoLongerNeed  = has("SET_ENTITY_AS_NO_LONGER_NEEDED");
    const bool hasGetPersChar   = has("VI_GET_PERSISTENT_CHARACTER");
    const bool hasCreatePers    = has("_CREATE_PERSISTENT_CHARACTER");
    const bool hasPersChar      = (hasGetPersChar || hasCreatePers) && has("_IS_PERSISTENT_CHARACTER_VALID") &&
        has("_FORCE_SPAWN_PERSCHAR") && has("_GET_PERSCHAR_PED_INDEX");
    const bool hasDespawnPers   = has("_FORCE_DESPAWN_PERSCHAR");
    const bool hasGetPersModel  = has("_GET_PERSCHAR_MODEL_NAME");
    const bool hasIsModelPed    = has("IS_MODEL_A_PED");
    const bool hasRequestModel  = has("REQUEST_MODEL");
    const auto resolve_perschar = [&](std::uint32_t hash) -> Ref {
        if (hasGetPersChar) {
            Ref pc = A::VI_GET_PERSISTENT_CHARACTER(hash);
            if (valid(pc) && A::_IS_PERSISTENT_CHARACTER_VALID(pc)) return pc;
        }
        if (hasCreatePers) {
            Ref pc = A::_CREATE_PERSISTENT_CHARACTER(hash);
            if (valid(pc) && A::_IS_PERSISTENT_CHARACTER_VALID(pc)) return pc;
        }
        return Ref{};
    };
    const auto resolve_story_model_key = [&](std::uint32_t hash) -> std::uint64_t {
        std::uint64_t key = 0;
        if (hasGetPersModel && hash != 0) {
            const auto nativeKey = shvi::invoke<std::uint64_t>(shvi::sdk::EngineHash("_GET_PERSCHAR_MODEL_NAME"), hash);
            if (dispatched() && nativeKey != 0) key = nativeKey;
        }
        if (key == 0) {
            if (const auto* def = find_story_skin_def(hash)) key = def->fallbackModel;
        }
        if (key == 0 || is_bare_ambient_body_model(key)) return 0;
        if (hasIsModelPed && !trainer::ModelQuery("IS_MODEL_A_PED", key)) return 0;
        return key;
    };
    const auto warm_model = [&](std::uint64_t modelKey) {
        if (hasRequestModel && modelKey != 0) {
            shvi::invoke<void>(shvi::sdk::EngineHash("REQUEST_MODEL"), modelKey, std::uint64_t{0});
        }
    };

    // The first frames of a new teammate leave a trail in the log, one line ahead of each step.
    int traceLines = 0;
    const auto trace = [&](const char* step) {
        if (traceLines <= 0) return;
        --traceLines;
        char line[96];
        std::snprintf(line, sizeof(line), "story_probe: new teammate frame: %s", step);
        api->log(line);
    };

    CoopCamera coopCam;
    coopCam.supported = hasCamCoord && hasGameplayView && api->native_exists(kPublishCoopView);

    FirstSteps farSteps;
    farSteps.load(coopIni, {"faces_people", "far_focus"});
    const bool hasFocus = has("SET_FOCUS_POS_AND_VEL") && has("CLEAR_FOCUS");
    bool focusSet = false;
    std::uint64_t focusMs = 0, focusOffMs = 0, p1NoGroundMs = 0;
    int focusTold = 0;
    const auto end_split = [&] {
        g_frameView.reset();
        if (std::exchange(focusSet, false)) A::CLEAR_FOCUS();
        split.live = false;
        if (!std::exchange(split.running, false)) return;
        coop_split::Sharpen(false);
        coop_split::Stop();
        detail.stop();
        coop_input::ReleaseMouseLook();
        // The shared camera picks up from wherever P1 is looking now.
        coopCam.hasPose = false;
        coopCam.nextAttemptMs = 0;
    };

    const auto apply_clone_relationship = [&](Ref ped, std::uint32_t playerRel) {
        if (playerRel != 0) {
            if (hasSetRelGroup) A::SET_PED_RELATIONSHIP_GROUP_HASH(ped, playerRel);
            if (hasSetRelDef) A::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(ped, playerRel);
            if (hasSetRelBetween) A::SET_RELATIONSHIP_BETWEEN_GROUPS(0, playerRel, playerRel);
            if (hasRelAffectsWanted) A::SET_RELATIONSHIP_GROUP_AFFECTS_WANTED_LEVEL(playerRel, false);
        }
        damageRules.Apply(ped, playerRel, friendlyFireEnabled);
    };
    const auto player_relationship = [&](Ref curPlayer) -> std::uint32_t {
        return hasGetRelGroup && valid(curPlayer) ? A::GET_PED_RELATIONSHIP_GROUP_HASH(curPlayer) : 0;
    };
    auto lock_clone_ai = [&](Ref ped, Ref curPlayer, bool ambientPed = false) {
        // Disconnect borrowed city NPCs from the ambient population/traffic AI so they never
        // wander off, drive away on their own, or bail out of the protagonist's vehicle.
        if (ambientPed && hasSetMission && hasMissionCheck && !A::IS_ENTITY_A_MISSION_ENTITY(ped) &&
            dispatched() && has("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT") &&
            shvi::invoke<std::int32_t>(shvi_engine_hash("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT"))) {
            A::SET_ENTITY_AS_MISSION_ENTITY(ped, true, false);
        }
        if (hasBlockAI) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, true);
        if (hasKeepTask) A::SET_PED_KEEP_TASK(ped, true);
        if (hasAmbientAnims) A::SET_PED_CAN_PLAY_AMBIENT_ANIMS(ped, false);
        // The lines above keep the NPC's own mind out of it. These lift what an NPC cannot do as well as a player.
        if (hasAccuracy) A::SET_PED_ACCURACY(ped, 100);
        if (hasWaterTime) A::SET_PED_MAX_TIME_IN_WATER(ped, 100000.0f);
        if (hasBreath) A::SET_PED_MAX_TIME_UNDERWATER(ped, 45.0f); // Anybody but P1 drowns after a few seconds.
        if (hasPlayerImpact) A::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(ped, false);
        // The game picks detail by the distance to P1. Teammates keep theirs from further away.
        if (hasLodDist) A::SET_ENTITY_LOD_DIST(ped, 600);
        if (hasGestures) A::SET_PED_CAN_PLAY_GESTURE_ANIMS(ped, true, 0);
        if (hasDriverSkill) {
            A::SET_DRIVER_ABILITY(ped, 1.0f);
            A::SET_DRIVER_AGGRESSIVENESS(ped, 1.0f);
            A::SET_DRIVER_RACING_MODIFIER(ped, 1.0f);
        }
        const auto playerRel = player_relationship(curPlayer);
        apply_clone_relationship(ped, playerRel);
        damageRules.ApplyProtagonist(curPlayer, playerRel, friendlyFireEnabled);
    };

    const auto clear_npc_behavior = [&](Ref ped) {
        if (hasAmbientAnims) A::SET_PED_CAN_PLAY_AMBIENT_ANIMS(ped, false);
        if (hasClearTask) A::CLEAR_PED_TASKS(ped, true, true);
        if (hasSecondaryTask) A::CLEAR_PED_SECONDARY_TASK(ped);
    };

    const bool hasDefaultGroup = has("GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH");
    const RemovalSupport cleanupSupport{
        has("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT"), hasMissionCheck, has("DOES_ENTITY_BELONG_TO_THIS_SCRIPT"),
        hasSetMission, hasDespawnPers && hasPersChar, hasNoLongerNeed, hasKeepTask, hasClearTask,
        hasSecondaryTask, hasGetRelGroup && hasSetRelGroup, hasDefaultGroup && hasSetRelDef,
        hasGetBlockAI && hasBlockAI, hasAmbientAnims};

    Ref player{};
    while (!valid(player = A::PLAYER_PED_ID()) || !A::IS_PLAYER_PLAYING(A::GET_PLAYER_INDEX()) ||
           (hasGameplayView && !A::IS_GAMEPLAY_CAM_RENDERING()) ||
           (hasScreenFade && !A::IS_SCREEN_FADED_IN())) {
        api->script_wait(250);
    }
    api->log("story_probe: gameplay visible, waiting for deliberate clone creation");

    XInputLoader xinput;
    xinput.init();
    if (xinput.getState) {
        XInputState probeSt[4]{};
        char xmsg[128];
        std::snprintf(xmsg, sizeof(xmsg), "story_probe: XInput ready (slots: 0=%d 1=%d 2=%d 3=%d)",
                      xinput.poll(0, probeSt[0]) ? 1 : 0, xinput.poll(1, probeSt[1]) ? 1 : 0,
                      xinput.poll(2, probeSt[2]) ? 1 : 0, xinput.poll(3, probeSt[3]) ? 1 : 0);
        api->log(xmsg);
    } else {
        api->log("story_probe: XInput unavailable");
    }

    WinMmLoader winmm;
    winmm.init();
    WinMmPadInfo winmmPads[kMaxWinMmPads]{};
    int winmmCount = winmm.scan(winmmPads);
    {
        char wmsg[160];
        std::snprintf(wmsg, sizeof(wmsg), "story_probe: WinMM pads detected=%d (0=%s 1=%s 2=%s 3=%s)",
                      winmmCount,
                      winmmPads[0].connected ? device_name(InputDevice::Joy0, winmmPads) : "none",
                      winmmPads[1].connected ? device_name(InputDevice::Joy1, winmmPads) : "none",
                      winmmPads[2].connected ? device_name(InputDevice::Joy2, winmmPads) : "none",
                      winmmPads[3].connected ? device_name(InputDevice::Joy3, winmmPads) : "none");
        api->log(wmsg);
    }
    std::uint64_t lastWinMmScanMs = now_ms();

    std::vector<PendingSpawn> pendingSpawns;
    struct LeftBody {
        Ref who;
        std::uint64_t ms;
    };
    std::vector<LeftBody> leftBodies;
    std::vector<PendingCharacterSwap> pendingSwaps;
    std::vector<CloneSlot> clones;
    std::vector<CloneSlot> corpses;
    std::array<ClonePreferences, kMaxClones> slotPreferences{};
    std::array<bool, kMaxClones> spawnFailed{};
    coop_input::Bridge inputBridge;
    coop_input::Snapshot hostInput;
    InputDevice protagonistDevice = InputDevice::None; // Automatic
    InputDevice retainedProtagonistDevice = InputDevice::None;
    bool inputPreferencesLoaded = false;
    const MoveMode mode = hasWalkTask ? MoveMode::Anim : MoveMode::Direct;
    const auto find_pending_clone = [&](std::size_t slotId) {
        return std::find_if(pendingSpawns.begin(), pendingSpawns.end(), [slotId](const PendingSpawn& spawn) {
            return spawn.slotId == slotId;
        });
    };
    const auto find_pending_swap = [&](std::size_t slotId) {
        return std::find_if(pendingSwaps.begin(), pendingSwaps.end(), [slotId](const PendingCharacterSwap& swap) {
            return swap.slotId == slotId;
        });
    };
    const auto release_stalled_perschar = [&](const PendingCharacterSwap& swap) {
        if (swap.mode == CharacterSwapMode::PersChar && swap.persCharForced && hasDespawnPers &&
            valid(swap.persChar) && A::_IS_PERSISTENT_CHARACTER_VALID(swap.persChar)) {
            A::_FORCE_DESPAWN_PERSCHAR(swap.persChar);
        }
    };
    const auto cancel_slot_swap = [&](std::size_t slotId) {
        for (auto it = pendingSwaps.begin(); it != pendingSwaps.end();) {
            if (it->slotId == slotId) {
                release_stalled_perschar(*it);
                it = pendingSwaps.erase(it);
            } else {
                ++it;
            }
        }
    };
    const auto cancel_all_swaps = [&]() {
        for (const auto& swap : pendingSwaps) release_stalled_perschar(swap);
        pendingSwaps.clear();
    };
    const auto request_create = [&](std::size_t slotId) {
        if (slotId >= kMaxClones || cleaning(slotId) || find_active_clone(clones, slotId) != clones.end() ||
            find_active_clone(corpses, slotId) != corpses.end() ||
            find_pending_clone(slotId) != pendingSpawns.end()) return false;
        PendingSpawn spawn{};
        spawn.slotId = slotId;
        pendingSpawns.push_back(std::move(spawn));
        spawnFailed[slotId] = false;
        return true;
    };

    std::uint64_t lastAiLockMs = 0;
    auto lastTickClock = std::chrono::steady_clock::now();
    int idleCamPokeCounterPulse = 0;
    int idleCamSuppressTicks = 0;
    bool prevJump[static_cast<int>(InputDevice::Count)]{};
    bool prevVehToggle[static_cast<int>(InputDevice::Count)]{};
    bool prevWeaponCycle[static_cast<int>(InputDevice::Count)]{};
    bool prevInteract[static_cast<int>(InputDevice::Count)]{};
    CloneKeyboardEdges cloneKeys;
    for (std::size_t i = 0; i < coop_keyboard::defaults.size(); ++i) {
        const auto name = load_coop_setting(coopIni, coop_keyboard::defaults[i].setting);
        if (!name.empty() && !cloneKeys.bindings.set(i, name)) {
            api->log((std::string("story_probe: unknown key \"") + name + "\" for " + coop_keyboard::defaults[i].setting).c_str());
        }
    }
    const EquipNatives equipNatives{hasGiveWpnCol, hasSetWeapon, hasGetCurWpn, hasWpnGroup, has("_GET_BEST_PED_WEAPON_IN_GROUP")};
    const BrawlNatives brawlNatives{hasCombatPed, hasEntityHealth, hasApplyDmg, hasApplyForce, hasHeading, hasClearTask,
                                    has("SET_ENTITY_VELOCITY"), has("IS_PED_PERFORMING_MELEE_ACTION")};
    const bool hasCrouch = has("FORCE_PED_MOTION_STATE") && has("TASK_FORCE_MOTION_STATE") && has("TASK_DUCK");
    coop_keyboard::WalkTrial walkTrial;
    const bool canWalkDirect = has("TASK_GO_STRAIGHT_TO_COORD_RELATIVE_TO_ENTITY") &&
        has("GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS");
    if (canWalkDirect) // For a while a choice, and off in a fresh install: P2 then found his own way instead of going where he was steered.
        walkTrial.mode = coop_keyboard::WalkTrial::Mode::Relative;
    HitParts hitParts;
    hitParts.load(coopIni);
    hitParts.natives = {hasBoneIndex && hasBonePos, has("APPLY_DAMAGE_TO_PED"), hasIsDead, has("TASK_KNOCKED_OUT"), has("SET_PED_CAN_RAGDOLL"), has("_FAKE_SET_PED_LOCO_INJURED"),
                        has("MAKE_PED_DROP_WEAPON"), has("SET_PED_ACCURACY"), has("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS"), has("IS_ENTITY_A_MISSION_ENTITY"), has("IS_PED_HUMAN"),
                        has("IS_PED_IN_ANY_VEHICLE"), has("GET_PED_LAST_DAMAGE_BONE"), hasWpnGroup};
    WalkAnchor walkAnchor;
    walkAnchor.natives = {has("IS_ENTITY_ATTACHED"), has("GET_ENTITY_HEADING"), has("DOES_ENTITY_HAVE_DRAWABLE")};
    EveryFrame everyFrame;
    LivePoses livePoses;
    livePoses.canBones = has("GET_ENTITY_BONE_INDEX_BY_NAME") && has("GET_WORLD_POSITION_OF_ENTITY_BONE") && has("GET_ENTITY_SPEED") && has("DOES_ENTITY_HAVE_DRAWABLE");
    livePoses.canForce = has("FORCE_PED_AI_AND_ANIMATION_UPDATE");
    livePoses.canSpeed = hasEntityVelocity, livePoses.canSeat = has("IS_PED_IN_ANY_VEHICLE") && has("GET_VEHICLE_PED_IS_USING");
    everyFrame.canTell = has("WAS_PED_SKELETON_UPDATED"), everyFrame.canForce = has("FORCE_PED_AI_AND_ANIMATION_UPDATE");
    FirstSteps walkSteps;
    walkSteps.load(coopIni, {"walk_anchor", "p2_every_frame", "live_poses", "p2_looks", "call_notes"});
    coop_keyboard::DetourGuard detour;
    coop_keyboard::WarpGuard warp;
    bool walkLogged = false, crouchLogged = false;
    std::optional<bool> weaponCheckLies;
    coop_keyboard::HoldKey getUp;
    bool keyboardDown = false;
    const bool hasSight = has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY");
    const bool hasSightTo = has("HAS_ENTITY_CLEAR_LOS_TO_COORD");
    g_playerPrefersSight = hasSight;
    TrialMark trial(coopIni.parent_path() / "coop_trial.txt");
    auto lastTrial = trial.take_last();
    // The crash mark could stay behind when nothing had gone wrong, and what really took the game down was the list of
    // every object in the world. So nobody is to blame this once.
    if (!coop_setting_is(coopIni, "last_build", "12")) {
        save_coop_setting(coopIni, "last_build", "12");
        lastTrial = {};
        for (const char* name : {"contract_goods", "notice_brake", "notice_voice"})
            if (coop_setting_is(coopIni, name, "off")) save_coop_setting(coopIni, name, "on");
    }
    if (lastTrial == "all_at_once") {
        split.allKnown = split.smoothKnown = split.fsrKnown = split.thirdKnown = false;
        save_coop_setting(coopIni, "smooth_halves_known", "no");
        save_coop_setting(coopIni, "fsr_halves_known", "no");
        save_coop_setting(coopIni, "fsr_3x_known", "no");
        api->log("story_probe: the game closed while everything was starting together; one after the other this time");
    }
    if (lastTrial == coop_scene::setting) {
        split.world = coop_scene::Mode::Off;
        save_coop_setting(coopIni, coop_scene::setting, "off");
        set_status("P2's hair fix was starting when the game closed, so it is now off");
        api->log("story_probe: the game closed while P2's place in the world was starting; it is now off");
    }
    if (lastTrial == coop_far::setting) {
        split.far = coop_far::Way::Off;
        save_coop_setting(coopIni, coop_far::setting, "off");
        set_status("The detail for far apart was starting when the game closed, so it is now off");
        api->log("story_probe: the game closed while detail by the right player was starting; it is now off");
    }
    if (lastTrial == coop_prompts::setting) {
        split.prompts = coop_prompts::Mode::ByHand;
        save_coop_setting(coopIni, coop_prompts::setting, coop_prompts::keys[static_cast<std::size_t>(split.prompts)]);
        set_status("P1's automatic prompts were starting when the game closed. F3 still shows the whole picture");
        api->log("story_probe: the game closed while P1's automatic prompts were starting; they are now by hand");
    }
    bool soundCheckDue = !coop_setting_is(coopIni, "detail_check_2", "done");
    if (lastTrial == "sound_check") api->log("story_probe: the game closed during the sound check; it will not start by itself again");
    bool workoutsOk = lastTrial != "p2_workout";
    if (!workoutsOk) api->log("story_probe: the game closed while P2 started an exercise; those are off for now");
    if (lastTrial == "split_dlss") {
        split.sharp = false;
        save_coop_setting(coopIni, coop_dlss::setting, "off");
        set_status("Separate DLSS was starting when the game closed, so it is now off");
        api->log("story_probe: the game closed while separate DLSS histories were starting; they are now off");
    }
    voice.supported = has("PLAY_PED_AMBIENT_SPEECH_NATIVE") && has("DOES_CONTEXT_EXIST_FOR_THIS_PED") && has("IS_ANY_SPEECH_PLAYING");
    voice.canShout = has("PLAY_PAIN");
    voice.canPrepare = has("_CREATE_NEW_SCRIPTED_PED_AMBIENT_SPEECH") && has("_PLAY_SOUND_FROM_SCRIPTED_PED_AMBIENT_SPEECH");
    Holdups holdups;
    holdups.natives = {has("TASK_HANDS_UP"), hasBlockAI, has("IS_PED_ARMED"), hasPedInCombat, has("GET_PED_MONEY") && has("SET_PED_MONEY"),
                       has("CREATE_PICKUP") && has("DOES_PICKUP_EXIST"), hasClearTask, has("IS_PED_USING_ANY_SCENARIO")};
    holdups.enabled = !coop_setting_is(coopIni, coop_actions::holdup_setting, "off");
    holdups.canExtend = has("UPDATE_TASK_HANDS_UP_DURATION");
    {
        auto& n = crew.natives;
        n.attach = has("ATTACH_ENTITY_TO_ENTITY") && has("DETACH_ENTITY") && has("IS_ENTITY_ATTACHED") && has("SET_ENTITY_COORDS");
        n.velocity = has("SET_ENTITY_VELOCITY");
        n.bodies = hasIsDead && has("GET_ENTITY_FORWARD_VECTOR") && has("IS_PED_IN_ANY_VEHICLE") && has("IS_ENTITY_ATTACHED") && (n.velocity || n.attach);
        n.visible = has("SET_ENTITY_VISIBLE") && has("IS_ENTITY_VISIBLE") && has("DOES_PICKUP_OBJECT_EXIST") && has("GET_ENTITY_MODEL");
        n.carriable = has("GET_IS_CARRIABLE_ENTITY");
        n.looting = has("GET_LOOTING_PICKUP_TARGET_ENTITY");
        n.interaction = has("GET_PLAYER_INTERACTION_TARGET_ENTITY");
        n.item = has("IS_PED_RUNNING_TASK_ITEM_INTERACTION");
        n.mission = has("SET_ENTITY_AS_MISSION_ENTITY") && has("IS_ENTITY_A_MISSION_ENTITY");
        n.ground = has("PLACE_OBJECT_ON_GROUND_PROPERLY");
        n.isObject = has("IS_ENTITY_AN_OBJECT");
        n.cuff = has("CUFF_PED");
        n.cower = has("TASK_COWER");
        n.stand = has("TASK_STAND_STILL");
        n.timeScale = has("SET_TIME_SCALE");
        n.limp = has("_FAKE_SET_PED_LOCO_INJURED");
        n.gravity = has("SET_GRAVITY_LEVEL");
        n.panic = has("SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME");
        n.storm = has("FORCE_LIGHTNING_FLASH");
        n.force = has("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS");
        n.rate = has("SET_PED_MOVE_RATE_OVERRIDE");
        n.stealth = has("WAS_PED_KILLED_BY_STEALTH");
        n.takedown = has("WAS_PED_KILLED_BY_TAKEDOWN");
        n.head = has("_PED_WAS_KILLED_BY_HEADSHOT");
        n.source = has("GET_PED_SOURCE_OF_DEATH");
        n.most = has("GET_ENTITY_MAX_HEALTH");
    }
    {
        auto& n = house.natives;
        n.blips = coop_locate::kBlips;
        n.heal = has("GET_ENTITY_HEALTH") && has("SET_ENTITY_HEALTH");
        n.most = has("GET_ENTITY_MAX_HEALTH");
        n.wanted = has("GET_PLAYER_WANTED_LEVEL");
        n.clear = has("CLEAR_PLAYER_WANTED_LEVEL");
        n.hours = has("GET_CLOCK_HOURS") && has("GET_CLOCK_MINUTES");
        n.clock = has("SET_CLOCK_TIME");
        n.fix = has("SET_VEHICLE_FIXED"), n.drawable = has("DOES_ENTITY_HAVE_DRAWABLE");
        n.dirt = has("SET_VEHICLE_DIRT_LEVEL");
        n.carHealth = has("GET_VEHICLE_ENGINE_HEALTH") && has("GET_VEHICLE_BODY_HEALTH");
        n.combat = hasPedInCombat;
        n.using_ = hasGetVehUsing;
        n.dead = hasIsDead;
        n.ammoByType = hasSetAmmoByType, n.bestAmmo = hasRecAmmo, n.refill = hasRefill, n.readAmmo = ammoNatives.read;
        n.hasWeapon = hasHasWeapon, n.current = hasGetCurWpn, n.best = hasBestWpn, n.held = hasHeldWpn, n.group = hasWpnGroup;
    }
    {
        auto& n = contracts.natives;
        n.groups = has("GET_PED_RELATIONSHIP_GROUP_HASH"), n.armed = has("IS_PED_ARMED"), n.source = has("GET_PED_SOURCE_OF_DEATH"), n.combat = hasPedInCombat, n.dead = hasIsDead;
        n.drawable = has("DOES_ENTITY_HAVE_DRAWABLE"), n.human = hasHumanPed, n.forward = hasForward, n.sight = has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY");
        n.relation = has("GET_RELATIONSHIP_BETWEEN_PEDS"), n.waypoint = has("IS_WAYPOINT_ACTIVE") && has("_GET_WAYPOINT_COORDS"), n.shooting = has("IS_PED_SHOOTING");
        n.carriable = has("GET_IS_CARRIABLE_ENTITY"), n.pickups = has("DOES_PICKUP_OBJECT_EXIST"), n.attached = has("IS_ENTITY_ATTACHED"), n.carHealth = house.natives.carHealth;
        n.using_ = hasGetVehUsing, n.seats = has("GET_PED_IN_VEHICLE_SEAT"), n.blips = house.natives.blips, n.hours = house.natives.hours;
    }
    if (contracts.steps.crashed(lastTrial)) set_status("Part of the contracts was new when the game closed, so that part is now off");
    if (house.steps.crashed(lastTrial)) set_status("Part of the safe house was new when the game closed, so that part is now off");
    bool tackles = !coop_setting_is(coopIni, coop_actions::tackle_setting, "off"), tackleTried = false, holdupTried = false;
    const TackleNatives tackleNatives{hasJump, has("TASK_KNOCKED_OUT"), hasApplyForce, has("SET_PED_CAN_RAGDOLL"), hasApplyDmg, hasHeading, has("SET_ENTITY_VELOCITY"), hasIsRagdoll, hasClearTask};
    Presence presence;
    presence.natives = {has("TASK_HANDS_UP"), has("TASK_FLEE_PED"), hasCombatPed, hasFleeing, hasPedInCombat, has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), hasForward,
                        hasHumanPed, hasMissionCheck, has("IS_PED_USING_ANY_SCENARIO"), hasClearTask};
    bool noticedTried = false;
    Crimes crimes;
    crimes.load(coopIni);
    crimes.natives = {has("VI_RAISE_PLAYER_WANTED_LEVEL"), hasWantedLevel, has("TASK_FLEE_PED"), hasFleeing, hasPedInCombat, hasCombatPed, has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), has("GET_PED_RELATIONSHIP_GROUP_HASH"),
                      has("DOES_ENTITY_HAVE_DRAWABLE"), hasIsDead, hasMissionCheck, has("IS_PED_ARMED"), hasHumanPed, has("SET_POLICE_IGNORE_PLAYER"),
                      has("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS"), has("IS_PED_SHOOTING"), has("CLEAR_PLAYER_WANTED_LEVEL"), has("TASK_GO_TO_ENTITY"), has("TASK_TURN_PED_TO_FACE_ENTITY"),
                      has("GET_ENTITY_SPEED"), has("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY"), has("TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD"), has("SHOOT_SINGLE_BULLET_BETWEEN_COORDS"), has("SET_EVERYONE_IGNORE_PLAYER")};
    presence.load(coopIni);
    presence.natives.leave = has("TASK_LEAVE_VEHICLE") && has("GET_ENTITY_SPEED"), presence.natives.seat = has("GET_PED_IN_VEHICLE_SEAT");
    if (presence.steps.crashed(lastTrial)) set_status("Drivers minding P2's gun was new when the game closed, so that part is now off");
    if (farSteps.crashed(lastTrial)) set_status("Something for when you are far apart was new when the game closed, so it is now off");
    Focus focus;
    focus.load(coopIni);
    focus.natives = {has("SET_IK_TARGET"), has("TASK_TURN_PED_TO_FACE_ENTITY"), has("TASK_WALK_AWAY"), has("TASK_FLEE_PED"), hasCombatPed, hasPedInCombat, hasFleeing, hasMissionCheck, hasIsDead, hasHumanPed,
                     has("TASK_WANDER_STANDARD"), has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY")};
    if (focus.steps.crashed(lastTrial)) set_status("Picking people out was new when the game closed, so that part is now off");
    Downed downed;
    downed.load(coopIni);
    downed.natives = {has("GET_ENTITY_HEALTH"), has("GET_ENTITY_MAX_HEALTH"), has("SET_ENTITY_HEALTH"), has("SET_ENTITY_INVINCIBLE"), has("TASK_KNOCKED_OUT"), has("SET_PED_CAN_RAGDOLL"), hasClearTask, hasIsDead, has("SET_EVERYONE_IGNORE_PLAYER"),
                      has("SET_ENTITY_MAX_HEALTH"), has("TASK_LEAVE_VEHICLE") && hasGetVehUsing, hasDisableControl};
    const bool hasCutsceneCheck = has("IS_CUTSCENE_ACTIVE");
    if (downed.steps.crashed(lastTrial)) set_status("Getting each other up was new when the game closed, so it is now off");
    if (crimes.steps.crashed(lastTrial)) set_status("People reporting P2 was new when the game closed, so that part is now off");
    Bystanders bystanders;
    bystanders.load(coopIni);
    if (bystanders.steps.crashed(lastTrial)) set_status("One way of noticing P2 was new when the game closed, so that one is now off");
    {
        auto& n = bystanders.natives;
        n.speed = has("GET_ENTITY_SPEED"), n.forward = hasForward, n.touching = has("IS_ENTITY_TOUCHING_ENTITY"), n.mission = hasMissionCheck;
        n.scenario = has("IS_PED_USING_ANY_SCENARIO"), n.armed = has("IS_PED_ARMED"), n.fleeing = hasFleeing, n.combat = hasPedInCombat;
        n.sight = has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), n.groups = has("GET_PED_RELATIONSHIP_GROUP_HASH"), n.source = has("GET_PED_SOURCE_OF_DEATH");
        n.ragdoll = has("SET_PED_CAN_RAGDOLL"), n.knockOut = has("TASK_KNOCKED_OUT"), n.force = hasApplyForce, n.dead = hasIsDead;
        n.walkAway = has("TASK_WALK_AWAY"), n.turn = has("TASK_TURN_PED_TO_FACE_ENTITY"), n.fight = hasCombatPed;
        n.voice = voice.supported, n.seats = has("GET_PED_IN_VEHICLE_SEAT"), n.brake = has("TASK_VEHICLE_TEMP_ACTION"), n.drawable = has("DOES_ENTITY_HAVE_DRAWABLE");
    }
    if (hitParts.steps.crashed(lastTrial)) set_status("Hits on legs or arms were new when the game closed, so that part is now off");
    if (walkSteps.crashed(lastTrial)) set_status("A new way of moving P2 was tried when the game closed, so it is now off");
    GunFeel gunFeel;
    Ears ears;
    ears.natives = {has("IS_PED_SHOOTING"), hasWpnGroup && hasGetCurWpn};
    FirstSteps earSteps;
    earSteps.load(coopIni, {"steady_ears"});
    if (earSteps.crashed(lastTrial)) set_status("Keeping the sound in one place was new when the game closed, so it is now off");
    const std::string soundHolds = load_coop_setting(coopIni, coop_ears::setting);
    const int soundTries = std::atoi(load_coop_setting(coopIni, "sound_holds_tries").c_str()); // Sessions that did not find it.
    gunFeel.load(coopIni);
    gunFeel.natives = {hasEntityHealth, hasPedInCombat, has("IS_PED_SHOOTING"), hasIsDead, has("_TOGGLE_PLAYER_PED_FLINCH"), has("IS_EXPLOSION_IN_SPHERE"), has("HAS_BULLET_IMPACTED_IN_AREA"), false};
    if (gunFeel.steps.crashed(lastTrial)) set_status("Part of what P2 feels in a fight was new when the game closed, so that part is now off");
    Guards guards;
    guards.load(coopIni);
    guards.natives = {has("GET_PED_RELATIONSHIP_GROUP_HASH"), has("IS_PED_ARMED"), has("GET_RELATIONSHIP_BETWEEN_PEDS"), has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), hasForward,
                      hasPedInCombat, hasIsDead, hasCombatPed, has("TASK_TURN_PED_TO_FACE_ENTITY"), has("IS_PED_USING_ANY_SCENARIO"), has("DOES_ENTITY_HAVE_DRAWABLE"), hasMissionCheck, hasHumanPed};
    CarDecoy carDecoy;
    carDecoy.load(coopIni);
    carDecoy.natives = {has("SET_VEHICLE_ALARM"), has("IS_VEHICLE_ALARM_ACTIVATED"), has("SET_VEHICLE_ENGINE_ON"), has("SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED"),
                        has("GET_PED_IN_VEHICLE_SEAT") && has("GET_ENTITY_SPEED"), has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), has("DOES_ENTITY_HAVE_DRAWABLE"), hasIsDead};
    if (carDecoy.steps.crashed(lastTrial)) set_status("Car alarms were new when the game closed, so they are now off");
    DoorBreach doorBreach;
    doorBreach.load(coopIni);
    doorBreach.natives = {hasApplyForce && traversalNatives.probe, has("GET_ENTITY_HEADING"), hasForward, has("DOES_ENTITY_HAVE_DRAWABLE")};
    if (doorBreach.steps.crashed(lastTrial)) set_status("Breaching a door was new when the game closed, so it is now off");
    CleanScene cleanScene;
    cleanScene.load(coopIni);
    cleanScene.natives = {hasIsDead, has("GET_PED_SOURCE_OF_DEATH"), has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), hasForward, hasPedInCombat, has("GET_PED_RELATIONSHIP_GROUP_HASH"), has("IS_PED_ARMED"),
                          has("DOES_ENTITY_HAVE_DRAWABLE"), hasHumanPed};
    if (cleanScene.steps.crashed(lastTrial)) set_status("Counting bodies was new when the game closed, so it is now off");
    WantedWatch wantedWatch;
    wantedWatch.load(coopIni);
    wantedWatch.natives = {hasWantedLevel, has("GET_WANTED_SCORE"), has("IS_PED_A_PLAYER"), hasIsDead, has("GET_PED_SOURCE_OF_DEATH"), has("HAS_ENTITY_CLEAR_LOS_TO_ENTITY"), hasPedInCombat,
                           has("GET_PED_RELATIONSHIP_GROUP_HASH"), has("DOES_ENTITY_HAVE_DRAWABLE"), hasHumanPed, has("IS_PED_SHOOTING"), hasGetVehUsing && has("GET_PED_IN_VEHICLE_SEAT")};
    wantedWatch.steps.crashed(lastTrial); // Only for the log, so nothing on screen.
    WheelSwap wheelSwap;
    wheelSwap.load(coopIni);
    wheelSwap.natives = {has("GET_PED_IN_VEHICLE_SEAT"), has("SET_PED_INTO_VEHICLE"), has("TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT"), has("GET_ENTITY_SPEED"), has("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS"),
                         has("DOES_ENTITY_HAVE_DRAWABLE")};
    if (wheelSwap.steps.crashed(lastTrial)) set_status("Changing seats was new when the game closed, so it is now off");
    if (guards.steps.crashed(lastTrial)) set_status("Guards minding P2 was new when the game closed, so it is now off");
    const bool hasForceHd = has("SET_FORCE_HD_VEHICLE");
    std::uint64_t heardShotMs = 0;
    int stallLines = 0;
    const bool hasMaxHealth = has("GET_ENTITY_MAX_HEALTH"), hasOffset = has("GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS");
    const bool hasLoadGround = has("SET_ENTITY_LOAD_COLLISION_FLAG"), hasMoreGround = has("REQUEST_ADDITIONAL_COLLISION_AT_COORD"),
        hasGround = has("REQUEST_COLLISION_AT_COORD"), hasGroundCheck = has("HAS_COLLISION_LOADED_AROUND_ENTITY"),
        hasWaitCheck = has("IS_ENTITY_WAITING_FOR_WORLD_COLLISION"), hasWake = has("ACTIVATE_PHYSICS"), hasNoDummy = has("SET_DISABLE_SUPERDUMMY"), hasFreeze = has("FREEZE_ENTITY_POSITION"), hasDriveable = has("IS_VEHICLE_DRIVEABLE"),
        hasCarLod = has("SET_VEHICLE_LOD_MULTIPLIER"), hasGroundCar = has("SET_VEHICLE_ON_GROUND_PROPERLY");
    detail.natives = {has("SET_HD_AREA") && has("CLEAR_HD_AREA"), hasLodDist && has("GET_ENTITY_LOD_DIST"), hasCarLod, has("IS_ENTITY_ON_SCREEN"),
                      has("_0x438EF01B6A17C8D7"), has("DOES_ENTITY_HAVE_DRAWABLE")};
    const bool hasObjectCheck = has("IS_ENTITY_AN_OBJECT") && has("GET_ENTITY_MODEL") && has("GET_MODEL_DIMENSIONS"), hasDrawableCheck = has("DOES_ENTITY_HAVE_DRAWABLE"),
        hasTaskCheck = has("GET_IS_TASK_ACTIVE"), hasReadyCheck = has("IS_PED_READY_TO_RENDER"), hasEngineOn = has("SET_VEHICLE_ENGINE_ON"),
        hasKeepEngine = has("SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED");
    bool codeNotes = false;
    std::uint64_t peopleMs = 0;
    struct Side {
        coop_side::Recorder numbers;
        coop_study::ActionWatch watch;
        std::uint64_t shotMs = 0;
        int shots = 0, kind = -1;
        unsigned seen = 0;
        bool shooting = false;
    };
    std::array<Side, 2> sides;
    std::uint64_t sidesMs = 0;
    int sidesSaid = 0;
    const bool sideReloads = has("IS_PED_RELOADING");
    struct CarSide { coop_driving::CarStudy study; Ref car{}; float said = 0.0f; };
    std::array<CarSide, 2> carSides{};
    bool callsWatched = false;
    bool codeNotesDue = !coop_setting_is(coopIni, "code_notes", "25");
    bool detailKnown = coop_setting_is(coopIni, "more_detail_known", "1");
    struct DoorStudy { // What a player does at a door, for the log.
        coop_study::ActionWatch usual, atDoor;
        std::uint64_t probeMs = 0, restMs = 0;
        int lines = 0;
        bool usualDone = false;
    };
    std::array<DoorStudy, 2> doorStudy{};
    struct PushedDoor {
        Ref door{};
        float heading = 0.0f;
        std::uint64_t sinceMs = 0;
    } pushedDoor;
    std::set<std::uint32_t> knownDoors, notDoors; // By model.
    int doorLines = 0, lureLines = 0;
    bool doorTried = false;
    int studyLines = 0, stuckLines = 0, orderLines = 0;
    // Fights: what the game's own swings, blocks and dodges look like from outside.
    const bool hasMeleeFlags = has("IS_PED_PERFORMING_MELEE_ACTION");
    std::array<coop_fight::FlagWatch, 3> meleeFlags{}; // P1, P2, whoever fights them.
    coop_study::ActionWatch p1Fight;
    std::uint64_t meleeLookMs = 0, p1FightMs = 0;
    int meleeLines = 0, p1FightLines = 0;
    const bool hasPushAlong = has("SET_ENTITY_VELOCITY");
    const bool hasSwimCheck = has("IS_PED_SWIMMING") && has("IS_PED_SWIMMING_UNDER_WATER") && has("IS_ENTITY_IN_WATER") && has("GET_ENTITY_SUBMERGED_LEVEL");
    const bool hasMotionState = has("FORCE_PED_MOTION_STATE");
    const bool hasActionMode = has("SET_PED_USING_ACTION_MODE") && has("IS_PED_USING_ACTION_MODE");
    std::uint64_t easeMs = 0;
    const float gunPunch = [&] {
        const auto want = load_coop_setting(coopIni, coop_boom::setting);
        for (std::size_t i = 0; i < coop_boom::keys.size(); ++i)
            if (want == coop_boom::keys[i]) return coop_boom::loudness[i];
        return coop_boom::loudness[2];
    }();
    const bool hasHeadingGet = has("GET_ENTITY_HEADING");
    std::uint64_t statusMs = 0, bodyWaitMs = 0, walkedAfterMs = 0;
    Ref measuredCar{};
    const auto thing_size = [&](Ref thing) {
        Vec3 lower{}, upper{};
        return model_corners(thing, lower, upper) ? Vec3{upper.x - lower.x, upper.y - lower.y, upper.z - lower.z} : Vec3{};
    };
    // Whether something is shaped like a door. Asked once per model.
    const auto is_door = [&](Ref thing) {
        if (!hasObjectCheck || !valid(thing) || !A::DOES_ENTITY_EXIST(thing) || !A::IS_ENTITY_AN_OBJECT(thing)) return false;
        const auto model = A::GET_ENTITY_MODEL(thing);
        if (!model || !dispatched() || notDoors.count(model)) return false;
        if (knownDoors.count(model)) return true;
        const Vec3 box = thing_size(thing);
        if (!dispatched()) return false;
        if (!(box.x > 0.0f && box.z > 0.0f)) return false; // Not known yet.
        const coop_magazine::Size size{box.x, box.y, box.z};
        const bool door = coop_magazine::door_like(size);
        (door ? knownDoors : notDoors).insert(model);
        if (doorLines++ < 40) {
            char line[128];
            std::snprintf(line, sizeof(line), "story_probe: in the way: model %08X, %.2f x %.2f x %.2f m%s", model, size.x, size.y, size.z, door ? ", a door" : "");
            api->log(line);
        }
        return door;
    };
    const bool hasLights = has("SET_VEHICLE_LIGHTS"), hasUpside = has("IS_ENTITY_UPSIDEDOWN"), hasShootingCheck = has("IS_PED_SHOOTING"),
        hasPadValue = has("GET_CONTROL_NORMAL");
    const bool hasSeats = has("TASK_USE_NEAREST_SCENARIO_TO_COORD") && has("IS_PED_USING_ANY_SCENARIO") && hasClearTask,
        hasSitDown = has("TASK_START_SCENARIO_IN_PLACE_HASH");
    if (codeNotesDue && lastTrial == "code_notes") {
        codeNotesDue = false;
        save_coop_setting(coopIni, "code_notes", "25");
        (void)walkSteps.crashed("call_notes");
        api->log("story_probe: the game closed during the code notes; they will not start again");
    }
    for (std::size_t i = 0; i < extras.size(); ++i) {
        const auto& item = coop_tactics::switches[i];
        if (lastTrial != item.setting) continue;
        extras[i] = false;
        save_coop_setting(coopIni, item.setting, "off");
        set_status((std::string(item.label) + " was starting when the game closed, so it is now off").c_str());
        api->log((std::string("story_probe: the game closed while this was starting, so it is now off: ") + item.label).c_str());
    }
    if (lastTrial == coop_actions::holdup_setting) {
        holdups.enabled = false;
        save_coop_setting(coopIni, coop_actions::holdup_setting, "off");
        set_status("A hold-up was starting when the game closed, so hold-ups are now off");
        api->log("story_probe: the game closed while a hold-up was starting; they are now off");
    }
    if (lastTrial == coop_actions::tackle_setting) {
        tackles = false;
        save_coop_setting(coopIni, coop_actions::tackle_setting, "off");
        set_status("A tackle was starting when the game closed, so tackles are now off");
        api->log("story_probe: the game closed during the first tackle; they are now off");
    }
    if (lastTrial == Voice::setting) {
        voice.enabled = false;
        save_coop_setting(coopIni, Voice::setting, "off");
        set_status("P2's voice was being tried when the game closed, so it is now off");
        api->log("story_probe: the game closed while P2's voice was being tried; it is now off");
    }
    if (lastTrial == "stop_frame_warp") {
        split.stopWarp = false;
        save_coop_setting(coopIni, coop_split::warp_setting, "off");
        set_status("The game closed while the mod was turning Frame Warp off, so it no longer does");
        api->log("story_probe: the game closed while Frame Warp was being turned off; the mod no longer does that");
    }
    if (lastTrial == "teammate_blips") {
        teammateBlips = false;
        save_coop_setting(coopIni, coop_locate::blips_setting, "off");
        set_status("Minimap blips were starting when the game closed, so they are now off");
        api->log("story_probe: the game closed while minimap blips were starting; they are now off");
    }
    std::array<std::uint64_t, kMaxClones> blipReadyMs{};
    bool blipsTried = false;
    const bool hasBlips = coop_locate::kBlips && has("BLIP_ADD_FOR_COORDS") && has("SET_BLIP_COORDS") && has("DOES_BLIP_EXIST") && has("REMOVE_BLIP");
    // Downed teammates keep their blip, and it goes with them when they leave.
    const auto update_blips = [&](Ref playerVehicle, std::uint64_t now) {
        trial.update(now);
        if (!hasBlips) return;
        for (std::size_t slot = 0; slot < blips.size(); ++slot) {
            const auto clone = find_active_clone(clones, slot);
            const auto corpse = find_active_clone(corpses, slot);
            const Ref actor = clone != clones.end() ? clone->actor : corpse != corpses.end() ? corpse->actor : Ref{};
            const bool present = teammateBlips && valid(actor) && A::DOES_ENTITY_EXIST(actor);
            // Riding with P1 puts it right on top of the player's own marker.
            const bool together = present && valid(playerVehicle) && same(A::GET_VEHICLE_PED_IS_USING(actor, false), playerVehicle);
            // Let a new teammate finish loading before the map hears about them.
            if (!present) blipReadyMs[slot] = 0;
            else if (!blipReadyMs[slot]) blipReadyMs[slot] = now + 5000;
            const bool ready = present && !together && now >= blipReadyMs[slot];
            if (ready && !std::exchange(blipsTried, true)) trial.begin("teammate_blips", now);
            blips[slot].update(ready, ready ? A::GET_ENTITY_COORDS(actor, false) : Vec3{}, now);
        }
    };
    bool sprintBoostLogged = false;
    bool helpHintShown = false;
    PassengerEntry passengerEntry;
    PassengerBoarding boarding;
    PassengerWatch passengerWatch;
    ExclusiveDriverGuard exclusiveDriver(hasExclusiveDrv);
    if (!hasExclusiveDrv) api->log("story_probe: SET_VEHICLE_EXCLUSIVE_DRIVER unavailable");
    bool prevProtPassengerAccel = false;
    Ref p1ShuffleVeh{};
    std::uint64_t p1ShuffleUntilMs = 0;
    const bool legacyDemo = g_demoEnabled && !menuAvailable;
    struct AppearanceRequest {
        std::size_t slot;
        Ref recipient;
        bool aimed;
        int candidateIndex = 0;
        Ref highlightedNpc{};
        bool immediate = false;
    };
    bool borrowingEnabled = true;
    bool clonePickupsEnabled = true;
    bool sharePickupsEnabled = true;
    bool autoProtUsesKeyboard = false;
    RespawnRecovery recovery;
    GamepadMenuPoller padMenu;
    ProtagonistCombatState protCombat{};
    coop_phone::CameraPolicy phoneCameraPolicy;
    Ref chaseVehicle{};
    std::optional<VehicleChasePose> chasePose;
    Vec3 previousChasePosition{};
    std::uint64_t previousChaseMs = 0;
    bool chasePublished = false;
    const auto set_phone_overlay = [&](bool active) {
        if (hasPhoneOverlayMode) shvi::invoke<void>(kPhoneOverlayMode, std::int32_t{active});
    };
    struct CloneHealthSample { Ref actor{}; int health = 0; };
    std::array<CloneHealthSample, 3> cloneHealthSamples{};
    std::uint64_t suppressCrimeUntil = 0;
    std::uint64_t pendingTeamWeaponSyncAtMs = 0;
    std::uint64_t lastIdleCamPokeMs = 0;
    std::optional<AppearanceRequest> appearanceRequest;
    std::string appearanceMessage;
    KeyEdge appearanceConfirm{shvi::ui::vk::Return};
    KeyEdge appearanceCancel{shvi::ui::vk::Back};
    KeyEdge appearancePrev{shvi::ui::vk::Left};
    KeyEdge appearanceNext{shvi::ui::vk::Right};
    std::array<KeyEdge, 4> menuKeys{{
        {shvi::ui::vk::Up}, {shvi::ui::vk::Down}, {shvi::ui::vk::Return}, {shvi::ui::vk::Back}
    }};
    const auto is_already_tracked = [&](Ref ped) {
        const auto matches = [ped](const CloneSlot& c) { return same(c.actor, ped); };
        return detaching(ped) || std::any_of(clones.begin(), clones.end(), matches) ||
            std::any_of(corpses.begin(), corpses.end(), matches);
    };

    update_hud_ready(clones, false, winmmPads);

    if (coopCam.supported) api->log(g_keyboardRegistered ? "story_probe: Ctrl+6 ready (window keyboard events)"
                                                        : "story_probe: Ctrl+6 ready (keyboard polling)");

    while (true) {
        api->script_wait((!removals.empty() || !pendingSpawns.empty() || !pendingSwaps.empty() || !clones.empty() ||
                          (autoReviveClones && !corpses.empty()) || keyboardDown || coopCam.active || menu.IsOpen()) ? 0 : 30);

        const auto tickClock = std::chrono::steady_clock::now();
        std::uint64_t tNow = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(tickClock.time_since_epoch()).count());
        float dt = std::chrono::duration<float>(tickClock - lastTickClock).count();
        lastTickClock = tickClock;
        if (hasFrameTime) {
            const float engineDt = A::GET_FRAME_TIME();
            if (dispatched() && std::isfinite(engineDt) && engineDt >= 0.001f && engineDt <= 0.1f) {
                dt = engineDt;
            }
        }
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.004f) dt = 0.004f;

        crew.check_time(tNow);
        player = A::PLAYER_PED_ID();
        const auto player_foot_tasks_available = [&] {
            return valid(player) && !boarding.pending() &&
                (!hasInVeh || !A::IS_PED_IN_ANY_VEHICLE(player, false, false, true)) &&
                (!hasGettingIn || !A::IS_PED_GETTING_INTO_A_VEHICLE(player)) &&
                !valid(get_vehicle_approach(player, hasEntering).vehicle);
        };
        const bool playing = valid(player) && A::IS_PLAYER_PLAYING(A::GET_PLAYER_INDEX());
        auto step = RespawnRecovery::Step::Normal;
        if (!removals.empty() || !clones.empty() || !corpses.empty() || coopCam.selected) {
            const bool available = playing && (!hasScreenFade || A::IS_SCREEN_FADED_IN()) &&
                !ped_is_dead(player, hasIsDead, hasPedDead) &&
                (!hasBeingArrested || !A::IS_PED_BEING_ARRESTED(player));
            const bool pending = recovery.pending;
            step = recovery.update(available, available ? A::GET_ENTITY_COORDS(player, true) : Vec3{},
                                   !hasGameplayView || (available && A::IS_GAMEPLAY_CAM_RENDERING()), tNow);
            if (!pending && recovery.pending) {
                api->log("story_probe: waiting for gameplay after protagonist transition");
                coopCam.hasPose = false;
                protCombat = {};
            }
        } else {
            recovery = {};
        }
        const bool autoRespawnBring = step == RespawnRecovery::Step::Reunite && !clones.empty();
        if (!playing || step == RespawnRecovery::Step::Waiting) {
            if (valid(player)) downed.alone(false, tNow), crimes.alone(false, tNow);
            indicators = {};
            playerPose.update(false);
            passengerEntry.redirect(false);
            passengerEntry.take_request();
            passengerWatch = {};
            exclusiveDriver.release_all();
            prevProtPassengerAccel = false;
            p1ShuffleVeh = {};
            p1ShuffleUntilMs = 0;
            menu.SetOpen(false);
            publish_menu_open(false);
            appearanceRequest.reset();
            g_appearancePromptOpen.store(false);
            clear_appearance_key_events();
            cancel_all_swaps();
            inputBridge.SetRoute(coop_input::Route::Legacy);
            inputBridge.SetCameraRoute(coop_input::Route::Legacy);
            inputBridge.SetPassengerCombat(false);
            if (g_demoTarget) set_demo_target(0);
            boarding = {};
            end_split();
            if (coopCam.active) coopCam.disable();
            if (chasePublished) release_coop_view();
            chasePublished = false;
            chaseVehicle = {};
            chasePose.reset();
            previousChaseMs = 0;
            coopCam.pausedForVehicle = false;
            coopCam.pausedForPhone = false;
            phoneCameraPolicy = {};
            set_phone_overlay(false);
            coopCam.nextAttemptMs = 0;
            cloneHealthSamples = {};
            suppressCrimeUntil = 0;
            continue;
        }

        if (!g_keyboardRegistered) poll_hotkeys();

        if (hasSuppressCrime && friendlyFireEnabled && (!clones.empty() || tNow < suppressCrimeUntil)) {
            constexpr float kCloseCombatRadiusSq = 4.0f * 4.0f;
            constexpr std::uint64_t kCrimeGraceMs = 600;
            const auto position = A::GET_ENTITY_COORDS(player, true);
            const auto meleeTarget = hasMeleeTarget ? A::GET_MELEE_TARGET_FOR_PED(player) : Ref{};
            const bool inMelee = hasInMelee && A::IS_PED_IN_MELEE_COMBAT(player);
            auto previousHealth = cloneHealthSamples;
            cloneHealthSamples = {};
            for (const auto& clone : clones) {
                if (!valid(clone.actor) || !A::DOES_ENTITY_EXIST(clone.actor)) continue;
                const auto clonePos = A::GET_ENTITY_COORDS(clone.actor, true);
                const bool nearby = finite(position) && finite(clonePos) &&
                    dist_sq(position, clonePos) <= kCloseCombatRadiusSq;
                if (nearby && (same(meleeTarget, clone.actor) ||
                    (inMelee && hasPedInCombat && A::IS_PED_IN_COMBAT(player, clone.actor)))) {
                    suppressCrimeUntil = tNow + kCrimeGraceMs;
                }
                if (hasEntityHealth) {
                    const int health = A::GET_ENTITY_HEALTH(clone.actor);
                    const auto& previous = previousHealth[clone.slotId];
                    if (nearby && same(previous.actor, clone.actor) && health < previous.health)
                        suppressCrimeUntil = tNow + kCrimeGraceMs;
                    cloneHealthSamples[clone.slotId] = {clone.actor, health};
                }
            }
            if (tNow < suppressCrimeUntil) A::SUPPRESS_CRIME_THIS_FRAME(player, 0u, 0, 0, 0);
        } else {
            cloneHealthSamples = {};
            suppressCrimeUntil = 0;
        }

        const bool p1Up = !ped_is_dead(player, hasIsDead, hasPedDead);
        if (clones.size() == 1 && valid(clones[0].actor) && A::DOES_ENTITY_EXIST(clones[0].actor)) {
            auto& c = clones[0];
            const bool riding = hasInVeh && A::IS_PED_IN_ANY_VEHICLE(c.actor, false, false, true);
            downed.floor(c.actor, player, p1Up, riding, extra(Extra::GetUp) && !(hasCutsceneCheck && shvi::invoke<std::int32_t>(shvi_engine_hash("IS_CUTSCENE_ACTIVE"))), trial.active(), tNow, [&](const char* setting) { trial.begin(setting, tNow); });
            if (ammoNatives.read && !infiniteAmmo && !c.ammoAtMs && tNow - c.ammoSeenMs > 2000 && !ped_is_dead(c.actor, hasIsDead, hasPedDead)) {
                c.ammoSeenMs = tNow;
                c.ammoKept.clear();
                for (const auto& gun : c.arsenal)
                    if (const auto type = A::GET_PED_AMMO_TYPE_FROM_WEAPON(c.actor, gun.weaponHash)) c.ammoKept.push_back({static_cast<std::uint32_t>(type), A::GET_PED_AMMO_BY_TYPE(c.actor, type)});
            }
            if (c.ammoAtMs && tNow >= c.ammoAtMs) {
                c.ammoAtMs = 0;
                for (const auto& kept : c.ammoKept)
                    if (hasSetAmmoByType && kept.count > 0) A::SET_PED_AMMO_BY_TYPE(c.actor, kept.type, kept.count, 0);
            }
        }
        const std::size_t previousBodies = corpses.size();
        const bool hadLiveClones = !clones.empty();
        move_dead_clones(clones, corpses, tNow, hasIsDead, hasPedDead);
        for (std::size_t i = previousBodies; i < corpses.size(); ++i) {
            damageRules.Release(corpses[i].actor);
            exclusiveDriver.release_driver(corpses[i].actor);
            if (g_demoTarget == corpses[i].slotId + 1) set_demo_target(0);
            char msg[96];
            std::snprintf(msg, sizeof(msg), "%s died", coop_menu::slot_tag(corpses[i].slotId));
            set_status(msg);
            api->log(msg);
        }
        // What keeps somebody safe or looked for ends with the two of them. Below here nothing runs without P2.
        if (clones.empty() || !p1Up) {
            const bool died = p1Up && previousBodies != corpses.size();
            downed.alone(died, tNow);
            crimes.alone(died, tNow);
        }
        if (previousBodies != corpses.size()) {
            if (clones.empty()) damageRules.ApplyProtagonist({}, 0, friendlyFireEnabled);
            if (hadLiveClones && clones.empty()) {
                boarding = {};
                exclusiveDriver.release_all();
                pendingTeamWeaponSyncAtMs = 0;
                restore_solo(player, hasClearTask && player_foot_tasks_available(), playerPose, protCombat,
                             passengerEntry, coopCam, indicators, reticles);
            }
            update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
        }

        XInputState padStates[4]{};
        bool padConnected[4]{false, false, false, false};
        const bool hostRouting = inputBridge.Read(hostInput);
        const bool testingEnabled = hostRouting || g_demoEnabled;
        if (hostRouting) {
            if (!inputPreferencesLoaded) {
                read_input_preferences(protagonistDevice, slotPreferences);
                inputPreferencesLoaded = true;
                api->log("story_probe: shared LARP input ready");
            }
            for (std::size_t slot = 0; slot < kControllerSlots.size(); ++slot) {
                padConnected[slot] = (hostInput.connected & (1u << slot)) != 0;
                padStates[slot].Gamepad = host_gamepad(hostInput.pads[slot]);
            }
            for (auto& pad : winmmPads) pad = {};
        } else {
            for (std::uint32_t s = 0; s < 4; ++s) padConnected[s] = xinput.poll(s, padStates[s]);
            if (tNow - lastWinMmScanMs >= 2000) {
                lastWinMmScanMs = tNow;
                winmm.scan(winmmPads);
            } else {
                winmm.poll_all(winmmPads);
            }
        }
        const auto reserved_for_clone = [&](InputDevice device) {
            return std::any_of(slotPreferences.begin(), slotPreferences.end(), [&](const auto& slot) {
                return !slot.autoAssignDevice && slot.device == device;
            });
        };
        const auto resolve_protagonist = [&] {
            if (hostRouting) {
                if (protagonistDevice != InputDevice::None) return protagonistDevice;
                if (retainedProtagonistDevice != InputDevice::None) {
                    if (!reserved_for_clone(retainedProtagonistDevice) &&
                        is_device_available(retainedProtagonistDevice, padConnected, winmmPads)) {
                        return retainedProtagonistDevice;
                    }
                    retainedProtagonistDevice = InputDevice::None;
                }
                for (const auto device : kControllerSlots) {
                    if (!reserved_for_clone(device) && is_device_available(device, padConnected, winmmPads)) return device;
                }
                return reserved_for_clone(InputDevice::Keyboard) ? InputDevice::None : InputDevice::Keyboard;
            }
            for (const auto device : {InputDevice::Pad0, InputDevice::Joy0, InputDevice::Pad1,
                                      InputDevice::Pad2, InputDevice::Pad3}) {
                if (is_device_available(device, padConnected, winmmPads)) return device;
            }
            return InputDevice::None;
        };
        auto primaryPad = resolve_protagonist();
        const auto has_main_device = [&] {
            return primaryPad != InputDevice::None && (primaryPad != InputDevice::Keyboard || hostRouting) &&
                is_device_available(primaryPad, padConnected, winmmPads);
        };
        if (!legacyDemo) {
            bool changed = false;
            for (auto& clone : clones) {
                if (clone.device == primaryPad || !is_device_available(clone.device, padConnected, winmmPads)) {
                    changed |= clone.device != InputDevice::None;
                    clone.device = InputDevice::None;
                }
            }
            for (auto& clone : clones) {
                if (clone.device != InputDevice::None) continue;
                const auto& preference = slotPreferences[clone.slotId];
                if (preference.autoAssignDevice) {
                    clone.device = pick_default_device(clones, padConnected, winmmPads, primaryPad, slotPreferences);
                } else if (preference.device != primaryPad && is_device_available(preference.device, padConnected, winmmPads) &&
                           !device_in_use(clones, preference.device)) {
                    clone.device = preference.device;
                }
                changed |= clone.device != InputDevice::None;
            }
            if (changed) update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
        }

        const auto can_assign = [&](std::size_t slot, InputDevice device) {
            return can_assign_device(slot, device, clones, slotPreferences, padConnected, winmmPads, primaryPad);
        };
        const auto assign_device = [&](std::size_t slot, InputDevice device, bool automatic) {
            if (!set_clone_preference(slotPreferences, slot, {device, automatic}, protagonistDevice, hostRouting)) {
                set_status("The device assignment could not be saved");
            }
            const auto actor = find_active_clone(clones, slot);
            if (actor == clones.end()) return;
            actor->device = device;
            actor->lastTaskHdgRad = -10.0f;
            if (device != InputDevice::None) {
                const auto id = static_cast<int>(device);
                prevJump[id] = prevVehToggle[id] = prevWeaponCycle[id] = true;
            }
        };
        const auto free_device = [&](std::size_t slot) {
            if (!slotPreferences[slot].autoAssignDevice) {
                const auto freedDevice = slotPreferences[slot].device;
                if (!set_clone_preference(slotPreferences, slot, {}, protagonistDevice, inputPreferencesLoaded)) {
                    api->log("story_probe: could not save the freed clone device");
                }
                // Releasing an earlier controller must not reroute an active protagonist.
                if (hostRouting && protagonistDevice == InputDevice::None &&
                    primaryPad != InputDevice::None && freedDevice != primaryPad &&
                    resolve_protagonist() == freedDevice) {
                    retainedProtagonistDevice = primaryPad;
                }
            }
        };
        const auto detach = [&](const CloneSlot& c) {
            damageRules.Release(c.actor);
            exclusiveDriver.release_driver(c.actor);
            if (same(protCombat.aimLock, c.actor)) protCombat.aimLock = {};
            for (auto& ally : clones) {
                if (same(ally.lastAimLock, c.actor)) ally.lastAimLock = {};
            }
            if (appearanceRequest && same(appearanceRequest->recipient, c.actor)) appearanceRequest.reset();
            cancel_slot_swap(c.slotId);
            if (same(boarding.driver, c.actor)) boarding = {};
            indicators = {};
            reticles.clear();
            loggedPlayers = -1;
        };
        const auto erase_clone = [&](std::vector<CloneSlot>& slots, auto selected) {
            const bool hadClones = !clones.empty();
            if (g_demoTarget == selected->slotId + 1) set_demo_target(0);
            detach(*selected);
            const auto next = slots.erase(selected);
            if (hadClones && clones.empty()) {
                damageRules.ApplyProtagonist({}, 0, friendlyFireEnabled);
                pendingTeamWeaponSyncAtMs = 0;
                boarding = {};
                exclusiveDriver.release_all();
                restore_solo(player, hasClearTask && player_foot_tasks_available(), playerPose, protCombat,
                             passengerEntry, coopCam, indicators, reticles);
            }
            update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
            return next;
        };

        const auto process_removal = [&](auto it) {
            return advance_cleanup(it, player, cleanupSupport, tNow, free_device, request_create);
        };
        for (auto it = removals.begin(); it != removals.end();) it = process_removal(it);
        prune_missing_clones(player, clones, corpses, pendingSpawns, erase_clone, free_device);
        if (g_demoTarget && (!has_main_device() ||
            find_active_clone(clones, g_demoTarget - 1) == clones.end())) {
            set_demo_target(0);
            update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
        }

        const auto begin_cleanup = [&](const CloneSlot& c, Cleanup action) {
            removals.emplace_back(c, action, tNow);
            log_removal(removals.back(), "start", tNow);
        };
        const auto replace_actor = [&](CloneSlot& current, CloneSlot replacement) {
            begin_cleanup(current, Cleanup::Replace);
            detach(current);
            current = std::move(replacement);
            process_removal(std::prev(removals.end()));
        };
        const auto request_remove = [&](std::size_t slotId, Cleanup action = Cleanup::Remove) {
            const auto pending = find_active_clone(removals, slotId);
            if (pending != removals.end()) {
                if (pending->removalFailed) {
                    pending->start(tNow);
                    log_removal(*pending, "retry", tNow);
                    process_removal(pending);
                }
                return;
            }
            auto* slots = &clones;
            auto selected = find_active_clone(*slots, slotId);
            if (selected == slots->end()) {
                slots = &corpses;
                selected = find_active_clone(*slots, slotId);
            }
            if (selected == slots->end()) return;
            begin_cleanup(*selected, action);
            erase_clone(*slots, selected);
            process_removal(std::prev(removals.end()));
            if (cleaning(slotId)) set_status("Removing player...");
        };

        // Somebody who died is not brought back: RESURRECT_PED did not come back once, and the whole game stood still. A new
        // one with his looks, guns and bag comes the way every teammate comes. The body is the game's from then on.
        const auto renew_clone = [&](std::size_t slotId, bool automatic) {
            const auto selected = find_active_clone(corpses, slotId);
            if (selected == corpses.end() || detaching(selected->actor)) return;
            if (tNow < recovery.reviveAt || ped_is_dead(player, hasIsDead, hasPedDead) ||
                (hasBeingArrested && A::IS_PED_BEING_ARRESTED(player) != 0) ||
                (hasScreenFade && !A::IS_SCREEN_FADED_IN())) {
                if (!automatic) set_status("Wait until the protagonist is up again");
                return;
            }
            if (cleaning(slotId) || find_pending_clone(slotId) != pendingSpawns.end()) return;
            PendingSpawn spawn{};
            spawn.slotId = slotId;
            spawn.model = selected->customModelKey ? selected->customModelKey : A::DOES_ENTITY_EXIST(selected->actor) ? trainer::ModelOf(selected->actor) : 0;
            spawn.keep = std::make_unique<CloneSlot>(*selected);
            if (spawn.model) warm_model(spawn.model);
            leftBodies.push_back({selected->actor, tNow});
            erase_clone(corpses, selected);
            pendingSpawns.push_back(std::move(spawn));
            spawnFailed[slotId] = false;
            char msg[96];
            std::snprintf(msg, sizeof(msg), "%s comes back %s", coop_menu::slot_tag(slotId), automatic ? "by himself" : "as asked");
            api->log(msg);
            set_status(msg);
        };
        // The game may clear the bodies away, as soon as a script is there that may say so.
        for (auto it = leftBodies.begin(); it != leftBodies.end();) {
            const bool there = valid(it->who) && A::DOES_ENTITY_EXIST(it->who);
            const bool may = there && hasNoLongerNeed && cleanupSupport.context && shvi::invoke<std::int32_t>(shvi_engine_hash("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT"));
            if (may && (!cleanupSupport.owner || A::DOES_ENTITY_BELONG_TO_THIS_SCRIPT(it->who))) {
                Ref copy = it->who;
                A::SET_ENTITY_AS_NO_LONGER_NEEDED(shvi_p2u(&copy));
                it = leftBodies.erase(it);
            } else {
                it = !there || tNow - it->ms > 30000 ? leftBodies.erase(it) : it + 1;
            }
        }
        for (std::size_t slot = 0; slot < kMaxClones && !corpses.empty(); ++slot) {
            const auto corpse = find_active_clone(corpses, slot);
            if (corpse == corpses.end()) continue;
            if (auto_revive_due(*corpse, autoReviveClones, tNow)) renew_clone(slot, autoReviveClones);
        }

        // A downed keyboard player can get up without anyone opening the menu.
        keyboardDown = false;
        for (std::size_t slot = 0; slot < kMaxClones; ++slot) {
            const auto corpse = find_active_clone(corpses, slot);
            if (corpse == corpses.end() || corpse->device != InputDevice::Keyboard || autoReviveClones) continue;
            keyboardDown = true;
            if (tNow - corpse->deadSinceMs < 3000 || menu.IsOpen()) break;
            const int key = cloneKeys.bindings[coop_keyboard::Action::Interact];
            const auto step = getUp.update(coop_input::GameHasFocus() && key_down(key), tNow, 1200);
            if (menuAvailable) {
                shvi::ui::DrawList prompt{{shvi::ui::DrawCmd::Text, 0.41f, 0.72f, 0, 0, kPlayerColors[slot + 1],
                    getUp.sinceMs && !getUp.done ? std::string("Getting up...") : "Hold " + coop_keyboard::key_name(key) + " to get up"}};
                shvi::ui::Submit(menuRenderer, prompt);
            }
            if (step == coop_keyboard::HoldKey::Step::Completed) {
                getUp = {};
                renew_clone(slot, false);
            }
            break;
        }

        const GamepadMenuEvents padMenuEv = padMenu.poll(padStates, padConnected, winmmPads, tNow, true, menuShortcut);
        if (padMenuEv.toggleCamera) g_reqToggleCam.store(true);
        const bool toggleMenu = g_reqToggleMenu.exchange(false) || padMenuEv.toggleMenu;
        if (toggleMenu) {
            appearanceRequest.reset();
            g_appearancePromptOpen.store(false);
            clear_appearance_key_events();
        }
        bool appearanceOpenedThisTick = false;
        const bool wantsMenu = toggleMenu || menu.IsOpen();
        if (wantsMenu && (!menuAvailable || !menu_can_draw(menu, hasOverlayStatus))) {
            set_status("Co-op menu requires the ScriptHook overlay");
            api->log("story_probe: overlay unavailable, ignoring menu input");
            if (g_demoTarget) set_demo_target(0);
        } else if (wantsMenu) {
            const auto device_label = [&](InputDevice device) -> std::string {
                if (device == InputDevice::None) return "Unassigned";
                if (device == InputDevice::Keyboard) return "Keyboard";
                if (hostRouting) {
                    const auto slot = std::find(kControllerSlots.begin(), kControllerSlots.end(), device);
                    if (slot != kControllerSlots.end()) {
                        return "Controller " + std::to_string(slot - kControllerSlots.begin() + 1);
                    }
                }
                const int id = static_cast<int>(device);
                const int number = device == InputDevice::Pad0 ? 1 :
                    (device >= InputDevice::Joy0 && device <= InputDevice::Joy3)
                    ? id - static_cast<int>(InputDevice::Joy0) + 1 : id;
                char label[48];
                std::snprintf(label, sizeof(label), "Controller %d (%s)", number, device_name(device, winmmPads));
                return label;
            };
            const auto build_view = [&] {
                coop_menu::View view{};
                view.protagonist = hostRouting ? device_label(primaryPad) :
                    primaryPad == InputDevice::None ? "LARP input" : device_label(primaryPad);
                if (hostRouting) {
                    if (protagonistDevice == InputDevice::None) view.protagonist = "Auto - " + view.protagonist;
                    else if (!is_device_available(primaryPad, padConnected, winmmPads)) view.protagonist += " - disconnected";
                    view.protagonistDevices.push_back({static_cast<int>(InputDevice::None), "Automatic", true});
                    for (const auto device : {InputDevice::Keyboard, InputDevice::Pad0,
                                              InputDevice::Pad1, InputDevice::Pad2, InputDevice::Pad3}) {
                        if (!is_device_available(device, padConnected, winmmPads)) continue;
                        const bool reserved = reserved_for_clone(device);
                        view.protagonistDevices.push_back({static_cast<int>(device),
                            device_label(device) + (reserved ? " - assigned to a clone" : ""), !reserved});
                    }
                }
                view.hasClones = !clones.empty();
                view.cameraAvailable = coopCam.supported;
                view.cameraSelected = coopCam.selected;
                view.phoneCameraMode = phoneCameraMode;
                view.menuShortcut = menuShortcut;
                view.borrowingEnabled = borrowingEnabled;
                view.aimAvailable = hasAimedEntity;
                view.clonePickupsEnabled = clonePickupsEnabled;
                view.sharePickupsEnabled = sharePickupsEnabled;
                view.healthBars = healthBars;
                view.ammoDisplay = ammoDisplay;
                view.infiniteAmmo = infiniteAmmo;
                view.mouseAim = mouseAimSetting;
                view.lookAim = lookAimSetting;
                view.aimAssist = aimAssist;
                view.vibration = vibrationSetting;
                view.teammateTags = teammateTags;
                view.teammateBlips = teammateBlips;
                view.teammateXray = teammateXray;
                view.splitMode = split.mode;
                view.splitLayout = split.layout;
                view.splitMap = split.minimap;
                view.splitMouse = split.mouseSpeed;
                view.splitAim = split.autoAim;
                view.splitCar = split.sameCar;
                view.splitHud = split.cleanHud;
                view.realGunfire = realGunfire;
                view.voice = voice.enabled;
                view.carPower = carPower;
                view.splitSharp = split.sharp;
                view.stopWarp = split.stopWarp;
                view.splitWorld = split.world;
                view.farDetail = split.far;
                view.extras = extras;
                view.role = crew.role;
                view.house = house.shown();
                view.contracts = contracts.shown(house);
                view.tracks = tracks.shown(house);
                view.sharpness = split.sharpness;
                view.splitFov = split.fov;
                view.prompts = split.prompts;
                view.frameCap = frameCap;
                view.holdups = holdups.enabled;
                view.tackles = tackles;
                view.splitProblem = split.problem;
                view.friendlyFireEnabled = friendlyFireEnabled;
                view.autoReviveClones = autoReviveClones;
                view.testingEnabled = testingEnabled;
                view.testingAvailable = view.testingEnabled && has_main_device() && view.hasClones;
                view.testingTargetIndex = g_demoTarget;
                view.testingTarget = coop_menu::kPlayerTags.at(g_demoTarget);
                static std::vector<coop_menu::CharacterChoice> cachedStorySkins;
                static std::uint64_t cachedStorySkinsMs = 0;
                if (cachedStorySkins.empty() || tNow - cachedStorySkinsMs >= 10000) {
                    cachedStorySkinsMs = tNow;
                    cachedStorySkins.clear();
                    cachedStorySkins.push_back({0u, "Default (Match P1)"});
                    for (const auto& def : kStorySkins) {
                        bool available = resolve_story_model_key(def.hash) != 0;
                        if (!available && hasPersChar) {
                            const Ref pc = resolve_perschar(def.hash);
                            if (valid(pc)) {
                                const Ref existingPed = A::_GET_PERSCHAR_PED_INDEX(pc);
                                available = !valid(existingPed) || !same(existingPed, player);
                            }
                        }
                        if (available) {
                            cachedStorySkins.push_back({def.hash, def.name});
                        }
                    }
                }
                for (std::size_t slot = 0; slot < view.clones.size(); ++slot) {
                    auto& row = view.clones[slot];
                    const auto actor = find_active_clone(clones, slot);
                    const auto corpse = find_active_clone(corpses, slot);
                    const auto pending = find_active_clone(removals, slot);
                    if (pending != removals.end()) {
                        row.state = coop_menu::SlotState::Removing;
                        row.removalFailed = pending->removalFailed;
                        row.retiringAppearance = pending->action == Cleanup::Replace;
                    } else if (actor != clones.end()) {
                        row.state = coop_menu::SlotState::Active;
                    } else if (corpse != corpses.end()) {
                        row.state = coop_menu::SlotState::Dead;
                    } else if (auto spawn = find_pending_clone(slot); spawn != pendingSpawns.end()) {
                        row.state = spawn->state();
                    } else if (spawnFailed[slot]) {
                        row.state = coop_menu::SlotState::Failed;
                    }
                    if (row.state == coop_menu::SlotState::Active) {
                        row.weapon = weapon_display_name(clone_effective_weapon(*actor, hasGetCurWpn, hasHeldWpn));
                        row.weapons = build_clone_weapon_choices(*actor, player, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn);
                        row.character = find_pending_swap(slot) != pendingSwaps.end()
                            ? "Swapping..."
                            : (actor->usesNpcAppearance ? "NPC" : actor->characterName);
                        row.characters = cachedStorySkins;
                    }
                    const auto& preference = slotPreferences[slot];
                    if (preference.autoAssignDevice) {
                        row.assignment = actor != clones.end() ? device_label(actor->device) : "Automatic";
                    } else {
                        row.assignment = device_label(preference.device);
                        if (!is_device_available(preference.device, padConnected, winmmPads)) row.assignment += " - disconnected";
                    }
                    row.devices.push_back({-1, "Automatic", true});
                    for (const auto device : {InputDevice::Keyboard, InputDevice::Pad0, InputDevice::Pad1,
                        InputDevice::Pad2, InputDevice::Pad3, InputDevice::Joy0, InputDevice::Joy1,
                        InputDevice::Joy2, InputDevice::Joy3}) {
                        if (!is_device_available(device, padConnected, winmmPads)) continue;
                        const bool available = can_assign(slot, device);
                        auto label = device_label(device);
                        if (!available) label += device == primaryPad ? " - P1" : " - in use";
                        row.devices.push_back({static_cast<int>(device), std::move(label), available});
                    }
                    row.devices.push_back({static_cast<int>(InputDevice::None), "Unassigned", true});
                }
                return view;
            };
            const auto apply_menu_action = [&](shvi::ui::Action action) {
                const auto command = house.command ? std::exchange(house.command, {}) : menu.Handle(action);
                if (!command) return;
                switch (command->operation) {
                    case coop_menu::Operation::Create:
                        if (request_create(command->slot)) set_status((std::string("Creating ") + coop_menu::slot_tag(command->slot) + "...").c_str());
                        break;
                    case coop_menu::Operation::RetryCleanup:
                        if (cleaning(command->slot)) request_remove(command->slot);
                        break;
                    case coop_menu::Operation::Remove:
                        if (!cleaning(command->slot)) request_remove(command->slot);
                        break;
                    case coop_menu::Operation::Revive:
                        renew_clone(command->slot, false);
                        break;
                    case coop_menu::Operation::Assign: {
                        if (cleaning(command->slot)) break;
                        const bool automatic = command->device == -1;
                        const auto device = automatic ? InputDevice::None : static_cast<InputDevice>(command->device);
                        if (!can_assign(command->slot, device)) break;
                        assign_device(command->slot, device, automatic);
                        menu.Handle(shvi::ui::Action::Back);
                        break;
                    }
                    case coop_menu::Operation::AssignProtagonist: {
                        const auto device = static_cast<InputDevice>(command->device);
                        if (!hostRouting || (device != InputDevice::None &&
                            (reserved_for_clone(device) || !is_device_available(device, padConnected, winmmPads)))) break;
                        protagonistDevice = device;
                        if (!save_input_preferences(protagonistDevice, slotPreferences)) {
                            set_status("The device assignment could not be saved");
                        }
                        if (g_demoTarget) set_demo_target(0);
                        retainedProtagonistDevice = InputDevice::None;
                        primaryPad = resolve_protagonist();
                        for (auto& actor : clones) {
                            if (actor.device != primaryPad) continue;
                            actor.device = InputDevice::None;
                            actor.lastTaskHdgRad = -10.0f;
                        }
                        menu.Handle(shvi::ui::Action::Back);
                        break;
                    }
                    case coop_menu::Operation::Reunite:
                        g_reqBring.store(true);
                        break;
                    case coop_menu::Operation::Camera:
                        g_reqToggleCam.store(true);
                        break;
                    case coop_menu::Operation::CycleMenuShortcut:
                        menuShortcut = coop_shortcuts::next(menuShortcut);
                        if (!save_coop_setting(coopIni, coop_shortcuts::setting, coop_shortcuts::preset(menuShortcut).key))
                            set_status("Menu shortcut changed, save failed");
                        break;
                    case coop_menu::Operation::CyclePhoneCamera:
                        phoneCameraMode = coop_phone::next(phoneCameraMode);
                        if (!save_coop_setting(coopIni, coop_phone::setting,
                                               coop_phone::keys[static_cast<unsigned>(phoneCameraMode)]))
                            set_status("Phone mode changed, save failed");
                        break;
                    case coop_menu::Operation::CycleHealthBars:
                        healthBars = coop_health::next(healthBars);
                        if (!save_coop_setting(coopIni, "health_bars", coop_health::keys[static_cast<unsigned>(healthBars)]))
                            set_status("Health Bars changed, save failed");
                        else if (!healthAvailable && healthBars != coop_health::Mode::Off)
                            set_status("Health natives unavailable");
                        break;
                    case coop_menu::Operation::ToggleAmmoDisplay:
                        ammoDisplay = !ammoDisplay;
                        if (!save_coop_setting(coopIni, "ammo_display", ammoDisplay ? "on" : "off"))
                            set_status("Ammo Display changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleInfiniteAmmo:
                        infiniteAmmo = !infiniteAmmo;
                        api->log(infiniteAmmo ? "story_probe: Infinite Ammo ON" : "story_probe: Infinite Ammo OFF");
                        for (auto& c : clones) {
                            c.pendingShot = {};
                            c.magazine.forget();
                        }
                        if (!save_coop_setting(coopIni, "infinite_ammo", infiniteAmmo ? "on" : "off"))
                            set_status("Infinite Ammo changed, save failed");
                        break;
                    case coop_menu::Operation::CycleTeammateTags:
                        teammateTags = coop_locate::next(teammateTags);
                        if (!save_coop_setting(coopIni, coop_locate::tags_setting, coop_locate::keys[static_cast<unsigned>(teammateTags)]))
                            set_status("Teammate tags changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleTeammateBlips:
                        teammateBlips = !teammateBlips;
                        for (auto& blip : blips) blip.refusals = 0;
                        blipsTried = false;
                        if (!save_coop_setting(coopIni, coop_locate::blips_setting, teammateBlips ? "on" : "off"))
                            set_status("Minimap blips changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleTeammateXray:
                        teammateXray = !teammateXray;
                        if (!save_coop_setting(coopIni, coop_locate::xray_setting, teammateXray ? "on" : "off"))
                            set_status("X-ray changed, save failed");
                        break;
                    case coop_menu::Operation::CycleSplitMode:
                        split.mode = coop_split::next(split.mode);
                        split.problem.clear();
                        split.reminded = false;
                        split.gate = {};
                        if (split.mode == coop_split::Mode::Off) {
                            end_split();
                            if (std::exchange(split.used, false)) coop_split::Release();
                        }
                        if (!save_coop_setting(coopIni, coop_split::mode_setting, coop_split::mode_keys[static_cast<unsigned>(split.mode)]))
                            set_status("Split screen changed, save failed");
                        break;
                    case coop_menu::Operation::CycleSplitLayout:
                        split.layout = coop_split::next(split.layout);
                        if (!save_coop_setting(coopIni, coop_split::layout_setting, coop_split::layout_keys[static_cast<unsigned>(split.layout)]))
                            set_status("Split layout changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleSplitMap:
                        split.minimap = !split.minimap;
                        if (!save_coop_setting(coopIni, coop_split::map_setting, split.minimap ? "on" : "off"))
                            set_status("Split minimap changed, save failed");
                        break;
                    case coop_menu::Operation::CycleSplitMouse:
                        split.mouseSpeed = coop_split::next_speed(split.mouseSpeed);
                        if (!save_coop_setting(coopIni, coop_split::mouse_setting, std::to_string(split.mouseSpeed).c_str()))
                            set_status("Split mouse speed changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleSplitAim:
                        split.autoAim = !split.autoAim;
                        for (auto& c : clones) c.lastAimLock = {};
                        if (!save_coop_setting(coopIni, coop_split::aim_setting, split.autoAim ? "on" : "off"))
                            set_status("P2 auto aim changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleSplitHud:
                        split.cleanHud = !split.cleanHud;
                        if (!save_coop_setting(coopIni, coop_split::hud_setting, split.cleanHud ? "on" : "off"))
                            set_status("Split screen display changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleSplitCar:
                        split.sameCar = !split.sameCar;
                        if (!save_coop_setting(coopIni, coop_split::car_setting, split.sameCar ? "on" : "off"))
                            set_status("Split screen in cars changed, save failed");
                        break;
                    case coop_menu::Operation::CycleCarPower:
                        carPower = carPower == 0 ? 15 : carPower == 15 ? 30 : carPower == 30 ? 50 : 0;
                        for (auto& c : clones) { // Applies at once to the car they are in.
                            if (hasTopSpeed && valid(c.boostedCar) && A::DOES_ENTITY_EXIST(c.boostedCar))
                                A::MODIFY_VEHICLE_TOP_SPEED(c.boostedCar, static_cast<float>(coop_crew::car_power(crew.role, carPower)));
                        }
                        if (!save_coop_setting(coopIni, "p2_car_power", std::to_string(carPower).c_str()))
                            set_status("Car power changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleVoice:
                        voice.enabled = !voice.enabled;
                        if (!save_coop_setting(coopIni, Voice::setting, voice.enabled ? "on" : "off"))
                            set_status("P2's voice changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleHoldups:
                        holdups.enabled = !holdups.enabled;
                        if (!holdups.enabled) holdups.release_all(hasIsDead);
                        if (!save_coop_setting(coopIni, coop_actions::holdup_setting, holdups.enabled ? "on" : "off"))
                            set_status("Hold-ups changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleTackles:
                        tackles = !tackles;
                        if (!save_coop_setting(coopIni, coop_actions::tackle_setting, tackles ? "on" : "off"))
                            set_status("Tackles changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleRealGunfire:
                        realGunfire = !realGunfire;
                        for (auto& c : clones) c.silentTriggers = 0;
                        if (!save_coop_setting(coopIni, "real_gunfire", realGunfire ? "on" : "off"))
                            set_status("Gunfire changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleSplitSharp:
                        split.sharp = !split.sharp;
                        if (!save_coop_setting(coopIni, coop_dlss::setting, split.sharp ? "on" : "off"))
                            set_status("Separate DLSS changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleExtra: {
                        const std::size_t index = command->slot;
                        if (index >= extras.size()) break;
                        extras[index] = !extras[index];
                        detail.recount();
                        split.seeTried |= index == coop_tactics::at(Extra::SeeEveryone); // Picked by hand: at once.
                        split.detailTried |= index == coop_tactics::at(Extra::KeepDetail);
                        split.facesTried |= index == coop_tactics::at(Extra::Faces);
                        split.moreTried |= index == coop_tactics::at(Extra::MoreDetail);
                        split.smoothTried |= index == coop_tactics::at(Extra::Smooth);
                        split.fsrTried |= index == coop_tactics::at(Extra::Fsr);
                        split.thirdTried |= index == coop_tactics::at(Extra::Third);
                        split.lensTried |= index == coop_tactics::at(Extra::OwnLens);
                        split.hudTried |= index == coop_tactics::at(Extra::OwnHud);
                        split.sameTried |= index == coop_tactics::at(Extra::SameDetail);
                        split.lightTried |= index == coop_tactics::at(Extra::OwnLight);
                        split.shadowsTried |= index == coop_tactics::at(Extra::OwnShadows);
                        if (index == coop_tactics::at(Extra::Hostages) || index == coop_tactics::at(Extra::Bodies)) crew.let_go(holdups, {}, true);
                        if (!save_coop_setting(coopIni, coop_tactics::switches[index].setting, extras[index] ? "on" : "off"))
                            set_status("Setting changed, save failed");
                        break;
                    }
                    case coop_menu::Operation::HouseOrder:
                        house.order(static_cast<coop_house::Order>(command->slot));
                        menu.SetOpen(false); // What it does is out in the world.
                        break;
                    case coop_menu::Operation::TrackOrder:
                        tracks.order(command->slot);
                        menu.SetOpen(false);
                        break;
                    case coop_menu::Operation::ContractOrder:
                        contracts.order(static_cast<coop_contract::Order>(command->slot));
                        menu.SetOpen(false);
                        break;
                    case coop_menu::Operation::CycleRole:
                        crew.role = coop_crew::next(crew.role);
                        if (!save_coop_setting(coopIni, coop_crew::role_setting, coop_crew::role_keys[static_cast<std::size_t>(crew.role)]))
                            set_status("Setting changed, save failed");
                        break;
                    case coop_menu::Operation::CyclePrompts:
                        split.prompts = coop_prompts::next(split.prompts);
                        split.promptsByKey = false;
                        split.promptsTried |= split.prompts == coop_prompts::Mode::Automatic; // Picked by hand: at once.
                        split.promptWatch = {};
                        if (!save_coop_setting(coopIni, coop_prompts::setting, coop_prompts::keys[static_cast<std::size_t>(split.prompts)]))
                            set_status("Setting changed, save failed");
                        break;
                    case coop_menu::Operation::CycleSplitFov:
                        split.fov = (split.fov + 1) % static_cast<int>(coop_split::fov_keys.size());
                        if (!save_coop_setting(coopIni, coop_split::fov_setting, coop_split::fov_keys[static_cast<std::size_t>(split.fov)]))
                            set_status("Field of view changed, save failed");
                        break;
                    case coop_menu::Operation::CycleSharpness:
                        split.sharpness = (split.sharpness + 1) % static_cast<int>(coop_split::sharp_keys.size());
                        if (!save_coop_setting(coopIni, coop_split::sharp_setting, coop_split::sharp_keys[static_cast<std::size_t>(split.sharpness)]))
                            set_status("Sharpness changed, save failed");
                        break;
                    case coop_menu::Operation::CycleFrameCap:
                        frameCap = coop_tactics::next_cap(frameCap);
                        set_status(save_coop_setting(coopIni, coop_tactics::cap_setting, std::to_string(frameCap).c_str())
                                       ? "Frame rate cap: used from the next start" : "Frame rate cap changed, save failed");
                        break;
                    case coop_menu::Operation::CycleSplitWorld:
                        split.world = coop_scene::next(split.world);
                        split.worldAtMs = tNow; // Picked by hand: at once.
                        if (!save_coop_setting(coopIni, coop_scene::setting, coop_scene::keys[static_cast<unsigned>(split.world)]))
                            set_status("P2's hair fix changed, save failed");
                        break;
                    case coop_menu::Operation::CycleFarDetail:
                        split.far = coop_far::next(split.far);
                        split.farTried = true; // Picked by hand: at once.
                        if (!save_coop_setting(coopIni, coop_far::setting, coop_far::keys[static_cast<unsigned>(split.far)]))
                            set_status("Detail far apart changed, save failed");
                        break;
                    case coop_menu::Operation::WatchReaders:
                        // The menu has to close first: split screen steps aside while it is open.
                        split.watchAtMs = tNow + 4000;
                        set_status("Sound check: close the menu and walk apart. It starts by itself");
                        break;
                    case coop_menu::Operation::ToggleStopWarp:
                        split.stopWarp = !split.stopWarp;
                        if (!split.stopWarp && split.warpReady) {
                            coop_split::StopFrameWarp(nullptr, false);
                            split.warpReady = false;
                        }
                        if (!save_coop_setting(coopIni, coop_split::warp_setting, split.stopWarp ? "on" : "off"))
                            set_status("Frame Warp choice changed, save failed");
                        break;
                    case coop_menu::Operation::SwapSplitPictures:
                        coop_split::SwapPictures();
                        break;
                    case coop_menu::Operation::CycleAimAssist:
                        aimAssist = coop_aim::next(aimAssist);
                        if (!save_coop_setting(coopIni, coop_aim::assist_setting, coop_aim::keys[static_cast<unsigned>(aimAssist)]))
                            set_status("Aim assist changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleVibration:
                        vibrationSetting = !vibrationSetting;
                        if (!save_coop_setting(coopIni, coop_aim::vibration_setting, vibrationSetting ? "on" : "off"))
                            set_status("Vibration changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleLookAim:
                        lookAimSetting = !lookAimSetting;
                        protCombat.aimLock = {};
                        if (!save_coop_setting(coopIni, "p1_look_aim", lookAimSetting ? "on" : "off"))
                            set_status("Look aim changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleMouseAim:
                        mouseAimSetting = !mouseAimSetting;
                        if (!save_coop_setting(coopIni, coop_keyboard::mouse_aim_setting, mouseAimSetting ? "on" : "off"))
                            set_status("Mouse aim changed, save failed");
                        break;
                    case coop_menu::Operation::ToggleFriendlyFire: {
                        friendlyFireEnabled = !friendlyFireEnabled;
                        if (!clones.empty()) {
                            const auto playerRel = player_relationship(player);
                            damageRules.ApplyProtagonist(player, playerRel, friendlyFireEnabled);
                            for (const auto& c : clones) {
                                apply_clone_relationship(c.actor, playerRel);
                            }
                        }
                        if (save_coop_setting(coopIni, "friendly_fire", friendlyFireEnabled ? "on" : "off")) {
                            set_status(friendlyFireEnabled ? "Friendly Fire ON" : "Friendly Fire OFF");
                            api->log(friendlyFireEnabled ? "story_probe: Friendly Fire ON" :
                                                          "story_probe: Friendly Fire OFF");
                        } else {
                            set_status("Friendly Fire changed, but coop.ini could not be saved");
                            api->log("story_probe: could not save Friendly Fire in coop.ini");
                        }
                        break;
                    }
                    case coop_menu::Operation::ToggleCloneRevive:
                        autoReviveClones = !autoReviveClones;
                        if (save_coop_setting(coopIni, "clone_revive", autoReviveClones ? "auto" : "manual")) {
                            set_status(autoReviveClones ? "P2-P4 Revive: Auto" : "P2-P4 Revive: Manual");
                        } else {
                            set_status("P2-P4 Revive changed, but coop.ini could not be saved");
                            api->log("story_probe: could not save Clone Revive in coop.ini");
                        }
                        break;
                    case coop_menu::Operation::Transfer:
                        if (!clones.empty() && has_main_device()) {
                            const auto next = next_demo_target(g_demoTarget, clones);
                            if (set_demo_target(next)) {
                                const auto device = static_cast<int>(primaryPad);
                                prevJump[device] = prevVehToggle[device] = prevWeaponCycle[device] = true;
                                update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
                            }
                        }
                        break;
                    case coop_menu::Operation::SetTestingTarget: {
                        if (!testingEnabled || !has_main_device()) break;
                        const std::size_t wanted = command->slot;
                        if (wanted > 0 && find_active_clone(clones, wanted - 1) == clones.end()) break;
                        if (set_demo_target(wanted)) {
                            const auto device = static_cast<int>(primaryPad);
                            prevJump[device] = prevVehToggle[device] = prevWeaponCycle[device] = true;
                            update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
                        }
                        break;
                    }
                    case coop_menu::Operation::ToggleAppearance:
                        borrowingEnabled = !borrowingEnabled;
                        break;
                    case coop_menu::Operation::CopyWeaponsToClone: {
                        const auto actor = find_active_clone(clones, command->slot);
                        if (actor == clones.end()) break;
                        const int count = copy_weapons_from_protagonist(
                            player, *actor, tNow, hasGiveWpnCol, hasHasWeapon, hasSetWeapon,
                            hasGetCurWpn, hasBestWpn, hasHeldWpn, hasWpnGroup, hasSetAmmoByType, hasRecAmmo, hasRefill);
                        char msg[96];
                        if (count > 0) {
                            std::snprintf(msg, sizeof(msg), "Copied loadout (%d weapon(s)) to %s", count, coop_menu::slot_tag(command->slot));
                        } else {
                            std::snprintf(msg, sizeof(msg), "Granted Jason loadout to %s", coop_menu::slot_tag(command->slot));
                        }
                        set_status(msg);
                        break;
                    }
                    case coop_menu::Operation::CopyWeaponsToAll: {
                        int totalClones = 0;
                        int lastCount = 0;
                        for (auto& actor : clones) {
                            lastCount = copy_weapons_from_protagonist(
                                player, actor, tNow, hasGiveWpnCol, hasHasWeapon, hasSetWeapon,
                                hasGetCurWpn, hasBestWpn, hasHeldWpn, hasWpnGroup, hasSetAmmoByType, hasRecAmmo, hasRefill);
                            ++totalClones;
                        }
                        if (totalClones > 0) {
                            char msg[96];
                            if (lastCount > 0) {
                                std::snprintf(msg, sizeof(msg), "Copied loadout to %d clone(s)", totalClones);
                            } else {
                                std::snprintf(msg, sizeof(msg), "Granted Jason loadout to %d clone(s)", totalClones);
                            }
                            set_status(msg);
                        }
                        break;
                    }
                    case coop_menu::Operation::CycleCloneWeapon: {
                        const auto actor = find_active_clone(clones, command->slot);
                        if (actor == clones.end()) break;
                        cycle_clone_weapon(*actor, hasGiveWpnCol, hasHasWeapon, hasSetWeapon,
                                           hasGetCurWpn, hasBestWpn, hasHeldWpn, false, hasWpnGroup, tNow);
                        break;
                    }
                    case coop_menu::Operation::SetCloneWeapon: {
                        const auto actor = find_active_clone(clones, command->slot);
                        if (actor == clones.end()) break;
                        set_clone_weapon(*actor, command->hash, tNow, hasGiveWpnCol, hasSetWeapon,
                                         hasBestWpn, hasSetAmmoByType, hasRecAmmo, hasRefill,
                                         hasHasWeapon, hasGetCurWpn, hasHeldWpn, hasWpnGroup);
                        break;
                    }
                    case coop_menu::Operation::ToggleClonePickups:
                        clonePickupsEnabled = !clonePickupsEnabled;
                        set_status(clonePickupsEnabled ? "P2-P4 ground pickups: On" : "P2-P4 ground pickups: Off");
                        break;
                    case coop_menu::Operation::ToggleSharePickups:
                        sharePickupsEnabled = !sharePickupsEnabled;
                        set_status(sharePickupsEnabled ? "P2-P4 pickups shared with team" : "Individual pickups");
                        break;
                    case coop_menu::Operation::SetCloneCharacter: {
                        const auto actor = find_active_clone(clones, command->slot);
                        if (actor == clones.end() || cleaning(command->slot)) break;
                        if (hasInVeh && A::IS_PED_IN_ANY_VEHICLE(actor->actor, false, false, true)) {
                            set_status("Leave the vehicle before changing character");
                            break;
                        }
                        const Vec3 pos = A::GET_ENTITY_COORDS(actor->actor, true);
                        if (!finite(pos)) break;
                        const std::uint64_t protModel = trainer::ModelOf(player);
                        if (command->hash == 0u && !valid(actor->persChar) && !actor->usesNpcAppearance &&
                            actor->customModelKey == 0) {
                            set_status("Already using default character");
                            break;
                        }
                        const auto* skinDef = find_story_skin_def(command->hash);
                        const std::string chosenName = command->hash == 0u
                            ? std::string(default_character_name_for_model(protModel))
                            : (skinDef ? std::string(skinDef->name) : std::string("Story Character"));
                        const Ref pc = (command->hash != 0u && hasPersChar) ? resolve_perschar(command->hash) : Ref{};
                        Ref existing{};
                        bool persCharBusy = false;
                        if (valid(pc)) {
                            existing = A::_GET_PERSCHAR_PED_INDEX(pc);
                            if (!dispatched()) {
                                persCharBusy = true;
                                existing = {};
                            } else if (valid(existing) && A::DOES_ENTITY_EXIST(existing)) {
                                persCharBusy = same(existing, player) || is_already_tracked(existing);
                            } else {
                                existing = {};
                            }
                        }
                        const std::uint64_t validModelKey = command->hash == 0u ? protModel : resolve_story_model_key(command->hash);
                        const auto plan = plan_character_swap(command->hash, protModel, hasPersChar, hasDespawnPers,
                                                              pc, persCharBusy, validModelKey);
                        if (!plan) {
                            char errLog[160];
                            std::snprintf(errLog, sizeof(errLog),
                                          "story_probe: %s character swap unavailable name=%s hash=0x%08X pc=%d busy=%d model=0x%llX",
                                          coop_menu::slot_tag(command->slot), chosenName.c_str(), command->hash,
                                          int(valid(pc)), int(persCharBusy),
                                          static_cast<unsigned long long>(validModelKey));
                            api->log(errLog);
                            set_status(persCharBusy ? "Character already in use" : "Character unavailable at this story point");
                            break;
                        }

                        cancel_slot_swap(command->slot);
                        if (plan->mode == CharacterSwapMode::PersChar && valid(existing) &&
                            A::DOES_ENTITY_EXIST(existing) && !same(existing, player) && !is_already_tracked(existing)) {
                            CloneSlot replacement{};
                            replacement.actor = existing;
                            replacement.slotId = actor->slotId;
                            replacement.persChar = pc;
                            replacement.characterName = chosenName;
                            replacement.usesNpcAppearance = false;
                            replacement.device = actor->device;
                            replacement.arsenal = actor->arsenal;
                            replacement.lastEquippedWeapon = actor->lastEquippedWeapon;
                            replacement.weaponIdx = actor->weaponIdx;
                            lock_clone_ai(existing, player, true);
                            clear_npc_behavior(existing);
                            teleport_ped_safe(existing, pos);
                            if (hasStand) A::TASK_STAND_STILL(existing, -1);
                            arm_clone(replacement, hasGiveWpnCol);
                            replace_actor(*actor, std::move(replacement));
                            char msg[160];
                            std::snprintf(msg, sizeof(msg), "story_probe: %s is now %s (perschar immediate)",
                                          coop_menu::slot_tag(command->slot), chosenName.c_str());
                            api->log(msg);
                            set_status((std::string(coop_menu::slot_tag(command->slot)) + " is now " + chosenName).c_str());
                            break;
                        }

                        PendingCharacterSwap swap{};
                        swap.slotId = command->slot;
                        swap.recipient = actor->actor;
                        swap.persCharHash = command->hash;
                        swap.persChar = plan->persChar;
                        swap.modelKey = plan->modelKey;
                        swap.fallbackModelKey = plan->fallbackModelKey;
                        swap.name = chosenName;
                        swap.mode = plan->mode;
                        swap.startedAtMs = tNow;
                        swap.deadlineMs = tNow + kPersCharSpawnTimeoutMs;
                        swap.spawnPos = pos;
                        swap.hasSpawnPos = true;

                        char reqLog[200];
                        std::snprintf(reqLog, sizeof(reqLog),
                                      "story_probe: %s character swap requested name=%s hash=0x%08X mode=%s model=0x%llX fallback=0x%llX",
                                      coop_menu::slot_tag(command->slot), chosenName.c_str(), command->hash,
                                      plan->mode == CharacterSwapMode::PersChar ? "perschar" : "model",
                                      static_cast<unsigned long long>(plan->modelKey),
                                      static_cast<unsigned long long>(plan->fallbackModelKey));
                        api->log(reqLog);

                        if (swap.mode == CharacterSwapMode::PersChar) {
                            A::_FORCE_SPAWN_PERSCHAR(swap.persChar);
                            swap.persCharForced = dispatched();
                            if (swap.fallbackModelKey != 0) warm_model(swap.fallbackModelKey);
                        } else {
                            warm_model(swap.modelKey);
                        }
                        pendingSwaps.push_back(std::move(swap));
                        set_status(("Switching " + std::string(coop_menu::slot_tag(command->slot)) + " to " + chosenName + "...").c_str());
                        break;
                    }
                    case coop_menu::Operation::BorrowQuickNearest: {
                        const auto actor = find_active_clone(clones, command->slot);
                        if (actor == clones.end()) break;
                        char reqLog[96];
                        std::snprintf(reqLog, sizeof(reqLog), "story_probe: %s borrow requested (quick)",
                                      coop_menu::slot_tag(command->slot));
                        api->log(reqLog);
                        appearanceRequest = AppearanceRequest{command->slot, actor->actor, false, 0, {}, true};
                        appearanceMessage.clear();
                        clear_appearance_key_events();
                        menu.SetOpen(false);
                        break;
                    }
                    case coop_menu::Operation::BorrowNearby:
                    case coop_menu::Operation::BorrowAimed: {
                        const auto actor = find_active_clone(clones, command->slot);
                        const bool aimed = command->operation == coop_menu::Operation::BorrowAimed;
                        if (actor == clones.end() || (aimed && !hasAimedEntity)) break;
                        char reqLog[96];
                        std::snprintf(reqLog, sizeof(reqLog), "story_probe: %s borrow requested (%s)",
                                      coop_menu::slot_tag(command->slot), aimed ? "aimed" : "nearby");
                        api->log(reqLog);
                        appearanceRequest = AppearanceRequest{command->slot, actor->actor, aimed, 0, {}, false};
                        appearanceMessage.clear();
                        appearanceConfirm.wasDown = true;
                        appearanceCancel.wasDown = true;
                        appearancePrev.wasDown = true;
                        appearanceNext.wasDown = true;
                        clear_appearance_key_events();
                        appearanceOpenedThisTick = true;
                        padMenu.reset_edges();
                        menu.SetOpen(false);
                        break;
                    }
                }
                menu.Update(build_view());
            };

            menu.Update(build_view());
            if (toggleMenu) {
                while (g_menuInput.Pop() != shvi::ui::Action::None) {}
                menu.Handle(shvi::ui::Action::Open);
                padMenu.reset_edges();
            }
            publish_menu_open(menu.IsOpen());
            if (house.command) apply_menu_action(shvi::ui::Action::None);
            if (menu.IsOpen()) {
                if (!g_keyboardRegistered) {
                    constexpr shvi::ui::Action actions[] = {shvi::ui::Action::Up, shvi::ui::Action::Down,
                        shvi::ui::Action::Select, shvi::ui::Action::Back};
                    for (std::size_t key = 0; key < menuKeys.size(); ++key) {
                        if (menuKeys[key].pressed()) apply_menu_action(actions[key]);
                    }
                } else {
                    for (auto action = g_menuInput.Pop(); action != shvi::ui::Action::None && menu.IsOpen();
                         action = g_menuInput.Pop()) apply_menu_action(action);
                }
                // Controller navigation for Co-op menu (D-Pad, A/Cross = Select, B/Circle = Back)
                if (menu.IsOpen() && !toggleMenu) {
                    if (padMenuEv.up) apply_menu_action(shvi::ui::Action::Up);
                    if (padMenuEv.down && menu.IsOpen()) apply_menu_action(shvi::ui::Action::Down);
                    if (padMenuEv.select && menu.IsOpen()) apply_menu_action(shvi::ui::Action::Select);
                    if (padMenuEv.back && menu.IsOpen()) apply_menu_action(shvi::ui::Action::Back);
                }
                publish_menu_open(menu.IsOpen());
                if (menu.IsOpen()) {
                    shvi::ui::Submit(menuRenderer, menu.Layout());
                }
            }
        }
        // Testing transfers P1 to another actor. Ordinary pages leave movement live.
        const bool navigating = wantsMenu || menu.IsOpen();

        if (g_reqCycleDemo.exchange(false) && testingEnabled) {
            if (clones.empty() || !has_main_device()) {
                set_status("Input transfer requires an active player and an assigned main device");
            } else {
                const auto next = next_demo_target(g_demoTarget, clones);
                if (set_demo_target(next)) {
                    // Ignore a held jump/enter button until it is released after a handoff.
                    const auto device = static_cast<int>(primaryPad);
                    prevJump[device] = true;
                    prevVehToggle[device] = true;
                    prevWeaponCycle[device] = true;
                    update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
                }
            }
        }
        // Host-only device reassignment per clone (Ctrl+7 -> C1, Ctrl+8 -> C2, Ctrl+9 -> C3)
        std::atomic<bool>* cycleReqs[3] = {&g_reqCycleDev1, &g_reqCycleDev2, &g_reqCycleDev3};
        for (int idx = 0; idx < 3; ++idx) {
            if (cycleReqs[idx]->exchange(false) && !g_demoEnabled) {
                const auto clone = find_active_clone(clones, idx);
                if (clone == clones.end()) {
                    set_status("Create that player before assigning its device");
                    continue;
                }
                const auto next = cycle_device_for_clone(*clone, can_assign);
                assign_device(idx, next, false);
                update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
            }
        }

        const auto can_use_skin = [&](Ref npc) {
            return is_owned_clone(npc, player) && !is_already_tracked(npc) &&
                hasNoLongerNeed && hasMissionCheck && cleanupSupport.context && cleanupSupport.owner &&
                (!hasSetRelGroup || hasGetRelGroup) && (!hasSetRelDef || hasDefaultGroup) &&
                (!hasBlockAI || hasGetBlockAI) &&
                (!hasHumanPed || A::IS_PED_HUMAN(npc)) &&
                !A::IS_ENTITY_A_MISSION_ENTITY(npc) && dispatched() &&
                !ped_is_dead(npc, hasIsDead, hasPedDead) &&
                (!hasInVeh || !A::IS_PED_IN_ANY_VEHICLE(npc, false, false, true));
        };
        constexpr float kSkinBorrowRadius = 35.0f;
        std::optional<AppearanceRequest> confirmedAppearance;
        if (appearanceRequest) {
            const auto target = find_active_clone(clones, appearanceRequest->slot);
            if (target == clones.end() || !same(target->actor, appearanceRequest->recipient)) {
                appearanceRequest.reset();
            } else if (appearanceRequest->immediate) {
                confirmedAppearance = appearanceRequest;
            } else {
                const bool keyCancel = g_appKeyCancel.exchange(false) || appearanceCancel.pressed();
                const bool keyConfirm = g_appKeyConfirm.exchange(false) || appearanceConfirm.pressed();
                const bool keyPrev = g_appKeyPrev.exchange(false) || appearancePrev.pressed();
                const bool keyNext = g_appKeyNext.exchange(false) || appearanceNext.pressed();
                const bool cancel = !appearanceOpenedThisTick && (keyCancel || padMenuEv.back);
                const bool confirm = !appearanceOpenedThisTick && (keyConfirm || padMenuEv.select);
                const bool prevNpc = !appearanceOpenedThisTick && (keyPrev || padMenuEv.left);
                const bool nextNpc = !appearanceOpenedThisTick && (keyNext || padMenuEv.right);
                if (cancel) {
                    appearanceRequest.reset();
                } else {
                    // Build sorted candidate list across the full ped pool so the player can preview & cycle NPCs.
                    const Vec3 cposRef = A::GET_ENTITY_COORDS(target->actor, true);
                    std::vector<std::pair<float, Ref>> candidates;
                    if (!appearanceRequest->aimed && finite(cposRef)) {
                        const int pedCount = shvi::world_get_all(SHVI_ENTITY_PED, nullptr, 0);
                        if (pedCount > 0) {
                            std::vector<Ref> peds(static_cast<std::size_t>(pedCount) + 16);
                            const int total = shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size()));
                            for (int k = 0; k < total && k < static_cast<int>(peds.size()); ++k) {
                                const Ref p = peds[k];
                                if (!valid(p) || !can_use_skin(p)) continue;
                                const Vec3 np = A::GET_ENTITY_COORDS(p, true);
                                if (!finite(np)) continue;
                                const float d2 = dist_sq(cposRef, np);
                                if (d2 <= kSkinBorrowRadius * kSkinBorrowRadius) candidates.push_back({d2, p});
                            }
                        }
                        std::sort(candidates.begin(), candidates.end(),
                                  [](const auto& a, const auto& b) { return a.first < b.first; });
                    }
                    if (!candidates.empty()) {
                        if (prevNpc) --appearanceRequest->candidateIndex;
                        if (nextNpc) ++appearanceRequest->candidateIndex;
                        const int count = static_cast<int>(candidates.size());
                        appearanceRequest->candidateIndex = ((appearanceRequest->candidateIndex % count) + count) % count;
                        appearanceRequest->highlightedNpc = candidates[static_cast<std::size_t>(appearanceRequest->candidateIndex)].second;
                        char info[96];
                        const float distM = std::sqrt(candidates[static_cast<std::size_t>(appearanceRequest->candidateIndex)].first);
                        std::snprintf(info, sizeof(info), "NPC %d/%d (%.1f m away) - highlighted in gold",
                                      appearanceRequest->candidateIndex + 1, count, distM);
                        appearanceMessage = info;
                    } else if (!appearanceRequest->aimed) {
                        appearanceRequest->highlightedNpc = {};
                        appearanceMessage = "No eligible NPC within 35 m of this clone";
                    } else if (hasAimedEntity) {
                        Ref aimed{};
                        if (A::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(A::GET_PLAYER_INDEX(), shvi_p2u(&aimed)) &&
                            valid(aimed) && A::IS_ENTITY_A_PED(aimed) && can_use_skin(aimed)) {
                            appearanceRequest->highlightedNpc = aimed;
                            appearanceMessage = "Target NPC locked - press Enter or A to confirm";
                        } else {
                            appearanceRequest->highlightedNpc = {};
                            appearanceMessage = "Aim the protagonist at an eligible NPC within 35 m";
                        }
                    }
                    if (confirm && coop_input::GameHasFocus()) {
                        confirmedAppearance = appearanceRequest;
                    }
                }
            }
        }
        std::atomic<bool>* stealReqs[] = {&g_reqStealSkin1, &g_reqStealSkin2, &g_reqStealSkin3};
        for (std::size_t idx = 0; idx < std::size(stealReqs); ++idx) {
            const bool legacyRequest = stealReqs[idx]->exchange(false);
            const bool fromMenu = confirmedAppearance && confirmedAppearance->slot == idx;
            if (!fromMenu && (!legacyRequest || menuAvailable)) continue;
            const auto appearance_feedback = [&](const char* text) {
                if (fromMenu) appearanceMessage = text;
                set_status(text);
                char logMsg[160];
                std::snprintf(logMsg, sizeof(logMsg), "story_probe: %s borrow failed: %s",
                              coop_menu::slot_tag(idx), text);
                api->log(logMsg);
            };
            const auto selected = find_active_clone(clones, idx);
            if (selected == clones.end()) {
                appearance_feedback("Create that clone before changing its appearance");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }
            auto& clone = *selected;
            if (cleaning(idx)) {
                appearance_feedback("Wait for previous character cleanup to finish");
                if (fromMenu) appearanceRequest.reset();
                continue;
            }
            if (hasInVeh && A::IS_PED_IN_ANY_VEHICLE(clone.actor, false, false, true)) {
                appearance_feedback("The receiving clone must leave its vehicle");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }
            const Vec3 position = A::GET_ENTITY_COORDS(clone.actor, true);
            if (!finite(position)) {
                appearance_feedback("Could not read clone position");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }

            Ref npc{};
            Ref aimed{};
            if (fromMenu && !confirmedAppearance->immediate && valid(confirmedAppearance->highlightedNpc) &&
                can_use_skin(confirmedAppearance->highlightedNpc)) {
                npc = confirmedAppearance->highlightedNpc;
            } else if ((!fromMenu || confirmedAppearance->aimed) && hasAimedEntity &&
                A::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(A::GET_PLAYER_INDEX(), shvi_p2u(&aimed)) && valid(aimed)) {
                const Vec3 playerPos = A::GET_ENTITY_COORDS(player, true);
                if (!A::IS_ENTITY_A_PED(aimed) || !can_use_skin(aimed) ||
                    !(dist_sq(playerPos, A::GET_ENTITY_COORDS(aimed, true)) <= kSkinBorrowRadius * kSkinBorrowRadius)) {
                    appearance_feedback("The targeted NPC is unavailable");
                    continue;
                }
                npc = aimed;
            } else if (!fromMenu || !confirmedAppearance->aimed) {
                npc = find_nearest_skin_source(position, kSkinBorrowRadius, can_use_skin);
            }
            if (!valid(npc)) {
                appearance_feedback(fromMenu && confirmedAppearance->aimed ?
                    "Aim the protagonist at an eligible NPC within 35 m" : "No eligible NPC near this clone");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }

            // Reuse this exact entity: the model key alone cannot retain the NPC's outfit.
            const Vec3 npcBefore = A::GET_ENTITY_COORDS(npc, true);
            const bool copyHeading = hasGetHeading && hasHeading;
            const float targetHeading = copyHeading ? A::GET_ENTITY_HEADING(clone.actor) : 0.0f;
            const auto npcRelationship = hasGetRelGroup ? A::GET_PED_RELATIONSHIP_GROUP_HASH(npc) : 0;
            if (hasGetRelGroup && !dispatched()) {
                appearance_feedback("Could not save NPC relationship");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }
            const auto npcDefaultRelationship = hasDefaultGroup ? A::GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(npc) : 0;
            if (hasDefaultGroup && !dispatched()) {
                appearance_feedback("Could not save NPC default relationship");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }
            const bool npcBlockedEvents = hasGetBlockAI && A::_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS(npc);
            if (hasGetBlockAI && !dispatched()) {
                appearance_feedback("Could not save NPC behavior");
                if (fromMenu && confirmedAppearance->immediate) appearanceRequest.reset();
                continue;
            }

            CloneSlot replacement{};
            replacement.actor = npc;
            replacement.slotId = clone.slotId;
            replacement.usesNpcAppearance = true;
            replacement.characterName = "NPC";
            replacement.npcRelationship = npcRelationship;
            replacement.npcDefaultRelationship = npcDefaultRelationship;
            replacement.npcBlockedEvents = npcBlockedEvents;
            replacement.device = clone.device;
            replacement.arsenal = clone.arsenal;
            replacement.lastEquippedWeapon = clone.lastEquippedWeapon;
            replacement.weaponIdx = clone.weaponIdx;
            replacement.settlePos = position;
            replacement.settleHeading = targetHeading;
            replacement.settleHasHeading = copyHeading;
            replacement.settlePosActive = true;
            replacement.settlePosUntilMs = tNow + 1500;
            lock_clone_ai(npc, player, true);
            clear_npc_behavior(npc);
            if (hasStand) A::TASK_STAND_STILL(npc, -1);
            arm_clone(replacement, hasGiveWpnCol);
            const bool wasAimed = same(npc, aimed);
            replace_actor(clone, std::move(replacement));
            // Teleport after replacing/starting cleanup on the old clone so the two peds do not
            // collide apart, using NO_OFFSET + keepTasks=true for exact center Z without deadlocking.
            teleport_ped_safe_exact(npc, position, hasCoordsNoOff);
            if (copyHeading) A::SET_ENTITY_HEADING(npc, targetHeading);
            if (hasStand) A::TASK_STAND_STILL(npc, -1);
            const Vec3 afterPos = A::GET_ENTITY_COORDS(npc, true);
            if (fromMenu) appearanceRequest.reset();
            char msg[240];
            std::snprintf(msg, sizeof(msg),
                          "story_probe: %s took exact NPC %llX:%llX (%s) target=(%.1f,%.1f,%.1f) before=(%.1f,%.1f,%.1f) after=(%.1f,%.1f,%.1f)",
                          coop_menu::slot_tag(idx), static_cast<unsigned long long>(npc.lo),
                          static_cast<unsigned long long>(npc.hi), wasAimed ? "aimed" : "selected",
                          position.x, position.y, position.z,
                          npcBefore.x, npcBefore.y, npcBefore.z,
                          afterPos.x, afterPos.y, afterPos.z);
            api->log(msg);
            update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
        }
        g_appearancePromptOpen.store(appearanceRequest && !appearanceRequest->immediate);
        if (appearanceRequest && !appearanceRequest->immediate) {
            const char* instruction = appearanceRequest->aimed ?
                "Aim the protagonist at an NPC within 35 m" : "Select an eligible NPC within 35 m of this clone";
            shvi::ui::DrawList prompt = coop_menu::Menu::AppearancePrompt(
                appearanceRequest->slot, appearanceMessage.empty() ? instruction : appearanceMessage);
            if (hasScreenCoord && valid(appearanceRequest->highlightedNpc) &&
                A::DOES_ENTITY_EXIST(appearanceRequest->highlightedNpc)) {
                const Vec3 np = A::GET_ENTITY_COORDS(appearanceRequest->highlightedNpc, true);
                float sx = 0.0f, sy = 0.0f;
                if (finite(np) &&
                    screen_coord(Vec3{np.x, np.y, np.z + 0.55f},
                                                         shvi_p2u(&sx), shvi_p2u(&sy)) &&
                    sx >= 0.02f && sx <= 0.98f && sy >= 0.02f && sy <= 0.98f) {
                    coop_menu::Menu::AppendReticle(prompt, sx, sy, {255, 220, 60, 255}, "NPC");
                }
            }
            shvi::ui::Submit(menuRenderer, prompt);
        }

        const bool hostCamera = take_host_request("LARP_COOP_CAMERA_REQUEST");
        if (g_reqToggleCam.exchange(false) || hostCamera) {
            api->log(hostCamera ? "story_probe: F6 camera toggle requested" : "story_probe: camera toggle requested");
            if (coopCam.selected) {
                coopCam.set_selected(false);
                update_hud_ready(clones, false, winmmPads);
            } else if (!coopCam.supported) {
                api->log("story_probe: gameplay viewport hook unavailable");
                set_status("Dynamic camera unavailable for this game build");
            } else {
                coopCam.set_selected(true);
            }
        }

        if (g_reqDelete.exchange(false)) {
            const auto failed = std::find_if(removals.begin(), removals.end(),
                [](const Removal& r) { return r.removalFailed; });
            if (failed != removals.end()) {
                request_remove(failed->slotId);
            } else if (clones.empty()) {
                set_status("No active player to remove");
            } else {
                const auto last = std::max_element(clones.begin(), clones.end(),
                    [](const CloneSlot& lhs, const CloneSlot& rhs) { return lhs.slotId < rhs.slotId; });
                request_remove(last->slotId);
            }
        }

        if (g_reqSpawn.exchange(false)) {
            bool queued = false;
            for (std::size_t slot = 0; slot < kMaxClones; ++slot) {
                if (request_create(slot)) {
                    queued = true;
                    set_status((std::string("Creating ") + coop_menu::slot_tag(slot) + "...").c_str());
                    break;
                }
            }
            if (!queued) set_status("All three player slots are occupied");
        }

        for (auto it = pendingSpawns.begin(); it != pendingSpawns.end();) {
            if (!it->sample || it->sample->SpawnPinLost()) {
                ++it;
                continue;
            }
            it->sample->Tick();
            const Ref confirmed = it->sample->ConfirmedSpawn();
            if (valid(confirmed)) {
                // Keep the confirmed result if either identity check cannot run.
                const Ref currentPlayer = A::PLAYER_PED_ID();
                const bool playerChecked = dispatched();
                const bool exists = A::DOES_ENTITY_EXIST(confirmed);
                if (!dispatched() || !playerChecked) {
                    it->slowReported = true;
                    ++it;
                    continue;
                }
                if (!exists || same(confirmed, player) || same(confirmed, currentPlayer) || is_already_tracked(confirmed)) {
                    api->log("story_probe: clone identity check failed");
                    spawnFailed[it->slotId] = true;
                } else {
                    CloneSlot slot{};
                    slot.actor = confirmed;
                    slot.slotId = it->slotId;
                    slot.characterName = default_character_name_for_model(trainer::ModelOf(confirmed));
                    const auto& preferences = slotPreferences[slot.slotId];
                    if (!legacyDemo) {
                        if (preferences.autoAssignDevice) {
                            slot.device = pick_default_device(clones, padConnected, winmmPads, primaryPad, slotPreferences);
                        } else if (preferences.device != primaryPad && !device_in_use(clones, preferences.device)) {
                            slot.device = preferences.device;
                        }
                    }
                    api->log("story_probe: clone task confirmed; initializing without teleport");
                    if (it->keep) {
                        auto& old = *it->keep;
                        slot.arsenal = old.arsenal, slot.lastEquippedWeapon = old.lastEquippedWeapon, slot.weaponIdx = old.weaponIdx;
                        slot.customModelKey = it->model ? old.customModelKey : 0, slot.snacks = old.snacks;
                        if (it->model) slot.characterName = old.characterName;
                        if (slot.device == InputDevice::None && !device_in_use(clones, old.device) && is_device_available(old.device, padConnected, winmmPads)) slot.device = old.device;
                        slot.ammoKept = old.ammoKept, slot.ammoAtMs = tNow + 2500;
                        api->log("story_probe: he has what he had when he died");
                    }
                    lock_clone_ai(confirmed, player);
                    if (hasClearTask) A::CLEAR_PED_TASKS(confirmed, true, true);
                    if (hasStand) A::TASK_STAND_STILL(confirmed, -1);
                    arm_clone(slot, hasGiveWpnCol);
                    const bool hadClones = !clones.empty();
                    if (it->keep) {
                        slot.fists = it->keep->fists;
                        const auto last = slot.lastEquippedWeapon;
                        const auto gun = std::find_if(slot.arsenal.begin(), slot.arsenal.end(), [last](const auto& g) { return g.weaponHash == last; });
                        if (slot.weaponIdx >= 0 && last && gun != slot.arsenal.end()) { // The one he had in his hand.
                            arm_clone(slot, hasGiveWpnCol, gun->loadoutHash ? gun->loadoutHash : loadout_for_weapon_group(last, hasWpnGroup));
                            slot.pendingEquipWeapon = last, slot.pendingEquipUntilMs = tNow + 6000;
                        }
                        if (!hadClones) crew.hand_over(confirmed, tNow);
                    }
                    clones.push_back(slot);
                    traceLines = 12; // Three frames of four steps.
                    coopCam.update_clone_session(hadClones, true);
                    char logBuf[128];
                    std::snprintf(logBuf, sizeof(logBuf), "story_probe: %s READY (device=%s)",
                                  coop_menu::slot_tag(slot.slotId), device_name(legacyDemo
                                      ? demo_device(slot.slotId, g_demoTarget, primaryPad, clones) : slot.device, winmmPads));
                    api->log(logBuf);
                    update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
                }
                it = pendingSpawns.erase(it);
            } else if (it->endedWithoutActor()) {
                if (it->queueRetry()) {
                    api->log("story_probe: spawn task ended without a clone, queued for retry");
                    ++it;
                } else if (it->keep && it->model) {
                    api->log("story_probe: he does not come back with those looks, now with the usual ones");
                    it->model = 0, it->retriesLeft = 3;
                    it->queueRetry();
                    ++it;
                } else {
                    api->log("story_probe: spawn failed after retries");
                    spawnFailed[it->slotId] = true;
                    it = pendingSpawns.erase(it);
                    set_status("Could not create the player. Try again.");
                }
            } else {
                if (!it->slowReported && tNow - it->startMs >= 6000) {
                    it->slowReported = true;
                    api->log("story_probe: still waiting for clone spawn task; no duplicate request sent");
                }
                ++it;
            }
        }
        if (auto queued = next_spawn(pendingSpawns); queued != pendingSpawns.end()) {
            auto& retry = *queued;
            if (canWaitForPedOwner && !shvi::invoke<std::int32_t>(requestPedOwner)) {
                if (!retry.waitingSinceMs) {
                    retry.waitingSinceMs = tNow;
                    api->log("story_probe: waiting for a game script that can create the requested clone");
                } else if (tNow - retry.waitingSinceMs >= 30000) {
                    api->log("story_probe: no eligible game script for clone creation (30s)");
                    spawnFailed[retry.slotId] = true;
                    pendingSpawns.erase(queued);
                    set_status("The game could not create this player here. Try again.");
                }
            } else if (start_spawn(retry.sample, player, retry.slotId, "queued spawn requested near player", retry.model)) {
                retry.startMs = tNow;
                retry.slowReported = false;
            } else {
                spawnFailed[retry.slotId] = true;
                pendingSpawns.erase(queued);
                set_status("Could not retry player creation");
            }
        }

        // Advance asynchronous character swaps (PersChar polling + 64-bit ModelKey spawn/fallback).
        const bool baseSpawnBusy = std::any_of(pendingSpawns.begin(), pendingSpawns.end(), [](const PendingSpawn& s) {
            return s.sample && s.state() == coop_menu::SlotState::Creating;
        });
        bool swapSpawnStarted = false;
        for (auto it = pendingSwaps.begin(); it != pendingSwaps.end();) {
            auto actor = find_active_clone(clones, it->slotId);
            if (actor == clones.end() || !same(actor->actor, it->recipient) || cleaning(it->slotId) ||
                (hasInVeh && A::IS_PED_IN_ANY_VEHICLE(actor->actor, false, false, true))) {
                release_stalled_perschar(*it);
                it = pendingSwaps.erase(it);
                continue;
            }
            const Vec3 curPos = A::GET_ENTITY_COORDS(actor->actor, true);
            if (finite(curPos)) {
                it->spawnPos = curPos;
                it->hasSpawnPos = true;
            }
            if (it->mode == CharacterSwapMode::PersChar) {
                const Ref ped = A::_GET_PERSCHAR_PED_INDEX(it->persChar);
                if (dispatched() && valid(ped) && A::DOES_ENTITY_EXIST(ped) &&
                    !same(ped, player) && !is_already_tracked(ped)) {
                    CloneSlot replacement{};
                    replacement.actor = ped;
                    replacement.slotId = actor->slotId;
                    replacement.persChar = it->persChar;
                    replacement.characterName = it->name;
                    replacement.usesNpcAppearance = false;
                    replacement.device = actor->device;
                    replacement.arsenal = actor->arsenal;
                    replacement.lastEquippedWeapon = actor->lastEquippedWeapon;
                    replacement.weaponIdx = actor->weaponIdx;
                    lock_clone_ai(ped, player, true);
                    clear_npc_behavior(ped);
                    if (it->hasSpawnPos) teleport_ped_safe(ped, it->spawnPos);
                    if (hasStand) A::TASK_STAND_STILL(ped, -1);
                    arm_clone(replacement, hasGiveWpnCol);
                    const std::string chosenName = it->name;
                    const std::size_t slotId = it->slotId;
                    const std::uint64_t elapsed = tNow - it->startedAtMs;
                    const std::uint64_t spawnedModel = trainer::ModelOf(ped);
                    it = pendingSwaps.erase(it);
                    replace_actor(*actor, std::move(replacement));
                    char doneLog[192];
                    std::snprintf(doneLog, sizeof(doneLog),
                                  "story_probe: %s swapped to %s via perschar (ms=%llu model=0x%llX)",
                                  coop_menu::slot_tag(slotId), chosenName.c_str(),
                                  static_cast<unsigned long long>(elapsed),
                                  static_cast<unsigned long long>(spawnedModel));
                    api->log(doneLog);
                    set_status((std::string(coop_menu::slot_tag(slotId)) + " is now " + chosenName).c_str());
                    continue;
                }
                if (tNow >= it->deadlineMs) {
                    release_stalled_perschar(*it);
                    it->persCharForced = false;
                    it->persChar = {};
                    if (it->fallbackModelKey != 0) {
                        char fbLog[192];
                        std::snprintf(fbLog, sizeof(fbLog),
                                      "story_probe: %s perschar timed out for %s; falling back to model 0x%llX",
                                      coop_menu::slot_tag(it->slotId), it->name.c_str(),
                                      static_cast<unsigned long long>(it->fallbackModelKey));
                        api->log(fbLog);
                        it->mode = CharacterSwapMode::ModelSpawn;
                        it->modelKey = it->fallbackModelKey;
                        it->fallbackModelKey = 0;
                        it->waitingSinceMs = 0;
                        warm_model(it->modelKey);
                        ++it;
                    } else {
                        char failLog[160];
                        std::snprintf(failLog, sizeof(failLog),
                                      "story_probe: %s perschar timed out for %s with no model fallback",
                                      coop_menu::slot_tag(it->slotId), it->name.c_str());
                        api->log(failLog);
                        set_status((it->name + " could not spawn at this story point").c_str());
                        it = pendingSwaps.erase(it);
                    }
                    continue;
                }
                ++it;
                continue;
            }

            // CharacterSwapMode::ModelSpawn
            if (it->sample) {
                if (it->sample->SpawnPinLost()) {
                    api->log("story_probe: character swap task pin lost");
                    set_status(("Could not switch to " + it->name).c_str());
                    it = pendingSwaps.erase(it);
                    continue;
                }
                it->sample->Tick();
                const Ref confirmed = it->sample->ConfirmedSpawn();
                if (valid(confirmed)) {
                    const Ref currentPlayer = A::PLAYER_PED_ID();
                    const bool playerChecked = dispatched();
                    const bool exists = A::DOES_ENTITY_EXIST(confirmed);
                    if (!dispatched() || !playerChecked) {
                        ++it;
                        continue;
                    }
                    if (!exists || same(confirmed, player) || same(confirmed, currentPlayer) || is_already_tracked(confirmed)) {
                        api->log("story_probe: character swap identity check failed");
                        set_status(("Could not switch to " + it->name).c_str());
                        it = pendingSwaps.erase(it);
                        continue;
                    }
                    CloneSlot replacement{};
                    replacement.actor = confirmed;
                    replacement.slotId = actor->slotId;
                    replacement.customModelKey = it->persCharHash == 0u ? 0ull : it->modelKey;
                    replacement.characterName = it->name;
                    replacement.usesNpcAppearance = false;
                    replacement.device = actor->device;
                    replacement.arsenal = actor->arsenal;
                    replacement.lastEquippedWeapon = actor->lastEquippedWeapon;
                    replacement.weaponIdx = actor->weaponIdx;
                    lock_clone_ai(confirmed, player, false);
                    if (hasClearTask) A::CLEAR_PED_TASKS(confirmed, true, true);
                    if (hasStand) A::TASK_STAND_STILL(confirmed, -1);
                    arm_clone(replacement, hasGiveWpnCol);
                    const std::string chosenName = it->name;
                    const std::size_t slotId = it->slotId;
                    const std::uint64_t elapsed = tNow - it->startedAtMs;
                    const std::uint64_t spawnedModel = trainer::ModelOf(confirmed);
                    it = pendingSwaps.erase(it);
                    replace_actor(*actor, std::move(replacement));
                    char doneLog[192];
                    std::snprintf(doneLog, sizeof(doneLog),
                                  "story_probe: %s swapped to %s via model spawn (ms=%llu model=0x%llX)",
                                  coop_menu::slot_tag(slotId), chosenName.c_str(),
                                  static_cast<unsigned long long>(elapsed),
                                  static_cast<unsigned long long>(spawnedModel));
                    api->log(doneLog);
                    set_status((std::string(coop_menu::slot_tag(slotId)) + " is now " + chosenName).c_str());
                    continue;
                }
                if (it->endedWithoutActor()) {
                    if (it->queueRetry()) {
                        api->log("story_probe: character model spawn ended without actor, retrying");
                        ++it;
                    } else {
                        api->log("story_probe: character model spawn failed after retries");
                        set_status(("Could not switch to " + it->name).c_str());
                        it = pendingSwaps.erase(it);
                    }
                    continue;
                }
                ++it;
                continue;
            }

            if (baseSpawnBusy || swapSpawnStarted) {
                ++it;
                continue;
            }
            if (canWaitForPedOwner && !shvi::invoke<std::int32_t>(requestPedOwner)) {
                if (!it->waitingSinceMs) {
                    it->waitingSinceMs = tNow;
                } else if (tNow - it->waitingSinceMs >= 15000) {
                    api->log("story_probe: no eligible game script for character swap (15s)");
                    set_status(("Could not switch to " + it->name + " here").c_str());
                    it = pendingSwaps.erase(it);
                    continue;
                }
                ++it;
                continue;
            }
            const std::optional<Vec3> fixedPos = it->hasSpawnPos ? std::optional<Vec3>(it->spawnPos) : std::nullopt;
            if (start_spawn(it->sample, player, it->slotId, "character model spawn requested", it->modelKey, fixedPos)) {
                swapSpawnStarted = true;
                it->slowReported = false;
                ++it;
            } else {
                set_status(("Could not switch to " + it->name).c_str());
                it = pendingSwaps.erase(it);
            }
        }

        // Publish ownership after hotkeys and confirmed spawns, before either player reads gameplay input.
        const bool keyboardAvailable = !device_in_use(clones, InputDevice::Keyboard);
        if (hostRouting) {
            const bool gameplayBlocked = g_demoTarget != 0;
            if (!keyboardAvailable) {
                autoProtUsesKeyboard = false;
            } else if (!gameplayBlocked && !appearanceRequest && coop_input::GameHasFocus()) {
                if (pad_gameplay_active(primaryPad, padStates, padConnected)) {
                    autoProtUsesKeyboard = false;
                } else if (keyboard_gameplay_active(key_down)) {
                    autoProtUsesKeyboard = true;
                }
            }

            // Taking turns at a game P1 plays: keyboard, mouse and controller all reach it, as without the mod.
            if (g_reqTogether.exchange(false)) {
                const bool can = !keyboardAvailable && protagonist_gameplay_device(primaryPad, false, false) != InputDevice::None && !gameplayBlocked;
                if (split.together || can) {
                    split.together = !split.together;
                    split.togetherMs = tNow;
                    api->log(split.together ? "story_probe: both players work P1 now" : "story_probe: P1 and P2 are on their own again");
                    set_status(split.together ? "Taking turns: both of you control P1. F11 to go back" : "Everybody controls their own player again");
                } else {
                    set_status("Taking turns needs P1 on a controller and a friend on keyboard and mouse");
                }
            }
            if (split.together && (clones.empty() || keyboardAvailable)) split.together = false;
            const bool soloAutomatic = split.together || (clones.empty() && protagonistDevice == InputDevice::None &&
                retainedProtagonistDevice == InputDevice::None);
            inputBridge.SetRoute(protagonist_route(primaryPad, soloAutomatic, keyboardAvailable,
                                                   autoProtUsesKeyboard, gameplayBlocked));
        }

        const auto reunite_clone = [&](CloneSlot& c) {
            const Vec3 target = spot_near_player(player, hasForward, static_cast<int>(c.slotId));
            if (!finite(target)) return false;
            if (canWalkDirect) {
                c.rejoin.start();
                c.sit.stop();
            } else {
                if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, true, true);
                teleport_ped_safe(c.actor, target);
                lock_clone_ai(c.actor, player, c.usesNpcAppearance);
                if (hasStand) A::TASK_STAND_STILL(c.actor, -1);
            }
            c.wasMoving = false;
            c.wasInVeh = false;
            c.wasAiming = false;
            c.footAimTask = {};
            c.passengerAimTask = {};
            c.meleeTaskIssued = false;
            c.lastAimLock = {};
            c.lastTaskHdgRad = -10.0f;
            c.traversal = {};
            c.cover = {};
            c.push.reset();
            clear_clone_veh_target(c);
            warp.reset();
            return true;
        };
        const bool manualBring = g_reqBring.exchange(false);
        if (manualBring || autoRespawnBring) {
            if (clones.empty()) {
                if (manualBring) {
                    set_status(!pendingSpawns.empty() ? "Wait for player creation to finish" : "Create another player before reuniting the team");
                }
            } else {
                for (int i = 0; i < static_cast<int>(clones.size()); ++i) {
                    auto& c = clones[i];
                    if (!is_owned_clone(c.actor, player)) continue;
                    reunite_clone(c);
                }
                if (autoRespawnBring) {
                    api->log("story_probe: auto-reunited clones after protagonist respawn/teleport");
                    set_status("Team reunited at protagonist respawn");
                }
                update_hud_ready(clones, coopCam.renderConfirmed, winmmPads);
            }
        }

        if (clones.empty()) {
            end_split();
            update_blips({}, tNow);
            passengerWatch = {};
            boarding = {};
            exclusiveDriver.release_all();
            prevProtPassengerAccel = false;
            p1ShuffleVeh = {};
            p1ShuffleUntilMs = 0;
            passengerEntry.redirect(false);
            passengerEntry.take_request();
            inputBridge.SetCameraRoute(coop_input::Route::Legacy);
            inputBridge.SetPassengerCombat(false);
            coop_input::ConfineCursor(false);
            coop_input::CaptureWheel(false);
            if (!coopCam.selected) {
                playerPose.update(false);
                protCombat.footAimTask.release(player, hasClearTask && valid(protCombat.footAimTask.actor) &&
                                                      player_foot_tasks_available());
                protCombat = {};
                continue;
            }
        }

        Vec3 ppos = A::GET_ENTITY_COORDS(player, true);
        std::vector<Vec3> groupPositions;
        std::vector<Vec3> clonePositions(clones.size());
        std::vector<bool> cloneInVehList(clones.size(), false);
        if (finite(ppos)) groupPositions.push_back(ppos);
        for (std::size_t i = 0; i < clones.size(); ++i) {
            clonePositions[i] = A::GET_ENTITY_COORDS(clones[i].actor, true);
            if (finite(clonePositions[i])) groupPositions.push_back(clonePositions[i]);
            cloneInVehList[i] = hasInVeh ? A::IS_PED_IN_ANY_VEHICLE(clones[i].actor, false, false, false) : false;
        }

        const bool playerInVeh = hasInVeh && A::IS_PED_IN_ANY_VEHICLE(player, false, false, false);
        const Ref playerVehicle = playerInVeh && hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(player, false) : Ref{};
        auto playerApproach = get_vehicle_approach(player, hasEntering && !playerInVeh);
        bool p1EntryChanged = false;
        const bool protectDriver = canBoardAsPassenger && hasGetVehUsing && finite(ppos);
        Ref nearbyCloneCar{};
        float closestCloneCar = kPassengerEntryRadius * kPassengerEntryRadius;
        std::vector<ExclusiveDriverGuard::Entry> protectedDrivers;
        if (protectDriver) {
            for (std::size_t i = 0; i < clones.size(); ++i) {
                auto& clone = clones[i];
                if (!cloneInVehList[i] || tNow < clone.leavePendingUntilMs) continue;
                const Ref vehicle = A::GET_VEHICLE_PED_IS_USING(clone.actor, false);
                if (!valid(vehicle) || !A::DOES_ENTITY_EXIST(vehicle) ||
                    !same(A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat), clone.actor)) continue;
                clone.recentDriverVeh = vehicle;
                clone.recentDriverUntilMs = tNow + 1200;
                const bool p1Riding = playerInVeh && same(playerVehicle, vehicle);
                const bool p1Boarding = boarding.pending() && same(boarding.reserved.vehicle, vehicle);
                bool p1Nearby = false;
                const Vec3 position = A::GET_ENTITY_COORDS(vehicle, true);
                if (finite(position)) {
                    const float distance = dist_sq(ppos, position);
                    if (distance <= kPassengerEntryRadius * kPassengerEntryRadius) {
                        p1Nearby = true;
                        if (distance < closestCloneCar) {
                            nearbyCloneCar = vehicle;
                            closestCloneCar = distance;
                        }
                    }
                }
                if (p1Riding || (!g_demoTarget && (p1Boarding || p1Nearby))) {
                    protectedDrivers.push_back({vehicle, clone.actor});
                }
            }
        }
        if (canBoardAsPassenger && hasGetVehUsing && playerInVeh && valid(playerVehicle) &&
            A::DOES_ENTITY_EXIST(playerVehicle)) {
            const Ref wheelOccupant = A::GET_PED_IN_VEHICLE_SEAT(playerVehicle, kDriverSeat);
            const bool p1InFrontPassenger = same(A::GET_PED_IN_VEHICLE_SEAT(playerVehicle, kFrontPassengerSeat), player);
            if (tNow < p1ShuffleUntilMs && same(playerVehicle, p1ShuffleVeh) && !same(wheelOccupant, player)) {
                playerApproach = {playerVehicle, kDriverSeat};
                p1EntryChanged = true;
            }
            const bool driverSeatOpen = p1InFrontPassenger &&
                seat_free(playerVehicle, kDriverSeat, hasSeatFree) &&
                !seat_reserved(playerVehicle, kDriverSeat, {}, clones, player, tNow);
            const InputDevice protDev = protagonist_gameplay_device(primaryPad, keyboardAvailable, autoProtUsesKeyboard);
            const bool p1AccelDown = !navigating && !g_demoTarget && !appearanceRequest &&
                coop_input::GameHasFocus() &&
                read_protagonist_accel(protDev, keyboardAvailable, padStates, padConnected, winmmPads,
                                       key_down(kVkCtrl), key_down(kVkW));
            if (should_shuffle_to_driver(p1InFrontPassenger, driverSeatOpen, p1AccelDown,
                                         prevProtPassengerAccel, tNow, p1ShuffleUntilMs)) {
                if (exclusiveDriver.release_for_vehicle(playerVehicle)) {
                    if (hasShuffleSeat) {
                        A::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT(player, playerVehicle, kDriverSeat);
                    } else {
                        A::SET_PED_INTO_VEHICLE(player, playerVehicle, kDriverSeat);
                    }
                    if (dispatched()) {
                        p1EntryChanged = true;
                        protCombat.footAimTask.forget(player);
                        protCombat.wasAiming = false;
                        p1ShuffleVeh = playerVehicle;
                        p1ShuffleUntilMs = tNow + 1400;
                        playerApproach = {playerVehicle, kDriverSeat};
                        passengerWatch = {};
                        api->log("story_probe: P1 voluntary shuffle to driver seat");
                    }
                }
            }
            retain_passenger_driver_guard(playerInVeh, playerVehicle, wheelOccupant, player,
                                          clones, tNow, exclusiveDriver, protectedDrivers);
        } else {
            prevProtPassengerAccel = false;
            p1ShuffleVeh = {};
            p1ShuffleUntilMs = 0;
        }

        if (passengerWatch.checkAt) {
            auto& watch = passengerWatch;
            const bool exists = A::DOES_ENTITY_EXIST(watch.car);
            const bool wheel = exists && same(A::GET_PED_IN_VEHICLE_SEAT(watch.car, kDriverSeat), watch.driver);
            if (!wheel && !watch.driverLostLogged) {
                watch.driverLostLogged = true;
                const bool riding = exists && same(A::GET_PED_IN_VEHICLE_SEAT(watch.car, watch.seat), player);
                const bool p1Wheel = exists && same(A::GET_PED_IN_VEHICLE_SEAT(watch.car, kDriverSeat), player);
                const bool wheelOcc = exists && seat_occupied(watch.car, kDriverSeat);
                const bool drvExists = A::DOES_ENTITY_EXIST(watch.driver);
                const bool drvInVeh = hasInVeh && drvExists && A::IS_PED_IN_ANY_VEHICLE(watch.driver, false, false, false);
                const bool drvJacked = hasBeingJacked && drvExists && A::IS_PED_BEING_JACKED(watch.driver);
                const bool p1Jacking = hasIsJacking && A::IS_PED_JACKING(player);
                const bool excl = exclusiveDriver.active_for(watch.car, watch.driver);
                char line[200];
                std::snprintf(line, sizeof(line),
                              "story_probe: P1 passenger driver lost ms=%llu seated=%d p1Wheel=%d wheelOcc=%d driverInVeh=%d driverJacked=%d p1Jacking=%d exclusive=%d",
                              static_cast<unsigned long long>(tNow - watch.startedAt),
                              int(riding), int(p1Wheel), int(wheelOcc), int(drvInVeh), int(drvJacked), int(p1Jacking), int(excl));
                api->log(line);
            }
            if (tNow >= watch.checkAt) {
                const bool riding = exists && same(A::GET_PED_IN_VEHICLE_SEAT(watch.car, watch.seat), player);
                const bool p1Wheel = exists && same(A::GET_PED_IN_VEHICLE_SEAT(watch.car, kDriverSeat), player);
                const bool drvInVeh = hasInVeh && A::DOES_ENTITY_EXIST(watch.driver) &&
                    A::IS_PED_IN_ANY_VEHICLE(watch.driver, false, false, false);
                const bool excl = exclusiveDriver.active_for(watch.car, watch.driver);
                char line[160];
                std::snprintf(line, sizeof(line),
                              "story_probe: P1 passenger check seated=%d originalDriver=%d p1Wheel=%d driverInVeh=%d exclusive=%d",
                              int(riding), int(wheel), int(p1Wheel), int(drvInVeh), int(excl));
                api->log(line);
                passengerWatch = {};
            }
        }
        exclusiveDriver.sync(protectedDrivers);
        const bool requested = passengerEntry.take_request();
        const bool wasPending = boarding.pending();
        if (wasPending) {
            const auto car = boarding.reserved.vehicle;
            const bool exists = A::DOES_ENTITY_EXIST(car);
            const bool atWheel = exists && same(A::GET_PED_IN_VEHICLE_SEAT(car, kDriverSeat), boarding.driver);
            const bool seated = exists && same(A::GET_PED_IN_VEHICLE_SEAT(car, boarding.reserved.seat), player);
            const bool jacking = atWheel && ((hasGetJacker && same(A::GET_PEDS_JACKER(boarding.driver), player)) ||
                (hasIsJacking && A::IS_PED_JACKING(player)));
            const auto seat = boarding.reserved.seat;
            const auto driver = boarding.driver;
            const bool entering = valid(playerApproach.vehicle) || (hasGettingIn && A::IS_PED_GETTING_INTO_A_VEHICLE(player));
            const bool fallback = boarding.fallbackUsed;
            const bool observed = boarding.observedEntry;
            const auto elapsed = tNow - boarding.started;
            const auto result = boarding.observe(tNow, playerVehicle, seated, atWheel, jacking, entering || playerInVeh);
            if (result != PassengerBoarding::Result::Waiting) {
                char line[160];
                std::snprintf(line, sizeof(line), "story_probe: P1 boarding ms=%llu approaching=%d seat=%d wheel=%d jacking=%d fallback=%d",
                    static_cast<unsigned long long>(elapsed), int(observed || entering), seat, int(atWheel), int(jacking), int(fallback));
                api->log(line);
            }
            switch (result) {
            case PassengerBoarding::Result::FallbackSeat: {
                // One attempt only, for a still-present teammate and a vacant,
                // unreserved passenger seat. Never override another entry task.
                const auto ally = std::find_if(clones.begin(), clones.end(), [&](const CloneSlot& c) {
                    return same(c.actor, driver) && tNow >= c.leavePendingUntilMs;
                });
                const auto pos = A::GET_ENTITY_COORDS(car, true);
                if (!dispatched() || !finite(ppos) || !finite(pos) || ally == clones.end() ||
                    dist_sq(pos, ppos) > kPassengerEntryRadius * kPassengerEntryRadius ||
                    g_demoTarget || !seat_free(car, seat, hasSeatFree) || !dispatched() ||
                    seat_reserved(car, seat, {}, clones, player, tNow)) {
                    api->log("story_probe: P1 passenger fallback skipped, no eligible seat or driver");
                    boarding = {};
                    break;
                }
                A::SET_PED_INTO_VEHICLE(player, car, seat);
                if (dispatched()) {
                    p1EntryChanged = true;
                    protCombat.footAimTask.forget(player);
                    playerApproach = boarding.reserved;
                    api->log("story_probe: P1 passenger fallback dispatched once");
                } else {
                    boarding = {};
                    api->log("story_probe: P1 passenger fallback dispatch failed");
                }
                break;
            }
            case PassengerBoarding::Result::Waiting:
                playerApproach = boarding.reserved;
                break;
            case PassengerBoarding::Result::Cancel:
                if (!playerInVeh && (jacking || same(playerApproach.vehicle, car))) {
                    cancel_vehicle_entry(player);
                    p1EntryChanged = true;
                }
                api->log("story_probe: P1 passenger task cancelled without retry");
                break;
            case PassengerBoarding::Result::Seated:
                passengerWatch = {car, driver, seat, tNow, tNow + 2500, false};
                api->log(atWheel ? "story_probe: P1 passenger seated with original driver"
                                 : "story_probe: P1 seated but driver changed");
                break;
            default:
                api->log("story_probe: P1 passenger task ended");
                break;
            }
        }

        if (!clones.empty() && !g_demoTarget && canBoardAsPassenger && hasEnterVeh &&
            !playerInVeh && finite(ppos) &&
            (!hasGameplayView || coopCam.renderConfirmed || A::IS_GAMEPLAY_CAM_RENDERING())) {
            const Ref nearest = valid(nearbyCloneCar) ? nearbyCloneCar :
                passengerEntry.nearby_vehicle(ppos, tNow, requested);
            // Only a teammate's car is boarded as a passenger. With an NPC at the wheel the game's own
            // carjacking runs: stepping in would cancel it halfway.
            const bool occupiedNearby = valid(nearest) && A::DOES_ENTITY_EXIST(nearest) &&
                (teammate_at_wheel(nearest, clones) ||
                 seat_reserved(nearest, kDriverSeat, {}, clones, player, tNow));
            passengerEntry.redirect(occupiedNearby || boarding.pending());
            if (requested && !wasPending && occupiedNearby) {
                const auto seat = free_passenger_seat(nearest, hasSeatFree, {}, clones, player, tNow);
                const Ref wheel = A::GET_PED_IN_VEHICLE_SEAT(nearest, kDriverSeat);
                if (!seat) {
                    set_status("No free passenger seats");
                } else if (boarding.begin(requested, nearest, *seat, wheel, tNow)) {
                    passengerWatch = {};
                    A::TASK_ENTER_VEHICLE(player, nearest, kVehicleEntryTimeoutMs, *seat, 2.0f, 1);
                    if (dispatched()) {
                        protCombat.footAimTask.forget(player);
                        protCombat.wasAiming = false;
                        playerApproach = boarding.reserved;
                        char line[96];
                        std::snprintf(line, sizeof(line), "story_probe: P1 passenger task requested seat=%d", *seat);
                        api->log(line);
                    } else {
                        boarding = {};
                        api->log("story_probe: P1 passenger task dispatch failed");
                    }
                }
            }
        } else {
            passengerEntry.redirect(false);
        }
        bool allInSameVeh = playerInVeh && !clones.empty();
        if (allInSameVeh) {
            Ref pVeh = hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(player, false) : Ref{};
            for (std::size_t i = 0; i < clones.size(); ++i) {
                if (!cloneInVehList[i]) {
                    allInSameVeh = false;
                    break;
                }
                bool sameVeh = false;
                if (hasGetVehUsing && valid(pVeh)) {
                    Ref cVeh = A::GET_VEHICLE_PED_IS_USING(clones[i].actor, false);
                    sameVeh = valid(cVeh) && same(pVeh, cVeh);
                }
                if (!hasGetVehUsing && finite(ppos) && finite(clonePositions[i])) {
                    sameVeh = dist_sq(ppos, clonePositions[i]) < 16.0f;
                }
                if (!sameVeh) {
                    allInSameVeh = false;
                    break;
                }
            }
        }

        // Testing lends the main device to a clone while P1 gameplay is muted.
        // Resolve it identically for the vehicle controls and for camera look.
        const auto activeDevice = [&](const CloneSlot& clone) {
            return legacyDemo ? demo_device(clone.slotId, g_demoTarget, primaryPad, clones)
                              : clone_gameplay_device(clone, g_demoTarget, primaryPad);
        };
        const Ref wheelPed = playerInVeh && valid(playerVehicle) && hasGetSeat && A::DOES_ENTITY_EXIST(playerVehicle)
            ? A::GET_PED_IN_VEHICLE_SEAT(playerVehicle, kDriverSeat) : Ref{};
        const auto driver = std::find_if(clones.begin(), clones.end(), [&](const CloneSlot& c) {
            return valid(wheelPed) && same(c.actor, wheelPed);
        });
        const InputDevice vehicleDriverDev = driver != clones.end() ? activeDevice(*driver) : InputDevice::None;
        const auto protActiveDev = protagonist_gameplay_device(primaryPad, keyboardAvailable, autoProtUsesKeyboard);
        const bool gameplayView = hasGameplayView && A::IS_GAMEPLAY_CAM_RENDERING();
        const bool cinematicView = (hasCinematicView && A::IS_CINEMATIC_CAM_RENDERING()) ||
            (hasIdleCamera && A::IS_CINEMATIC_IDLE_CAM_RENDERING());
        const bool normalView = gameplayView || cinematicView;
        // The game's crash camera is P1's alone, and so is the one that comes when he has not touched anything for a while,
        // or that he picks in a car. It is no reason to take P2's picture away.
        const bool crashView = split.live && cinematicView;
        split.filming = cinematicView;
        if (!crashView) split.crashSinceMs = 0;
        else if (!split.crashSinceMs) {
            split.crashSinceMs = tNow;
            api->log(playerInVeh ? "story_probe: P1's crash or film camera, both pictures stay" : "story_probe: P1's idle camera, both pictures stay");
        }
        const bool splitView = (gameplayView && !cinematicView) || crashView;
        const bool sharedVehicle = coopCam.selected && allInSameVeh && !(split.running && split.sameCar);
        const bool cameraReady = coopCam.selected && tNow >= recovery.cameraAt && finite(ppos) &&
            (clones.empty() || groupPositions.size() >= 2);
        const bool screenFadedIn = cameraReady && (!hasScreenFade || A::IS_SCREEN_FADED_IN());
        // Opening the phone can briefly take over the gameplay view.
        const bool checkPhone = vehicleDriverDev != InputDevice::None ||
            (screenFadedIn && (phoneCameraMode == coop_phone::Mode::Overlay ||
             (phoneCameraMode == coop_phone::Mode::Pause && !sharedVehicle && normalView)));
        const auto phoneState = checkPhone && hasPhoneState ? shvi::invoke<std::int32_t>(kPhoneState) : 0;
        const bool phoneOpen = checkPhone && (hasPhoneState ? (phoneState & coop_phone::kOpen) != 0 :
            hasPhoneTask && A::IS_PED_RUNNING_MOBILE_PHONE_TASK(player, true));
        const bool protDeadNow = valid(player) && ((hasIsDead && A::IS_ENTITY_DEAD(player)) ||
                                                   (hasPedDead && A::IS_PED_DEAD_OR_DYING(player, true)));
        if (protDeadNow) split.together = false;
        const bool playerAimReady = !p1EntryChanged && !boarding.pending() && !navigating && !g_demoTarget && !appearanceRequest &&
            !protDeadNow && finite(ppos);
        std::uint32_t equippedP1 = 0;
        const std::uint32_t protCurWpn = valid(player)
            ? clone_current_weapon(player, hasGetCurWpn, hasHeldWpn, ammoDisplay && !clones.empty() ? &equippedP1 : nullptr) : 0;
        const bool playerHasFirearm = supports_player_aim(protCurWpn, hasGunCheck, hasBinocularCheck);
        // With a picture each, P1 keeps the game's own passenger camera and aim whoever drives.
        const bool splitInCar = split.running && split.sameCar && allInSameVeh;
        const bool suppressPassengerZoom = playerInVeh && vehicleDriverDev != InputDevice::None &&
            !phoneOpen && !navigating && !splitInCar;
        const bool sharedPassenger = playerAimReady && suppressPassengerZoom;
        const bool assistPassengerAim = sharedPassenger && (playerHasFirearm || seated_firearm_fallback(protCurWpn));
        const bool suppressPassengerCombat = assistPassengerAim || (suppressPassengerZoom && g_demoTarget != 0);
        const auto p1Buttons = device_shortcuts(protActiveDev, padStates, padConnected, winmmPads);
        const bool wheelShortcut = protActiveDev == InputDevice::Keyboard ? key_down(kVkTab) :
            p1Buttons.shoulder_available(menuShortcut);
        const bool p1WeaponWheelOpen = sharedPassenger && !p1Buttons.r3 && !p1Buttons.menu(menuShortcut) &&
            (wheelShortcut || (hasControlPressed && A::IS_CONTROL_PRESSED(0, kOpenWeaponWheel)));
        const coop_phone::CameraEligibility eligibility{cameraReady, sharedVehicle, screenFadedIn, normalView};
        if (sharedVehicle != coopCam.pausedForVehicle) {
            coopCam.pausedForVehicle = sharedVehicle;
            if (sharedVehicle) {
                coopCam.hasPose = false;
                set_status("Shared vehicle | Dynamic camera resumes when the team separates");
            } else {
                coopCam.nextAttemptMs = 0;
            }
        }

        const auto cameraView = eligibility.view(phoneCameraMode, phoneOpen);
        const auto phone = phoneCameraPolicy.update(phoneCameraMode, cameraView != coop_phone::CameraView::Native, phoneOpen,
            hasPhoneOverlayMode && (phoneState & coop_phone::kFreshCapture) != 0, tNow);
        set_phone_overlay(phone.overlay);
        if (phone.pause != coopCam.pausedForPhone) {
            coopCam.pausedForPhone = phone.pause;
            if (phone.pause) coopCam.hasPose = false;
            else coopCam.nextAttemptMs = 0;
        }
        if (split.stopWarp && !split.warpReady) {
            // Once DLSS is loaded, and never again.
            if (coop_split::DlssLoaded()) {
                trial.begin(coop_split::warp_setting, tNow);
                split.warpReady = coop_split::StopFrameWarp([](const char* line) { shvi::api()->log(line); }, true);
            }
        }
        // Split screen needs P1's own camera, so the shared one steps aside while it runs.
        bool wantSplit = false;
        const auto gameScreen = split.mode != coop_split::Mode::Off && !clones.empty() ? coop_split::GameScreen() : coop_screens::Screen::World;
        if (gameScreen == coop_screens::Screen::Menu) split.menuMs = tNow;
        const bool gameMenu = split.menuMs && tNow - split.menuMs < 250;
        if (split.mode != coop_split::Mode::Off && split.problem.empty() && menuAvailable && !clones.empty()) {
            const bool keyboardP2 = clones.size() == 1 && clones[0].slotId < 3 && activeDevice(clones[0]) == InputDevice::Keyboard;
            const bool placed = finite(ppos) && finite(clonePositions[0]);
            const bool far = placed && split.gate.update(std::sqrt(dist_sq(ppos, clonePositions[0])));
            const bool wanted = split.mode == coop_split::Mode::Always || far;
            if (wanted && !keyboardP2 && !std::exchange(split.reminded, true)) {
                split.noticeUntilMs = tNow + 7000;
                api->log("story_probe: split screen needs exactly one other player, on keyboard and mouse");
            }
            wantSplit = wanted && !split.together && !gameMenu && keyboardP2 && placed && splitView && !protDeadNow && !navigating &&
                !appearanceRequest && !g_demoTarget && (split.sameCar || !allInSameVeh) && tNow >= recovery.cameraAt &&
                hasCamCoord && hasCamRot && hasCamFov && hasForward && coop_input::GameHasFocus() &&
                (!hasScreenFade || A::IS_SCREEN_FADED_IN()) &&
                !(hasPhoneState && (shvi::invoke<std::int32_t>(kPhoneState) & coop_phone::kOpen));
        }
        if (split.running && coop_split::Current() == coop_split::Status::Failed) {
            split.problem = coop_split::Failure();
            split.noticeUntilMs = tNow + 10000;
            wantSplit = false;
        }
        if (split.running && coop_split::Current() == coop_split::Status::Idle) end_split();
        if (!wantSplit) {
            if (split.running) {
                const char* why = split.together ? "taking turns" : gameMenu ? "a menu or the map" : !splitView ? "a cutscene or another game camera" : protDeadNow ? "P1 is down" :
                    navigating || appearanceRequest || g_demoTarget ? "the mod's menu" : !split.sameCar && allInSameVeh ? "the same car" : !coop_input::GameHasFocus() ? "the game is not in front" :
                    hasScreenFade && !A::IS_SCREEN_FADED_IN() ? "a fade" : "the phone, or P2 is gone";
                api->log(("story_probe: one picture: " + std::string(why)).c_str());
            }
            end_split();
        } else if (!split.running) {
            std::string why;
            log_first_use("split screen");
            if (coop_split::Start(api, [](const char* line) { shvi::api()->log(line); }, why)) {
                split.running = split.used = true;
                split.camera.start(A::GET_GAMEPLAY_CAM_ROT(2).z);
            } else {
                split.problem = why;
                split.noticeUntilMs = tNow + 10000;
                wantSplit = false;
                api->log(("story_probe: split screen cannot start: " + why).c_str());
            }
        }
        if (split.running) {
            const auto& c = clones[0];
            const auto look = coop_input::TakeMouseLook();
            const bool riding = cloneInVehList[0];
            const bool aiming = c.wasAiming;
            const float wide = coop_split::widening(split.layout);
            const float across = coop_split::fov_degrees[static_cast<std::size_t>(split.fov)];
            split.camera.normal = across > 0.0f ? std::max(coop_split::upright(across, look.aspect), 55.0f) : 55.0f;
            // With the gun, not with the click: the game fires a frame or two later, and the kick and the sound have to be one.
            if (c.firedMs != std::exchange(split.kickedMs, c.firedMs) && tNow - c.firedMs < 120) {
                const auto group = hasWpnGroup ? A::GET_WEAPONTYPE_GROUP(c.lastEquippedWeapon) : 0u;
                const float push = group == joaat("GROUP_SHOTGUN") ? 2.6f : group == joaat("GROUP_SNIPER") ? 3.0f :
                    group == joaat("GROUP_PISTOL") ? 0.9f : group == joaat("GROUP_SMG") ? 0.35f : 0.5f;
                const auto felt = extra(Extra::GunFeel) ? gunFeel.shot(c, group, tNow) : std::nullopt;
                // Not under a silencer: that one is meant to be quiet.
                const bool quiet = c.activeLoadout == 0xC9EF4BC7u && c.lastEquippedWeapon == 0x5875B5DCu;
                if (split.live && extra(Extra::GunPunch) && !quiet && group) coop_split::GunPunch(GunFeel::kind(group), gunPunch * coop_boom::at_distance(finite(ppos) ? std::sqrt(dist_sq(ppos, clonePositions[0])) : 0.0f), 0.0f);
                if (split.live && extra(Extra::BothEars) && !quiet && group) ears.own(GunFeel::kind(group), gunPunch, finite(ppos) && finite(clonePositions[0]) ? std::sqrt(dist_sq(ppos, clonePositions[0])) : 0.0f);
                if (felt) split.camera.kick(felt->up, felt->side);
                else split.camera.kick(push, push * 0.35f * (static_cast<float>(std::rand() % 200) / 100.0f - 1.0f));
            }
            {
                const float cy = std::cos(split.camera.yaw), sy = std::sin(split.camera.yaw);
                const GunFeel::Frame f{&c, player, clonePositions[0], cy, sy, -sy, cy, split.carried.vz, aiming, riding, split.camera.sprinting, trial.active(),
                                       hasWpnGroup ? A::GET_WEAPONTYPE_GROUP(c.lastEquippedWeapon) : 0u, hasMaxHealth, tNow};
                split.camera.extra = gunFeel.update(split.live && extra(Extra::GunFeel), f, clones, dt, [&](const char* setting) { trial.begin(setting, tNow); });
                if (split.live && extra(Extra::StepSway)) {
                    const float pace = split.carried.speed();
                    split.walker.add(split.camera.extra, split.sways.of(coop_sway::gait(pace, aiming)), pace, riding, dt);
                }
                const float blast = std::exchange(gunFeel.blast, 0.0f);
                if (split.live && extra(Extra::BothEars) && finite(ppos) && finite(clonePositions[0])) {
                    if (blast > 0.0f) ears.blast(blast, gunPunch, std::sqrt(dist_sq(ppos, clonePositions[0])));
                    ears.update(true, {&c, player, clonePositions[0], ppos, cy, sy, gunPunch, tNow}, clones);
                }
            }
            const auto kind = hasWpnGroup && is_firearm_weapon(c.lastEquippedWeapon) ? A::GET_WEAPONTYPE_GROUP(c.lastEquippedWeapon) : 0u;
            const auto gun = kind == joaat("GROUP_SNIPER") ? coop_tactics::Gun::Sniper : kind == joaat("GROUP_RIFLE") ? coop_tactics::Gun::Rifle : coop_tactics::Gun::Other;
            split.camera.aimFov = coop_crew::sight(crew.role, coop_tactics::aim_fov(gun, coop_split::FollowCamera::kAimFov));
            split.camera.aimDistance = coop_tactics::aim_distance(gun);
            split.camera.drop = !riding && (c.crouch.on || (c.cover.active && c.cover.manual)) ? 0.34f : 0.0f;
            split.camera.look(look.x, look.y, static_cast<float>(split.mouseSpeed) / 100.0f, aiming, dt);
            split.focused = {c.actor, player, clonePositions[0], {}, extra(Extra::LockOn) && !riding && !aiming, trial.active(), look.x, look.y, dt, tNow};
            split.camera.close = focus.update(split.focused, split.camera.yaw, split.camera.pitch, clones, [&](const char* setting) { trial.begin(setting, tNow); });
            split.freeLook.update(split.lookHeld && c.wasMoving && !riding, aiming || riding,
                                  split.camera.yaw, split.camera.pitch, dt);
            Ref carrier = c.actor;
            split.camera.speed = 0.0f;
            if (!riding) split.carKnown = false;
            if (riding && hasGetVehUsing) {
                if (const Ref vehicle = A::GET_VEHICLE_PED_IS_USING(c.actor, false); valid(vehicle)) {
                    carrier = vehicle;
                    if (hasEntitySpeed) split.camera.speed = A::GET_ENTITY_SPEED(vehicle);
                    const Vec3 ahead = A::GET_ENTITY_FORWARD_VECTOR(vehicle);
                    if (!same(vehicle, measuredCar) && hasOffset) {
                        measuredCar = vehicle;
                        split.camera.length = coop_split::FollowCamera::kCarLength, split.camera.height = coop_split::FollowCamera::kCarHeight, split.camera.roof = coop_split::FollowCamera::kCarRoof;
                        Vec3 lower{}, upper{};
                        const auto model = hasObjectCheck ? A::GET_ENTITY_MODEL(vehicle) : 0u;
                        if (model) model_corners(vehicle, lower, upper);
                        const Vec3 seat = A::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(vehicle, clonePositions[0]);
                        const float length = upper.y - lower.y, height = upper.z - lower.z;
                        if (model && finite(seat) && length > 0.8f && length < 40.0f && height > 0.3f && height < 12.0f) {
                            split.camera.length = length, split.camera.height = height, split.camera.roof = upper.z - seat.z;
                            char line[128];
                            std::snprintf(line, sizeof(line), "story_probe: P2's vehicle %08X: %.1f m long, %.1f m high, the roof %.1f m above him", model, length, height, split.camera.roof);
                            api->log(line);
                        }
                    }
                    if (finite(ahead)) {
                        const float heading = std::atan2(-ahead.x, ahead.y);
                        split.carTurning = split.carKnown && dt > 0.004f ? std::remainder(heading - split.lastCarHeading, 6.2831853f) / dt : 0.0f;
                        split.lastCarHeading = heading, split.carKnown = true;
                        if (!aiming) split.camera.trail(heading, split.camera.speed > 2.5f, dt, split.carTurning);
                    }
                }
            }
            Vec3 at = clonePositions[0];
            split.carried.update(at.x, at.y, at.z, dt);
            // In a vehicle the camera follows that, at the speed the engine gives it.
            split.rideKnown = false;
            if (riding && !same(carrier, c.actor) && hasEntityVelocity) {
                const Vec3 body = A::GET_ENTITY_COORDS(carrier, true), goes = shvi::invoke<Vec3>(kGetEntityVelocity, carrier.lo, carrier.hi);
                if (dispatched() && finite(body) && finite(goes) && dist_sq(body, at) < 20.0f * 20.0f) {
                    const bool stays = same(carrier, split.ride);
                    split.ride = carrier, split.rideKnown = true, split.rideGoes = goes;
                    split.steps.sample({body.x, body.y, body.z}, {goes.x, goes.y, goes.z}, dt, stays);
                    const auto from = split.seat.update({at.x, at.y, at.z}, {body.x, body.y, body.z}, dt, stays);
                    at = {from.x, from.y, from.z};
                }
            }
            if (!split.rideKnown) split.ride = {}, split.seat.leave();
            split.p1Carried.update(ppos.x, ppos.y, ppos.z, dt);
            split.p2 = split.camera.place({at.x, at.y, at.z}, riding, aiming, dt, wide, look.aspect,
                [&](coop_split::Point3 from, coop_split::Point3 to) {
                    return traversalNatives.probe ? probe_free(carrier, from, to, riding && split.camera.speed > 4.0f ? 1 : 1 | 16) : 1.0f; // Posts and signs fly by.
                });
            const Vec3 eye = A::GET_GAMEPLAY_CAM_COORD(), turn = A::GET_GAMEPLAY_CAM_ROT(2);
            const float lens = A::GET_GAMEPLAY_CAM_FOV();
            if (finite(eye) && finite(turn) && std::isfinite(lens)) {
                const bool zooming = hasFreeAimCheck && A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX());
                split.p1Wider = split.p1Lens.update(lens, zooming, across, look.aspect, dt);
                if (split.live && finite(ppos) && hasPadValue) {
                    // How P1's camera goes along with him, for P2's to do the same.
                    const Vec3 off{eye.x - ppos.x, eye.y - ppos.y, eye.z - ppos.z};
                    const float right = off.x * std::cos(turn.z / 57.2957795f) + off.y * std::sin(turn.z / 57.2957795f);
                    const bool calm = !playerInVeh && dist_sq(eye, ppos) < 25.0f && !split.filming && !A::IS_PED_SHOOTING(player) &&
                        std::fabs(A::GET_CONTROL_NORMAL(0, joaat("INPUT_LOOK_LR"))) < 0.03f && std::fabs(A::GET_CONTROL_NORMAL(0, joaat("INPUT_LOOK_UD"))) < 0.03f;
                    split.sways.sample(coop_sway::gait(split.p1Carried.speed(), zooming), {off.z, right, turn.z, turn.x, turn.y}, calm, dt);
                    if (split.liveMs > split.swaySaidMs + 60000) {
                        split.swaySaidMs = split.liveMs;
                        if (const auto words = split.sways.words(); !words.empty()) api->log(("story_probe: P1's camera while he " + words).c_str());
                    }
                }
                split.p1 = coop_split::View::from_angles({eye.x, eye.y, eye.z}, turn.z, turn.x, coop_split::widen(lens, wide * split.p1Wider), look.aspect);
                split.decoy = coop_split::View::from_angles({eye.x, eye.y, eye.z}, turn.z + kPi, 1.0f, 55.0f, look.aspect);
            }
            const bool wasLive = std::exchange(split.live, coop_split::Current() == coop_split::Status::Live);
            if (split.live && !wasLive) {
                split.liveSinceMs = tNow;
                split.frames = 0;
            }
            // Counted over the whole session: a look at the map must not start the wait again.
            if (split.live) split.liveMs += wasLive ? std::min<std::uint64_t>(tNow - split.liveTickMs, 200) : 0;
            split.liveTickMs = tNow;
            if (split.live) {
                // One after the other with a mark on the disk each, or a moment apart when all of it is known to work here.
                const std::uint64_t slotMs = split.allKnown ? 300 : TrialMark::kSurvivedMs + 500;
                const auto try_out = [&](const char* setting) {
                    if (!split.allKnown) return trial.begin(setting, tNow);
                    if (!std::exchange(split.allSaid, true)) api->log("story_probe: everything starts together, it is known to work here");
                    trial.begin("all_at_once", tNow);
                };
                if (split.sharp && !std::exchange(split.sharpTried, true)) try_out(coop_dlss::setting);
                coop_split::Sharpen(split.sharp);
                // After the first test mark is off the disk, so a crash names the right one.
                if (split.world != coop_scene::Mode::Off && !split.worldTried) {
                    if (!split.worldAtMs) split.worldAtMs = tNow + (split.sharp ? slotMs : 0);
                    if (tNow >= split.worldAtMs) {
                        split.worldTried = true;
                        try_out(coop_scene::setting);
                    }
                }
                coop_split::PlaceWorld(split.worldTried ? split.world : coop_scene::Mode::Off);
                if (split.far != coop_far::Way::Off && !split.farTried && split.worldTried && split.liveMs >= 11 * slotMs) {
                    split.farTried = true;
                    try_out(coop_far::setting);
                }
                coop_split::FarDetail(split.farTried ? split.far : coop_far::Way::Off);
                // By itself, once ever: the two apart on foot with Way 4, everything started, nobody busy.
                if (soundCheckDue) {
                    const bool calm = split.world == coop_scene::Mode::Deep && split.worldTried && split.detailTried && !cloneInVehList[0] && !playerInVeh &&
                        !c.wasAiming && tNow >= split.p1BusyUntilMs && split.liveMs > 30000 && tNow - split.liveSinceMs > 5000 && finite(ppos) && finite(at) && dist_sq(ppos, at) > 28.0f * 28.0f;
                    if (!calm) split.calmSinceMs = 0;
                    else if (!split.calmSinceMs) split.calmSinceMs = tNow;
                    else if (tNow - split.calmSinceMs > 3000) {
                        soundCheckDue = false;
                        trial.begin("sound_check", tNow);
                        save_coop_setting(coopIni, "detail_check_2", "done");
                        split.watchAtMs = tNow;
                    }
                }
                if (split.watchAtMs && tNow >= split.watchAtMs && tNow - split.liveSinceMs > 3000) {
                    split.watchAtMs = 0;
                    if (split.world != coop_scene::Mode::Deep || !split.worldTried) {
                        toast = {"Sound check needs the hair fix on Way 4", tNow + 5000, true};
                    } else {
                        api->log("story_probe: first use of the sound check");
                        const bool looking = coop_split::WatchReaders();
                        toast = {looking ? "Measuring something for the log: two seconds" : "Sound check cannot start here", tNow + 5000, !looking};
                    }
                }
                // The same for these two, one after the other.
                const auto turn_on = [&](bool& tried, Extra which, std::uint64_t slot) {
                    if (tried || !extra(which) || split.liveMs < slot * slotMs) return;
                    tried = true;
                    try_out(coop_tactics::switches[coop_tactics::at(which)].setting);
                };
                turn_on(split.facesTried, Extra::Faces, 2);
                turn_on(split.lightTried, Extra::OwnLight, 3);
                turn_on(split.seeTried, Extra::SeeEveryone, 4);
                turn_on(split.detailTried, Extra::KeepDetail, 5);
                turn_on(split.shadowsTried, Extra::OwnShadows, 7);
                turn_on(split.moreTried, Extra::MoreDetail, 8);
                // It has to get through its first time like the others, but from then on it is there right away.
                if (split.sharp && !split.smoothTried && split.smoothKnown) split.smoothTried = true;
                if (split.sharp) turn_on(split.smoothTried, Extra::Smooth, 9);
                if (split.smoothTried && !split.smoothKnown && split.liveMs > 10 * (TrialMark::kSurvivedMs + 500) && extra(Extra::Smooth)) {
                    split.smoothKnown = true;
                    save_coop_setting(coopIni, "smooth_halves_known", "10");
                }
                if (split.sharp && !split.fsrTried && split.fsrKnown) split.fsrTried = true;
                if (split.sharp) turn_on(split.fsrTried, Extra::Fsr, 10);
                if (split.fsrTried && !split.fsrKnown && split.liveMs > 11 * (TrialMark::kSurvivedMs + 500) && coop_split::HasFsrHalves()) {
                    split.fsrKnown = true;
                    save_coop_setting(coopIni, "fsr_halves_known", "1");
                }
                // One of the two, never both. Until FSR has started, and wherever it cannot, the mod's own way goes on.
                coop_split::FsrHalves(split.sharp && split.fsrTried && extra(Extra::Fsr));
                // Only on top of that, and once that has gone well.
                if (split.fsrKnown && !split.thirdTried && split.thirdKnown) split.thirdTried = true;
                if (split.sharp && split.fsrKnown && coop_split::HasFsrHalves()) turn_on(split.thirdTried, Extra::Third, 12);
                // It compares first, so what is new only starts a while later.
                if (coop_split::HasFsrThree() && !split.thirdKnown && !std::exchange(split.thirdMarked, true)) trial.begin("fsr_3x", tNow);
                if (coop_split::HasFsrThree()) split.thirdMs += static_cast<std::uint64_t>(dt * 1000.0f);
                if (split.thirdTried && !split.thirdKnown && split.thirdMs > TrialMark::kSurvivedMs) {
                    split.thirdKnown = true;
                    save_coop_setting(coopIni, "fsr_3x_known", "1");
                }
                coop_split::FsrThree(split.thirdTried && extra(Extra::Third));
                // The biggest step first: everything after it is looked at through that lens.
                if (split.sharp && split.layout == coop_split::Layout::Stacked) turn_on(split.lensTried, Extra::OwnLens, 1);
                coop_split::OwnLens(split.sharp && split.lensTried && extra(Extra::OwnLens));
                turn_on(split.hudTried, Extra::OwnHud, 6);
                coop_split::OwnHud(split.hudTried && extra(Extra::OwnHud));
                if (split.worldTried) turn_on(split.sameTried, Extra::SameDetail, 13);
                coop_split::SameDetail(split.sameTried && extra(Extra::SameDetail));
                coop_split::SmoothHalves(split.sharp && split.smoothTried && extra(Extra::Smooth) && !coop_split::HasFsrHalves(), false);
                const bool wantsMore = split.moreTried && extra(Extra::MoreDetail);
                if (detailKnown) split.afford.know();
                else if (split.afford.known()) detailKnown = true, save_coop_setting(coopIni, "more_detail_known", "1");
                split.afford.update(wantsMore, coop_split::HasMoreDetail(), dt, [&](const char* what, float was, float now) {
                    char line[160];
                    std::snprintf(line, sizeof(line), "story_probe: more detail %s: %.1f frames per second, %.1f before", what, now, was);
                    api->log(line);
                });
                // Two cars going fast in different directions have twice the city to bring in. What nobody can make out
                // at that speed anyway waits until they are slower for a while: switching it costs a moment, too.
                {
                    const float own = playerInVeh && hasEntitySpeed && valid(playerVehicle) ? A::GET_ENTITY_SPEED(playerVehicle) : 0.0f;
                    const bool quick = std::max(std::isfinite(own) ? own : 0.0f, split.camera.speed) > (split.rushing > 2.0f ? 7.0f : 13.0f);
                    split.rushing = quick ? (split.rushing > 2.0f ? 14.0f : split.rushing + dt) : split.rushing > 2.0f ? split.rushing - dt : 0.0f;
                }
                const bool more = wantsMore && split.afford.on() && split.rushing <= 2.0f;
                coop_split::MoreDetail(more);
                split.pace.update(coop_split::HasMoreDetail(), dt, [&](float off, float on) {
                    char line[140];
                    std::snprintf(line, sizeof(line), "story_probe: more detail: %.1f frames per second before and %.1f with it", off, on);
                    api->log(line);
                    if (on < off * 0.85f && on < 50.0f) toast = {"More detail costs a lot here: F8, Split screen, turns it off", tNow + 8000, true};
                });
                // Their own two cars never turn plain.
                if (more && hasForceHd && tNow >= split.carsMs) {
                    split.carsMs = tNow + 700;
                    const std::array<Ref, 2> now{playerInVeh ? playerVehicle : Ref{}, riding && hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(c.actor, false) : Ref{}};
                    for (std::size_t i = 0; i < 2; ++i) {
                        if (same(now[i], split.cars[i])) continue;
                        if (valid(split.cars[i]) && A::DOES_ENTITY_EXIST(split.cars[i]) && !same(split.cars[i], now[1 - i])) A::SET_FORCE_HD_VEHICLE(split.cars[i], false);
                        if (valid(now[i]) && A::DOES_ENTITY_EXIST(now[i])) {
                            log_first_use("a car that keeps its detail");
                            A::SET_FORCE_HD_VEHICLE(now[i], true);
                        }
                        split.cars[i] = now[i];
                    }
                }
                const bool faces = split.facesTried && extra(Extra::Faces);
                if (faces) detail.looksMs = detail.looksMs == UINT64_MAX ? 0 : detail.looksMs;
                if (split.facesTried) detail.both(faces, player, c.actor, tNow);
                const auto first = [&](const char* name) { return farSteps.ready(name, trial.active(), [&](const char* setting) { trial.begin(setting, tNow); }); };
                if (faces && split.detailTried && finite(ppos) && dist_sq(ppos, at) > 14.0f * 14.0f && first("faces_people")) detail.people(at, hasIsDead, tNow);
                // The ground is only kept around P1. Between the two of them it reaches both for longer.
                if (hasFocus && finite(ppos) && finite(at) && tNow >= focusMs) {
                    focusMs = tNow + 300;
                    const float apart = std::sqrt(dist_sq(ppos, at));
                    const bool p1Ground = !hasGroundCheck || A::HAS_COLLISION_LOADED_AROUND_ENTITY(playerInVeh && valid(playerVehicle) ? playerVehicle : player);
                    if (p1Ground) p1NoGroundMs = 0;
                    else if (!p1NoGroundMs) p1NoGroundMs = tNow;
                    if (focusSet && p1NoGroundMs && tNow - p1NoGroundMs > 600) {
                        focusOffMs = tNow + 20000;
                        api->log("story_probe: far apart: P1 lost his ground, back to him alone for a while");
                    }
                    if (extra(Extra::FarWorld) && apart > (focusSet ? 100.0f : 120.0f) && tNow >= focusOffMs && first("far_focus")) {
                        const float part = std::min(80.0f, (apart - 90.0f) * 0.8f) / apart;
                        A::SET_FOCUS_POS_AND_VEL(Vec3{ppos.x + (at.x - ppos.x) * part, ppos.y + (at.y - ppos.y) * part, ppos.z + (at.z - ppos.z) * part}, Vec3{});
                        if (!std::exchange(focusSet, true) && focusTold++ < 6) api->log("story_probe: far apart: the world is kept between the two of them");
                    } else if (std::exchange(focusSet, false)) {
                        A::CLEAR_FOCUS();
                    }
                }
                coop_split::OwnPast(split.shadowsTried && extra(Extra::OwnShadows));
                coop_split::SteadyLight(extra(Extra::SteadyLight));
                {
                    const float gap = finite(ppos) && finite(at) ? dist_sq(ppos, at) : 0.0f;
                    split.storeApart = gap > (split.storeApart ? 10.0f * 10.0f : 14.0f * 14.0f);
                    // This used to come and go with the distance, and the light on everything jumped each time.
                    coop_split::OwnStore(false, split.storeApart); // A store for each made the light flicker three times as much (25 December).
                }
                {
                    // Only once they are apart: before that nobody hears it, and what else is new waits while this is on trial.
                    const float gap = finite(ppos) && finite(at) ? dist_sq(ppos, at) : 0.0f;
                    const bool apart = gap > 30.0f * 30.0f && tNow - split.liveSinceMs > 3000;
                    if (!apart) split.earsFromMs = tNow + 12000; // Whatever else is new when they part goes first.
                    if (!extra(Extra::BothEars)) split.earsOn = false;
                    else if (!split.earsOn && tNow >= split.earsFromMs && split.worldTried && split.liveMs >= 12 * slotMs && (!soundHolds.empty() || soundTries < 3))
                        split.earsOn = earSteps.ready("steady_ears", trial.active(), [&](const char* setting) { trial.begin(setting, tNow); });
                    const auto news = coop_split::SteadySound(split.earsOn, apart, soundHolds);
                    if (news.toast) toast = {news.toast, tNow + 6000, false};
                    if (news.outcome) {
                        const std::string what = news.outcome;
                        api->log(("story_probe: sound: " + what + (news.found.empty() ? "" : " (" + news.found + ")")).c_str());
                        if (what == "found") save_coop_setting(coopIni, coop_ears::setting, news.found.c_str());
                        else if (what != "known" && what != "stopped" && what != "cannot listen" && what != "there was nothing to hear") save_coop_setting(coopIni, "sound_holds_tries", std::to_string(soundTries + 1).c_str());
                    }
                }
                coop_split::OwnLighting(split.lightTried && extra(Extra::OwnLight));
                if (!split.promptsTried && split.prompts == coop_prompts::Mode::Automatic && split.liveMs >= 6 * slotMs) {
                    split.promptsTried = true;
                    try_out(coop_prompts::setting);
                }
                const bool seesAll = split.seeTried && extra(Extra::SeeEveryone);
                coop_split::SeeEveryone(seesAll);
                // At driving speed the game has enough to load already.
                const bool rushing = std::max(split.carried.speed(), split.p1Carried.speed()) > 12.0f;
                detail.update(split.detailTried && extra(Extra::KeepDetail) && !rushing, split.p1, split.p2, clonePositions[0], c.actor, player, tNow);
                detail.watch(split.p1, split.p2, coop_split::NextIsP2(), seesAll);
                // Each player gets every other frame. Say it once if that is a slideshow.
                ++split.frames;
                if (!split.slowSaid && tNow - split.liveSinceMs >= 10000) {
                    split.slowSaid = true;
                    const double rate = static_cast<double>(split.frames) * 1000.0 / static_cast<double>(tNow - split.liveSinceMs);
                    char line[96];
                    std::snprintf(line, sizeof(line), "story_probe: split screen runs at %.1f frames per second", rate);
                    api->log(line);
                    if (rate < 40.0) split.slowUntilMs = tNow + 12000;
                }
            }
        }
        // Stays through the map and menus: loading everything again each time would show.
        if (split.mode == coop_split::Mode::Off || clones.empty()) coop_split::MoreDetail(false);
        if (!split.running) coop_split::FarDetail(coop_far::Way::Off), coop_split::SameDetail(false), coop_split::SmoothHalves(false, false), coop_split::FsrHalves(false);
        const bool useDynamicCamera = cameraView == coop_phone::CameraView::Aerial && !phone.pause && !wantSplit && !split.together;
        if (coopCam.active && !useDynamicCamera) {
            coopCam.disable();
        }
        const Ref chaseTarget = sharedVehicle && phoneCameraMode == coop_phone::Mode::Overlay ? playerVehicle : Ref{};
        if (!same(chaseTarget, chaseVehicle)) {
            chaseVehicle = chaseTarget;
            chasePose.reset();
            previousChaseMs = 0;
        }
        const bool sampleChase = screenFadedIn && !phoneOpen && gameplayView && !cinematicView && hasCamRot && hasCamFov;
        const bool useChase = cameraView == coop_phone::CameraView::VehicleChase && !phone.pause;
        const bool p1ThrowableAiming = sharedPassenger && !assistPassengerAim && hasFreeAimCheck &&
            A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX());
        inputBridge.SetCameraRoute(vehicle_camera_route(playerInVeh, p1WeaponWheelOpen || p1ThrowableAiming,
                                                        splitInCar || split.together ? InputDevice::None : vehicleDriverDev, useChase));
        inputBridge.SetPassengerCombat(suppressPassengerCombat);
        if (suppressPassengerZoom && hasDisableControl) {
            A::DISABLE_CONTROL_ACTION(0, kCinematicCamControl, true);
            A::DISABLE_CONTROL_ACTION(0, kInspectZoomControl, true);
        }
        if (suppressPassengerCombat) {
            // PAD group 0 is the gameplay group used by SHVI here and in the on-foot path.
            if (hasDisableControl) {
                for (const auto control : kPassengerCombatControls) A::DISABLE_CONTROL_ACTION(0, control, true);
            }
            if (hasDisableFiring) A::DISABLE_PLAYER_FIRING(static_cast<std::uint64_t>(A::GET_PLAYER_INDEX()), true);
        }
        std::optional<CoopCameraView> chaseView;
        if ((sampleChase || (useChase && chasePose)) && hasForward && valid(chaseVehicle)) {
            const Vec3 position = A::GET_ENTITY_COORDS(chaseVehicle, true);
            const Vec3 forward = A::GET_ENTITY_FORWARD_VECTOR(chaseVehicle);
            if (sampleChase) {
                if (const auto sample = VehicleChasePose::capture(position, forward, A::GET_GAMEPLAY_CAM_COORD(),
                        A::GET_GAMEPLAY_CAM_ROT(2), A::GET_GAMEPLAY_CAM_FOV())) {
                    chasePose = sample;
                }
            } else {
                const InputDevice lookDev = same(wheelPed, player) ? protActiveDev : vehicleDriverDev;
                float lookX = 0.0f, lookY = 0.0f;
                if (lookDev == InputDevice::Keyboard && hasControlNormal) {
                    // The native mouse look actions report normalized axes for this frame.
                    lookX = A::GET_CONTROL_NORMAL(0, joaat("INPUT_VEH_LOOK_LR"));
                    lookY = -A::GET_CONTROL_NORMAL(0, joaat("INPUT_VEH_LOOK_UD"));
                    if (lookX == 0.0f && lookY == 0.0f) {
                        lookX = A::GET_CONTROL_NORMAL(0, joaat("INPUT_LOOK_LR"));
                        lookY = -A::GET_CONTROL_NORMAL(0, joaat("INPUT_LOOK_UD"));
                    }
                } else if (lookDev == InputDevice::Pad0 || (lookDev >= InputDevice::Pad1 && lookDev <= InputDevice::Pad3)) {
                    const int slot = lookDev == InputDevice::Pad0 ? 0 : static_cast<int>(lookDev) - 1;
                    if (padConnected[slot]) {
                        lookX = normalize_stick(padStates[slot].Gamepad.sThumbRX, kXInputRightDeadzone);
                        lookY = normalize_stick(padStates[slot].Gamepad.sThumbRY, kXInputRightDeadzone);
                    }
                } else if (lookDev >= InputDevice::Joy0 && lookDev <= InputDevice::Joy3) {
                    const auto& pad = winmmPads[static_cast<int>(lookDev) - static_cast<int>(InputDevice::Joy0)];
                    if (pad.connected) {
                        lookX = normalize_u16_axis(pad.state.dwZpos, 0.22f);
                        lookY = -normalize_u16_axis(pad.state.dwRpos, 0.22f);
                    }
                }
                const bool moving = hasEntitySpeed && A::GET_ENTITY_SPEED(chaseVehicle) > 1.5f;
                const bool lookBehind = device_shortcuts(lookDev, padStates, padConnected, winmmPads).look_behind();
                chasePose->update_orbit(lookX, lookY, dt, moving, lookBehind);
                chaseView = chasePose->track(position, forward);
            }
            if (chaseView && hasMovingCamera) {
                Vec3 velocity{};
                bool haveVelocity = false;
                if (hasEntityVelocity) {
                    velocity = shvi::invoke<Vec3>(kGetEntityVelocity, chaseVehicle.lo, chaseVehicle.hi);
                    haveVelocity = dispatched() && finite(velocity);
                }
                if (!haveVelocity) {
                    const auto elapsedMs = tNow - previousChaseMs;
                    if (previousChaseMs && elapsedMs > 0 && elapsedMs <= 250) {
                        const float scale = 1000.0f / static_cast<float>(elapsedMs);
                        velocity = Vec3{(position.x - previousChasePosition.x) * scale,
                                        (position.y - previousChasePosition.y) * scale,
                                        (position.z - previousChasePosition.z) * scale};
                    } else {
                        velocity = {};
                    }
                }
                if (finite(velocity)) {
                    chaseView->velocity[0] = velocity.x;
                    chaseView->velocity[1] = velocity.y;
                    chaseView->velocity[2] = velocity.z;
                }
            }
            if (finite(position) && tNow != previousChaseMs) {
                previousChasePosition = position;
                previousChaseMs = tNow;
            }
        }
        if (chaseView) {
            if (hasMovingCamera) shvi::invoke<std::int32_t>(kPublishMovingCoopView, &*chaseView);
            else shvi::invoke<std::int32_t>(kPublishCoopView, &*chaseView, static_cast<CoopCameraView*>(nullptr));
        } else if (chasePublished) {
            release_coop_view();
        }
        chasePublished = chaseView.has_value();
        trace("camera");
        if (useDynamicCamera && !coopCam.active && tNow >= coopCam.nextAttemptMs) {
            if (coopCam.hasPose) {
                coopCam.resume();
            } else {
                const Vec3 gcam = A::GET_GAMEPLAY_CAM_COORD();
                if (finite(gcam)) {
                    const Vec3 grot = hasCamRot ? A::GET_GAMEPLAY_CAM_ROT(2) : Vec3{};
                    coopCam.enable(groupPositions, gcam, hasCamFov ? A::GET_GAMEPLAY_CAM_FOV() : 56.0f,
                                   hasCamRot && finite(grot), grot);
                }
            }
            coopCam.nextAttemptMs = tNow + 3000;
        }
        // The same for split screen: P1 waiting while P2 does something must not turn his half into a film. Only when he
        // has let go of everything, so nothing he does is touched.
        if (split.running && !coopCam.active && hasSetCtrlVal && !playerInVeh) {
            const auto still = [&] {
                if (protActiveDev == InputDevice::Keyboard || protActiveDev == InputDevice::None || !hasControlNormal) return true;
                return std::fabs(A::GET_CONTROL_NORMAL(0, joaat("INPUT_LOOK_LR"))) < 0.05f && std::fabs(A::GET_CONTROL_NORMAL(0, joaat("INPUT_LOOK_UD"))) < 0.05f;
            };
            if (idleCamPokeCounterPulse > 0) {
                A::SET_CONTROL_VALUE_NEXT_FRAME(0, joaat("INPUT_LOOK_LR"), -0.20f);
                --idleCamPokeCounterPulse;
            } else if (split.p1Carried.known && split.p1Carried.speed() > 0.3f) {
                lastIdleCamPokeMs = tNow; // He is walking.
            } else if ((cinematicView && tNow - lastIdleCamPokeMs >= 1500) || tNow - lastIdleCamPokeMs >= 15000) {
                lastIdleCamPokeMs = tNow;
                if (tNow >= split.p1BusyUntilMs && still()) {
                    log_first_use("keeping P1's own camera while he waits");
                    A::SET_CONTROL_VALUE_NEXT_FRAME(0, joaat("INPUT_LOOK_LR"), 0.20f);
                    idleCamPokeCounterPulse = 1;
                }
            }
        }
        if (coopCam.active) {
            // Prevent cinematic black horizontal bars (idle cam / cinematic cam button) during Dynamic camera.
            // Use a balanced +/- pulse every 20s and suppress reading grot on the poke ticks so the camera never jerks.
            if (hasDisableControl) {
                A::DISABLE_CONTROL_ACTION(0, joaat("INPUT_VEH_CIN_CAM"), true);
                A::DISABLE_CONTROL_ACTION(0, 0x53296B75u /* INPUT_INSPECT_ZOOM */, true);
            }
            if (hasSetCtrlVal) {
                if (idleCamPokeCounterPulse > 0) {
                    A::SET_CONTROL_VALUE_NEXT_FRAME(0, 0xA987235Fu /* INPUT_LOOK_LR */, -0.20f);
                    --idleCamPokeCounterPulse;
                } else if (cinematicView || (tNow - lastIdleCamPokeMs >= 20000)) {
                    A::SET_CONTROL_VALUE_NEXT_FRAME(0, 0xA987235Fu /* INPUT_LOOK_LR */, 0.20f);
                    idleCamPokeCounterPulse = 1;
                    idleCamSuppressTicks = 2;
                    lastIdleCamPokeMs = tNow;
                }
            }
            const bool suppressOrbit = idleCamSuppressTicks > 0;
            if (idleCamSuppressTicks > 0) --idleCamSuppressTicks;
            const bool wasRendering = coopCam.renderConfirmed;
            const bool followGameplayOrbit = gameplayView && !cinematicView && hasCamRot && !suppressOrbit;
            const Vec3 grot = followGameplayOrbit ? A::GET_GAMEPLAY_CAM_ROT(2) : Vec3{};
            const bool lookingBehind = followGameplayOrbit && hasLookBehind && A::IS_GAMEPLAY_CAM_LOOKING_BEHIND();
            coopCam.update(groupPositions, dt, followGameplayOrbit && finite(grot), grot, lookingBehind);
            if (!wasRendering && coopCam.renderConfirmed) {
                update_hud_ready(clones, true, winmmPads);
            }
        }

        Vec3 nativeCamRot{0, 0, 0};
        bool hasNativeCamRot = false;
        if (!coopCam.renderConfirmed) {
            if (hasFinalCamRot) {
                nativeCamRot = A::GET_FINAL_RENDERED_CAM_ROT(2);
                hasNativeCamRot = finite(nativeCamRot);
            }
            if (!hasNativeCamRot && hasCamRot) {
                nativeCamRot = A::GET_GAMEPLAY_CAM_ROT(2);
                hasNativeCamRot = finite(nativeCamRot);
            }
        }

        Vec3 activeCamPos = coopCam.renderConfirmed
            ? coopCam.camPos
            : (hasFinalCamCoord ? A::GET_FINAL_RENDERED_CAM_COORD()
                                : (hasCamCoord ? A::GET_GAMEPLAY_CAM_COORD()
                                               : Vec3{ppos.x, ppos.y - 6.0f, ppos.z + 2.5f}));
        Vec3 activeLookAt = coopCam.renderConfirmed
            ? coopCam.lookAt
            : Vec3{ppos.x, ppos.y, ppos.z + 0.55f};

        if (tNow - lastAiLockMs >= 1000) {
            lastAiLockMs = tNow;
            for (const auto& c : clones) {
                lock_clone_ai(c.actor, player, c.usesNpcAppearance);
            }
        }

        // Camera 2D basis shared by all clones this tick
        float camFx = 0.0f, camFy = 1.0f, camRx = 1.0f, camRy = 0.0f;
        if (coopCam.renderConfirmed) {
            coopCam.get_movement_basis(camFx, camFy, camRx, camRy);
        } else if (chaseView) {
            const auto& forward = chaseView->pose[1];
            const float len = std::hypot(forward[0], forward[1]);
            if (len > 0.001f) {
                camFx = forward[0] / len;
                camFy = forward[1] / len;
                camRx = camFy;
                camRy = -camFx;
            }
        } else if (!hasNativeCamRot || !get_cam_rot_basis_2d(nativeCamRot, camFx, camFy, camRx, camRy)) {
            get_screen_2d_basis_from_view(activeCamPos, activeLookAt, player, hasForward, camFx, camFy, camRx, camRy);
        }

        if (split.live) { // P2's keys follow P2's camera.
            camFx = -std::sin(split.camera.yaw);
            camFy = std::cos(split.camera.yaw);
            camRx = camFy;
            camRy = -camFx;
        }

        // Delayed weapon sync after a clone shares a ground pickup with the protagonist
        if (pendingTeamWeaponSyncAtMs && tNow >= pendingTeamWeaponSyncAtMs) {
            pendingTeamWeaponSyncAtMs = 0;
            const auto protWeapons = collect_ped_weapons(player, hasHasWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn);
            for (auto& ally : clones) {
                if (std::exchange(ally.wantsPickedUpGun, false)) {
                    const auto fresh = std::find_if(protWeapons.begin(), protWeapons.end(), [&](std::uint32_t weapon) {
                        const auto* gun = coop_weapons::find(weapon);
                        return gun && gun->slot != coop_keyboard::WeaponSlot::Thrown &&
                            std::none_of(ally.arsenal.begin(), ally.arsenal.end(), [&](const auto& item) { return item.weaponHash == weapon; });
                    });
                    if (fresh != protWeapons.end()) {
                        take_gun(ally, *fresh, hasGiveWpnCol, hasSetWeapon, hasWpnGroup, tNow);
                        show_notice(ally, std::string("Took ") + weapon_display_name(*fresh), tNow);
                    }
                }
                for (const auto weapon : protWeapons)
                    remember_arsenal_weapon(ally, weapon, loadout_for_weapon_group(weapon, hasWpnGroup));
            }
        }

        // Native camera keeps its own aim and movement. Only route an explicit clone target
        // through the assisted shot when Friendly Fire is enabled.
        const bool protOnFoot = valid(player) && !playerInVeh && !valid(playerApproach.vehicle) &&
            (!hasInVeh || !A::IS_PED_IN_ANY_VEHICLE(player, false, false, true)) &&
            (!hasGettingIn || !A::IS_PED_GETTING_INTO_A_VEHICLE(player));
        PedAimFrame aimFrame{hasBoneIndex && hasBonePos, hasHumanPed, hasInVeh};
        const auto target_aim_point = [&](Ref target) { return aimFrame.resolve(target); };
        if (playerHasFirearm) protCombat.lastFirearm = protCurWpn;
        const bool canAim = playerAimReady && protOnFoot && playerHasFirearm;
        const auto clear_player_aim_task = [&] {
            protCombat.wasAiming = false;
            protCombat.footAimTask.release(player, hasClearTask && protOnFoot &&
                                          !boarding.pending() && !p1EntryChanged && !protDeadNow);
        };
        if (protCombat.passengerAim != assistPassengerAim) {
            clear_player_aim_task();
            playerPose.update(false);
            protCombat.passengerAim = assistPassengerAim;
            protCombat.aimLock = {};
            protCombat.aimStickHeld = false;
        }
        bool wantPlayerPose = false;
        const auto mark_person = [&](Ref person) -> std::string {
            if (!valid(person) || !A::DOES_ENTITY_EXIST(person)) return "Nobody to mark";
            using Change = coop_marks::Board::Change;
            const auto change = marks.toggle(person.lo, person.hi);
            return change == Change::Added ? "Marked" : change == Change::Removed ? "Mark removed" : "Too many marks";
        };
        int fallen = 0;
        marks.update(tNow, [&](coop_marks::Mark& mark) {
            const Ref person{mark.lo, mark.hi};
            if (!A::DOES_ENTITY_EXIST(person)) return false;
            if (hasIsDead && A::IS_ENTITY_DEAD(person)) {
                ++fallen;
                crew.down(person, player, clones, mark.alert);
                return false;
            }
            if (holdups.tied(person)) { // As good as down.
                ++fallen;
                crew.tied_up();
                return false;
            }
            mark.alert = hasPedInCombat && (A::IS_PED_IN_COMBAT(person, player) ||
                std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& c) { return A::IS_PED_IN_COMBAT(person, c.actor); }));
            return true;
        });
        using News = coop_tactics::Raid::News;
        if (!raid.startedMs) crew.begin_job();
        crew.hurt(0, valid(player) ? A::GET_ENTITY_HEALTH(player) : 0);
        if (!clones.empty() && valid(clones[0].actor)) crew.hurt(1, A::GET_ENTITY_HEALTH(clones[0].actor));
        if (const auto news = raid.update(static_cast<int>(marks.marks().size()), marks.alerted(), fallen, tNow); news == News::Noticed) {
            toast = {"They know you are here!", tNow + 2600, true};
            crew.slow_down(0.35f, 1100, extra(Extra::SlowMoments), tNow);
        } else if (news == News::Done) {
            if (extra(Extra::JobScore) || contracts.needs_score()) crew.finish_job(raid.noticed, tNow - raid.startedMs, tNow);
            else toast = {raid.summary(tNow), tNow + 6000, false};
            crew.slow_down(0.30f, 900, extra(Extra::SlowMoments), tNow);
            raid = {};
        }
        if (canAim && coopCam.active) {
            // Suppress native aim/attack inputs & player firing while Dynamic camera is active:
            // eliminates the white center crosshair, stops the native aim cam from pointing at the sky,
            // and prevents stray native bullets.
            if (hasDisableControl) {
                A::DISABLE_CONTROL_ACTION(0, 0xF84FA74Fu /* INPUT_AIM */, true);
                A::DISABLE_CONTROL_ACTION(0, 0x07CE1E61u /* INPUT_ATTACK */, true);
                A::DISABLE_CONTROL_ACTION(0, 0x406ADFAEu /* INPUT_ACCURATE_AIM */, true);
                A::DISABLE_CONTROL_ACTION(0, 0xF8982F00u /* INPUT_INTERACT_LOCKON */, true);
            }
        }
        if (assistPassengerAim || (canAim && (coopCam.active || (friendlyFireEnabled && !clones.empty())))) {
            float pMoveFwd = 0.0f, pMoveRight = 0.0f;
            float pStickR = 0.0f, pStickU = 0.0f;
            bool pAimInput = false;
            bool pFireInput = false;
            protCombat.usingKeyboard = (protActiveDev == InputDevice::Keyboard);
            bool switchLeftDown = false, switchRightDown = false;
            bool lookToggleDown = false; // R3 while aiming.
            bool jog = false, headDown = false; // On foot: hold A/Cross to jog, click L3 for the head.
            if (protActiveDev == InputDevice::Keyboard) {
                const bool ctrl = key_down(kVkCtrl);
                pMoveFwd = (key_down(kVkW) ? 1.0f : 0.0f) - (key_down(kVkS) ? 1.0f : 0.0f);
                pMoveRight = (key_down(kVkD) ? 1.0f : 0.0f) - (key_down(kVkA) ? 1.0f : 0.0f);
                pAimInput = !ctrl && key_down(kVkRButton);
                pFireInput = !ctrl && key_down(kVkLButton);
                switchLeftDown = !ctrl && key_down('Q');
                switchRightDown = !ctrl && key_down('E');
            } else if (protActiveDev == InputDevice::Pad0 || protActiveDev == InputDevice::Pad1 ||
                       protActiveDev == InputDevice::Pad2 || protActiveDev == InputDevice::Pad3) {
                const int slot = protActiveDev == InputDevice::Pad0 ? 0 : static_cast<int>(protActiveDev) - 1;
                if (padConnected[slot]) {
                    const auto& gp = padStates[slot].Gamepad;
                    pMoveRight = normalize_stick(gp.sThumbLX, kXInputLeftDeadzone);
                    pMoveFwd = normalize_stick(gp.sThumbLY, kXInputLeftDeadzone);
                    pStickR = normalize_stick(gp.sThumbRX, kXInputRightDeadzone);
                    pStickU = normalize_stick(gp.sThumbRY, kXInputRightDeadzone);
                    pAimInput = gp.bLeftTrigger > 60;
                    pFireInput = gp.bRightTrigger > 80;
                    switchLeftDown = (gp.wButtons & kXInputLeftShoulder) != 0;
                    switchRightDown = (gp.wButtons & kXInputRightShoulder) != 0;
                    jog = (gp.wButtons & kXInputA) != 0;
                    headDown = (gp.wButtons & (kXInputLeftThumb | kXInputRightThumb)) == kXInputLeftThumb;
                    lookToggleDown = (gp.wButtons & (kXInputRightThumb | kXInputLeftThumb | kXInputLeftShoulder |
                                                     kXInputRightShoulder)) == kXInputRightThumb;
                }
            } else if (protActiveDev == InputDevice::Joy0 || protActiveDev == InputDevice::Joy1 ||
                       protActiveDev == InputDevice::Joy2 || protActiveDev == InputDevice::Joy3) {
                const int j = static_cast<int>(protActiveDev) - static_cast<int>(InputDevice::Joy0);
                if (winmmPads[j].connected) {
                    pMoveRight = normalize_u16_axis(winmmPads[j].state.dwXpos, 0.22f);
                    pMoveFwd = -normalize_u16_axis(winmmPads[j].state.dwYpos, 0.22f);
                    pStickR = normalize_u16_axis(winmmPads[j].state.dwZpos, 0.22f);
                    pStickU = -normalize_u16_axis(winmmPads[j].state.dwRpos, 0.22f);
                    pAimInput = (winmmPads[j].state.dwButtons & (1u << 6)) != 0;
                    pFireInput = (winmmPads[j].state.dwButtons & (1u << 7)) != 0;
                    switchLeftDown = (winmmPads[j].state.dwButtons & (1u << 4)) != 0;
                    switchRightDown = (winmmPads[j].state.dwButtons & (1u << 5)) != 0;
                    jog = (winmmPads[j].state.dwButtons & (1u << 1)) != 0;
                    headDown = (winmmPads[j].state.dwButtons & ((1u << 10) | (1u << 11))) == (1u << 10);
                    lookToggleDown = (winmmPads[j].state.dwButtons & ((1u << 4) | (1u << 5) | (1u << 10) | (1u << 11))) == (1u << 11);
                }
            }
            if (assistPassengerAim) {
                switchLeftDown |= p1Buttons.left;
                switchRightDown |= p1Buttons.right;
            }
            const int manualSwitchDir =
                (switchRightDown && !protCombat.prevSwitchRight) ? 1 :
                ((switchLeftDown && !protCombat.prevSwitchLeft) ? -1 : 0);
            protCombat.prevSwitchLeft = switchLeftDown;
            protCombat.prevSwitchRight = switchRightDown;
            if (headDown && !protCombat.prevHeadToggle && pAimInput) protCombat.aimAtHead = !protCombat.aimAtHead;
            protCombat.prevHeadToggle = headDown;
            protCombat.aimPoint.reset();
            protCombat.lookCursor.reset();
            if (pAimInput && coopCam.active && !assistPassengerAim) {
                // R3 is free for the toggle while aiming.
                if (hasDisableControl) A::DISABLE_CONTROL_ACTION(0, 0x9959A6F0u /* INPUT_LOOK_BEHIND */, true);
                using Press = coop_marks::TapOrHold::Result;
                const auto press = protCombat.markButton.update(lookToggleDown, tNow, 450);
                if (press == Press::Tap) {
                    aimNotice = "P1: " + mark_person(protCombat.aimLock);
                    aimModeNoticeUntilMs = tNow + 1200;
                }
                if (press == Press::Hold) {
                    lookAimSetting = !lookAimSetting;
                    protCombat.aimLock = {};
                    aimNotice = lookAimSetting ? "P1: Look aim" : "P1: Lock-on aim";
                    aimModeNoticeUntilMs = tNow + 1800;
                    if (!save_coop_setting(coopIni, "p1_look_aim", lookAimSetting ? "on" : "off")) set_status("Look aim changed, save failed");
                }
            } else {
                protCombat.markButton.reset();
            }
            // Pulling the trigger reaches further for a moment.
            if (pAimInput && !std::exchange(protCombat.aimHeld, true)) protCombat.magnet.snap(tNow, coop_aim::kSnapMs);
            if (!pAimInput) protCombat.aimHeld = false;

            if (assistPassengerAim) {
                // Keep P1's assisted shots independent of the clone's vehicle camera.
                protCombat.freeAimUntil = 0;
                if (!p1WeaponWheelOpen && (pAimInput || pFireInput)) {
                    float aimDx = camFx, aimDy = camFy;
                    const Ref target = update_aim_lock(protCombat.aimLock, protCombat.aimStickHeld, player, ppos,
                        pStickR, pStickU, camFx, camFy, camRx, camRy, 45.0f, player, clones,
                        hasForward, hasIsDead, friendlyFireEnabled, hasHumanPed, aimDx, aimDy, manualSwitchDir,
                        playerVehicle, hasScreenCoord, hasInVeh);
                    Vec3 aimPos{ppos.x + aimDx * 25.0f, ppos.y + aimDy * 25.0f, ppos.z + 0.45f};
                    bool aimPointReady = true;
                    if (valid(target)) {
                        aimPos = target_aim_point(target);
                        aimPointReady = finite(aimPos);
                    }
                    if (pFireInput && aimPointReady) {
                        const auto weapon = resolve_passenger_firearm(
                            player, protCurWpn, protCombat.lastFirearm, hasVehicleWeapon, hasBestWpn, hasGunCheck);
                        fire_assisted_bullet(playerOrigin, player, weapon, aimPos, protCombat.lastShotMs, tNow,
                                             hasWpnGroup, hasShootIgnore, hasShootBullet,
                                             team_aim(target, player, clones, friendlyFireEnabled), playerVehicle);
                    }
                } else {
                    protCombat.aimLock = {};
                    protCombat.aimStickHeld = false;
                }
            } else if (!coopCam.active) {
                clear_player_aim_task();
                protCombat.aimLock = {};
                if (pAimInput && gameplayView && coop_input::GameHasFocus()) {
                    const auto index = A::GET_PLAYER_INDEX();
                    Ref target{};
                    const bool acquired =
                        (hasAimedEntity && A::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(index, shvi_p2u(&target))) ||
                        (hasPlayerTarget && A::GET_PLAYER_TARGET_ENTITY(index, shvi_p2u(&target))) ||
                        (hasInteractionTarget && A::GET_PLAYER_INTERACTION_TARGET_ENTITY(
                            index, shvi_p2u(&target), false, false));
                    if (acquired && is_live_clone_target(target, clones) &&
                        is_valid_combat_target(target, player, ppos, 45.0f, player, clones, hasIsDead, true, hasHumanPed)) {
                        wantPlayerPose = true;
                        if (hasDisableControl) A::DISABLE_CONTROL_ACTION(0, 0xF8982F00u, true);
                        if (pFireInput && hasDisableControl && (hasShootIgnore || hasShootBullet)) {
                            const Vec3 aimPos = target_aim_point(target);
                            if (finite(aimPos)) {
                                A::DISABLE_CONTROL_ACTION(0, 0x07CE1E61u, true);
                                if (!hasPedShooting || !A::IS_PED_SHOOTING(player)) {
                                    fire_assisted_bullet(playerOrigin, player, protCurWpn, aimPos, protCombat.lastShotMs,
                                                         tNow, hasWpnGroup, hasShootIgnore, hasShootBullet,
                                                         team_aim(target, player, clones, friendlyFireEnabled));
                                }
                            }
                        }
                    }
                }
            } else if (pAimInput || pFireInput) {
                playerPose.update(hasSimulatedAim, protCurWpn, tNow, hasFreeAimCheck);
                protCombat.wasAiming = true;
                float pAimDx = camFx, pAimDy = camFy;
                const bool lookAim = lookAimSetting && hasScreenCoord;
                const float lookPitch = lookAim && hasCamRot ? A::GET_GAMEPLAY_CAM_ROT(2).x : kLevelLookPitch;
                const Ref target = lookAim
                    ? update_look_lock(protCombat, player, ppos, camFx, camFy, lookPitch, clones, hasIsDead,
                                       friendlyFireEnabled, hasHumanPed, hasSight, tNow, aimAssist)
                    : update_aim_lock(
                    protCombat.aimLock, protCombat.aimStickHeld, player, ppos,
                    pStickR, pStickU, camFx, camFy, camRx, camRy,
                    45.0f, player, clones, hasForward, hasIsDead, friendlyFireEnabled, hasHumanPed,
                    pAimDx, pAimDy, manualSwitchDir);
                // The movement task alone does not raise P1's arms. Request the pose
                // independently of attack input, including when firing without a lock.
                const bool instantAim = !valid(target) || team_aim(target, player, clones, friendlyFireEnabled);
                protCombat.freeAimUntil = !valid(target) && pFireInput ? tNow + 300 : 0;
                // When no target is locked, aim horizontally straight ahead (never at the sky!)
                Vec3 aimPos{ppos.x + pAimDx * 25.0f, ppos.y + pAimDy * 25.0f, ppos.z + 0.45f};
                if (lookAim && std::isfinite(lookPitch)) aimPos = look_point(ppos, camFx, camFy, lookPitch, 25.0f);
                if (valid(target)) {
                    const Vec3 tp = target_aim_point(target);
                    if (finite(tp)) aimPos = tp;
                    if (protCombat.aimAtHead && finite(tp) && hasBoneIndex && hasBonePos) {
                        const auto head = head_position(target);
                        if (head && dist_sq(*head, tp) < 4.0f) protCombat.aimPoint = head;
                        if (protCombat.aimPoint) aimPos = *protCombat.aimPoint;
                    }
                }
                const float aimHdg = wrap_rad(std::atan2(-(aimPos.x - ppos.x), aimPos.y - ppos.y));
                if (hasDesHeading) A::SET_PED_DESIRED_HEADING(player, aimHdg);
                if (hasHeading) A::SET_ENTITY_HEADING(player, aimHdg);

                if (hasAimWalkTask) {
                    const Vec3 move{camFx * pMoveFwd + camRx * pMoveRight, camFy * pMoveFwd + camRy * pMoveRight, 0.0f};
                    protCombat.footAimTask.update(player, ppos, aimPos, move, target, protCurWpn, instantAim, tNow, 2500,
                                                  jog ? 2.0f : 1.0f);
                }
                if (pFireInput) {
                    fire_assisted_bullet(playerOrigin, player, protCurWpn, aimPos, protCombat.lastShotMs, tNow,
                                         hasWpnGroup, hasShootIgnore, hasShootBullet,
                                         team_aim(target, player, clones, friendlyFireEnabled));
                }
            } else if (!protCombat.holdFreeAim(tNow)) {
                clear_player_aim_task();
                protCombat.aimLock = {};
            }
        } else {
            clear_player_aim_task();
            protCombat.aimLock = {};
            protCombat.targetingModeSet = false;
        }
        if (assistPassengerAim || !coopCam.active || !protCombat.wasAiming) {
            playerPose.update(hasSimulatedAim && wantPlayerPose, protCurWpn, tNow, hasFreeAimCheck);
        }
        if (canAim && coopCam.active && hasDisableFiring) {
            A::DISABLE_PLAYER_FIRING(static_cast<std::uint64_t>(A::GET_PLAYER_INDEX()), true);
        }

        trace("teammates");
        if (hasEntityHealth) update_hit_marker(protCombat.hitMarker, protCombat.aimLock, protCombat.lastShotMs, hasIsDead, tNow);
        // The assisted shots skip the game's own weapon vibration, so give P1's controller its own.
        const bool heavyShot = hasWpnGroup && protCombat.lastShotMs == tNow &&
            (A::GET_WEAPONTYPE_GROUP(protCurWpn) == joaat("GROUP_SHOTGUN") || A::GET_WEAPONTYPE_GROUP(protCurWpn) == joaat("GROUP_SNIPER"));
        const auto pulse = vibration.update(protCombat.lastShotMs, protCombat.hitMarker.hitUntilMs,
                                            protCombat.hitMarker.killUntilMs, heavyShot, tNow);
        if (pulse && vibrationSetting && hasControlShake && coopCam.active && protActiveDev != InputDevice::Keyboard) {
            log_first_use("controller vibration");
            A::SET_CONTROL_SHAKE(0, pulse->durationMs, pulse->strength);
        }
        update_blips(playerInVeh ? playerVehicle : Ref{}, tNow);
        const bool gameFocused = coop_input::GameHasFocus();
        auto keyboardInput = split.together || downed.down(1) ? cloneKeys.sample([](int) { return false; }) : cloneKeys.sample(key_down);
        const bool keyboardPlays = std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& c) {
            return activeDevice(c) == InputDevice::Keyboard;
        });
        coop_input::CaptureWheel(keyboardPlays && !split.together && gameFocused && !navigating && !appearanceRequest);
        keyboardInput.wheel = coop_input::TakeWheel();
        // Mouse aim belongs to a keyboard teammate on foot. In vehicles the host uses the mouse for the camera,
        // except in split screen, where P2 has a camera of his own.
        std::optional<std::size_t> mouseSlot;
        for (std::size_t i = 0; i < clones.size(); ++i) {
            if (activeDevice(clones[i]) == InputDevice::Keyboard && (!cloneInVehList[i] || split.live)) mouseSlot = clones[i].slotId;
        }
        const bool mouseReady = mouseAimSetting && !split.together && hasScreenCoord && mouseSlot && gameFocused &&
            !navigating && !appearanceRequest;
        coop_input::ConfineCursor(mouseReady || split.running);
        auto cursor = mouseReady && !split.running ? coop_input::ReadCursor() : std::nullopt;
        if (split.live) {
            if (mouseSlot) cursor = coop_input::Cursor{0.5f, 0.5f, split.p2.aspect};
            g_frameView = split.p2; // Until the players have moved. The only clone is P2.
        }
        // What P2's crosshair points at: along his view, at the depth of whoever or whatever is there.
        const auto crosshair_point = [&](Ref ignore, Ref under, float extraClear) {
            const float clear = split.camera.distance + extraClear;
            const auto from = split.p2.along(clear), to = split.p2.along(80.0f);
            const float part = traversalNatives.probe ? probe_free(ignore, from, to, 1 | 2 | 16) : 1.0f;
            float reach = std::max(clear + (80.0f - clear) * part, clear + 1.0f);
            // The gun is beside the camera, so the shot must cross the crosshair where that person is.
            const Vec3 there = valid(under) ? A::GET_ENTITY_COORDS(under, true) : Vec3{};
            if (valid(under) && finite(there)) {
                const auto& eye = split.p2;
                const float depth = (there.x - eye.position.x) * eye.forward.x + (there.y - eye.position.y) * eye.forward.y +
                    (there.z - eye.position.z) * eye.forward.z;
                if (depth > clear && depth < reach + 0.5f) reach = depth;
            }
            const auto point = split.p2.along(reach);
            return Vec3{point.x, point.y, point.z};
        };
        if (hasHasWeapon && hasGetCurWpn && !clones.empty() && !protDeadNow && !playerInVeh && finite(ppos) && !weaponCheckLies.value_or(false)) {
            const auto held = real_weapon(player, true);
            const auto* gun = coop_weapons::find(held);
            dropWatch.update(gun && gun->slot != coop_keyboard::WeaponSlot::Thrown ? held : 0, ppos.x, ppos.y, ppos.z, tNow,
                             [&](std::uint32_t weapon) { return A::HAS_PED_GOT_WEAPON(player, weapon, 0, false) || !dispatched(); });
        }
        const auto person_under_crosshair = [&](const CloneSlot& c, const MouseAim& mouse, Vec3 at) {
            return find_mouse_target(mouse, {}, c.actor, at, 80.0f, player, clones, hasIsDead, friendlyFireEnabled, hasHumanPed, false, 0.025f);
        };
        voice.update(tNow);
        if (owedCash && !playerInVeh && !protDeadNow && finite(ppos) && split.live && split.p1Carried.known && split.p1Carried.speed() < 2.5f) {
            if (!owedSinceMs) owedSinceMs = tNow;
            if (tNow - owedSinceMs > 1200) {
                holdups.pay(ppos, std::exchange(owedCash, 0));
                toast = {"The money is at P1's feet", tNow + 3000, false};
                owedSinceMs = 0;
            }
        } else {
            owedSinceMs = 0;
        }
        if (holdups.count()) {
            const auto boss = std::find_if(clones.begin(), clones.end(), [&](const auto& c) { return activeDevice(c) == InputDevice::Keyboard; });
            holdups.update(boss != clones.end() && A::DOES_ENTITY_EXIST(boss->actor) ? A::GET_ENTITY_COORDS(boss->actor, true) : ppos, hasIsDead, tNow);
        }
        split.lookHeld = split.running && keyboardInput.lookAround && keyboardInput.sprint;
        if (split.running) split.camera.sprinting = keyboardInput.sprint && clones[0].wasMoving && !clones[0].wasAiming;
        for (std::size_t i = 0; i < clones.size(); ++i) {
            auto& c = clones[i];
            if (!valid(c.boostedCar)) continue;
            const bool there = A::DOES_ENTITY_EXIST(c.boostedCar);
            if (there && cloneInVehList[i] && same(A::GET_PED_IN_VEHICLE_SEAT(c.boostedCar, kDriverSeat), c.actor)) continue;
            char line[160];
            std::snprintf(line, sizeof(line), "story_probe: %s drove at up to %.0f km/h, the car's own limit is %.0f, the gas was down for %.1f s",
                          coop_menu::slot_tag(c.slotId), c.fastest * 3.6f, c.carLimit * 3.6f, c.gasSeconds);
            api->log(line);
            if (there && hasTopSpeed && coop_crew::car_power(crew.role, carPower)) A::MODIFY_VEHICLE_TOP_SPEED(c.boostedCar, 0.0f);
            c.boostedCar = {};
        }
        for (auto& c : clones) {
            if (activeDevice(c) != InputDevice::Keyboard || !(keyboardInput.talkPressed || keyboardInput.insultPressed) || same(c.actor, player)) continue;
            if (c.wasAiming && holdups.enabled && !c.wasInVeh) {
                const Vec3 from = A::GET_ENTITY_COORDS(c.actor, true);
                Ref aimedAt = c.lastAimLock;
                if (!valid(aimedAt) && split.live && finite(from))
                    aimedAt = find_combat_target(c.actor, from, camFx, camFy, 12.0f, player, clones, hasIsDead, false, {}, true);
                if (valid(aimedAt) && !std::exchange(holdupTried, true)) trial.begin(coop_actions::holdup_setting, tNow);
                const int gaveIn = finite(from) ? holdups.demand(c.actor, from, aimedAt, player, clones, hasIsDead, tNow) : 0;
                if (gaveIn) {
                    char line[80];
                    std::snprintf(line, sizeof(line), "story_probe: a hold-up: %d gave in, %zu held", std::max(gaveIn, 0), holdups.count());
                    api->log(line);
                    show_notice(c, gaveIn < 0 ? "They won't give in" : gaveIn == 1 ? "Hands up!" : "Everybody, hands up!", tNow);
                }
            }
            if (focus.on() && split.live && !c.wasInVeh && focus.say(split.focused, keyboardInput.insultPressed))
                show_notice(c, focus.toast, tNow);
            const bool fighting = c.wasAiming || (hasPedInCombat && valid(c.lastAimLock) && A::IS_PED_IN_COMBAT(c.lastAimLock, c.actor));
            const auto mood = keyboardInput.insultPressed ? Voice::Mood::Rude : fighting ? Voice::Mood::Fighting : Voice::Mood::Friendly;
            if (!voice.say(c.actor, mood, tNow, [&] { trial.begin(Voice::setting, tNow); }) && voice.gave_up() &&
                mood == Voice::Mood::Friendly && !std::exchange(silentSaid, true))
                show_notice(c, "This character has nothing to say", tNow);
        }
        // While a track is made, two of P2's keys are for that.
        const bool madeTrack = tracks.recording() && gameFocused && !navigating;
        const bool gateHere = madeTrack && std::exchange(keyboardInput.markPressed, false), trackDone = madeTrack && std::exchange(keyboardInput.teamPressed, false);
        // Things only the keyboard player starts, for both.
        bool syncFire = false;
        for (std::size_t i = 0; i < clones.size(); ++i) {
            auto& c = clones[i];
            if (activeDevice(c) != InputDevice::Keyboard || same(c.actor, player) || !gameFocused || navigating) continue;
            const bool riding = cloneInVehList[i];
            const auto name = [&](coop_keyboard::Action a) { return coop_keyboard::key_name(cloneKeys.bindings[a]); };
            const bool p1Shot = hasShootingCheck && A::IS_PED_SHOOTING(player);
            if (keyboardInput.teamPressed) {
                if (c.wasAiming) {
                    syncShot.toggle(tNow);
                } else {
                    countdown.toggle(tNow);
                    const Vec3 goal{ping.x, ping.y, ping.z};
                    crew.race.cancel();
                    if (countdown.running(tNow) && extra(Extra::Races) && ping.shown(tNow) && finite(ppos) && finite(clonePositions[i]) &&
                        dist_sq(goal, ppos) > coop_crew::Race::kFar * coop_crew::Race::kFar && dist_sq(goal, clonePositions[i]) > coop_crew::Race::kFar * coop_crew::Race::kFar) {
                        crew.race.prepare(ping.x, ping.y, ping.z);
                        toast = {"Race to the mark!", tNow + 2400, false};
                    }
                }
            }
            syncFire = syncShot.update(c.wasAiming, p1Shot, tNow);
            if (keyboardInput.shoulderPressed && split.live) split.camera.side = -split.camera.side;
            split.camera.behind = riding && keyboardInput.lookAround;
            const Ref car = riding && hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(c.actor, false) : Ref{};
            const bool drives = valid(car) && same(A::GET_PED_IN_VEHICLE_SEAT(car, kDriverSeat), c.actor);
            if (drives && keyboardInput.lightsPressed && hasLights) {
                c.lightsOff = !c.lightsOff;
                A::SET_VEHICLE_LIGHTS(car, c.lightsOff ? 1 : 0); // 0 is up to the game again.
                show_notice(c, c.lightsOff ? "Lights off" : "Lights on", tNow);
            }
            if (!riding) c.lightsOff = false;
            if (c.flipCheckMs && tNow >= c.flipCheckMs) {
                c.flipCheckMs = 0;
                // On its side the game leaves it lying. Then it is put on its wheels by hand, a little above the ground.
                const bool still = drives && hasUpside && A::IS_ENTITY_UPSIDEDOWN(car);
                const Vec3 spot = still ? A::GET_ENTITY_COORDS(car, true) : Vec3{}, way = still && hasForward ? A::GET_ENTITY_FORWARD_VECTOR(car) : Vec3{};
                const bool byHand = still && hasSetRotation && hasCoordsNoOff && finite(spot) && finite(way);
                if (byHand) {
                    A::SET_ENTITY_COORDS_NO_OFFSET(car, Vec3{spot.x, spot.y, spot.z + 0.9f}, true, false, false, -1.0f);
                    A::SET_ENTITY_ROTATION(car, Vec3{0.0f, 0.0f, std::atan2(-way.x, way.y)}, 2, true);
                }
                api->log(byHand ? "story_probe: the game left the car on its side, turned it by hand" : still ? "story_probe: the car would not turn over" : "story_probe: turned a car back over");
            }
            if (drives && hasUpside && hasGroundCar && A::IS_ENTITY_UPSIDEDOWN(car) && (!hasEntitySpeed || A::GET_ENTITY_SPEED(car) < 1.5f)) {
                if (keyboardInput.jumpDown && tNow - c.flippedMs > 3000) {
                    c.flippedMs = tNow;
                    A::SET_VEHICLE_ON_GROUND_PROPERLY(car, false, 0, false);
                    c.flipCheckMs = tNow + 250;
                } else if (tNow - c.flippedMs > 3000 && tNow >= c.noticeUntilMs) {
                    show_notice(c, name(coop_keyboard::Action::Jump) + ": turn the car over", tNow);
                    c.noticeUntilMs = tNow + 400;
                }
            }
            const auto calm = [&](Ref ped) {
                return hasPedInCombat && !A::IS_PED_IN_COMBAT(ped, player) && !A::IS_PED_IN_COMBAT(ped, c.actor);
            };
            { // J at a parked car: the car makes the noise.
                bool used = false;
                const CarDecoy::Frame noisy{&c, player, clonePositions[i], split.p2, keyboardInput.whistlePressed && !holdups.count(), riding, split.live, !marks.marks().empty() && extra(Extra::Hints),
                                            name(coop_keyboard::Action::Whistle), tNow};
                const auto noise = carDecoy.update(extra(Extra::Decoy), noisy, used, [&](const char* setting) { trial.begin(setting, tNow); });
                if (used) keyboardInput.whistlePressed = false;
                if (noise && finite(*noise) && hasWalkTask && hasClearTask && lure.state == coop_tactics::Lure::State::None) {
                    Ref nearest{};
                    Vec3 stands{};
                    float best = coop_decoy::Decoy::kHears;
                    for (const Ref ped : combat_candidates(player, clones, false)) {
                        if (!is_combat_candidate(ped, c.actor, player, clones, false, hasHumanPed) || (hasIsDead && A::IS_ENTITY_DEAD(ped)) || !A::DOES_ENTITY_HAVE_DRAWABLE(ped) ||
                            (hasInVeh && A::IS_PED_IN_ANY_VEHICLE(ped, false, false, false)) || !calm(ped)) continue;
                        const Vec3 there = A::GET_ENTITY_COORDS(ped, true);
                        const float distance = finite(there) ? std::sqrt(dist_sq(there, *noise)) : 1e9f;
                        if (distance >= best || distance < 3.0f) continue;
                        best = distance, nearest = ped, stands = there;
                    }
                    if (valid(nearest)) { // Up to the car, not into it.
                        const float part = std::max(0.0f, 1.0f - 2.6f / best);
                        const Vec3 goal{stands.x + (noise->x - stands.x) * part, stands.y + (noise->y - stands.y) * part, noise->z};
                        lured = nearest;
                        lure.start(goal.x, goal.y, goal.z, tNow, best);
                        A::TASK_GO_TO_COORD_ANY_MEANS(nearest, goal, 1.0f, Ref{}, false, 0, 0.0f);
                        char line[120];
                        std::snprintf(line, sizeof(line), "story_probe: decoy: somebody %.0f m away is sent to look", best);
                        api->log(line);
                    } else {
                        show_notice(c, "Nobody near enough to hear that", tNow);
                    }
                }
            }
            if (keyboardInput.whistlePressed && extra(Extra::Whistle) && !riding && hasWalkTask && hasClearTask && !holdups.count() &&
                lure.state == coop_tactics::Lure::State::None && lure.ready(tNow) && finite(clonePositions[i])) {
                Ref nearest{};
                float best = 26.0f;
                for (const Ref ped : combat_candidates(player, clones, false)) {
                    if (!is_combat_candidate(ped, c.actor, player, clones, false, hasHumanPed) || (hasIsDead && A::IS_ENTITY_DEAD(ped)) ||
                        (hasInVeh && A::IS_PED_IN_ANY_VEHICLE(ped, false, false, false)) || !calm(ped)) continue;
                    const Vec3 there = A::GET_ENTITY_COORDS(ped, true);
                    const float distance = finite(there) ? std::sqrt(dist_sq(there, clonePositions[i])) : 1e9f;
                    if (distance >= best || distance < 2.0f) continue;
                    best = distance;
                    nearest = ped;
                }
                if (valid(nearest)) {
                    if (!std::exchange(whistleTried, true)) trial.begin(coop_tactics::switches[coop_tactics::at(Extra::Whistle)].setting, tNow);
                    lured = nearest;
                    lure.start(clonePositions[i].x, clonePositions[i].y, clonePositions[i].z, tNow);
                    A::TASK_GO_TO_COORD_ANY_MEANS(nearest, clonePositions[i], 1.0f, Ref{}, false, 0, 0.0f);
                    show_notice(c, "Someone is coming to look", tNow);
                    api->log("story_probe: P2 whistled someone over");
                } else {
                    show_notice(c, "Nobody around to hear that", tNow);
                }
            }
        }
        if (split.live && !clones.empty() && valid(clones[0].actor) && finite(clonePositions[0])) {
            const Vec3 at = clonePositions[0];
            const auto& eye = split.p1;
            const Vec3 to{at.x - eye.position.x, at.y - eye.position.y, at.z - eye.position.z};
            const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
            const bool seen = away < 1.0f || (to.x * eye.forward.x + to.y * eye.forward.y + to.z * eye.forward.z) / away > 0.62f;
            if (!cloneInVehList[0]) everyFrame.update(clones[0].actor, finite(ppos) ? std::sqrt(dist_sq(ppos, at)) : NAN, seen, tNow,
                              [&] { return walkSteps.ready("p2_every_frame", trial.active(), [&](const char* setting) { trial.begin(setting, tNow); }); });
            const LivePoses::Frame seenBy{clones[0].actor, player, at, ppos, {Vec3{eye.position.x, eye.position.y, eye.position.z}, Vec3{split.p2.position.x, split.p2.position.y, split.p2.position.z}},
                                          {Vec3{eye.forward.x, eye.forward.y, eye.forward.z}, Vec3{split.p2.forward.x, split.p2.forward.y, split.p2.forward.z}},
                                          extra(Extra::LivePoses), coop_split::NextIsP2() ? 1 : 0, dt, tNow};
            livePoses.update(seenBy, clones, [&] { return walkSteps.ready("live_poses", trial.active(), [&](const char* setting) { trial.begin(setting, tNow); }); });
        }
        hitParts.update(extra(Extra::HitParts), player, clones, trial.active(), tNow, [&](const char* setting) { trial.begin(setting, tNow); },
                        [&](const char* words) { if (!clones.empty()) show_notice(clones[0], words, tNow); });
        // Notes for the log, so that the next build knows instead of guessing.
        if (split.live && !clones.empty() && valid(clones[0].actor) && A::DOES_ENTITY_EXIST(clones[0].actor)) {
            const auto& c = clones[0];
            if (tNow >= peopleMs) peopleMs = tNow + 500, coop_split::NotePeople(valid(player) ? shvi::entity_ptr(player) : nullptr, shvi::entity_ptr(c.actor));
            if (codeNotesDue && split.liveMs > 9000 && !trial.active()) {
                codeNotesDue = false;
                trial.begin("code_notes", tNow);
                codeNotes = callsWatched = true;
                api->log(("story_probe: " + std::to_string(coop_split::WatchCalls()) + " of the game's own calls are watched").c_str());
            }
            // How the game's own scripts report crimes and start fights, for the next build.
            // The first time it starts together with the notes above, under the same mark, so that nothing else has to wait for it.
            if (!callsWatched && split.liveMs > 15000 && !codeNotesDue && !walkSteps.off("call_notes")) {
                callsWatched = true;
                char line[96];
                std::snprintf(line, sizeof(line), "story_probe: %d of the game's own calls are watched", coop_split::WatchCalls());
                api->log(line);
            }
            if (std::string line; callsWatched && tNow % 8 == 0) {
                static_assert(sizeof(Ref) == 16);
                std::array<std::uint32_t, 4> one{}, two{};
                std::memcpy(one.data(), &player, 16), std::memcpy(two.data(), &c.actor, 16);
                if (coop_split::NextCall(one.data(), two.data(), line)) api->log(("story_probe: " + line).c_str());
            }
            if (codeNotes && tNow % 4 == 0) {
                codeNotes = coop_split::NoteCode([](const char* line) { shvi::api()->log(line); });
                // Only now: a session that ends halfway leaves nothing to go by.
                if (!codeNotes) save_coop_setting(coopIni, "code_notes", "25");
            }
            // The same for their cars: whoever sits at the wheel.
            for (std::size_t who = 0; who < 2; ++who) {
                const Ref ped = who ? c.actor : player;
                const Ref car = valid(ped) && hasGetVehUsing && (who ? bool(cloneInVehList[0]) : playerInVeh) ? A::GET_VEHICLE_PED_IS_USING(ped, false) : Ref{};
                auto& mine = carSides[who];
                const bool drives = valid(car) && A::DOES_ENTITY_EXIST(car) && hasGetSeat && hasEntitySpeed && hasForward && same(A::GET_PED_IN_VEHICLE_SEAT(car, kDriverSeat), ped);
                const Vec3 nose = drives ? A::GET_ENTITY_FORWARD_VECTOR(car) : Vec3{};
                mine.study.sample(drives ? std::fabs(A::GET_ENTITY_SPEED(car)) : NAN, std::atan2(-nose.x, nose.y), dt, drives && same(car, mine.car));
                mine.car = drives ? car : Ref{};
                if (mine.study.driven() - mine.said < (mine.said > 0.0f ? 20.0f : 6.0f)) continue;
                mine.said = mine.study.driven();
                api->log((std::string("story_probe: side by side: ") + (who ? "P2" : "P1") + "'s driving: " + mine.study.words()).c_str());
                if (who) {
                    char line[240];
                    std::snprintf(line, sizeof(line), "story_probe: P2's car and camera: its steps fit the frame before within %.0f mm and the same frame within %.0f mm (%d), so %.0f ahead; he sits %.0f mm off, at most %.0f; something behind the car %d times, %d frames closer for it",
                                  split.steps.before() * 1000.0f, split.steps.within() * 1000.0f, split.steps.count(), split.steps.ahead(), split.seat.shake() * 1000.0f, split.seat.most() * 1000.0f, split.camera.room.times(), split.camera.room.held());
                    api->log(line);
                }
            }
            // P1 and P2 side by side, in numbers (coop_side_by_side.h).
            for (std::size_t who = 0; who < 2; ++who) {
                const Ref ped = who ? c.actor : player;
                if (!valid(ped) || !hasEntitySpeed || !hasHeadingGet || (who ? bool(cloneInVehList[0]) : playerInVeh) || (!who && !hasPadValue)) continue;
                auto& side = sides[who];
                const Vec3 at = who ? clonePositions[0] : ppos;
                if (!finite(at)) continue;
                coop_side::Now n;
                n.ms = tNow;
                if (who) {
                    n.move = std::hypot(keyboardInput.moveFwd, keyboardInput.moveRight) > 0.08f, n.sprint = keyboardInput.sprint, n.aim = keyboardInput.aim, n.fire = keyboardInput.fire;
                    n.aiming = c.wasAiming;
                    if (c.lastShotMs != std::exchange(side.shotMs, c.lastShotMs)) ++side.shots;
                } else {
                    n.move = std::hypot(A::GET_CONTROL_NORMAL(0, joaat("INPUT_MOVE_LR")), A::GET_CONTROL_NORMAL(0, joaat("INPUT_MOVE_UD"))) > 0.2f;
                    n.sprint = A::GET_CONTROL_NORMAL(0, joaat("INPUT_SPRINT")) > 0.5f;
                    n.aim = A::GET_CONTROL_NORMAL(0, 0xF84FA74Fu /* INPUT_AIM */) > 0.3f, n.fire = A::GET_CONTROL_NORMAL(0, 0x07CE1E61u /* INPUT_ATTACK */) > 0.3f;
                    n.aiming = hasFreeAimCheck && A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX());
                    const bool shooting = hasShootingCheck && A::IS_PED_SHOOTING(player);
                    if (shooting && !std::exchange(side.shooting, shooting)) ++side.shots;
                    side.shooting = shooting;
                }
                n.reloading = (who && c.magazine.reloading()) || (sideReloads && A::IS_PED_RELOADING(ped) && dispatched());
                n.shots = side.shots;
                n.x = at.x, n.y = at.y, n.z = at.z, n.speed = A::GET_ENTITY_SPEED(ped), n.heading = A::GET_ENTITY_HEADING(ped);
                const auto& eye = who ? split.p2 : split.p1;
                n.camX = eye.position.x, n.camY = eye.position.y, n.camZ = eye.position.z, n.fov = eye.fov;
                n.yaw = std::atan2(-eye.forward.x, eye.forward.y), n.pitch = std::asin(std::clamp(eye.forward.z, -1.0f, 1.0f));
                side.numbers.frame(n);
                // What the game keeps each of them busy with, once for every kind of moment.
                if (hasTaskCheck && !doorStudy[who].usual.running() && !doorStudy[who].atDoor.running()) {
                    const int kind = n.reloading ? 5 : n.fire && n.aiming ? 4 : n.aiming ? (n.speed > 0.6f ? 3 : 2) : n.move && n.speed > 1.0f ? (n.sprint ? 6 : 1) : !n.move && n.speed < 0.1f ? 0 : -1;
                    if (side.watch.running()) {
                        if (kind != side.kind) side.watch = {};
                        else if (side.watch.look([&](int number) { return A::GET_IS_TASK_ACTIVE(ped, number) && dispatched(); })) {
                            static constexpr const char* moments[]{"stands", "runs", "aims", "aims and walks", "shoots", "reloads", "sprints"};
                            side.seen |= 1u << kind;
                            api->log((std::string("story_probe: side by side: P") + (who ? "2 " : "1 ") + moments[kind] + ": actions" + side.watch.words()).c_str());
                        }
                    } else if (kind >= 0 && !(side.seen >> kind & 1)) {
                        side.kind = kind;
                        side.watch.start();
                    }
                }
            }
            if (tNow >= sidesMs) {
                sidesMs = tNow + 30000;
                const int events = sides[0].numbers.events() + sides[1].numbers.events();
                if (events >= sidesSaid + 4) {
                    sidesSaid = events;
                    for (std::size_t who = 0; who < 2; ++who)
                        sides[who].numbers.tell(who ? "P2" : "P1", [&](const char* line) { api->log((std::string("story_probe: side by side: ") + line).c_str()); });
                }
            }
            if (tNow >= statusMs) {
                statusMs = tNow + 15000;
                char line[256];
                const auto reach = [&](Ref who) { return detail.natives.reach && valid(who) ? A::GET_ENTITY_LOD_DIST(who) : -1; };
                std::snprintf(line, sizeof(line), "story_probe: status: %.0f m apart, reach P1 %d P2 %d, ready P1 %d P2 %d, %zu people near P2, magazine %d of %d, health %d, whole picture %d",
                              finite(ppos) && finite(clonePositions[0]) ? std::sqrt(dist_sq(ppos, clonePositions[0])) : -1.0f, reach(player), reach(c.actor),
                              hasReadyCheck ? A::IS_PED_READY_TO_RENDER(player) : -1, hasReadyCheck ? A::IS_PED_READY_TO_RENDER(c.actor) : -1, detail.around.size(),
                              c.magazine.left(), c.magazine.capacity(), hasEntityHealth ? A::GET_ENTITY_HEALTH(c.actor) : -1, split.promptSaid != coop_prompts::Reason::None);
                api->log(line);
            }
            // Fists: which of the game's melee flags come and go, for swings, blocks and dodges.
            const bool p1Melee = hasInMelee && !playerInVeh && A::IS_PED_IN_MELEE_COMBAT(player);
            if (hasMeleeFlags && meleeLines < 140 && tNow - meleeLookMs >= 60 && (p1Melee || valid(c.fight.foe))) {
                meleeLookMs = tNow;
                const Ref foe = valid(c.fight.foe) ? c.fight.foe : hasMeleeTarget ? A::GET_MELEE_TARGET_FOR_PED(player) : Ref{};
                const Ref fighters[]{p1Melee ? player : Ref{}, valid(c.fight.foe) ? c.actor : Ref{}, foe};
                constexpr const char* names[]{"P1", "P2", "the other one"};
                for (std::size_t who = 0; who < 3; ++who) {
                    const Ref ped = fighters[who];
                    if (!valid(ped) || !A::DOES_ENTITY_EXIST(ped)) continue;
                    if (!meleeFlags[who].look([&](int flag) { return A::IS_PED_PERFORMING_MELEE_ACTION(ped, flag, 0) && dispatched(); }, tNow) || meleeLines++ >= 140) continue;
                    char line[160];
                    std::snprintf(line, sizeof(line), "story_probe: fists: %s flags %08X after %08X for %llu ms, health %d", names[who], meleeFlags[who].mask(), meleeFlags[who].before(),
                                  static_cast<unsigned long long>(meleeFlags[who].lasted()), hasEntityHealth ? A::GET_ENTITY_HEALTH(ped) : -1);
                    api->log(line);
                }
            }
            if (hasTaskCheck && p1FightLines < 12) {
                if (p1Fight.running()) {
                    if (p1Fight.look([&](int number) { return A::GET_IS_TASK_ACTIVE(player, number) && dispatched(); })) {
                        ++p1FightLines;
                        p1FightMs = tNow;
                        api->log(("story_probe: P1 in a fist fight: actions" + p1Fight.words()).c_str());
                    }
                } else if (p1Melee && tNow - p1FightMs > 1500) {
                    p1Fight.start();
                }
            }
            // What each of them does at a door, next to what he does while just running.
            if (hasTaskCheck && hasObjectCheck && hasEntitySpeed && traversalNatives.probe && hasForward) {
                for (std::size_t who = 0; who < 2; ++who) {
                    auto& study = doorStudy[who];
                    const Ref ped = who ? c.actor : player;
                    if (study.lines >= 8 || !valid(ped) || (who ? bool(cloneInVehList[0]) : playerInVeh)) continue;
                    const auto active = [&](int number) { return A::GET_IS_TASK_ACTIVE(ped, number) && dispatched(); };
                    const auto tell = [&](const char* when, const coop_study::ActionWatch& watch) {
                        api->log((std::string("story_probe: ") + (who ? "P2 " : "P1 ") + when + ": actions" + watch.words()).c_str());
                    };
                    if (study.usual.running()) {
                        if (study.usual.look(active)) study.usualDone = true, tell("while running", study.usual);
                    } else if (study.atDoor.running()) {
                        if (study.atDoor.look(active)) ++study.lines, study.restMs = tNow + 4000, tell("at a door", study.atDoor);
                    } else if (tNow >= study.restMs && tNow - study.probeMs >= 100) {
                        study.probeMs = tNow;
                        if (A::GET_ENTITY_SPEED(ped) < 1.6f) continue;
                        const Vec3 at = who ? clonePositions[0] : ppos, way = A::GET_ENTITY_FORWARD_VECTOR(ped);
                        if (!finite(at) || !finite(way)) continue;
                        if (is_door(probe_thing(ped, {at.x, at.y, at.z + 0.1f}, way.x, way.y, 1.4f))) study.atDoor.start();
                        else if (!study.usualDone && A::GET_ENTITY_SPEED(ped) > 3.0f) study.usual.start();
                    }
                }
            }
            if (valid(pushedDoor.door) && tNow - pushedDoor.sinceMs > 450) {
                if (doorLines++ < 40 && A::DOES_ENTITY_EXIST(pushedDoor.door) && hasHeadingGet) {
                    char line[128];
                    const float turned = std::remainder(A::GET_ENTITY_HEADING(pushedDoor.door) - pushedDoor.heading, 6.2831853f);
                    std::snprintf(line, sizeof(line), "story_probe: P2 hit a door %08X, it turned %.0f degrees", A::GET_ENTITY_MODEL(pushedDoor.door), turned * 57.29578f);
                    api->log(line);
                }
                pushedDoor = {};
            }
        }
        {
            CrewFrame f;
            const auto it = std::find_if(clones.begin(), clones.end(), [&](const CloneSlot& c) {
                return activeDevice(c) == InputDevice::Keyboard && !same(c.actor, player) && valid(c.actor) && A::DOES_ENTITY_EXIST(c.actor);
            });
            if (it != clones.end() && !(hasIsDead && A::IS_ENTITY_DEAD(it->actor))) {
                const auto index = static_cast<std::size_t>(it - clones.begin());
                f.p2 = &*it;
                f.p2At = clonePositions[index];
                f.p2Riding = cloneInVehList[index];
                f.quiet = !it->wasAiming && !valid(it->brawl.target) && !it->tackle.running() && !menu.IsOpen();
            }
            f.player = player;
            f.p1At = ppos;
            f.dx = split.live ? split.p2.forward.x : camFx, f.dy = split.live ? split.p2.forward.y : camFy;
            if (const float length = std::hypot(f.dx, f.dy); length > 0.01f) f.dx /= length, f.dy /= length;
            f.p1Riding = playerInVeh;
            f.p1Down = protDeadNow;
            f.p1Calm = finite(ppos) && split.p1Carried.known && split.p1Carried.speed() < 2.2f && tNow >= split.p1BusyUntilMs;
            f.p1Player = !protDeadNow && valid(player);
            f.hints = extra(Extra::Hints);
            f.now = tNow;
            const auto begin = [&](const char* setting) {
                if (crewTried.insert(setting).second) trial.begin(setting, tNow);
            };
            crew.key = coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Grab]);
            crew.takeKey = coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Interact]);
            if (holdups.count()) {
                holdups.watch(f.p2At, f.dx, f.dy, ppos, tNow);
                if (std::exchange(holdups.ran, false)) toast = {"Someone runs! Keep an eye on them", tNow + 3000, true};
            }
            const bool leaves = keyboardInput.vehTogglePressed || keyboardInput.jumpPressed;
            if (crew.burdened() && leaves) crew.let_go(holdups, f, true);
            crew.grab(f, gameFocused && !navigating && keyboardInput.grabDown, holdups, extra(Extra::Bodies), extra(Extra::Hostages), clones, begin);
            if (crew.dragging()) { // Both hands are full.
                keyboardInput.aim = keyboardInput.fire = keyboardInput.mouseAim = keyboardInput.sprint = keyboardInput.crouchPressed = keyboardInput.coverPressed = false;
                keyboardInput.walk = true;
            } else if (crew.shielded()) {
                keyboardInput.sprint = keyboardInput.crouchPressed = keyboardInput.coverPressed = false;
            }
            const bool takes = f.p2 && keyboardInput.interactPressed && crew.offering();
            if (!crew.watches && extra(Extra::Loot) && split.live && split.liveMs > 70000 && !trial.active()) {
                trial.begin("p2_bag", tNow);
                crew.watches = true;
            }
            crew.loot(f, extra(Extra::Loot) && clonePickupsEnabled, f.p2 && keyboardInput.interactPressed && f.quiet && !holdups.count(), begin);
            if (takes) keyboardInput.interactPressed = false;
            if (f.p2 && extra(Extra::Noticed)) {
                const auto& c = *f.p2;
                const bool pointing = c.wasAiming && !c.fists && is_firearm_weapon(c.lastEquippedWeapon) && !crew.burdened() && gameFocused && !navigating;
                presence.aim(pointing, c.actor, f.p2At, f.dx, f.dy, c.lastAimLock, player, clones, holdups, hasIsDead, f.p2Riding, tNow, [&] {
                    if (!std::exchange(noticedTried, true)) trial.begin(coop_tactics::switches[coop_tactics::at(Extra::Noticed)].setting, tNow);
                    log_first_use("people noticing P2's gun");
                });
                if (c.lastShotMs != std::exchange(heardShotMs, c.lastShotMs) && heardShotMs) presence.shot(c.actor, f.p2At, player, clones, tNow);
                if (std::exchange(presence.threatened, false)) crimes.crime(coop_crime::Kind::Threat, tNow);
            }
            {
                const Downed::Frame both{{player, f.p2 ? f.p2->actor : Ref{}}, {ppos, f.p2At}, {playerInVeh, f.p2Riding}, extra(Extra::GetUp), split.live,
                                         (hasCutsceneCheck && shvi::invoke<std::int32_t>(shvi_engine_hash("IS_CUTSCENE_ACTIVE"))) || (hasBeingArrested && A::IS_PED_BEING_ARRESTED(player)), trial.active(), tNow};
                downed.update(both, [&](const char* setting) { trial.begin(setting, tNow); });
                if (!downed.toast.empty()) toast = {std::exchange(downed.toast, {}), tNow + 3500, downed.toastBad};
            }
            {
                const bool pointing = f.p2 && f.p2->wasAiming && !f.p2->fists && is_firearm_weapon(f.p2->lastEquippedWeapon);
                if (std::exchange(bystanders.killed, false)) crimes.crime(coop_crime::Kind::Kill, tNow);
                if (std::exchange(bystanders.killedPolice, false)) crimes.crime(coop_crime::Kind::Officer, tNow);
                const bool silenced = f.p2 && f.p2->activeLoadout == 0xC9EF4BC7u && f.p2->lastEquippedWeapon == 0x5875B5DCu;
                const Crimes::Frame seen{f.p2, player, f.p2At, extra(Extra::Crimes), split.live && split.carried.riding(pointing) && !f.p2Riding, pointing, trial.active(),
                                         hasWantedLevel && valid(player) ? A::GET_PLAYER_WANTED_LEVEL(player) : 0, tNow, downed.down(1), silenced, crew.bag.carried()};
                crimes.update(seen, clones, holdups, [&](const char* setting) { trial.begin(setting, tNow); });
                if (!crimes.toast.empty()) toast = {std::exchange(crimes.toast, {}), tNow + 3500, crimes.toastBad};
            }
            {
                const bool pointing = f.p2 && f.p2->wasAiming, armed = f.p2 && !f.p2->fists && is_firearm_weapon(f.p2->lastEquippedWeapon);
                const Guards::Frame before{f.p2, player, f.p2At, f.dx, f.dy, armed, armed && pointing, f.p2Riding, trial.active(), tNow};
                if (const char* words = guards.update(extra(Extra::Guards) && split.live, before, clones, [&](const char* setting) { trial.begin(setting, tNow); }))
                    if (f.p2) show_notice(clones[0], words, tNow), clones[0].noticeUntilMs = tNow + 2600;
                const NoticeFrame around{f.p2, player, f.p2At, extra(Extra::Bystanders), f.p2Riding, split.live && split.carried.riding(pointing), pointing, trial.active(),
                                         hasWantedLevel && valid(player) ? A::GET_PLAYER_WANTED_LEVEL(player) : 0, tNow};
                bystanders.update(around, clones, holdups, marks, [&](const char* setting) { trial.begin(setting, tNow); });
            }
            {
                Ref car{};
                if (f.p2 && f.p2Riding && playerInVeh && valid(playerVehicle) && hasGetVehUsing && same(A::GET_VEHICLE_PED_IS_USING(f.p2->actor, false), playerVehicle)) car = playerVehicle;
                const bool gas = read_protagonist_accel(protActiveDev, keyboardAvailable, padStates, padConnected, winmmPads, key_down(kVkCtrl), key_down(kVkW));
                const WheelSwap::Frame seats{f.p2, player, car, keyboardInput.interactPressed && !keyboardInput.aim && gameFocused && !navigating, gas, extra(Extra::Hints), trial.active(), crew.takeKey, tNow};
                if (wheelSwap.update(extra(Extra::SwapSeats), seats, exclusiveDriver, clones, [&](const char* setting) { trial.begin(setting, tNow); })) keyboardInput.interactPressed = false;
                if (!wheelSwap.toast.empty()) toast = {std::exchange(wheelSwap.toast, {}), tNow + 4000, wheelSwap.toastBad};
            }
            crew.world(f, extra(Extra::SlowMoments), extra(Extra::Limp), extra(Extra::Chaos), begin);
            if (f.p2) crew.apply_role(f.p2->actor);
            {
                const bool counts = countdown.running(tNow);
                const DoorBreach::Frame doors{{player, f.p2 ? f.p2->actor : Ref{}}, {ppos, f.p2At}, {playerInVeh, f.p2Riding}, f.dx, f.dy, counts, counts && std::string_view(countdown.words(tNow)) == "GO", tNow};
                const bool kicks = doorBreach.update(extra(Extra::Breach), doors, [&](Ref ped, Vec3 from, float dx, float dy, float reach) {
                    const Ref ahead = probe_thing(ped, {from.x, from.y, from.z + 0.1f}, dx, dy, reach);
                    return is_door(ahead) ? ahead : Ref{};
                }, [&](const char* setting) { trial.begin(setting, tNow); });
                if (kicks) split.camera.kick(1.6f, (std::rand() & 1) ? 0.9f : -0.9f);
                if (doorBreach.opened()) crew.slow_down(0.40f, 1100, extra(Extra::SlowMoments), tNow);
                if (doorBreach.ready()) crew.race.cancel(); // At a door nobody means to run.
                if (!doorBreach.toast.empty()) toast = {std::exchange(doorBreach.toast, {}), tNow + 2600, doorBreach.toastBad};
            }
            if (crew.race.ready && !countdown.running(tNow)) crew.race.cancel();
            if (crew.race.ready && std::string_view(countdown.words(tNow)) == "GO") crew.race.go(tNow);
            if (crew.race.running) {
                ping = {crew.race.x, crew.race.y, crew.race.z, tNow};
                const Vec3 goal{crew.race.x, crew.race.y, crew.race.z};
                const auto away = [&](Vec3 at, bool riding) { return finite(at) ? std::max(0.0f, std::sqrt(dist_sq(at, goal)) - (riding ? 5.0f : 0.0f)) : 1e9f; };
                if (const int won = crew.race.update(away(ppos, playerInVeh), away(f.p2At, f.p2Riding), tNow); won >= 0) {
                    char words[80];
                    std::snprintf(words, sizeof(words), "P%d wins the race!  %d : %d", won + 1, crew.race.wins[0], crew.race.wins[1]);
                    toast = {words, tNow + 6000, false};
                    api->log((std::string("story_probe: ") + words).c_str());
                    ping = {};
                }
            }
            if (!crew.toast.empty()) toast = {std::exchange(crew.toast, {}), tNow + 3500, crew.toastBad};
            HouseFrame at{f, extra(Extra::SafeHouse), extra(Extra::Season), menu.IsOpen(), trial.active(), hasWantedLevel && valid(player) ? A::GET_PLAYER_WANTED_LEVEL(player) : 0};
            cleanScene.update(extra(Extra::CleanScene), raid.startedMs != 0, f, marks, clones, crew, trial.active(), [&](const char* setting) { trial.begin(setting, tNow); });
            wantedWatch.update(f, split.live, at.wanted, tNow < suppressCrimeUntil, bystanders.sent, clones, trial.active(), [&](const char* setting) { trial.begin(setting, tNow); });
            if (!cleanScene.toast.empty()) toast = {std::exchange(cleanScene.toast, {}), tNow + 3500, true};
            {
                const bool counts = countdown.running(tNow);
                const Tracks::Frame laps{{ppos, f.p2At}, f.p2 != nullptr, protDeadNow, gateHere, trackDone, counts, counts && std::string_view(countdown.words(tNow)) == "GO", tNow};
                tracks.update(extra(Extra::Tracks), laps, house);
                if (tracks.waits()) crew.race.cancel(); // At the start of a track Y is for the track.
            }
            const ContractFrame deal{f, extra(Extra::Contracts), menu.IsOpen(), trial.active(), at.wanted, marks, raid, ping};
            contracts.update(deal, clones, crew, house, holdups, [&](const char* setting) { trial.begin(setting, tNow); });
            house.update(at, clones, crew, [&](const char* setting) { trial.begin(setting, tNow); });
            if (!house.toast.empty()) toast = {std::exchange(house.toast, {}), tNow + 4000, house.toastBad};
        }
        if (lure.state != coop_tactics::Lure::State::None) {
            const bool there = valid(lured) && A::DOES_ENTITY_EXIST(lured) && !(hasIsDead && A::IS_ENTITY_DEAD(lured));
            const bool alarmed = there && hasPedInCombat && (A::IS_PED_IN_COMBAT(lured, player) ||
                std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& c) { return A::IS_PED_IN_COMBAT(lured, c.actor); }));
            if (!there || alarmed) { // Somebody else's business now.
                lure.state = coop_tactics::Lure::State::None;
                lured = {};
            } else {
                const Vec3 to{lure.x, lure.y, lure.z}, now = A::GET_ENTITY_COORDS(lured, true);
                const auto step = lure.update(finite(now) ? std::sqrt(dist_sq(now, to)) : 0.0f, tNow);
                if (step == coop_tactics::Lure::Step::Look && lureLines++ < 12) {
                    char line[120];
                    std::snprintf(line, sizeof(line), "story_probe: whoever came to look stopped %.1f m from the spot", finite(now) ? std::sqrt(dist_sq(now, to)) : -1.0f);
                    api->log(line);
                }
                if (step == coop_tactics::Lure::Step::Look && hasStand) A::TASK_STAND_STILL(lured, static_cast<int>(coop_tactics::Lure::kLookMs));
                if (step == coop_tactics::Lure::Step::Release) {
                    A::CLEAR_PED_TASKS(lured, true, true);
                    lured = {};
                }
            }
        }
        for (std::size_t i = 0; i < clones.size() && keyboardInput.markPressed && cursor && mouseSlot; ++i) {
            auto& c = clones[i];
            if (c.slotId != *mouseSlot || !finite(clonePositions[i])) continue;
            // Only whoever is right under the cursor, however far away.
            const Ref person = find_mouse_target({*cursor, 0.0f, 0.0f}, {}, c.actor, clonePositions[i], 150.0f, player,
                                                 clones, hasIsDead, friendlyFireEnabled, hasHumanPed, false, 0.07f, 0.0f);
            if (!valid(person) && split.live) {
                const Vec3 place = crosshair_point(c.actor, {}, 0.6f);
                if (finite(place)) {
                    ping = {place.x, place.y, place.z, tNow};
                    show_notice(c, "Marked that place", tNow);
                }
                continue;
            }
            show_notice(c, mark_person(person), tNow);
        }
        g_magazines = extra(Extra::Magazines);
        for (std::size_t i = 0; i < clones.size(); ++i) {
            auto& c = clones[i];

            if (same(c.actor, player) || tNow < c.reviveGraceUntilMs) continue;
            if (c.pendingShot.type) observe_clone_shot(c, ammoNatives, infiniteAmmo, tNow);
            settle_clone_shot(c, hasApplyDmg && hasEntityHealth && hasIsDead, hasSight, tNow);
            if (g_magazines) {
                hold_magazine(c, clone_effective_weapon(c, hasGetCurWpn, hasHeldWpn), hasMaxClip);
                update_magazine(c, magazineNatives, infiniteAmmo, ammoNatives.read, cloneInVehList[i], tNow);
            }

            Vec3 cpos = clonePositions[i];
            bool inVeh = cloneInVehList[i];

            if (!i && downed.down(1)) { // He lies there and waits for P1.
                c.wasMoving = c.wasAiming = false;
                c.lastAimLock = {};
                c.footAimTask = {};
                c.lastTaskHdgRad = -10.0f;
                continue;
            }
            if (c.rejoin.active()) {
                using Step = coop_actions::Rejoin::Step;
                const bool riding = inVeh || (hasInVeh && A::IS_PED_IN_ANY_VEHICLE(c.actor, false, false, true));
                const float distance = finite(cpos) && finite(ppos) ? std::sqrt(dist_sq(cpos, ppos)) : 1e9f;
                const auto step = c.rejoin.update(riding, distance, tNow);
                if (step == Step::Leave && hasGetVehUsing) {
                    if (const Ref car = A::GET_VEHICLE_PED_IS_USING(c.actor, false); valid(car))
                        A::TASK_LEAVE_VEHICLE(c.actor, car, 16, Ref{}, 0, 0); // Out at once.
                } else if (step == Step::Move) {
                    log_first_use("a jump to P1");
                    const Vec3 beside{c.slotId == 1 ? -0.9f : 0.9f, c.slotId == 2 ? 1.2f : -0.9f, 0.0f};
                    A::TASK_GO_STRAIGHT_TO_COORD_RELATIVE_TO_ENTITY(c.actor, player, beside, 1.0f, -1, -1);
                } else if (step == Step::Done || step == Step::Failed) {
                    lock_clone_ai(c.actor, player, c.usesNpcAppearance);
                    if (hasStand) A::TASK_STAND_STILL(c.actor, -1);
                    split.camera.placed = false;
                    warp.reset();
                    show_notice(c, step == Step::Done ? "Joined P1" : "Could not get to P1. Try again in a moment", tNow);
                    api->log(step == Step::Done ? "story_probe: a teammate joined P1" : "story_probe: a teammate could not get to P1");
                }
                continue;
            }
            // Wait for the selected collection to stream without switching back to its highest-ranked gun.
            if (tNow < c.pendingEquipUntilMs && is_firearm_weapon(c.pendingEquipWeapon)) {
                const auto current = clone_current_weapon(c.actor, hasGetCurWpn, hasHeldWpn);
                if (current == c.pendingEquipWeapon) {
                    c.pendingEquipUntilMs = 0;
                } else if (hasSetWeapon) {
                    A::SET_CURRENT_PED_WEAPON(c.actor, c.pendingEquipWeapon, true, 0, false, false, 4);
                }
            }

            // Ground item pickups for clones (optional team sharing from Co-op menu)
            const bool pickupsToBag = activeDevice(c) == InputDevice::Keyboard && extra(Extra::Loot) && split.p1Carried.known &&
                (playerInVeh || protDeadNow || split.p1Carried.speed() > 7.5f || (finite(cpos) && finite(ppos) && dist_sq(cpos, ppos) > 40.0f * 40.0f));
            if (!inVeh && clonePickupsEnabled && !menu.IsOpen() && finite(cpos)) {
                bool scheduleSync = false;
                if (try_clone_ground_pickup(c, cpos, player, ppos, clones, sharePickupsEnabled, tNow,
                                            hasPickupObjExist, hasIsAttached, hasDeleteObj, hasSetMission,
                                            hasSetVisible, hasSetHealth, hasGiveWpnCol, hasSetAmmoByType,
                                            hasRecAmmo, hasRefill, scheduleSync, &crew, pickupsToBag) && scheduleSync) {
                    pendingTeamWeaponSyncAtMs = tNow + 450;
                }
            }
            // Periodically re-assert AI lock so ambient/traffic AI never reclaims a disguised NPC clone
            if (tNow - c.lastAiLockMs >= 1000) {
                c.lastAiLockMs = tNow;
                lock_clone_ai(c.actor, player, c.usesNpcAppearance);
            }

            if (inVeh != c.wasInVeh) {
                c.wasInVeh = inVeh;
                c.leavePendingUntilMs = 0;
                c.lastDriveAction = -1;
                c.driveTaskVehicle = {};
                c.passengerAimTask = {};
                c.footAimTask = {};
                c.meleeTaskIssued = false;
                c.wasAiming = false;
                c.lastAimLock = {};
                c.aimStickHeld = false;
                c.driveSpeed = {};
                c.traversal = {};
                c.push.reset();
                c.cover = {};
                if (inVeh) {
                    c.enteredVehAtMs = tNow;
                    if (std::exchange(c.walkedIn, false) && valid(c.targetVeh)) {
                        c.assignedVeh = c.targetVeh;
                        c.assignedSeat = c.targetSeat;
                        c.assignedVehUntilMs = tNow + 1800;
                        c.retryAssignedSeatAtMs = tNow + 200;
                        c.retriedAssignedSeat = false;
                        lock_clone_ai(c.actor, player, true);
                    }
                    c.wasMoving = false;
                    if (hasMoveRate) A::SET_PED_MOVE_RATE_OVERRIDE(c.actor, 1.0f);
                    clear_clone_veh_target(c);
                }
            }

            const InputDevice device = activeDevice(c);
            CloneInput in = device == InputDevice::None ? CloneInput{} :
                read_device_input(device, padStates, padConnected, winmmPads, prevJump, prevVehToggle,
                                  prevWeaponCycle, prevInteract, keyboardInput);
            const bool keyboardClone = device == InputDevice::Keyboard;
            // Key state is global: typing in another window must not move the character.
            if (keyboardClone && !gameFocused) in = {};
            if (keyboardClone && syncFire && in.aim) in.fire = true;
            if (extra(Extra::Heal) && hasSetHealth && hasEntityHealth) {
                const auto mine = hunger_of(c.actor, hasMaxHealth);
                if (const auto better = c.heal.update(mine.health, mine.most, tNow)) A::SET_ENTITY_HEALTH(c.actor, *better, Ref{}, false, false);
            }
            c.aimPoint.reset();
            float headHeight = 0.0f;
            if (keyboardClone) {
                if (hasEntityHealth) update_hit_marker(c.hitMarker, c.lastAimLock, c.lastShotMs, hasIsDead, tNow);
                const bool weaponKey = in.weaponCyclePressed || in.lastWeaponPressed ||
                    in.weaponSlot != coop_keyboard::WeaponSlot::None;
                if (weaponKey && !weaponCheckLies && hasHasWeapon) {
                    weaponCheckLies = weapon_check_lies(c.actor);
                    api->log(*weaponCheckLies ? "story_probe: HAS_PED_GOT_WEAPON says yes to everything, ignoring it"
                                              : "story_probe: HAS_PED_GOT_WEAPON looks reliable");
                }
                // Drawing a weapon would interrupt getting into a car.
                if (valid(c.targetVeh) || inVeh) {
                    c.equip.active = false;
                    if (valid(c.targetVeh)) c.pendingEquipUntilMs = 0;
                    c.crouch.set(false, 0.0f, tNow);
                } else {
                    update_equip(c, equipNatives, tNow);
                    if (hasBoneIndex && hasBonePos && finite(cpos)) {
                        if (const auto head = head_position(c.actor)) headHeight = head->z - cpos.z;
                    }
                }
                if (!std::exchange(helpHintShown, true)) {
                    show_notice(c, "Hold " + coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Help]) + " for controls", tNow);
                    c.noticeUntilMs = tNow + 6000;
                }
                // Stuck or left behind: hold the key to come back, into P1's car if there is a seat.
                using Hold = coop_keyboard::HoldKey::Step;
                const bool farRider = inVeh && c.away.far && finite(ppos) && finite(cpos) &&
                    dist_sq(cpos, ppos) > coop_actions::FarAway::kPull * coop_actions::FarAway::kPull;
                const auto hold = c.catchUp.update(in.catchUpHeld && (!inVeh || farRider) && !protDeadNow, tNow, 700);
                if (hold == Hold::Started) show_notice(c, "Catching up...", tNow);
                if (hold == Hold::Completed) {
                    bool moved = false;
                    if (playerInVeh && valid(playerVehicle)) {
                        const auto seat = free_passenger_seat(playerVehicle, hasSeatFree, playerApproach, clones, c.actor, tNow);
                        moved = seat && seat_clone(c, playerVehicle, *seat, tNow);
                        show_notice(c, moved ? "Joined P1" : "No free seat", tNow);
                    } else {
                        moved = reunite_clone(c);
                        if (!moved || !c.rejoin.active()) show_notice(c, moved ? "Joined P1" : "Cannot reach P1", tNow);
                    }
                    if (moved) {
                        api->log("story_probe: keyboard player asked to join P1");
                        continue;
                    }
                }
            }
            // Far from P1: ask for solid ground around this teammate, and keep his car awake.
            if (finite(cpos) && finite(ppos)) {
                const float distance = std::sqrt(dist_sq(cpos, ppos));
                const Ref car = inVeh && hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(c.actor, false) : Ref{};
                if (c.away.update(distance, valid(car))) {
                    const Ref body = valid(car) ? car : c.actor;
                    if (!same(c.farCar, body)) {
                        c.farCar = body;
                        log_first_use("the world around a teammate far away");
                        if (hasLoadGround) A::SET_ENTITY_LOAD_COLLISION_FLAG(body, true);
                        if (valid(car) && hasLodDist) A::SET_ENTITY_LOD_DIST(car, 1000);
                        if (valid(car) && hasCarLod) A::SET_VEHICLE_LOD_MULTIPLIER(car, 4.0f);
                        if (valid(car) && hasNoDummy) A::SET_DISABLE_SUPERDUMMY(car, true);
                    }
                    Vec3 going = hasForward ? A::GET_ENTITY_FORWARD_VECTOR(body) : Vec3{};
                    const float pace = hasEntitySpeed ? A::GET_ENTITY_SPEED(body) : 0.0f;
                    going = {going.x * pace, going.y * pace, 0.0f};
                    if (c.away.ask(tNow)) {
                        if (hasMoreGround) A::REQUEST_ADDITIONAL_COLLISION_AT_COORD(cpos);
                        // Where he will be in two seconds, too.
                        if (hasGround && finite(going)) A::REQUEST_COLLISION_AT_COORD(Vec3{cpos.x + going.x * 2.0f, cpos.y + going.y * 2.0f, cpos.z});
                    }
                    const bool wants = std::hypot(in.moveFwd, in.moveRight) > 0.3f;
                    const auto stuck = c.away.stuck(wants, hasEntitySpeed ? pace : 9.0f, tNow);
                    const bool ground = hasGroundCheck && A::HAS_COLLISION_LOADED_AROUND_ENTITY(body);
                    if (stuck >= 700 && tNow - c.away.wokenMs >= 1000) {
                        c.away.wokenMs = tNow;
                        if (ground && hasWake) A::ACTIVATE_PHYSICS(body); // Never without ground: he would fall through the world.
                        char line[128];
                        std::snprintf(line, sizeof(line), "story_probe: %s is stuck %.0f m from P1, ground %s, waiting for it %d", coop_menu::slot_tag(c.slotId),
                                      distance, !hasGroundCheck ? "unknown" : ground ? "there" : "missing", hasWaitCheck && A::IS_ENTITY_WAITING_FOR_WORLD_COLLISION(body));
                        api->log(line);
                    }
                    if (stuck >= 2500 && distance > 90.0f && keyboardClone && tNow >= c.noticeUntilMs) {
                        show_notice(c, "Too far from P1. Hold " + coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::CatchUp]) + " to catch up", tNow);
                    }
                    if (const int hundreds = static_cast<int>(distance / 100.0f); hundreds > c.away.logged) {
                        c.away.logged = hundreds;
                        char line[112];
                        std::snprintf(line, sizeof(line), "story_probe: %s is %.0f m from P1, ground %s", coop_menu::slot_tag(c.slotId), distance,
                                      !hasGroundCheck ? "unknown" : ground ? "there" : "missing");
                        api->log(line);
                    }
                } else if (valid(c.farCar)) {
                    if (hasLoadGround && A::DOES_ENTITY_EXIST(c.farCar)) A::SET_ENTITY_LOAD_COLLISION_FLAG(c.farCar, false);
                    c.farCar = {};
                }
            }
            if (navigating && device != InputDevice::Keyboard) reserve_menu_buttons(in);
            if (appearanceRequest && device == InputDevice::Keyboard) {
                in.aim = false;
                in.fire = false;
                in.manualSwitchDir = 0;
            }
            if (c.settlePosActive) {
                const bool playerSteered = std::hypot(in.moveFwd, in.moveRight) > 0.15f;
                if (inVeh || playerSteered || in.aim || tNow >= c.settlePosUntilMs) {
                    c.settlePosActive = false;
                    if (finite(cpos)) {
                        char settleLog[180];
                        std::snprintf(settleLog, sizeof(settleLog),
                                      "story_probe: %s borrow settled at (%.1f,%.1f,%.1f) target=(%.1f,%.1f,%.1f)",
                                      coop_menu::slot_tag(c.slotId),
                                      cpos.x, cpos.y, cpos.z,
                                      c.settlePos.x, c.settlePos.y, c.settlePos.z);
                        api->log(settleLog);
                    }
                } else if (finite(cpos) && dist_sq(cpos, c.settlePos) > 0.25f) {
                    teleport_ped_safe_exact(c.actor, c.settlePos, hasCoordsNoOff);
                    if (c.settleHasHeading && hasHeading) A::SET_ENTITY_HEADING(c.actor, c.settleHeading);
                    cpos = A::GET_ENTITY_COORDS(c.actor, true);
                }
            }
            if (keyboardClone && hasSeats && hasSitDown && workoutsOk) {
                const bool wantsOut = in.jumpPressed || in.aim || in.fire || in.vehTogglePressed || in.coverPressed || in.crouchPressed ||
                    std::hypot(in.moveFwd, in.moveRight) > 0.15f;
                const auto exercise = [&] {
                    A::TASK_START_SCENARIO_IN_PLACE_HASH(c.actor, joaat(c.workout.name()), -1, true, 0, -1.0f, false);
                };
                if (c.workout.active() && (wantsOut || inVeh || in.sitPressed)) {
                    c.workout.stop();
                    if (!inVeh) A::CLEAR_PED_TASKS(c.actor, true, true);
                    c.wasMoving = false;
                    c.lastTaskHdgRad = -10.0f;
                    if (in.sitPressed) continue;
                } else if (!c.workout.active() && in.sitPressed && in.sprint && !inVeh && !in.aim && !c.sit.active() && !valid(c.targetVeh) && !c.cover.active) {
                    in.sitPressed = false;
                    if (c.workout.none) {
                        show_notice(c, "No exercises found in this game", tNow);
                    } else {
                        trial.begin("p2_workout", tNow);
                        c.workout.start(tNow);
                        c.wasMoving = false;
                        c.crouch.set(false, 0.0f, tNow);
                        exercise();
                    }
                }
                if (c.workout.active()) {
                    using Step = coop_actions::Workout::Step;
                    const auto was = std::string(c.workout.name());
                    const auto step = c.workout.update(A::IS_PED_USING_ANY_SCENARIO(c.actor, false), tNow);
                    if (step == Step::Going) {
                        show_notice(c, "Shift+U for another one, move to stop", tNow);
                        api->log(("story_probe: P2 works out: " + was).c_str());
                    } else if (step == Step::Next || step == Step::Failed) {
                        api->log(("story_probe: this game has no " + was).c_str());
                        A::CLEAR_PED_TASKS(c.actor, true, true);
                        if (step == Step::Next) exercise();
                        else show_notice(c, "No exercises found in this game", tNow);
                    }
                    if (c.workout.active()) continue;
                }
            }
            if (keyboardClone && hasSeats) {
                const bool wantsUp = in.sitPressed || in.jumpPressed || in.aim || in.fire || in.vehTogglePressed || in.coverPressed || in.crouchPressed ||
                    std::hypot(in.moveFwd, in.moveRight) > 0.15f;
                if (c.sit.active() && (wantsUp || inVeh)) {
                    c.sit.stop();
                    if (!inVeh) A::CLEAR_PED_TASKS(c.actor, true, true);
                    c.wasMoving = false;
                    c.lastTaskHdgRad = -10.0f;
                    if (in.sitPressed) continue;
                } else if (!c.sit.active() && in.sitPressed && !inVeh && !in.aim && !valid(c.targetVeh) && !c.cover.active && finite(cpos)) {
                    log_first_use("sitting down");
                    c.sit.start(tNow);
                    c.wasMoving = false;
                    c.crouch.set(false, 0.0f, tNow);
                    A::TASK_USE_NEAREST_SCENARIO_TO_COORD(c.actor, cpos, 3.0f, -1, false, false, false, false);
                }
                if (c.sit.active()) {
                    using Step = coop_actions::Sit::Step;
                    const auto step = c.sit.update(A::IS_PED_USING_ANY_SCENARIO(c.actor, false), tNow);
                    if (step == Step::Settled) {
                        if (c.sit.state == coop_actions::Sit::State::Down) show_notice(c, "Move to get up", tNow);
                        api->log("story_probe: P2 sat down");
                    } else if (step == Step::TryGround) {
                        A::CLEAR_PED_TASKS(c.actor, true, true);
                        if (hasSitDown && sitGround) A::TASK_START_SCENARIO_IN_PLACE_HASH(c.actor, joaat("WORLD_HUMAN_SIT_GROUND"), -1, true, 0, -1.0f, false);
                        else c.sit.stop();
                        if (!c.sit.active()) show_notice(c, "Nowhere to sit here", tNow);
                    } else if (step == Step::Failed) {
                        sitGround = false; // Not in this game under that name.
                        A::CLEAR_PED_TASKS(c.actor, true, true);
                        show_notice(c, "Nowhere to sit here", tNow);
                        api->log("story_probe: no way to sit on the ground");
                    }
                    if (c.sit.active()) continue;
                }
            }
            // Never let native AI start autonomous combat or fleeing on a clone when its player isn't aiming/firing
            const bool idleAi = !inVeh && !in.aim && !in.fire && !valid(c.targetVeh) && tNow >= c.brawl.untilMs &&
                ((hasInCombat && A::IS_PED_IN_COMBAT(c.actor, Ref{})) ||
                 (c.usesNpcAppearance && hasFleeing && A::IS_PED_FLEEING(c.actor)));
            if (idleAi && !c.clearedIdleAi) {
                clear_npc_behavior(c.actor);
                if (keyboardClone) g_orders.add(coop_gun_pose::Orders::Clear);
                c.footAimTask.forget(c.actor);
                c.meleeTaskIssued = false;
                c.wasMoving = false;
                c.wasAiming = false;
                if (c.cover.active) c.cover.peeking = true; // The cover task went with the rest: take it again.
            }
            c.clearedIdleAi = idleAi;

            // Detect close-range animal / melee attack or ragdoll so the clone can break free with Square/X/B/E
            c.underCloseAttack = c.fistFight = false;
            if (!inVeh && finite(cpos)) {
                const bool cloneRagdoll = hasIsRagdoll && A::IS_PED_RAGDOLL(c.actor);
                const bool cloneInMelee = hasInMelee && A::IS_PED_IN_MELEE_COMBAT(c.actor);
                Ref closeAttacker{};
                const bool ownFight = keyboardClone && (valid(c.brawl.target) || c.tackle.running());
                if (cloneRagdoll || cloneInMelee || in.jumpPressed || in.interactPressed || in.manualSwitchDir == 1) {
                    closeAttacker = find_combat_target(c.actor, cpos, camFx, camFy, 2.4f,
                                                      player, clones, hasIsDead, false, {}, false);
                }
                // His own fight is not something to break free from.
                c.underCloseAttack = !ownFight && (cloneRagdoll || cloneInMelee ||
                    (valid(closeAttacker) && hasHumanPed && !A::IS_PED_HUMAN(closeAttacker)));
                c.fistFight = cloneInMelee && !cloneRagdoll && !(valid(closeAttacker) && hasHumanPed && !A::IS_PED_HUMAN(closeAttacker));
                if (keyboardClone) {
                    auto& f = c.fight;
                    if (tNow - f.lookMs >= 150) {
                        f.lookMs = tNow;
                        const Ref before = f.foe;
                        f.foe = valid(c.brawl.target) ? c.brawl.target
                            : find_combat_target(c.actor, cpos, camFx, camFy, 3.2f, player, clones, hasIsDead, false, {}, hasHumanPed);
                        if (valid(f.foe) && !valid(c.brawl.target)) {
                            // Only somebody who goes for him with his hands.
                            const bool his = hasPedInCombat && A::IS_PED_IN_COMBAT(f.foe, c.actor);
                            if (!his || !(cloneInMelee || (hasInMelee && A::IS_PED_IN_MELEE_COMBAT(f.foe)))) f.foe = {};
                        }
                        if (valid(f.foe) && !valid(before) && f.hints < 4 && tNow - f.hintMs > 20000) {
                            ++f.hints;
                            f.hintMs = tNow;
                            show_notice(c, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Jump]) + ": dodge. With right mouse held: block", tNow);
                        }
                    }
                    const Vec3 there = valid(f.foe) && A::DOES_ENTITY_EXIST(f.foe) ? A::GET_ENTITY_COORDS(f.foe, true) : Vec3{NAN, NAN, NAN};
                    const float ox = there.x - cpos.x, oy = there.y - cpos.y, distance = std::hypot(ox, oy);
                    const bool close = finite(there) && distance < 3.4f && distance > 0.05f && !cloneRagdoll;
                    // What a hit took comes back: all of it in a dodge, most of it behind his guard.
                    const int health = hasEntityHealth && (close || f.guards || f.dodge.safe(tNow)) ? A::GET_ENTITY_HEALTH(c.actor) : 0;
                    if (health > 0 && f.health > health && hasSetHealth) {
                        // Whoever stands next to him did it, P1 as well. A bullet from further off is not blocked with an arm.
                        Ref who = close ? f.foe : Ref{};
                        if (!valid(who) && f.guards) {
                            float least = 2.8f * 2.8f;
                            const auto look = [&](Ref p) {
                                const Vec3 at = valid(p) && A::DOES_ENTITY_EXIST(p) ? A::GET_ENTITY_COORDS(p, true) : Vec3{NAN, NAN, NAN};
                                if (finite(at) && dist_sq(at, cpos) < least && !(hasIsDead && A::IS_ENTITY_DEAD(p))) least = dist_sq(at, cpos), who = p;
                            };
                            look(player);
                            for (const Ref p : combat_candidates(player, clones, false))
                                if (is_combat_candidate(p, c.actor, player, clones, false, hasHumanPed)) look(p);
                        }
                        const bool shields = f.guards && valid(who), parried = shields && coop_fight::parries(true, f.guardMs, tNow);
                        if (parried && !same(who, player)) {
                            const Vec3 at = A::GET_ENTITY_COORDS(who, true);
                            const float ax = at.x - cpos.x, ay = at.y - cpos.y, off = std::max(std::hypot(ax, ay), 0.05f);
                            if (tackleNatives.ragdoll) A::SET_PED_CAN_RAGDOLL(who, true);
                            if (tackleNatives.knockOut) A::TASK_KNOCKED_OUT(who, 900, false);
                            if (hasApplyForce) A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(who, 1, Vec3{ax / off * 2.6f, ay / off * 2.6f, 0.2f}, false, false, true, false);
                        }
                        if (shields) {
                            show_notice(c, parried ? "Parried!" : "Blocked", tNow);
                            static int blocked = 0;
                            if (++blocked <= 30) {
                                char line[128];
                                std::snprintf(line, sizeof(line), "story_probe: P2 %s a hit of %d, %llu ms after his arms went up", parried ? "parried" : "blocked", f.health - health, static_cast<unsigned long long>(tNow - f.guardMs));
                                api->log(line);
                            }
                        }
                        const int back = coop_fight::given_back(f.health - health, f.dodge.safe(tNow), shields, parried);
                        if (back) A::SET_ENTITY_HEALTH(c.actor, health + back, Ref{}, false, false);
                        f.health = health + back;
                    } else {
                        f.health = health;
                    }
                    if (in.jumpPressed && !in.aim && close && !c.cover.active && f.dodge.ready(tNow)) {
                        in.jumpPressed = false;
                        float dx = camFx * in.moveFwd + camRx * in.moveRight, dy = camFy * in.moveFwd + camRy * in.moveRight;
                        const float asked = std::hypot(dx, dy);
                        if (asked > 0.1f) dx /= asked, dy /= asked;
                        else dx = -ox / distance, dy = -oy / distance;
                        log_first_use("a dodge");
                        f.dodge.start(dx, dy, tNow);
                        f.guards = false;
                        c.brawl = {};
                        c.footAimTask.forget(c.actor);
                        c.wasMoving = false;
                        c.lastTaskHdgRad = -10.0f;
                        // He steps with his feet, and ends up facing the other one.
                        if (hasStraightWalkTask) A::TASK_GO_STRAIGHT_TO_COORD(c.actor, cpos.x + dx * 1.6f, cpos.y + dy * 1.6f, cpos.z, 3.0f, 0, 900, 0,
                                                                             wrap_rad(std::atan2(-ox, oy)), 0.2f, 0);
                        show_notice(c, "Dodge", tNow);
                    }
                    if (f.dodge.stepping(tNow)) {
                        if (hasPushAlong) A::SET_ENTITY_VELOCITY(c.actor, Vec3{f.dodge.dx * f.dodge.speed(tNow), f.dodge.dy * f.dodge.speed(tNow), 0.0f});
                        continue;
                    }
                    if (!in.aim || !in.jumpHeld) f.guards = false;
                    // He only fights when P2 clicks.
                    if (hasMeleeFlags && hasClearTask && !cloneRagdoll && !ownFight && !in.fire) {
                        const bool swings = (A::IS_PED_PERFORMING_MELEE_ACTION(c.actor, 1, 0) || A::IS_PED_PERFORMING_MELEE_ACTION(c.actor, 0x1000, 0)) && dispatched();
                        const bool angry = hasPedInCombat && (A::IS_PED_IN_COMBAT(c.actor, player) || (valid(f.foe) && A::IS_PED_IN_COMBAT(c.actor, f.foe)));
                        if (f.leash.call(swings || angry, tNow)) {
                            log_first_use("stopping a fight nobody asked for");
                            A::CLEAR_PED_TASKS(c.actor, false, false);
                            if (hasStand && std::hypot(in.moveFwd, in.moveRight) < 0.08f) A::TASK_STAND_STILL(c.actor, 600);
                            c.footAimTask.forget(c.actor);
                            c.wasMoving = false;
                            c.lastTaskHdgRad = -10.0f;
                        } else if (f.leash.settled(swings || angry, tNow)) {
                            static int lines = 0;
                            if (++lines <= 30) {
                                char line[120];
                                std::snprintf(line, sizeof(line), "story_probe: P2 fought without being asked, quiet after %llu ms and %d orders", static_cast<unsigned long long>(f.leash.calledMs - f.leash.sinceMs), f.leash.calls);
                                api->log(line);
                            }
                            f.leash = {};
                        }
                    } else {
                        f.leash = {};
                    }
                }
                const bool breakFreeRequested = clone_break_free_requested(in, c.underCloseAttack, valid(closeAttacker), keyboardClone);
                if (breakFreeRequested && (tNow - c.lastBreakFreeMs >= 450)) {
                    c.lastBreakFreeMs = tNow;
                    api->log("story_probe: a teammate broke free");
                    if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, true, true);
                    if (valid(closeAttacker) && A::DOES_ENTITY_EXIST(closeAttacker)) {
                        const Vec3 ap = A::GET_ENTITY_COORDS(closeAttacker, true);
                        if (finite(ap)) {
                            float dx = ap.x - cpos.x, dy = ap.y - cpos.y;
                            float len = std::max(0.1f, std::hypot(dx, dy));
                            const bool person = keyboardClone && hasHumanPed && A::IS_PED_HUMAN(closeAttacker);
                            if (hasApplyForce) {
                                A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(
                                    closeAttacker, 1, person ? Vec3{(dx / len) * 3.0f, (dy / len) * 3.0f, 0.3f} : Vec3{(dx / len) * 7.5f, (dy / len) * 7.5f, 2.5f},
                                    false, false, true, false);
                            }
                            if (hasApplyDmg && !person) {
                                A::APPLY_DAMAGE_TO_PED(closeAttacker, 25, 0, c.actor, false, joaat("WEAPON_UNARMED"));
                            }
                        }
                    }
                    c.wasMoving = false;
                    c.wasAiming = false;
                    c.footAimTask.forget(c.actor);
                    c.meleeTaskIssued = false;
                    char msg[96];
                    std::snprintf(msg, sizeof(msg), "%s broke free!", coop_menu::slot_tag(c.slotId));
                    set_status(msg);
                    continue;
                }
                if (keyboardClone && in.eatPressed) {
                    const auto mine = hunger_of(c.actor, hasMaxHealth);
                    if (!mine.needs()) {
                        show_notice(c, "Not hungry", tNow);
                    } else if (!c.snacks.can_eat(tNow)) {
                        show_notice(c, c.snacks.left ? "Still chewing" : "Nothing left to eat. Ask P1 or rob someone", tNow);
                    } else {
                        --c.snacks.left;
                        c.snacks.ateMs = tNow;
                        A::SET_ENTITY_HEALTH(c.actor, coop_actions::healed(mine.health, mine.most), Ref{}, false, false);
                        show_notice(c, "Ate a snack, " + std::to_string(c.snacks.left) + " left", tNow);
                    }
                }
                // Also with the gun up: E only picks the next target when nobody is in reach.
                if (keyboardClone && holdups.count()) {
                    if (const Ref victim = holdups.to_rob(cpos); valid(victim)) {
                        if (in.interactPressed || (in.aim && in.manualSwitchDir == 1)) {
                            const int cash = holdups.rob(victim);
                            crimes.crime(coop_crime::Kind::Robbery, tNow);
                            // On a moving train the money would stay behind on the tracks.
                            const bool later = split.live && (split.p1Carried.speed() > 3.0f || split.carried.speed() > 3.0f || playerInVeh);
                            if (later) owedCash += cash;
                            const bool paid = later || holdups.pay(finite(ppos) && dist_sq(cpos, ppos) < 60.0f * 60.0f ? ppos : cpos, cash);
                            const bool food = std::rand() % 3 == 0 && c.snacks.left < coop_actions::Snacks::kMost;
                            if (food) c.snacks.add(1);
                            show_notice(c, (later ? "$" + std::to_string(cash) + ", P1 gets it when he stops" : paid ? "Got $" + std::to_string(cash) + " for P1" : "Took $" + std::to_string(cash)) + (food ? " and a snack" : ""), tNow);
                            api->log(paid ? "story_probe: P2 robbed someone, the cash went to P1" : "story_probe: P2 robbed someone, no way to pay P1");
                            continue;
                        }
                        if (tNow >= c.noticeUntilMs) {
                            show_notice(c, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Interact]) + ": rob", tNow);
                            c.noticeUntilMs = tNow + 400;
                        }
                    }
                }
                // Side by side with P1: whoever is hurt gets something to eat.
                if (keyboardClone && !in.aim && !in.fire && !protDeadNow && !playerInVeh && finite(ppos) && dist_sq(cpos, ppos) < 1.7f * 1.7f &&
                    !c.fistFight && !valid(c.fight.foe) && !(hasInMelee && A::IS_PED_IN_MELEE_COMBAT(player)) && c.snacks.can_share(tNow)) {
                    const auto mine = hunger_of(c.actor, hasMaxHealth), his = hunger_of(player, hasMaxHealth);
                    if (mine.needs() || (his.needs() && c.snacks.left)) {
                        if (in.interactPressed) {
                            c.snacks.sharedMs = tNow;
                            const Ref eater = mine.needs() ? c.actor : player;
                            const auto& who = mine.needs() ? mine : his;
                            if (!mine.needs()) c.snacks.add(-1);
                            A::SET_ENTITY_HEALTH(eater, coop_actions::healed(who.health, who.most), Ref{}, false, false);
                            show_notice(c, mine.needs() ? "P1 shared some food" : "Gave P1 a snack", tNow);
                            api->log(mine.needs() ? "story_probe: P1 shared food with P2" : "story_probe: P2 gave P1 food");
                            continue;
                        }
                        if (tNow >= c.noticeUntilMs) {
                            show_notice(c, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Interact]) +
                                               (mine.needs() ? ": eat something from P1" : ": give P1 a snack"), tNow);
                            c.noticeUntilMs = tNow + 400;
                        }
                    }
                }
                // P1's gun: one he dropped, or the one in his hands when both stand together.
                std::uint32_t fromP1 = 0;
                bool handOver = false;
                if (keyboardClone && clonePickupsEnabled && !in.aim && !in.fire) {
                    const auto held = real_weapon(player, true);
                    const auto* gun = coop_weapons::find(held);
                    if (dropWatch.in_reach(cpos.x, cpos.y, cpos.z)) {
                        fromP1 = dropWatch.drop->weapon;
                    } else if (gun && gun->slot != coop_keyboard::WeaponSlot::Thrown && !protDeadNow && !playerInVeh && finite(ppos) &&
                               dist_sq(cpos, ppos) < 1.7f * 1.7f &&
                               std::none_of(c.arsenal.begin(), c.arsenal.end(), [&](const auto& item) { return item.weaponHash == held; })) {
                        fromP1 = held;
                        handOver = true;
                    }
                    if (fromP1 && tNow >= c.noticeUntilMs) {
                        show_notice(c, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Interact]) +
                                           (handOver ? ": get P1's " : ": take P1's ") + weapon_display_name(fromP1), tNow);
                        c.noticeUntilMs = tNow + 400;
                    }
                }
                if (fromP1 && in.interactPressed) {
                    if (!handOver) {
                        dropWatch.take();
                        remove_dropped_gun(cpos, hasPickupObjExist, hasIsAttached, hasSetMission, hasDeleteObj);
                    }
                    take_gun(c, fromP1, hasGiveWpnCol, hasSetWeapon, hasWpnGroup, tNow);
                    show_notice(c, std::string("Got ") + weapon_display_name(fromP1), tNow);
                    api->log(handOver ? "story_probe: P1's gun copied to P2" : "story_probe: P2 took the gun P1 dropped");
                    continue;
                }
                if (keyboardClone && !fromP1 && clonePickupsEnabled && hasGetCurWpn && hasIsDead) {
                    gunSpotter.update(cpos, c.actor, player, clones, hasHumanPed, tNow);
                    if (gunSpotter.offer && tNow >= c.noticeUntilMs && !in.aim && !in.fire) {
                        show_notice(c, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Interact]) + ": take " +
                                           weapon_display_name(gunSpotter.offer->weapon), tNow);
                        c.noticeUntilMs = tNow + 400;
                    }
                }
                // Manual interact button (B / Circle / E): force immediate ground pickup scan nearby
                if (const auto gun = keyboardClone && in.interactPressed && clonePickupsEnabled ? gunSpotter.take() : 0u) {
                    take_gun(c, gun, hasGiveWpnCol, hasSetWeapon, hasWpnGroup, tNow);
                    show_notice(c, std::string("Took ") + weapon_display_name(gun), tNow);
                } else if (in.interactPressed && clonePickupsEnabled) {
                    c.lastPickupCheckMs = 0;
                    bool scheduleSync = false;
                    if (try_clone_ground_pickup(c, cpos, player, ppos, clones, sharePickupsEnabled, tNow,
                                                hasPickupObjExist, hasIsAttached, hasDeleteObj, hasSetMission,
                                                hasSetVisible, hasSetHealth, hasGiveWpnCol, hasSetAmmoByType,
                                                hasRecAmmo, hasRefill, scheduleSync, &crew, pickupsToBag) && scheduleSync) {
                        c.wantsPickedUpGun = keyboardClone;
                        pendingTeamWeaponSyncAtMs = tNow + 450;
                    }
                }
            }

            const auto busy_at_door = [&] {
                return (hasIsJacking && A::IS_PED_JACKING(c.actor)) || (hasGettingIn && A::IS_PED_GETTING_INTO_A_VEHICLE(c.actor));
            };
            if (inVeh) c.seatLater = {};
            if (valid(c.seatLater.vehicle)) {
                // He was about to pull a teammate out. Let that wind down first, then give him a seat of his own.
                const Ref vehicle = c.seatLater.vehicle;
                if (tNow - c.seatLater.sinceMs > 4000 || !A::DOES_ENTITY_EXIST(vehicle)) {
                    c.seatLater = {};
                } else if (tNow - c.seatLater.sinceMs >= 250 && !busy_at_door()) {
                    c.seatLater = {};
                    const auto seat = free_passenger_seat(vehicle, hasSeatFree, playerApproach, clones, c.actor, tNow);
                    if (seat && finite(cpos) && dist_sq(cpos, A::GET_ENTITY_COORDS(vehicle, true)) <= kPassengerEntryRadius * kPassengerEntryRadius &&
                        seat_clone(c, vehicle, *seat, tNow)) {
                        lock_clone_ai(c.actor, player, c.usesNpcAppearance);
                        api->log("story_probe: seated as a passenger after a stopped carjacking");
                    }
                }
                continue;
            }

            if (!inVeh && valid(c.targetVeh)) {
                const Ref vehicle = c.targetVeh;
                const bool exists = A::DOES_ENTITY_EXIST(vehicle);
                const Ref seatOccupant = exists ? A::GET_PED_IN_VEHICLE_SEAT(vehicle, c.targetSeat) : Ref{};
                const bool seatTakenByAlly = is_ally_ped(seatOccupant, player, clones, c.actor);
                const bool seatTakenByNonTarget = c.targetSeat != kDriverSeat && seat_occupied(vehicle, c.targetSeat, c.actor);
                const bool jackingAlly = hasIsJacking && A::IS_PED_JACKING(c.actor) &&
                    (!hasGetJackTarget || is_ally_ped(A::GET_JACK_TARGET(c.actor), player, clones, c.actor));
                const bool conflict = exists && (seat_reserved(vehicle, c.targetSeat, playerApproach, clones, c.actor, tNow) ||
                    seatTakenByAlly || seatTakenByNonTarget || jackingAlly);
                if (c.enterAtMs && tNow >= c.enterAtMs && exists && !conflict && hasEnterVeh) {
                    c.enterAtMs = 0;
                    A::TASK_ENTER_VEHICLE(c.actor, vehicle, kVehicleEntryTimeoutMs, c.targetSeat, 2.0f, c.enterFlags);
                }
                if (keyboardClone && exists && !conflict && tNow - c.vehicleEntryMs >= 500) {
                    // Pressing the key again, or an engine that never starts, gets in directly.
                    const bool started = valid(get_vehicle_approach(c.actor, hasEntering).vehicle) ||
                        (hasGettingIn && A::IS_PED_GETTING_INTO_A_VEHICLE(c.actor));
                    const float carDistance = std::sqrt(dist_sq(cpos, A::GET_ENTITY_COORDS(vehicle, true)));
                    const std::uint64_t patience = carDistance > 4.0f ? 4500 : 2500; // Walking over takes time.
                    const bool drivingOff = hasEntitySpeed && A::GET_ENTITY_SPEED(vehicle) > 2.5f && playerInVeh && same(vehicle, playerVehicle);
                    // A door against a wall or another car never opens far enough, and he stands there.
                    if (c.vehicleEntryMs != std::exchange(c.entryWatchedMs, c.vehicleEntryMs) || !finite(c.entrySpot) || dist_sq(cpos, c.entrySpot) > 0.2f * 0.2f) {
                        c.entrySpot = cpos;
                        c.entryStillMs = tNow;
                    }
                    const bool jammed = started && tNow - c.entryStillMs >= 3000;
                    if ((in.vehTogglePressed || drivingOff || jammed || (!started && tNow - c.vehicleEntryMs >= patience) ||
                         tNow - c.vehicleEntryMs >= 7000) &&
                        !seat_occupied(vehicle, c.targetSeat, c.actor) && carDistance <= kPassengerEntryRadius) {
                        const int seat = c.targetSeat;
                        clear_clone_veh_target(c);
                        // Gently: wiping tasks at once halfway into a car has crashed the game before.
                        if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, true, true);
                        seat_clone(c, vehicle, seat, tNow);
                        c.lastVehToggleMs = tNow;
                        api->log(in.vehTogglePressed ? "story_probe: keyboard player pressed again, seated directly"
                                 : drivingOff ? "story_probe: the car drove off, seated directly"
                                 : jammed ? "story_probe: the door was blocked, seated directly"
                                              : "story_probe: getting in took too long, seated directly");
                        continue;
                    }
                }
                const bool cancel = in.vehTogglePressed || in.jumpPressed || in.aim;
                if (exists && !conflict && !cancel && tNow < c.targetVehUntilMs) continue;

                const bool entering = valid(get_vehicle_approach(c.actor, hasEntering).vehicle) ||
                    (hasGettingIn && A::IS_PED_GETTING_INTO_A_VEHICLE(c.actor));
                if (jackingAlly || entering || (exists && tNow < c.targetVehUntilMs && !hasEntering && !hasGettingIn)) {
                    cancel_vehicle_entry(c.actor);
                    c.cancelledAllyJack = jackingAlly;
                }
                clear_clone_veh_target(c);
                if (jackingAlly) {
                    api->log("story_probe: stopped a teammate from pulling another out");
                    if (exists && !cancel) c.seatLater = {vehicle, tNow};
                    continue;
                }
                if (conflict && !cancel) {
                    const auto seat = free_passenger_seat(vehicle, hasSeatFree, playerApproach, clones, c.actor, tNow);
                    if (seat && finite(cpos) &&
                        dist_sq(cpos, A::GET_ENTITY_COORDS(vehicle, true)) <= kPassengerEntryRadius * kPassengerEntryRadius) {
                        if (seat_clone(c, vehicle, *seat, tNow)) {
                            api->log("story_probe: redirected contested boarding to passenger seat");
                        }
                    }
                    continue;
                }
                continue;
            }

            // Anti-jacking symmetry: if this clone is ever trying to jack the protagonist or another clone,
            // cancel immediately and seat the clone in a free passenger seat instead.
            if (!inVeh && hasIsJacking && A::IS_PED_JACKING(c.actor)) {
                const Ref victim = hasGetJackTarget ? A::GET_JACK_TARGET(c.actor) : Ref{};
                const bool victimIsAlly = valid(victim) && (same(victim, player) || is_already_tracked(victim));
                if (victimIsAlly) {
                    if (c.cancelledAllyJack) continue;
                    c.cancelledAllyJack = true;
                    const Ref victimCar = hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(victim, false) : Ref{};
                    cancel_vehicle_entry(c.actor);
                    clear_clone_veh_target(c);
                    api->log("story_probe: stopped a teammate from pulling another out");
                    if (valid(victimCar) && A::DOES_ENTITY_EXIST(victimCar)) c.seatLater = {victimCar, tNow};
                    continue;
                }
            }
            c.cancelledAllyJack = false;

            // Retain disguised NPC clones if ambient AI tries to eject them right after boarding an ally vehicle
            if (!inVeh && !in.vehTogglePressed && assigned_seat_retry_due(c, tNow)) {
                if (A::DOES_ENTITY_EXIST(c.assignedVeh) && finite(cpos) &&
                    dist_sq(cpos, A::GET_ENTITY_COORDS(c.assignedVeh, true)) <= kPassengerEntryRadius * kPassengerEntryRadius) {
                    int targetSeat = c.assignedSeat;
                    if (targetSeat < kDriverSeat || seat_occupied(c.assignedVeh, targetSeat, c.actor) ||
                        seat_reserved(c.assignedVeh, targetSeat, playerApproach, clones, c.actor, tNow)) {
                        const auto fallback = free_passenger_seat(c.assignedVeh, hasSeatFree, playerApproach, clones, c.actor, tNow);
                        targetSeat = fallback ? *fallback : -2;
                    }
                    if (targetSeat >= kDriverSeat) {
                        if (retry_assigned_seat(c, targetSeat)) lock_clone_ai(c.actor, player, true);
                        continue;
                    }
                }
            }

            if (in.vehTogglePressed) {
                c.cover = {};
                c.brawl = {};
                c.vehicleEntryMs = tNow;
            }
            // F again while getting out: leave the engine running, and no stopping to shut the door.
            if (in.vehTogglePressed && valid(c.leftCar) && c.quickExit.second(tNow)) {
                in.vehTogglePressed = false;
                if (hasKeepEngine) A::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(c.leftCar, true);
                show_notice(c, "Engine left running", tNow);
                log_first_use("getting out with the engine running");
            }
            if (c.quickExit.running(tNow) && A::DOES_ENTITY_EXIST(c.leftCar)) {
                if (hasEngineOn) A::SET_VEHICLE_ENGINE_ON(c.leftCar, true, true, false);
                if (!inVeh && c.leavePendingUntilMs) { // Out: he can run off at once.
                    c.leavePendingUntilMs = 0;
                    if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, false, false);
                }
            }
            if (in.vehTogglePressed && tNow >= c.leavePendingUntilMs && tNow - c.lastVehToggleMs >= 300) {
                c.lastVehToggleMs = tNow;
                c.quickExit.done();
                if (inVeh && hasGetVehUsing && hasLeaveVeh) {
                    const Ref vehicle = A::GET_VEHICLE_PED_IS_USING(c.actor, false);
                    if (valid(vehicle) && A::DOES_ENTITY_EXIST(vehicle)) {
                        if (canBoardAsPassenger && unseated_rider(vehicle, c.actor, player, clones)) {
                            const auto seat = free_passenger_seat(vehicle, hasSeatFree, playerApproach, clones, c.actor, tNow);
                            if (seat) {
                                if (seat_clone(c, vehicle, *seat, tNow)) {
                                    api->log("story_probe: moved unseated rider to free passenger seat");
                                }
                                continue;
                            }
                        }
                        // Jump out of a moving car (0x1000) instead of waiting for it to stop (0x40).
                        const bool jumpOut = keyboardClone && hasEntitySpeed && A::GET_ENTITY_SPEED(vehicle) > 6.0f;
                        if (jumpOut) log_first_use("jumping out of a car");
                        const bool wasDriving = same(A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat), c.actor);
                        A::TASK_LEAVE_VEHICLE(c.actor, vehicle, jumpOut ? 0x1040 : 0, Ref{}, 0, 0);
                        if (!dispatched()) continue;
                        if (wasDriving) {
                            c.leftCar = vehicle;
                            c.quickExit.first(tNow);
                        }
                        c.passengerAimTask = {};
                        const bool keepForPassenger = playerInVeh && same(playerVehicle, vehicle) &&
                            !same(A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat), player);
                        if (keepForPassenger) {
                            if (exclusiveDriver.active_for(vehicle, c.actor)) {
                                api->log("story_probe: exclusive driver retained for passenger");
                            }
                        } else {
                            exclusiveDriver.release_driver(c.actor);
                        }
                        if (same(c.actor, boarding.driver)) boarding = {};
                        clear_clone_veh_target(c);
                        c.leavePendingUntilMs = tNow + 2000;
                        c.recentDriverVeh = {};
                        c.recentDriverUntilMs = 0;
                        c.assignedVeh = {};
                        c.assignedSeat = -2;
                        c.assignedVehUntilMs = 0;
                        c.prevPassengerAccel = false;
                        c.shuffleUntilMs = 0;
                        c.wasAiming = false;
                        c.lastAimLock = {};
                        c.aimStickHeld = false;
                        continue;
                    }
                } else if (!inVeh && canBoardAsPassenger && finite(cpos)) {
                    Ref vehicle = find_nearest_vehicle(cpos, kPassengerEntryRadius);
                    std::optional<int> preferredSeat;
                    if (playerInVeh && valid(playerVehicle) && A::DOES_ENTITY_EXIST(playerVehicle)) {
                        const Vec3 playerCarPos = A::GET_ENTITY_COORDS(playerVehicle, true);
                        std::optional<float> otherDistanceSq;
                        if (valid(vehicle) && !same(vehicle, playerVehicle))
                            otherDistanceSq = dist_sq(cpos, A::GET_ENTITY_COORDS(vehicle, true));
                        if (finite(playerCarPos) && prefer_protagonist_vehicle(dist_sq(cpos, playerCarPos), otherDistanceSq)) {
                            preferredSeat = choose_vehicle_seat(playerVehicle, hasSeatFree, playerApproach,
                                                                 player, clones, c.actor, tNow, false,
                                                                 exclusiveDriver.active_for(playerVehicle, c.actor));
                            if (preferredSeat) vehicle = playerVehicle;
                        }
                    }
                    if (valid(vehicle)) {
                        const auto seat = preferredSeat ? preferredSeat :
                            choose_vehicle_seat(vehicle, hasSeatFree, playerApproach, player, clones, c.actor, tNow);
                        if (!seat) {
                            set_status("No free passenger seats");
                            continue;
                        }
                        const bool npcDriverInSeat = (*seat == kDriverSeat) &&
                            driver_seat_can_carjack_npc(vehicle, player, clones, c.actor);
                        char entryLog[128];
                        std::snprintf(entryLog, sizeof(entryLog), "story_probe: %s boarding seat=%d npcDriver=%d",
                                      coop_menu::slot_tag(c.slotId), *seat, int(npcDriverInSeat));
                        api->log(entryLog);
                        const Ref guardedDriver = exclusiveDriver.driver_for(vehicle);
                        const bool returningToGuardedWheel = *seat == kDriverSeat && !npcDriverInSeat &&
                            valid(guardedDriver) && playerInVeh && same(playerVehicle, vehicle);
                        if (*seat != kDriverSeat && same(guardedDriver, c.actor) &&
                            !same(A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat), c.actor)) {
                            exclusiveDriver.release_for_vehicle(vehicle);
                        }
                        c.leavePendingUntilMs = 0;
                        c.wasMoving = false;
                        c.wasAiming = false;
                        c.lastTaskHdgRad = -10.0f;
                        if (*seat == kDriverSeat && npcDriverInSeat) crimes.taking(vehicle, A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat), tNow);
                        if (hasNoDummy) A::SET_DISABLE_SUPERDUMMY(vehicle, true); // Or he would walk up to a car that is only a picture.
                        if (*seat == kDriverSeat && valid(guardedDriver) && !same(guardedDriver, c.actor)) {
                            exclusiveDriver.claim_driver(vehicle, c.actor);
                        }
                        if (hasVehicleLockStatus) {
                            const auto lock = vehicle_entry_lock_actions(
                                A::GET_VEHICLE_DOOR_LOCK_STATUS(vehicle), *seat, npcDriverInSeat);
                            // Locked, but it can be broken into: the engine plays that itself.
                            const bool breakIn = keyboardClone && lock.breakWindow && hasEnterVeh;
                            if (lock.unlock && hasSetVehicleLock) A::SET_VEHICLE_DOORS_LOCKED(vehicle, breakIn ? 7 : 1);
                            if (lock.breakWindow && !breakIn && hasRemoveVehicleWindow) A::REMOVE_VEHICLE_WINDOW(vehicle, 0);
                        }
                        // Passengers and unoccupied-car disguised NPC clones seat directly so ambient AI
                        // cannot yank an ally or loop entering/exiting. When an NPC occupies the driver seat,
                        // use TASK_ENTER_VEHICLE with ECF_JACK_ANYONE (9) so P2-P4 carjack just like P1.
                        // A keyboard player walks up and gets in like P1 does. The checks at the top seat him directly when
                        // the engine does not start, takes too long, or P1 drives off.
                        const bool rolling = hasEntitySpeed && A::GET_ENTITY_SPEED(vehicle) > 1.5f && !npcDriverInSeat;
                        // With somebody of the team in the car, only from the side the seat is on: from the other one the
                        // engine goes in through that person.
                        const bool occupied = *seat != kDriverSeat && valid(A::GET_PED_IN_VEHICLE_SEAT(vehicle, kDriverSeat));
                        const Vec3 side = occupied && hasOffset ? A::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(vehicle, cpos) : Vec3{NAN, 0, 0};
                        const bool rightSide = !occupied || (finite(side) && (*seat == 1 ? side.x < -0.4f : side.x > 0.4f));
                        const bool animated = keyboardClone && hasEnterVeh && !returningToGuardedWheel && !rolling && rightSide;
                        if (!animated && (*seat != kDriverSeat || returningToGuardedWheel || (!npcDriverInSeat && c.usesNpcAppearance) || !hasEnterVeh)) {
                            if (seat_clone(c, vehicle, *seat, tNow)) lock_clone_ai(c.actor, player, c.usesNpcAppearance);
                        } else {
                            // 0x100000 keeps him from sliding over to another seat, 0x800000 from pulling anyone out.
                            const int enterFlags = npcDriverInSeat ? 9 : *seat == kDriverSeat ? 1 : 1 | 0x100000 | 0x800000;
                            if (hasMoveRate) A::SET_PED_MOVE_RATE_OVERRIDE(c.actor, 1.0f); // He may come running.
                            c.moveRate = 1.0f;
                            c.sprintBoost = {};
                            c.steady = {};
                            // First out of whatever he was doing. The game went down once when he got in straight from a sprint.
                            const bool settle = keyboardClone && hasClearTask;
                            if (settle) A::CLEAR_PED_TASKS(c.actor, true, true);
                            else A::TASK_ENTER_VEHICLE(c.actor, vehicle, kVehicleEntryTimeoutMs, *seat, 2.0f, enterFlags);
                            if (dispatched()) {
                                c.enterAtMs = settle ? tNow + 120 : 0;
                                c.enterFlags = enterFlags;
                                c.footAimTask.forget(c.actor);
                                c.meleeTaskIssued = false;
                                c.targetVeh = vehicle;
                                c.targetSeat = *seat;
                                c.targetVehUntilMs = tNow + kVehicleEntryTimeoutMs;
                                c.walkedIn = animated && c.usesNpcAppearance;
                            }
                        }
                        continue;
                    }
                }
            }

            // --- Vehicle control (clone drives whenever in seat -1) ---
            if (inVeh) {
                if (tNow < c.leavePendingUntilMs) continue;
                if (tNow - c.enteredVehAtMs >= 600) {
                    const Ref veh = hasGetVehUsing ? A::GET_VEHICLE_PED_IS_USING(c.actor, false) : Ref{};
                    if (hasGetVehUsing && !dispatched()) continue;
                    const bool canReadSeat = valid(veh) && hasGetSeat;
                    const Ref driver = canReadSeat ? A::GET_PED_IN_VEHICLE_SEAT(veh, kDriverSeat) : Ref{};
                    if (canReadSeat && !dispatched()) continue;
                    const bool cloneIsDriver = same(driver, c.actor);
                    const auto vehicle_combat = [&](bool aim, bool fire, bool cycleWeapon, bool driving, int switchDir,
                                                    bool canUsePassengerTask) {
                        if (cycleWeapon) {
                            cycle_clone_weapon(c, hasGiveWpnCol, hasHasWeapon, hasSetWeapon, hasGetCurWpn,
                                               hasBestWpn, hasHeldWpn, driving, hasWpnGroup, tNow, in.weaponStep);
                            if (keyboardClone) show_notice(c, weapon_display_name(c.lastEquippedWeapon), tNow);
                        }
                        if ((aim || fire) && finite(cpos)) {
                            const bool freshAim = !c.wasAiming;
                            c.wasAiming = true;
                            std::uint32_t w = clone_effective_weapon(c, hasGetCurWpn, hasHeldWpn);
                            if (!supports_player_aim(w, hasGunCheck, hasBinocularCheck) &&
                                (freshAim || (driving && tNow - c.lastDriveWeaponAttemptMs >= 350))) {
                                if (driving) c.lastDriveWeaponAttemptMs = tNow;
                                cycle_clone_weapon(c, hasGiveWpnCol, hasHasWeapon, hasSetWeapon, hasGetCurWpn,
                                                   hasBestWpn, hasHeldWpn, driving, hasWpnGroup, tNow);
                                w = clone_effective_weapon(c, hasGetCurWpn, hasHeldWpn);
                            }
                            if (supports_player_aim(w, hasGunCheck, hasBinocularCheck)) {
                                float aimDx = camFx, aimDy = camFy;
                                // Split screen aims with the crosshair, the same as on foot.
                                const auto mouse = split.live && in.mouseAim ? resolve_mouse_aim(cursor, cpos, camFx, camFy, camRx, camRy)
                                                                              : std::nullopt;
                                if (mouse && !split.autoAim) c.lastAimLock = person_under_crosshair(c, *mouse, cpos);
                                const Ref target = mouse && !split.autoAim ? Ref{} : mouse
                                    ? update_mouse_lock(c, *mouse, switchDir, cpos, camRx, camRy, 45.0f, player, clones, hasIsDead,
                                                        friendlyFireEnabled, hasHumanPed, tNow, hasSight)
                                    : update_aim_lock(
                                    c.lastAimLock, c.aimStickHeld, c.actor, cpos,
                                    in.aimRight, in.aimUp, camFx, camFy, camRx, camRy,
                                    45.0f, player, clones, hasForward, hasIsDead, friendlyFireEnabled,
                                    hasHumanPed, aimDx, aimDy, switchDir, veh, hasScreenCoord, hasInVeh);
                                Vec3 aimPos{cpos.x + aimDx * 25.0f, cpos.y + aimDy * 25.0f, cpos.z + 0.4f};
                                if (valid(target)) {
                                    Vec3 tp = target_aim_point(target);
                                    if (!finite(tp)) {
                                        if (canUsePassengerTask) c.passengerAimTask.release(c.actor, hasClearTask, tNow);
                                        return;
                                    }
                                    aimPos = tp;
                                } else if (mouse) {
                                    // Start past the car, so it is never in the way of its own passengers.
                                    aimPos = crosshair_point(veh, c.lastAimLock, 3.0f);
                                } else if (driving && fire && hasForward && valid(veh)) {
                                    const auto forward = horizontal_vehicle_forward(A::GET_ENTITY_FORWARD_VECTOR(veh));
                                    if (forward) aimPos = {cpos.x + forward->x * 25.0f, cpos.y + forward->y * 25.0f, cpos.z + 0.4f};
                                }
                                if (canUsePassengerTask) {
                                    c.passengerAimTask.update(c.actor, target, aimPos, w, hasVehAimPed, hasVehAimCoord, tNow);
                                }
                                if (fire) {
                                    fire_clone_weapon(c, w, aimPos, tNow, hasWpnGroup, hasMaxClip, hasReload, hasWpnEnt,
                                                      hasShootIgnore, hasShootBullet, ammoNatives, infiniteAmmo,
                                                      mouse ? c.lastAimLock : target,
                                                      veh, team_aim(target, player, clones, friendlyFireEnabled), realGunfire);
                                }
                            }
                        } else if (c.wasAiming) {
                            c.wasAiming = false;
                            c.lastAimLock = {};
                        }
                        if (canUsePassengerTask) c.passengerAimTask.release(c.actor, hasClearTask, tNow);
                    };
                    if (cloneIsDriver) {
                        c.passengerAimTask = {};
                        if (!same(c.driveTaskVehicle, veh)) {
                            c.driveTaskVehicle = veh;
                            c.lastDriveAction = -1;
                            c.driveSpeed = {};
                            c.currentSteerBias = 0.0f;
                            c.stall = {};
                            if (hasNoDummy) A::SET_DISABLE_SUPERDUMMY(veh, true); // Far from P1 the game puts cars to sleep.
                        }
                        c.prevPassengerAccel = false;
                        c.shuffleUntilMs = 0;
                        if (same(c.targetVeh, veh) && c.targetSeat == kDriverSeat) {
                            clear_clone_veh_target(c);
                        }
                        Vec3 fw{};
                        bool haveForward = false;
                        if (hasForward) {
                            fw = A::GET_ENTITY_FORWARD_VECTOR(veh);
                            haveForward = dispatched() && finite(fw) && (fw.x != 0.0f || fw.y != 0.0f || fw.z != 0.0f);
                        }
                        float fwdSpeed = c.driveSpeed.forward, slide = 0.0f;
                        if (haveForward) {
                            std::optional<Vec3> velocity;
                            if (hasEntityVelocity) {
                                const auto v = shvi::invoke<Vec3>(kGetEntityVelocity, veh.lo, veh.hi);
                                if (dispatched() && finite(v)) velocity = v;
                            }
                            if (!velocity && hasEntitySpeedVector) {
                                // The build's SDK metadata labels the two entity cells as a vector.
                                const auto v = shvi::invoke<Vec3>(kGetEntitySpeedVector, veh.lo, veh.hi, false);
                                if (dispatched() && finite(v)) velocity = v;
                            }
                            const auto vp = A::GET_ENTITY_COORDS(veh, true);
                            const auto position = dispatched() && finite(vp) ? std::optional{vp} : std::nullopt;
                            fwdSpeed = c.driveSpeed.sample(fw, velocity, position, tNow);
                            // Where the car goes compared to its nose, left positive.
                            if (velocity && std::hypot(velocity->x, velocity->y) > 3.0f)
                                slide = std::atan2(-fw.y * velocity->x + fw.x * velocity->y, fw.x * velocity->x + fw.y * velocity->y);
                        }

                        const bool keyboard = device == InputDevice::Keyboard;
                        const auto buttons = device_shortcuts(device, padStates, padConnected, winmmPads);
                        const bool combatEnabled = !navigating && !appearanceRequest;
                        const auto combat = coop_shortcuts::driver_combat(
                            buttons, menuShortcut, keyboard, in.aim, in.fire, in.handbrake, combatEnabled);
                        int action = 0;
                        if (combat.handbrake) {
                            action = 6; // handbrake (sets 0x281E61A5 = 1.0f)
                        } else if (in.throttle > 0.15f) {
                            // Build 1794606036: actions 9 and 34 use the same centered steering
                            // helper with 0.5 and 1.0 throttle, respectively.
                            if (!hasSteerBias && in.steerLeft) action = 7;
                            else if (!hasSteerBias && in.steerRight) action = 8;
                            else action = (in.boost || in.throttle > 0.65f) ? 34 : 9;
                        } else if (in.brake > 0.15f && fwdSpeed > 1.5f) {
                            action = 24; // foot brake with a centered steering request
                        } else if (in.brake > 0.15f) {
                            // When SET_VEHICLE_STEER_BIAS is available, use straight reverse (28)
                            // so steering is not doubled by actions 13/14.
                            action = hasSteerBias ? 28 : (in.steerLeft ? 13 : (in.steerRight ? 14 : 28));
                        } else if (!hasSteerBias && in.steerLeft) {
                            action = 4;
                        } else if (!hasSteerBias && in.steerRight) {
                            action = 5;
                        }

                        // Keep a temp action alive to retain driver control while rolling or parked.
                        // Action 40 runs the centered steering helper without writing pedal values.
                        // Clear the pedals explicitly while coasting. Action 24 applies the foot brake.
                        constexpr int kCenteredSteeringAction = 40;
                        constexpr std::uint64_t kThrottleChannel = 0xEA0151DC00000000ull;
                        constexpr std::uint64_t kBrakeChannel = 0x0E83633C00000000ull;
                        constexpr std::uint64_t kHandbrakeChannel = 0x281E61A500000000ull;
                        constexpr int kScriptInputMode = 2;
                        using shvi::nativedb::_UNNAMED::_0x67ECBD982B3D09A5;
                        const bool coastWithCenteredSteering = hasVehicleControlFloat && action == 0;
                        const bool releasedThrottle = !keyboard && hasVehTempAction &&
                            driver_released_throttle(c.lastDriveAction, action);
                        if (hasVehTempAction) {
                            // Reissuing the native replaces the engine's script-task record.
                            // Renew before the timeout and apply input changes immediately.
                            if (refresh_driver_task(c.lastDriveAction, action, c.lastVehActionMs, tNow)) {
                                const int tempAction = action != 0 ? action :
                                    (coastWithCenteredSteering ? kCenteredSteeringAction : 1);
                                A::TASK_VEHICLE_TEMP_ACTION(c.actor, veh, tempAction, kDriveTaskDurationMs);
                                if (dispatched()) {
                                    c.lastDriveAction = action;
                                    c.lastVehActionMs = tNow;
                                }
                            }
                            if (coastWithCenteredSteering) {
                                // The native rotates the 64-bit selector by 32 bits and adds flag
                                // 0x1000. Mode 2 gives the same flags as SET_VEHICLE_STEER_BIAS.
                                _0x67ECBD982B3D09A5(veh, kThrottleChannel, 0.0f, kScriptInputMode);
                                _0x67ECBD982B3D09A5(veh, kBrakeChannel, 0.0f, kScriptInputMode);
                                _0x67ECBD982B3D09A5(veh, kHandbrakeChannel, 0.0f, kScriptInputMode);
                            }
                        }
                        // The task alone lets go of the gas while it is renewed, and with the handbrake. Hold the pedal
                        // itself down too, as far as the player does.
                        if (hasVehicleControlFloat && action != 0) {
                            const bool gas = in.throttle > 0.15f && (action == 34 || action == 9 || action == 6);
                            if (gas) _0x67ECBD982B3D09A5(veh, kThrottleChannel, action == 34 ? 1.0f : in.throttle, kScriptInputMode);
                            else if (c.pedalWritten) _0x67ECBD982B3D09A5(veh, kThrottleChannel, 0.0f, kScriptInputMode);
                            c.pedalWritten = gas;
                        } else {
                            c.pedalWritten = false;
                        }
                        c.fastest = std::max(c.fastest, std::fabs(fwdSpeed));
                        if (in.throttle > 0.15f) c.gasSeconds += dt;
                        // Somebody put into a parked car never turned its key, and far from P1 the car itself is asleep.
                        {
                            using Do = coop_driving::Stall::Do;
                            const bool pedal = (in.throttle > 0.15f || in.brake > 0.15f) && action != 6;
                            const auto what = c.stall.update(pedal, hasEntitySpeed ? A::GET_ENTITY_SPEED(veh) : std::fabs(fwdSpeed), tNow);
                            if (what != Do::Nothing) {
                                const Vec3 here = A::GET_ENTITY_COORDS(veh, true);
                                const float off = finite(here) && finite(ppos) ? std::sqrt(dist_sq(here, ppos)) : 0.0f;
                                const bool ground = off < 60.0f || !hasGroundCheck || A::HAS_COLLISION_LOADED_AROUND_ENTITY(veh); // Next to P1 there always is some.
                                log_first_use("waking a car that does not go");
                                if (hasEngineOn) A::SET_VEHICLE_ENGINE_ON(veh, true, true, false);
                                if (what >= Do::Wake && hasNoDummy) A::SET_DISABLE_SUPERDUMMY(veh, true);
                                if (what >= Do::Wake && ground && hasFreeze) A::FREEZE_ENTITY_POSITION(veh, false);
                                if (what >= Do::Wake && ground && hasWake) A::ACTIVATE_PHYSICS(veh);
                                if (what == Do::Push && ground && hasVehFwdSpeed) A::SET_VEHICLE_FORWARD_SPEED(veh, in.throttle > 0.15f ? 2.5f : -2.0f, false);
                                if (stallLines++ < 24) {
                                    char line[200];
                                    std::snprintf(line, sizeof(line), "story_probe: P2's car does not go, %s: %.1f s on the pedal, %.0f m from P1, ground %s, driveable %d, doors %d", what == Do::Engine ? "engine on" : what == Do::Wake ? "woken" : "pushed",
                                                  static_cast<float>(c.stall.spent(tNow)) * 0.001f, off, ground ? "there" : "missing",
                                                  hasDriveable ? A::IS_VEHICLE_DRIVEABLE(veh, false, false) : -1, hasVehicleLockStatus ? A::GET_VEHICLE_DOOR_LOCK_STATUS(veh) : -1);
                                    api->log(line);
                                }
                            } else if (c.stall.went(tNow) && stallLines++ < 24) {
                                api->log("story_probe: P2's car goes now");
                            }
                        }
                        if (!same(c.boostedCar, veh)) {
                            c.boostedCar = veh;
                            c.fastest = c.gasSeconds = 0.0f;
                            c.wheel.reset();
                            c.carHeadingMs = 0, c.carTurning = NAN;
                            c.carBase = coop_driving::wheelbase(hasObjectCheck ? thing_size(veh).y : 0.0f);
                            c.carLimit = hasEstimatedSpeed ? A::GET_VEHICLE_ESTIMATED_MAX_SPEED(veh) : 0.0f;
                            if (const int power = coop_crew::car_power(crew.role, carPower); hasTopSpeed && power) {
                                log_first_use("extra car power");
                                A::MODIFY_VEHICLE_TOP_SPEED(veh, static_cast<float>(power));
                            }
                        }
                        // Apply speed-sensitive, rate-limited steering after each task refresh.
                        if (keyboard) {
                            c.currentSteerBias = c.wheel.update(in.steer, fwdSpeed, slide, c.carBase, combat.handbrake, dt, c.carTurning);
                            const float heading = haveForward ? std::atan2(-fw.x, fw.y) : 0.0f;
                            if (haveForward && tNow - c.carHeadingMs >= 100) {
                                const float spent = static_cast<float>(tNow - c.carHeadingMs) * 0.001f;
                                c.carTurning = c.carHeadingMs && spent < 0.4f ? std::remainder(heading - c.lastCarHeading, 6.2831853f) / spent : NAN;
                                if (std::isfinite(c.carTurning)) c.steerStudy.sample(fwdSpeed, c.currentSteerBias, c.carTurning, slide, c.carBase);
                                c.lastCarHeading = heading;
                                c.carHeadingMs = tNow;
                            }
                            if (tNow - c.steerSaidMs >= 30000) {
                                if (c.steerSaidMs && c.steerStudy.any()) {
                                    char extra[80];
                                    std::snprintf(extra, sizeof(extra), "; asks for %.2f, %.2f, %.2f, %.2f times as much", c.wheel.more(5.0f), c.wheel.more(12.0f), c.wheel.more(20.0f), c.wheel.more(30.0f));
                                    api->log(("story_probe: steering: " + c.steerStudy.words() + extra).c_str());
                                }
                                c.steerStudy = {};
                                c.steerSaidMs = tNow;
                            }
                        } else {
                            const float targetBias = vehicle_steer_bias(in.steer, fwdSpeed);
                            c.currentSteerBias = step_vehicle_steer(c.currentSteerBias, targetBias, dt, releasedThrottle);
                        }
                        if (hasSteerBias) {
                            A::SET_VEHICLE_STEER_BIAS(veh, c.currentSteerBias);
                        }

                        const bool cycle = combatEnabled && (keyboard ? in.weaponCyclePressed :
                            (in.jumpPressed && !buttons.camera() && !buttons.menu(menuShortcut)));
                        const int switchDir = keyboard ? in.manualSwitchDir :
                            (buttons.right && !c.prevDriverDpadRight ? 1 :
                             buttons.left && !c.prevDriverDpadLeft ? -1 : 0);
                        c.prevDriverDpadLeft = buttons.left;
                        c.prevDriverDpadRight = buttons.right;
                        vehicle_combat(combat.aim, combat.fire, cycle, true, switchDir, false);
                    } else {
                        c.currentSteerBias = 0.0f;
                        c.driveSpeed = {};
                        c.lastDriveAction = -1;
                        c.driveTaskVehicle = {};
                        const bool inFrontPassenger = valid(veh) && hasGetSeat &&
                            same(A::GET_PED_IN_VEHICLE_SEAT(veh, kFrontPassengerSeat), c.actor);
                        const bool driverSeatOpen = inFrontPassenger &&
                            seat_free(veh, kDriverSeat, hasSeatFree) &&
                            !seat_reserved(veh, kDriverSeat, playerApproach, clones, c.actor, tNow);
                        const bool cloneAccelDown = in.accel && !in.aim;
                        if (should_shuffle_to_driver(inFrontPassenger, driverSeatOpen, cloneAccelDown,
                                                     c.prevPassengerAccel, tNow, c.shuffleUntilMs)) {
                            if ((playerInVeh && same(playerVehicle, veh)) || valid(exclusiveDriver.driver_for(veh))) {
                                exclusiveDriver.claim_driver(veh, c.actor);
                            }
                            if (hasShuffleSeat) {
                                A::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT(c.actor, veh, kDriverSeat);
                            } else {
                                A::SET_PED_INTO_VEHICLE(c.actor, veh, kDriverSeat);
                            }
                            if (!dispatched()) continue;
                            c.passengerAimTask = {};
                            c.wasAiming = false;
                            c.lastAimLock = {};
                            c.targetVeh = veh;
                            c.targetSeat = kDriverSeat;
                            c.targetVehUntilMs = tNow + 2200;
                            c.shuffleUntilMs = c.targetVehUntilMs;
                            char shuffleLog[96];
                            std::snprintf(shuffleLog, sizeof(shuffleLog),
                                          "story_probe: %s voluntary shuffle to driver seat",
                                          coop_menu::slot_tag(c.slotId));
                            api->log(shuffleLog);
                            continue;
                        }
                        if (tNow < c.shuffleUntilMs) {
                            continue;
                        }
                        if (same(c.targetVeh, veh) && c.targetSeat == kDriverSeat) clear_clone_veh_target(c);
                        bool canUsePassengerTask = false;
                        if (canReadSeat && (in.aim || in.fire || c.passengerAimTask.issued)) {
                            const int cached = same(c.passengerAimTask.vehicle, veh) ? c.passengerAimTask.seat : -2;
                            const auto seat = inFrontPassenger ? std::optional{kFrontPassengerSeat} :
                                occupied_passenger_seat(veh, c.actor, hasMaxPass, cached);
                            if (seat) {
                                c.passengerAimTask.update_seat(veh, *seat);
                                canUsePassengerTask = *seat >= 0;
                            }
                        }
                        if (in.weaponSlot != coop_keyboard::WeaponSlot::None) {
                            select_clone_weapon_slot(c, in.weaponSlot, hasGiveWpnCol, hasHasWeapon, hasSetWeapon,
                                                     hasGetCurWpn, hasBestWpn, hasHeldWpn, hasWpnGroup, tNow, equipNatives.bestInGroup);
                        }
                        vehicle_combat(in.aim, in.fire, in.weaponCyclePressed, false, in.manualSwitchDir, canUsePassengerTask);
                    }
                }
                continue;
            }
            c.prevPassengerAccel = false;
            c.shuffleUntilMs = 0;
            c.currentSteerBias = 0.0f;

            const bool trustWeaponCheck = hasHasWeapon && !(keyboardClone && weaponCheckLies.value_or(false));
            if (in.weaponCyclePressed) {
                cycle_clone_weapon(c, hasGiveWpnCol, trustWeaponCheck, hasSetWeapon, hasGetCurWpn,
                                   hasBestWpn, hasHeldWpn, false, hasWpnGroup, tNow, in.weaponStep);
                if (keyboardClone) begin_equip(c, hasWpnGroup, tNow);
                if (keyboardClone) show_notice(c, weapon_display_name(c.lastEquippedWeapon), tNow);
            }

            // In deep water he swims. Once he ran along the bottom of the sea: crouching puts him in a pose for land, and
            // with it on he does not swim any more.
            if (keyboardClone && hasSwimCheck && finite(cpos)) {
                auto& swim = c.swim;
                if (tNow - swim.lookMs >= 120) {
                    swim.lookMs = tNow;
                    const bool swims = A::IS_PED_SWIMMING(c.actor) || A::IS_PED_SWIMMING_UNDER_WATER(c.actor);
                    const float under = A::IS_ENTITY_IN_WATER(c.actor) ? A::GET_ENTITY_SUBMERGED_LEVEL(c.actor) : 0.0f;
                    swim.on = swims || under > 0.8f;
                    if (swims || !(under > 0.92f)) {
                        if (swims && swim.tries) log_first_use("swimming again");
                        swim.wrongSinceMs = 0, swim.tries = 0;
                    } else if (!swim.wrongSinceMs) {
                        swim.wrongSinceMs = tNow;
                    } else if (tNow - swim.wrongSinceMs > 700 && tNow - swim.forcedMs > 1500 && swim.tries < 6) {
                        ++swim.tries;
                        swim.forcedMs = tNow;
                        log_first_use("P2 walks under water, back to swimming");
                        if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, false, false);
                        static const std::uint32_t dive = joaat("motionstate_diving_idle"), tread = joaat("motionstate_swimming_treadwater");
                        if (hasMotionState) A::FORCE_PED_MOTION_STATE(c.actor, swim.tries & 1 ? dive : tread, true, 0, false);
                        swim.way = 1.0f, swim.moveUntilMs = tNow + 900;
                        c.wasMoving = false;
                        c.lastTaskHdgRad = -10.0f;
                    }
                }
                if (swim.on) {
                    if (c.crouch.on) c.crouch.set(false, 0.0f, tNow);
                    c.cover = {};
                    if (in.crouchPressed) swim.way = -1.0f, swim.moveUntilMs = tNow + 700, log_first_use("diving");
                    if (in.jumpPressed) swim.way = 1.0f, swim.moveUntilMs = tNow + 700;
                    in.crouchPressed = in.coverPressed = false;
                    if (tNow < swim.moveUntilMs && hasPushAlong && split.carried.known)
                        A::SET_ENTITY_VELOCITY(c.actor, Vec3{split.carried.vx, split.carried.vy, swim.way * 1.7f});
                }
            }
            // Ground direction of the movement keys, or where the character faces.
            const bool steering = std::hypot(in.moveFwd, in.moveRight) > 0.08f;
            float faceDx = camFx * in.moveFwd + camRx * in.moveRight;
            float faceDy = camFy * in.moveFwd + camRy * in.moveRight;
            if (keyboardClone) {
                if (!steering && hasForward) {
                    const Vec3 forward = A::GET_ENTITY_FORWARD_VECTOR(c.actor);
                    faceDx = forward.x;
                    faceDy = forward.y;
                }
                const float length = std::hypot(faceDx, faceDy);
                if (std::isfinite(length) && length > 0.001f) {
                    faceDx /= length;
                    faceDy /= length;
                } else {
                    faceDx = camFx;
                    faceDy = camFy;
                }

                if (in.weaponSlot != coop_keyboard::WeaponSlot::None) {
                    select_clone_weapon_slot(c, in.weaponSlot, hasGiveWpnCol, trustWeaponCheck, hasSetWeapon,
                                             hasGetCurWpn, hasBestWpn, hasHeldWpn, hasWpnGroup, tNow, equipNatives.bestInGroup);
                }
                if (in.lastWeaponPressed) {
                    swap_to_last_weapon(c, hasGiveWpnCol, trustWeaponCheck, hasSetWeapon, hasGetCurWpn, hasBestWpn, hasHeldWpn, hasWpnGroup, tNow);
                }
                if (in.reloadPressed && hasReload && clone_effective_weapon(c, hasGetCurWpn, hasHeldWpn)) {
                    if (!g_magazines || !c.magazine.capacity()) A::MAKE_PED_RELOAD(c.actor);
                    else if (!begin_reload(c, magazineNatives, infiniteAmmo, ammoNatives.read, false, tNow) && !c.magazine.reloading() && c.magazine.left() == c.magazine.capacity())
                        show_notice(c, "The magazine is full", tNow);
                }

                if (update_traversal_and_cover(c, in, cpos, faceDx, faceDy, steering, traversalNatives, hasClearTask, tNow, headHeight)) {
                    detour.reset();
                    warp.reset();
                    if (!c.cover.sliding) walkTrial.stop();
                    if (!c.cover.manual) continue;
                }
                const bool slides = c.cover.active && c.cover.manual && !c.cover.peeking && c.cover.sliding;
                if (slides) {
                    in.moveFwd = c.cover.slide.x * camFx + c.cover.slide.y * camFy;
                    in.moveRight = c.cover.slide.x * camRx + c.cover.slide.y * camRy;
                    in.sprint = in.walk = false;
                } else if (c.cover.active && c.cover.peeking && !steering && split.live && traversalNatives.probe) {
                    if (const auto step = lean_out(c, cpos, camFx, camFy, tNow)) {
                        in.moveFwd = step->x * camFx + step->y * camFy;
                        in.moveRight = step->x * camRx + step->y * camRy;
                    }
                }
                if (in.crouchPressed && !c.cover.active) {
                    if (!hasCrouch || c.crouch.method == coop_keyboard::Crouch::Method::None) show_notice(c, "Crouching is not available", tNow);
                    else c.crouch.set(!c.crouch.on, headHeight, tNow);
                }
                if ((in.sprint && steering) || in.jumpPressed || c.traversal.move != coop_keyboard::Traversal::Move::None) {
                    c.crouch.set(false, 0.0f, tNow);
                }
                if (hasCrouch && !in.aim && !in.fire && !c.swim.on) {
                    const bool wasOn = c.crouch.on;
                    const bool moves = steering && (!c.cover.active || slides);
                    apply_crouch(c, c.crouch.update(headHeight, moves, tNow), moves, false);
                    if (wasOn && !c.crouch.on) {
                        show_notice(c, "Crouching is not available", tNow);
                        api->log("story_probe: no crouch method lowered the character");
                    } else if (c.crouch.proven && !std::exchange(crouchLogged, true)) {
                        char line[80];
                        std::snprintf(line, sizeof(line), "story_probe: crouch works with method %d", static_cast<int>(c.crouch.method));
                        api->log(line);
                    }
                }
                if (c.cover.active && c.cover.manual && !c.cover.peeking && !slides) {
                    if (std::exchange(c.wasMoving, false)) { // The end of a walk along the wall.
                        walkTrial.stop();
                        c.lastTaskHdgRad = -10.0f;
                        if (hasStand) A::TASK_STAND_STILL(c.actor, -1);
                    }
                    continue;
                }

                // Empty hands or a melee weapon: the mouse hits, and never draws a gun.
                const auto held = hasGetCurWpn && !c.fists ? real_weapon(c.actor, true) : 0;
                const bool blade = weapon_slot(held, hasWpnGroup) == coop_keyboard::WeaponSlot::Melee;
                const bool bareHands = c.fists || blade || (!c.equip.active && hasGetCurWpn && is_fists(held, hasWpnGroup));
                // With a gun in his hand, too, but only with a click: who holds the button down shoots.
                const bool clicks = in.interactPressed || (in.fire && !c.triggerHeld);
                const bool dive = tackles && in.sprint && steering && !in.aim && !c.swim.on && !c.crouch.on && tNow - c.brawl.swungMs > 500 &&
                    (clicks || (bareHands && in.fire));
                if ((dive || c.tackle.running()) && finite(cpos) &&
                    update_tackle(c, dive, clicks, cpos, faceDx, faceDy, split.carried.known ? split.carried.vz : 0.0f, player, clones, hasIsDead, friendlyFireEnabled, hasHumanPed, tackleNatives, tNow,
                                  [&] { if (!std::exchange(tackleTried, true)) trial.begin(coop_actions::tackle_setting, tNow); })) continue;
                // Right mouse with empty hands picks somebody out. He turns to him, and hits go there.
                if (split.live && bareHands && in.aim) focus.hold(tNow);
                const Vec3 pickedAt = focus.on() && bareHands ? A::GET_ENTITY_COORDS(focus.who(), true) : Vec3{NAN, NAN, NAN};
                if (finite(pickedAt) && !steering && !in.fire && hasDesHeading) A::SET_PED_DESIRED_HEADING(c.actor, wrap_rad(std::atan2(-(pickedAt.x - cpos.x), pickedAt.y - cpos.y)));
                // Right mouse with empty hands: his guard goes up, and hits do little.
                // Right mouse alone looks at somebody, and with Space on top he blocks. Space is no jump then.
                const bool guards = bareHands && in.aim && in.jumpHeld && !in.fire;
                if (bareHands && in.aim) in.jumpPressed = false;
                if (guards && !c.fight.guards) c.fight.guardMs = tNow;
                if (guards != c.fight.guards) {
                    c.fight.guards = guards;
                    if (guards) {
                        log_first_use("blocking");
                        show_notice(c, "Blocking", tNow);
                        // Not the game's fight: that one hits back by itself.
                        if (hasClearTask && valid(c.brawl.target)) A::CLEAR_PED_TASKS(c.actor, false, false);
                        c.brawl = {};
                        if (hasActionMode) A::SET_PED_USING_ACTION_MODE(c.actor, true, -1);
                        if (hasStand) A::TASK_STAND_STILL(c.actor, -1);
                        c.footAimTask.forget(c.actor);
                        c.wasMoving = false;
                        c.lastTaskHdgRad = -10.0f;
                    }
                }
                if (guards) {
                    const Ref faced = focus.on() ? focus.who() : c.fight.foe;
                    const Vec3 foeAt = valid(faced) && A::DOES_ENTITY_EXIST(faced) ? A::GET_ENTITY_COORDS(faced, true) : Vec3{NAN, NAN, NAN};
                    if (hasDesHeading && finite(foeAt)) A::SET_PED_DESIRED_HEADING(c.actor, wrap_rad(std::atan2(-(foeAt.x - cpos.x), foeAt.y - cpos.y)));
                    continue;
                }
                if (bareHands) {
                    float punchDx = faceDx, punchDy = faceDy;
                    if (const auto mouse = resolve_mouse_aim(cursor, cpos, camFx, camFy, camRx, camRy)) {
                        punchDx = mouse->dx;
                        punchDy = mouse->dy;
                    }
                    if (finite(pickedAt) && dist_sq(pickedAt, cpos) < 3.5f * 3.5f && dist_sq(pickedAt, cpos) > 0.01f) {
                        const float gap = std::hypot(pickedAt.x - cpos.x, pickedAt.y - cpos.y);
                        if (gap > 0.05f) punchDx = (pickedAt.x - cpos.x) / gap, punchDy = (pickedAt.y - cpos.y) / gap;
                        if (in.fire && valid(c.brawl.target) && !same(c.brawl.target, focus.who())) c.brawl.target = {};
                    }
                    if (update_brawl(c, in.fire, steering, cpos, punchDx, punchDy, player, clones, hasIsDead,
                                     friendlyFireEnabled, hasHumanPed, brawlNatives, blade ? held : 0, tNow)) continue;
                    in.aim = in.fire = false;
                } else if (valid(c.brawl.target)) { // Drew a gun in the middle of a fight.
                    if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, false, false);
                    c.brawl = {};
                    c.wasMoving = false;
                    c.lastTaskHdgRad = -10.0f;
                }
            }

            if (keyboardClone && g_magazines && c.magazine.reloading()) {
                using coop_magazine::Magazine;
                if (c.magazine.way() == Magazine::Aimed && !in.fire) in.aim = true; // With the gun up the game loads it.
                // Standing for the task. Walking on is more important than watching it.
                // The orders to aim would push it aside, also when he keeps the button down. He aims again right after.
                if (c.magazine.way() == Magazine::Asked && (in.aim || in.fire)) {
                    in.aim = in.fire = false;
                    c.wasAiming = false;
                    c.footAimTask.forget(c.actor);
                }
                if (c.magazine.way() == Magazine::Asked && !steering && !in.jumpPressed) {
                    c.wasMoving = false;
                    c.lastTaskHdgRad = -10.0f;
                    continue;
                }
            }

            if (keyboardClone && split.live && !inVeh) {
                // After a shot from the hip the gun stays up for a moment. It went down and up again with every click.
                if (in.fire) c.hipShot = !in.aim;
                else if (!in.aim && c.hipShot && !in.sprint && !in.jumpPressed && c.wasAiming && tNow - c.lastShotMs < 700 && !valid(c.brawl.target)) in.aim = true;
                // Whoever is hit flinches, and is not put back into his pose at once.
                const int health = hasEntityHealth && (in.aim || in.fire) ? A::GET_ENTITY_HEALTH(c.actor) : 0;
                if (health > 0 && c.poseHealth > health) c.footAimTask.settle.hurt(tNow);
                c.poseHealth = health;
                g_orders.afoot += dt;
                if (in.aim || in.fire) g_orders.aiming += dt;
                if (g_orders.afoot >= 60.0f) {
                    if (g_orders.aiming > 1.0f && orderLines++ < 30) api->log(("story_probe: P2's tasks " + g_orders.words()).c_str());
                    g_orders = {};
                }
            }
            if (keyboardClone) {
                if (in.fire && !std::exchange(c.triggerHeld, in.fire)) c.clickUntilMs = tNow + 260;
                c.triggerHeld = in.fire;
                if (!in.aim && !in.fire) c.aimedMs = 0;
                else if (!c.aimedMs) c.aimedMs = tNow;
            }
            // --- Aiming, strafing and firing on foot (always-on clone auto-aim) ---
            if ((in.aim || in.fire) && finite(cpos)) {
                c.wasAiming = true;
                if (hasMoveRate) A::SET_PED_MOVE_RATE_OVERRIDE(c.actor, 1.0f);
                const auto aim_replaced_walk = [&] {
                    c.wasMoving = false;
                    c.smoothedPace = 0.0f;
                    c.stopDecelUntilMs = 0;
                };

                float aimDx = camFx, aimDy = camFy;
                const auto mouse = in.mouseAim ? resolve_mouse_aim(cursor, cpos, camFx, camFy, camRx, camRy) : std::nullopt;
                Ref target{};
                if (mouse) {
                    aimDx = mouse->dx;
                    aimDy = mouse->dy;
                    // Without auto aim nobody is taken. Whoever is right under the crosshair only colors it and gets hit marks.
                    if (split.live && !split.autoAim)
                    {
                        c.lastAimLock = person_under_crosshair(c, *mouse, cpos);
                        // Right in front of him somebody fills half the picture, and hardly any of it is his middle.
                        if (!valid(c.lastAimLock)) {
                            const auto& eye = split.p2;
                            float least = 0.42f;
                            for (const Ref p : combat_candidates(player, clones, friendlyFireEnabled)) {
                                if (!is_combat_candidate(p, c.actor, player, clones, friendlyFireEnabled, hasHumanPed) || (hasIsDead && A::IS_ENTITY_DEAD(p))) continue;
                                const Vec3 at = A::GET_ENTITY_COORDS(p, true);
                                if (!finite(at) || dist_sq(at, cpos) > 2.4f * 2.4f) continue;
                                const auto pass = coop_aim::passes_body({eye.position.x, eye.position.y, eye.position.z}, {eye.forward.x, eye.forward.y, eye.forward.z}, {at.x, at.y, at.z});
                                if (pass.along > split.camera.distance * 0.6f && pass.by < least) least = pass.by, c.lastAimLock = p;
                            }
                        }
                    }
                    else target = update_mouse_lock(c, *mouse, in.manualSwitchDir, cpos, camRx, camRy, 42.0f, player, clones,
                                                    hasIsDead, friendlyFireEnabled, hasHumanPed, tNow, hasSight);
                } else {
                    target = update_aim_lock(
                        c.lastAimLock, c.aimStickHeld, c.actor, cpos,
                        in.aimRight, in.aimUp, camFx, camFy, camRx, camRy,
                        42.0f, player, clones, hasForward, hasIsDead, friendlyFireEnabled, hasHumanPed,
                        aimDx, aimDy, in.manualSwitchDir);
                }
                Vec3 aimPos{cpos.x + aimDx * 25.0f, cpos.y + aimDy * 25.0f, cpos.z + 0.45f};
                if (split.live && mouse) {
                    // Shoot at what is under the crosshair, not along a line beside it.
                    aimPos = crosshair_point(c.actor, split.autoAim ? Ref{} : c.lastAimLock, 0.6f);
                    if (!split.autoAim && valid(c.lastAimLock)) {
                        const Vec3 body = A::GET_ENTITY_COORDS(c.lastAimLock, true);
                        if (finite(body) && dispatched()) {
                            c.aimedAt.update(c.lastAimLock.lo, c.lastAimLock.hi, {body.x, body.y, body.z}, tNow);
                            const auto at = coop_aim::on_body({aimPos.x, aimPos.y, aimPos.z}, {body.x, body.y, body.z}, c.aimedAt.speed);
                            aimPos = {at.x, at.y, at.z};
                            // Right on his head, wherever he leans with it: what looks out from behind something is not
                            // above the middle of him.
                            const auto& eye = split.p2;
                            const auto index = hasBoneIndex && hasBonePos ? A::GET_ENTITY_BONE_INDEX_BY_NAME(c.lastAimLock, static_cast<std::int32_t>(joaat("skel_head"))) : -1;
                            const Vec3 head = index >= 0 ? A::GET_WORLD_POSITION_OF_ENTITY_BONE(c.lastAimLock, index) : Vec3{NAN, NAN, NAN};
                            if (finite(head) && dist_sq(head, body) < 4.0f) {
                                const auto pass = coop_aim::passes({eye.position.x, eye.position.y, eye.position.z}, {eye.forward.x, eye.forward.y, eye.forward.z}, {head.x, head.y, head.z + 0.04f});
                                if (pass.along > 0.5f && pass.by < 0.20f) aimPos = {head.x + c.aimedAt.speed.x * coop_aim::kFlightS, head.y + c.aimedAt.speed.y * coop_aim::kFlightS, head.z + 0.04f};
                            }
                        }
                    }
                }
                if (valid(target)) {
                    Vec3 tp = target_aim_point(target);
                    if (finite(tp)) {
                        aimPos = tp;
                        if (mouse && hasBoneIndex && hasBonePos) c.aimPoint = mouse_head_point(*mouse, target, tp);
                        if (c.aimPoint) aimPos = *c.aimPoint;
                    }
                }

                std::uint32_t w = clone_effective_weapon(c, hasGetCurWpn, hasHeldWpn);
                const bool armedNow = is_firearm_weapon(w);

                if (!armedNow) {
                    // Unarmed melee attack against closest foe in front
                    if (in.fire && valid(target) && hasCombatPed &&
                        (!c.meleeTaskIssued || tNow - c.lastMeleeTaskMs >= 2000)) {
                        A::TASK_COMBAT_PED(c.actor, target, 0, 0, 0, 0);
                        if (dispatched()) {
                            c.footAimTask.forget(c.actor);
                            c.meleeTaskIssued = true;
                            c.lastMeleeTaskMs = tNow;
                            aim_replaced_walk();
                        }
                    }
                    continue;
                }

                if (hasHeading) {
                    float aimHdg = wrap_rad(std::atan2(-(aimPos.x - cpos.x), aimPos.y - cpos.y));
                    if (split.live && keyboardClone && hasForward && !split.carried.riding(true)) {
                        const Vec3 faces = A::GET_ENTITY_FORWARD_VECTOR(c.actor);
                        const float now = std::atan2(-faces.x, faces.y), off = std::remainder(aimHdg - now, kTwoPi) * 57.29578f;
                        const float turn = c.hips.update(off, std::hypot(in.moveFwd, in.moveRight) > 0.28f, in.fire, dt);
                        if (turn != 0.0f) A::SET_ENTITY_HEADING(c.actor, wrap_rad(now + turn / 57.29578f));
                    } else {
                        A::SET_ENTITY_HEADING(c.actor, aimHdg);
                    }
                }

                const bool instantAim = !valid(target) || team_aim(target, player, clones, friendlyFireEnabled);
                // Strafe while aiming, or hold aim stance with arms up when standing still
                if (hasAimWalkTask) {
                    const Vec3 move{camFx * in.moveFwd + camRx * in.moveRight,
                                    camFy * in.moveFwd + camRy * in.moveRight, 0.0f};
                    const auto& ground = split.carried;
                    const bool carried = split.live && keyboardClone && ground.riding(true);
                    Vec3 from = cpos, at = aimPos;
                    if (carried) {
                        // Far along the same line: a point nearby would swing past him before the next order.
                        const float ox = aimPos.x - cpos.x, oy = aimPos.y - cpos.y, oz = aimPos.z - cpos.z - 0.45f;
                        const float far = 400.0f / std::max(std::sqrt(ox * ox + oy * oy + oz * oz), 0.5f);
                        from = {cpos.x + ground.vx * 0.15f, cpos.y + ground.vy * 0.15f, cpos.z};
                        at = {from.x + ox * far, from.y + oy * far, cpos.z + 0.45f + oz * far};
                    }
                    // A new order in the middle of a reload would break it off.
                    const bool loading = c.magazine.shown() && valid(c.footAimTask.actor) && c.footAimTask.walking == (std::hypot(move.x, move.y) > 0.28f);
                    const bool exact = split.live && keyboardClone && !carried;
                    if (exact) {
                        const bool rests = std::hypot(move.x, move.y) < 0.08f && !loading && !c.magazine.reloading() && !in.fire && tNow - c.lastShotMs > 500 &&
                            c.aimedMs && tNow - c.aimedMs > 700 && tNow - c.footAimTask.issuedAt > 450 && tNow - c.footAimTask.settle.movedMs > 400;
                        at = level_gun(c, w, from, at, rests, hasWpnEnt, hasBoneIndex && hasBonePos, tNow);
                    }
                    if (!loading) c.footAimTask.update(c.actor, from, at, move, target, w, instantAim, tNow, 3500,
                                                       keyboardClone && in.sprint ? 2.0f : 1.0f, carried, exact, in.fire);
                    if (valid(c.footAimTask.actor)) {
                        c.meleeTaskIssued = false;
                        aim_replaced_walk();
                    }
                }

                if (in.fire || (keyboardClone && tNow < c.clickUntilMs)) {
                    if (split.live && keyboardClone && split.carried.riding(true)) { // Where it will be when the gun goes off.
                        aimPos.x += split.carried.vx * dt;
                        aimPos.y += split.carried.vy * dt;
                    }
                    std::optional<Vec3> sure;
                    if (split.live && keyboardClone && !valid(target) && valid(c.lastAimLock) && tNow - c.lastShotMs > 80) {
                        const Vec3 barrel = clone_ray_origin(c.actor, hasWpnEnt), who = A::GET_ENTITY_COORDS(c.lastAimLock, true);
                        const Vec3 chest{cpos.x, cpos.y, cpos.z + 0.35f};
                        const char* why = nullptr;
                        if (finite(who) && std::hypot(who.x - cpos.x, who.y - cpos.y) < 1.9f) {
                            sure = chest, why = "right in front of him";
                        } else if (traversalNatives.probe && finite(barrel)) {
                            const float length = std::sqrt(dist_sq(barrel, aimPos));
                            const auto over = split.p2.along(split.camera.distance + 0.5f);
                            const coop_split::Point3 end{aimPos.x, aimPos.y, aimPos.z};
                            if (length > 1.0f && probe_free(c.actor, {barrel.x, barrel.y, barrel.z}, end, 1 | 2 | 16) * length < length - 0.45f &&
                                std::sqrt(dist_sq(Vec3{over.x, over.y, over.z}, aimPos)) > 0.5f && probe_free(c.actor, over, end, 1 | 2 | 16) > 0.97f)
                                sure = Vec3{over.x, over.y, over.z}, why = "over what is in front of the barrel";
                        }
                        static int lines = 0;
                        if (sure && ++lines <= 12) api->log((std::string("story_probe: P2 shoots somebody ") + why).c_str());
                    }
                    fire_clone_weapon(c, w, aimPos, tNow, hasWpnGroup, hasMaxClip, hasReload, hasWpnEnt,
                                      hasShootIgnore, hasShootBullet, ammoNatives, infiniteAmmo,
                                      valid(target) ? target : split.live ? c.lastAimLock : Ref{}, {}, false, realGunfire, split.live && keyboardClone && !valid(target), sure);
                }
                continue;
            }

            c.wasAiming = false;
            c.lastAimLock = {};
            c.manualTarget = {};
            // His head goes where the mouse looks, like P1's does with the stick.
            if (keyboardClone && split.live && hasIkTarget && hasForward && extra(Extra::HeadLooks) && !focus.on() && !c.swim.on && !c.tackle.running() && !valid(c.fight.foe) && finite(cpos)) {
                const Vec3 body = A::GET_ENTITY_FORWARD_VECTOR(c.actor);
                const auto& eyes = split.p2.forward;
                const float side = std::atan2(body.x * eyes.y - body.y * eyes.x, body.x * eyes.x + body.y * eyes.y) * 57.29578f;
                if (finite(body) && c.look.update(side) && walkSteps.ready("p2_looks", trial.active(), [&](const char* setting) { trial.begin(setting, tNow); })) {
                    const auto there = split.p2.along(split.camera.distance + 20.0f);
                    A::SET_IK_TARGET(c.actor, 1, Ref{}, 0, Vec3{there.x, there.y, there.z}, 0, 250, 250); // 1: the head.
                }
            }
            const bool hadAimTask = c.footAimTask.forget(c.actor);
            const bool hadMeleeTask = std::exchange(c.meleeTaskIssued, false);
            if (keyboardClone) {
                if (in.jumpPressed && finite(cpos) && tNow - c.lastJumpMs > 400) {
                    start_traversal(c, cpos, faceDx, faceDy, steering, in.sprint, traversalNatives, hasHeading, tNow);
                    if (c.traversal.move != coop_keyboard::Traversal::Move::None) {
                        if (hasMoveRate) A::SET_PED_MOVE_RATE_OVERRIDE(c.actor, 1.0f);
                        c.wasMoving = false;
                        c.smoothedPace = 0.0f;
                        c.lastTaskHdgRad = -10.0f;
                        continue;
                    }
                }
            } else if (in.jumpPressed && hasJump && (tNow - c.lastJumpMs > 700)) {
                c.lastJumpMs = tNow;
                if (hasMoveRate) A::SET_PED_MOVE_RATE_OVERRIDE(c.actor, 1.0f);
                c.wasMoving = false;
                c.smoothedPace = 0.0f;
                c.stopDecelUntilMs = 0;
                A::TASK_JUMP(c.actor, false);
                continue;
            }
            if (!keyboardClone && c.lastJumpMs && tNow - c.lastJumpMs < 350) continue;
            if (keyboardClone && hasMoveRate) {
                const bool sprinting = in.sprint && steering;
                const auto rate = c.sprintBoost.update(
                    sprinting, !hasIsSprinting || (sprinting && A::IS_PED_SPRINTING(c.actor)), tNow);
                const bool running = steering && !in.walk && !c.crouch.on && c.wasMoving && hasEntitySpeed;
                const float keep = c.steady.update(running ? A::GET_ENTITY_SPEED(c.actor) : 0.0f, running, dt);
                const float wantRate = std::min((c.sprintBoost.active ? 1.3f : 1.0f) * keep * (crew.rushes() ? 1.45f : coop_crew::move_rate(crew.role)), 1.6f);
                if (rate || std::fabs(wantRate - c.moveRate) > 0.01f) {
                    c.moveRate = wantRate;
                    A::SET_PED_MOVE_RATE_OVERRIDE(c.actor, wantRate);
                }
                if (c.sprintBoost.active && !sprintBoostLogged) {
                    sprintBoostLogged = true;
                    api->log("story_probe: engine kept jogging during a keyboard sprint, speeding up the jog");
                }
            }

            const float inputMag = std::min(1.0f, std::hypot(in.moveFwd, in.moveRight));
            // On the ground, on his own feet, and not on something that moves.
            const bool feetHelp = keyboardClone && !c.swim.on && split.live && extra(Extra::QuickFeet) && hasPushAlong && hasForward && split.carried.known &&
                !split.carried.riding(false) && std::fabs(split.carried.vz) < 1.6f && !(hasIsRagdoll && A::IS_PED_RAGDOLL(c.actor)) && !traversalNatives.active(c.actor);
            if (!feetHelp) c.feet.forget();
            // The game leaves him with both hands on his gun after a fight, for minutes. P1 lets it hang.
            if (keyboardClone && hasActionMode && tNow - easeMs >= 700 && !valid(c.fight.foe) && tNow - c.lastShotMs > 2500) {
                easeMs = tNow;
                if (A::IS_PED_USING_ACTION_MODE(c.actor) && dispatched()) {
                    log_first_use("P2 at ease");
                    A::SET_PED_USING_ACTION_MODE(c.actor, false, -1);
                }
            }
            const bool walkReplacesAim = mode == MoveMode::Anim && hasWalkTask && inputMag > 0.08f && finite(cpos);
            if ((hadAimTask || hadMeleeTask) && !walkReplacesAim && hasStand) {
                A::TASK_STAND_STILL(c.actor, -1);
                if (keyboardClone) g_orders.add(coop_gun_pose::Orders::Stand);
            }
            if (inputMag > 0.08f && finite(cpos)) {
                c.stopDecelUntilMs = 0;
                float dx = camFx * in.moveFwd + camRx * in.moveRight;
                float dy = camFy * in.moveFwd + camRy * in.moveRight;
                if (keyboardClone && split.live && split.freeLook.active) { // Keeps running the way he was.
                    const float way = split.freeLook.heading(split.camera.yaw), wx = -std::sin(way), wy = std::cos(way);
                    dx = wx * in.moveFwd + wy * in.moveRight;
                    dy = wy * in.moveFwd - wx * in.moveRight;
                }
                const float length = std::hypot(dx, dy);
                dx /= length;
                dy /= length;
                const float heading = wrap_rad(std::atan2(-dx, dy));
                const float targetPace = std::min(desired_walk_pace(inputMag, in.sprint, in.walk), keyboardClone && c.crouch.on ? 1.5f : 3.0f);
                const float paceAlpha = 1.0f - std::exp(-(targetPace > c.smoothedPace ? 12.0f : 16.0f) * dt);
                c.smoothedPace = c.wasMoving
                    ? (c.smoothedPace + (targetPace - c.smoothedPace) * paceAlpha)
                    : targetPace;

                if (keyboardClone && mode == MoveMode::Anim && hasWalkTask) {
                    using Mode = coop_keyboard::WalkTrial::Mode;
                    const coop_keyboard::Point at{cpos.x, cpos.y}, direction{dx, dy};
                    c.push.update(at, direction, tNow);
                    if (extra(Extra::Doors) && hasApplyForce && traversalNatives.probe && in.sprint && tNow - c.doorProbeMs >= 90 && tNow - c.doorMs >= 700) {
                        c.doorProbeMs = tNow;
                        const Ref ahead = probe_thing(c.actor, {cpos.x, cpos.y, cpos.z + 0.1f}, dx, dy, 1.25f);
                        if (is_door(ahead)) {
                            if (!doorTried) {
                                doorTried = true;
                                trial.begin(coop_tactics::switches[coop_tactics::at(Extra::Doors)].setting, tNow);
                            }
                            log_first_use("busting a door open");
                            c.doorMs = tNow;
                            pushedDoor = {ahead, hasHeadingGet ? A::GET_ENTITY_HEADING(ahead) : 0.0f, tNow};
                            A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(ahead, 1, Vec3{dx * 9.0f, dy * 9.0f, 0.0f}, false, false, true, false);
                            split.camera.kick(1.6f, (std::rand() & 1) ? 0.9f : -0.9f);
                        }
                    }
                    if (hasPushAlong && traversalNatives.probe && c.push.stuck(tNow) >= coop_keyboard::Squeeze::kStuckMs && tNow >= c.squeeze.nextMs) {
                        const auto open = [&](float height) { return !probe_obstacle(c.actor, {cpos.x, cpos.y, cpos.z + height}, dx, dy, 1.5f); };
                        const bool low = open(-0.45f), middle = open(0.1f), high = open(0.6f);
                        const bool pushes = c.squeeze.start(c.push.stuck(tNow), low && middle && high, tNow);
                        if (pushes) log_first_use("squeezing past something");
                        if (!pushes) c.squeeze.nextMs = tNow + 500;
                        if (!low && high) show_notice(c, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Jump]) + ": climb over", tNow);
                        if (stuckLines++ < 30) {
                            char line[160];
                            std::snprintf(line, sizeof(line), "story_probe: P2 is stuck at %.1f %.1f %.1f, ahead: low %s, middle %s, high %s%s", cpos.x, cpos.y, cpos.z,
                                          low ? "free" : "blocked", middle ? "free" : "blocked", high ? "free" : "blocked", pushes ? ", pushing through" : "");
                            api->log(line);
                        }
                    }
                    if (c.squeeze.pushing(tNow)) A::SET_ENTITY_VELOCITY(c.actor, Vec3{dx * 3.6f, dy * 3.6f, 1.1f});
                    const auto before = walkTrial.mode;
                    bool reissue = walkTrial.update(at, direction, tNow);
                    if (walkTrial.mode != before || (walkTrial.proven && !std::exchange(walkLogged, true))) {
                        char line[96];
                        std::snprintf(line, sizeof(line), "story_probe: keyboard walk mode %d %s", static_cast<int>(walkTrial.mode),
                                      walkTrial.mode == before ? "works" : walkTrial.mode == Mode::Path ? "is next, the last one did not move" : "gets another try");
                        api->log(line);
                    }
                    if (walkTrial.mode == Mode::Path) {
                        warp.reset();
                    } else if (warp.update(at, tNow)) {
                        // Undo the jump and go back to the walking that is known to work.
                        teleport_ped_safe(c.actor, {warp.last.x, warp.last.y, cpos.z});
                        if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, false, false);
                        walkTrial = {};
                        warp.reset();
                        detour.reset();
                        c.lastTaskHdgRad = -10.0f;
                        api->log("story_probe: direct walking teleported the character; by the path task until the next start");
                        continue;
                    }
                    Ref anchor{};
                    if (walkTrial.current() == Mode::Relative && !walkSteps.off("walk_anchor")) {
                        anchor = walkAnchor.pick(cpos, tNow);
                        if (valid(anchor) && !walkSteps.ready("walk_anchor", trial.active(), [&](const char* setting) { trial.begin(setting, tNow); })) anchor = {};
                    }
                    // A goal relative to P1 would drive off with P1's car.
                    const auto walkMode = playerInVeh && !valid(anchor) && walkTrial.current() == Mode::Relative ? Mode::Path : walkTrial.current();
                    if (walkMode != std::exchange(c.walkedBy, walkMode) || same(anchor, Ref{}) != std::exchange(c.walkedPlain, same(anchor, Ref{}))) reissue = true;
                    if (walkMode == Mode::Path && detour.update(at, direction, tNow)) {
                        // Something is in the way. Stand and face it, ready to climb, instead of wandering off.
                        if (c.lastTaskHdgRad >= 0.0f && hasStand) A::TASK_STAND_STILL(c.actor, -1);
                        c.lastTaskHdgRad = -10.0f;
                        if (hasDesHeading) A::SET_PED_DESIRED_HEADING(c.actor, heading);
                        c.push.blockedSinceMs = std::min(c.push.blockedSinceMs ? c.push.blockedSinceMs : tNow, tNow - 300);
                        c.wasMoving = true;
                        continue;
                    }
                    const bool atRun = c.wasMoving && c.lastTaskHdgRad >= 0.0f && targetPace >= 1.8f && std::fabs(targetPace - c.lastWalkPace) < 0.25f;
                    reissue |= atRun ? coop_actions::refresh_run(angle_diff_rad(heading, c.lastTaskHdgRad), tNow - c.lastWalkTaskMs)
                                     : refresh_walk_task(c, heading, targetPace, tNow);
                    // On 22 December the game stopped in the middle of this request, half a second after the split came
                    // back. A character whose body is not loaded is the one thing that can be checked beforehand.
                    if (reissue && hasDrawableCheck && !A::DOES_ENTITY_HAVE_DRAWABLE(c.actor)) {
                        if (!bodyWaitMs) {
                            bodyWaitMs = tNow;
                            api->log("story_probe: P2's body is not loaded, the walk waits");
                        }
                        reissue = tNow - bodyWaitMs > 1500;
                    } else {
                        bodyWaitMs = 0;
                    }
                    if (reissue && split.live && std::exchange(walkedAfterMs, split.liveSinceMs) != split.liveSinceMs && studyLines++ < 30) {
                        char line[160];
                        std::snprintf(line, sizeof(line), "story_probe: P2's first steps %llu ms after the split began: body %d, ready %d, %.0f m from P1, pace %.1f, crouched %d",
                                      static_cast<unsigned long long>(tNow - split.liveSinceMs), hasDrawableCheck ? A::DOES_ENTITY_HAVE_DRAWABLE(c.actor) : -1,
                                      hasReadyCheck ? A::IS_PED_READY_TO_RENDER(c.actor) : -1, finite(ppos) ? std::sqrt(dist_sq(cpos, ppos)) : -1.0f, targetPace, c.crouch.on);
                        api->log(line);
                    }
                    if (reissue) {
                        const float reach = walkMode == Mode::Path ? keyboard_walk_reach(targetPace, c.push.blocked(tNow)) : 14.0f;
                        issue_keyboard_walk(c, walkMode, valid(anchor) ? anchor : player, {cpos.x + dx * reach, cpos.y + dy * reach, cpos.z}, targetPace);
                        c.lastWalkTaskMs = tNow;
                        c.lastTaskHdgRad = heading;
                        c.lastWalkPace = targetPace;
                    }
                    if (hasDesHeading) A::SET_PED_DESIRED_HEADING(c.actor, heading);
                    if (hasDesBlend) A::SET_PED_DESIRED_MOVE_BLEND_RATIO(c.actor, c.smoothedPace);
                    if (feetHelp) {
                        if (!c.wasMoving) c.feet.starts(tNow);
                        const Vec3 forward = A::GET_ENTITY_FORWARD_VECTOR(c.actor);
                        // Only once he looks that way, or he would slide sideways.
                        const float most = c.crouch.on || targetPace < 1.5f ? 1.4f : 2.6f;
                        const float speed = finite(forward) && forward.x * dx + forward.y * dy > 0.5f ? c.feet.start(split.carried.speed(), most, tNow) : 0.0f;
                        if (speed > 0.0f) log_first_use("a quicker start"), A::SET_ENTITY_VELOCITY(c.actor, Vec3{dx * speed, dy * speed, split.carried.vz});
                    }
                } else if (mode == MoveMode::Anim && hasWalkTask) {
                    if (refresh_walk_task(c, heading, targetPace, tNow)) {
                        // Keep the navmesh target close (4.5 m) so it stays on the local navmesh
                        // near walls/curbs/vehicles instead of projecting inside obstacles.
                        const Vec3 dest{cpos.x + dx * 4.5f, cpos.y + dy * 4.5f, cpos.z};
                        const bool reverse = c.wasMoving && c.lastTaskHdgRad >= 0.0f &&
                            angle_diff_rad(heading, c.lastTaskHdgRad) > 1.2f;
                        if (reverse && hasStraightWalkTask) {
                            A::TASK_GO_STRAIGHT_TO_COORD(c.actor, dest.x, dest.y, dest.z, targetPace,
                                                        0, -1, 0, heading, 0.5f, 0);
                        } else {
                            A::TASK_GO_TO_COORD_ANY_MEANS(c.actor, dest, targetPace, Ref{}, false, 0, 0.0f);
                        }
                        c.lastWalkTaskMs = tNow;
                        c.lastTaskHdgRad = heading;
                        c.lastWalkPace = targetPace;
                    }
                    if (hasDesHeading) A::SET_PED_DESIRED_HEADING(c.actor, heading);
                    if (hasDesBlend) A::SET_PED_DESIRED_MOVE_BLEND_RATIO(c.actor, c.smoothedPace);
                } else {
                    const float speed = (in.sprint ? 6.5f : 2.4f) * inputMag;
                    const Vec3 next{cpos.x + dx * speed * dt, cpos.y + dy * speed * dt, cpos.z};
                    teleport_ped_safe(c.actor, next);
                    if (hasHeading) A::SET_ENTITY_HEADING(c.actor, heading);
                }
                c.wasMoving = true;
            } else if (c.wasMoving) {
                c.wasMoving = false;
                if (feetHelp) c.feet.stops(split.carried.vx, split.carried.vy, tNow);
                c.push.reset();
                if (keyboardClone) {
                    detour.reset();
                    warp.reset();
                    walkTrial.stop();
                }
                c.lastTaskHdgRad = -10.0f;
                c.smoothedPace = 0.0f;
                c.stopDecelUntilMs = 0;
                if (mode == MoveMode::Anim) {
                    if (hasDesBlend) A::SET_PED_DESIRED_MOVE_BLEND_RATIO(c.actor, 0.0f);
                    if (hasStand) A::TASK_STAND_STILL(c.actor, -1);
                    else if (hasClearTask) A::CLEAR_PED_TASKS(c.actor, false, false);
                }
            } else if (feetHelp) {
                if (const float speed = c.feet.stop(split.carried.speed(), tNow); speed >= 0.0f) {
                    log_first_use("a quicker stop");
                    A::SET_ENTITY_VELOCITY(c.actor, Vec3{c.feet.dx * speed, c.feet.dy * speed, split.carried.vz});
                }
            }
        }

        g_frameView.reset();

        // Keep overhead player badges visible while the co-op menu is open.
        trace("overlay");
        if (menuAvailable) {
            reticles.clear();
            indicators.refresh(player, playerInVeh, clones, cloneInVehList,
                               healthAvailable && healthBars != coop_health::Mode::Off, dt);
            int players = 0;
            for (std::size_t i = 0; i < indicators.slots.size(); ++i)
                if (valid(indicators.slots[i].actor)) players |= 1 << i;
            if (loggedMode != healthBars || loggedPlayers != players) {
                char msg[112];
                std::snprintf(msg, sizeof(msg), "story_probe: Health Bars=%s active slots=%c%c%c%c health natives=%s",
                              coop_health::labels[static_cast<unsigned>(healthBars)],
                              players & 1 ? '1' : '-', players & 2 ? '2' : '-',
                              players & 4 ? '3' : '-', players & 8 ? '4' : '-', healthAvailable ? "yes" : "no");
                api->log(msg);
                loggedMode = healthBars;
                loggedPlayers = players;
            }
            if (ammoDisplay && players)
                indicators.sample_ammo(equippedP1, protDeadNow, infiniteAmmo, ammoNatives,
                                       hasGetCurWpn, hasHeldWpn, hasGunCheck, tNow, &clones);
            if (players && !split.live && (ammoDisplay || coop_health::hud(healthBars)))
                append_health_hud(reticles, indicators, coop_health::hud(healthBars));
            constexpr std::int32_t kSkelHeadHash = static_cast<std::int32_t>(0x34C53E77u); // skel_head in build 1794606036
            const auto append_head_badge = [&](Ref ped, bool inVehNow, shvi::ui::Color accent, const char* label,
                                               const coop_health::Gauge& gauge) {
                if (!hasScreenCoord || !valid(ped)) return;
                const Vec3 basePos = A::GET_ENTITY_COORDS(ped, true);
                if (!finite(basePos)) return;
                Vec3 anchor{basePos.x, basePos.y, basePos.z + (inVehNow ? 0.95f : 1.05f)};
                if (hasBoneIndex && hasBonePos) {
                    const std::int32_t headIdx = A::GET_ENTITY_BONE_INDEX_BY_NAME(ped, kSkelHeadHash);
                    if (headIdx >= 0) {
                        const Vec3 headPos = A::GET_WORLD_POSITION_OF_ENTITY_BONE(ped, headIdx);
                        if (finite(headPos) && dist_sq(headPos, basePos) < 4.0f) {
                            anchor = Vec3{headPos.x, headPos.y, headPos.z + (inVehNow ? 0.40f : 0.32f)};
                        }
                    }
                }
                float sx = 0.0f, sy = 0.0f;
                if (!screen_coord(anchor, shvi_p2u(&sx), shvi_p2u(&sy))) return;
                if (sx < 0.02f || sx > 0.98f || sy < 0.03f || sy > 0.96f) return;

                append_badge(reticles, sx, sy, accent, label, gauge, healthBars);
            };

            if (split.running) {
                // Draw in each player's own frame, then move it into that player's pane.
                const auto in_pane = [&](int eye, const auto& draw) {
                    const auto pane = coop_split::pane(split.layout, eye);
                    const auto first = reticles.size();
                    g_frameView = eye ? split.p2 : split.p1;
                    draw(pane);
                    g_frameView.reset();
                    std::size_t kept = first;
                    for (std::size_t i = first; i < reticles.size(); ++i) {
                        auto& item = reticles[i];
                        if (item.kind == shvi::ui::DrawCmd::Text) item.scale *= pane.scale();
                        if (!coop_split::into_pane(pane, item.x, item.y, item.w, item.h)) continue;
                        if (kept != i) reticles[kept] = std::move(item);
                        ++kept;
                    }
                    reticles.resize(kept);
                };
                const auto find_friend = [&](const coop_split::Pane& pane, const coop_split::View& view, Ref actor, Vec3 position,
                                             Vec3 from, shvi::ui::Color color, const char* tag, bool riding) {
                    if (!valid(actor) || !finite(position)) return;
                    const float ox = position.x - from.x, oy = position.y - from.y, distance = std::hypot(ox, oy);
                    const auto& s = pane.source;
                    float sx = 0.0f, sy = 0.0f;
                    const bool visible = screen_coord(position, shvi_p2u(&sx), shvi_p2u(&sy)) &&
                        sx > s.x && sx < s.x + s.w && sy > s.y && sy < s.y + s.h;
                    if (visible && teammateXray && !riding) {
                        auto ink = color;
                        const Vec3 eye{view.position.x, view.position.y, view.position.z};
                        if (hasSightTo && A::HAS_ENTITY_CLEAR_LOS_TO_COORD(actor, eye, true, true)) ink.a = 70;
                        append_outline(reticles, actor, position, ink, hasBoneIndex && hasBonePos);
                    }
                    if (visible ? teammateTags == coop_locate::Tags::Always && distance >= 12.0f
                                : teammateTags != coop_locate::Tags::Off && distance >= 3.0f) {
                        coop_locate::Spot spot{sx, std::min(sy + 0.05f, s.y + s.h * 0.94f)};
                        if (!visible) {
                            const float length = std::max(std::hypot(view.forward.x, view.forward.y), 0.001f);
                            const float fx = view.forward.x / length, fy = view.forward.y / length;
                            const auto edge = coop_locate::edge_spot(ox * fy - oy * fx, ox * fx + oy * fy);
                            spot = {s.x + (0.5f + (edge.x - 0.5f) * 0.88f) * s.w, s.y + edge.y * s.h};
                        }
                        append_teammate_tag(reticles, spot, distance, color, tag, split.cleanHud);
                    }
                };
                const auto& c = clones[0];
                const auto color = kPlayerColors[c.slotId + 1];
                // Close together the name tags only clutter the picture.
                const bool nearby = split.cleanHud && finite(ppos) && finite(clonePositions[0]) && dist_sq(ppos, clonePositions[0]) < 7.0f * 7.0f;
                // The game's weapon wheel is taller than P1's half. Holding LB/L1 shows P1's whole frame, smaller.
                const bool wheel = split.live && p1Buttons.left && protActiveDev != InputDevice::Keyboard && protActiveDev != InputDevice::None;
                if (!wheel) split.wheelSinceMs = 0;
                else if (!split.wheelSinceMs) split.wheelSinceMs = tNow;
                const bool shopping = gameScreen == coop_screens::Screen::Shop; // Its list is at the edge of the picture as well.
                const bool wheelShown = wheel && tNow - split.wheelSinceMs >= 180;
                if (g_reqP1Prompts.exchange(false) && split.live) split.promptsByKey = !split.promptsByKey;
                bool prompted = false;
                if (split.live && split.promptsTried && split.prompts == coop_prompts::Mode::Automatic && split.layout != coop_split::Layout::Whole) {
                    // Talking to people, sitting down, lifting weights: the game shows its buttons at the edges P1 cannot see.
                    const bool wasShown = split.promptWatch.reason() != coop_prompts::Reason::None;
                    if (tNow - split.inputsMs >= 200) {
                        split.inputsMs = tNow;
                        split.inputs = coop_prompts::inputs::scan(coop_split::GameImage(), [](std::uint64_t at, void* to, std::size_t bytes) {
                            unsigned long long copied = 0;
                            return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, bytes, &copied) && copied == bytes;
                        }, split.inputGroups);
                    }
                    coop_prompts::Moment now;
                    now.onFoot = !playerInVeh;
                    // On a moving train or boat he may well be standing still.
                    now.speed = split.p1Carried.riding(false) ? 0.0f : split.p1Carried.speed();
                    now.aiming = hasFreeAimCheck && A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX());
                    now.fighting = (hasMeleeCheck && A::IS_PED_IN_MELEE_COMBAT(player)) || (hasShootingCheck && A::IS_PED_SHOOTING(player));
                    now.focusHeld = hasPadValue && hasArmedCheck && !A::IS_PED_ARMED(player, 7) &&
                        (A::GET_CONTROL_NORMAL(0, 0xF84FA74Fu /* INPUT_AIM */) > 0.3f || A::GET_CONTROL_NORMAL(0, coop_prompts::joaat("INPUT_INTERACT_LOCKON")) > 0.3f);
                    if (hasTalkTarget) {
                        std::array<Ref, 2> picked{};
                        const bool found = A::GET_PLAYER_INTERACTION_TARGET_ENTITY(A::GET_PLAYER_INDEX(), shvi_p2u(picked.data()), true, true) && dispatched();
                        if (found && valid(picked[0]) && !same(picked[0], c.actor) && A::DOES_ENTITY_EXIST(picked[0])) {
                            const Vec3 at = A::GET_ENTITY_COORDS(picked[0], true);
                            now.person = finite(at) && finite(ppos) && dist_sq(at, ppos) < 3.5f * 3.5f;
                        }
                    }
                    now.activity = hasScenarioCheck && A::IS_PED_USING_ANY_SCENARIO(player, false);
                    now.item = hasItemCheck && A::IS_PED_RUNNING_TASK_ITEM_INTERACTION(player, false);
                    now.controls = split.inputs.any();
                    prompted = split.promptWatch.update(coop_prompts::why(now), now.aiming || now.fighting || playerInVeh, tNow);
                    const auto reason = split.promptWatch.reason();
                    const auto describe = [&](const std::string& what) {
                        if (split.promptLines >= 60) return;
                        ++split.promptLines;
                        char line[240];
                        std::snprintf(line, sizeof(line), "story_probe: %s (L2 %d, person %d, item %d, activity %d, stick %d by 0x%08x, triggers %d)", what.c_str(),
                                      now.focusHeld, now.person, now.item, now.activity, split.inputs.stick, static_cast<unsigned>(split.inputs.control), split.inputs.triggers);
                        api->log(line);
                    };
                    if (prompted && (!wasShown || reason != split.promptSaid))
                        describe(std::string("P1's whole picture came up: ") + coop_prompts::reasons[static_cast<std::size_t>(reason)]);
                    split.promptSaid = reason;
                    // Asked for by hand on foot: a place where it should have come up by itself.
                    const bool byHand = !prompted && !playerInVeh && split.promptsByKey;
                    if (byHand && !split.handSaid) describe("P1's whole picture was asked for by hand");
                    split.handSaid = byHand;
                }
                const bool wholeP1 = split.live && split.layout != coop_split::Layout::Whole &&
                    (wheelShown || shopping || prompted || split.promptsByKey || split.prompts == coop_prompts::Mode::Always);
                if (split.live) {
                    // Each half has its own player's health, ammo and the wanted level.
                    if (hasWantedLevel) log_first_use("the wanted level");
                    const std::int32_t wanted = hasWantedLevel ? A::GET_PLAYER_WANTED_LEVEL(player) : 0;
                    for (int eye = 0; eye < 2; ++eye) {
                        const auto place = coop_split::pane(split.layout, eye).screen;
                        const auto first = reticles.size();
                        const auto slotIndex = eye ? c.slotId + 1 : std::size_t{0};
                        const auto& mine = indicators.slots[slotIndex];
                        auto& quiet = split.hud[eye];
                        const bool aiming = eye ? c.wasAiming : hasFreeAimCheck && A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX());
                        quiet.update(mine, aiming, dt, tNow);
                        if (split.cleanHud) {
                            quiet.draw(reticles, mine, kPlayerColors[slotIndex], place.x + place.w - 0.018f, place.y + place.h - 0.030f,
                                       coop_health::hud(healthBars), ammoDisplay);
                            for (int star = 0; star < 5 && wanted > 0; ++star) {
                                const float x = place.x + place.w - 0.018f - 0.0105f * static_cast<float>(5 - star) + 0.0030f;
                                const bool on = star >= 5 - wanted;
                                reticles.push_back({shvi::ui::DrawCmd::Rect, x, place.y + 0.026f, 0.0075f, 0.0050f,
                                                    on ? shvi::ui::Color{255, 214, 96, 245} : shvi::ui::Color{0, 0, 0, 90}, {}});
                            }
                        } else {
                            if (ammoDisplay || coop_health::hud(healthBars))
                                append_health_hud(reticles, indicators, coop_health::hud(healthBars), place.y + 0.022f, static_cast<int>(slotIndex));
                            for (auto i = first; i < reticles.size(); ++i) reticles[i].x -= 1.0f - (place.x + place.w) - 0.014f;
                            if (wanted > 0 && wanted <= 6)
                                reticles.push_back({shvi::ui::DrawCmd::Text, place.x + place.w - 0.016f, place.y + 0.072f, 0, 0, {255, 210, 90, 255},
                                                    "WANTED " + std::string(static_cast<std::size_t>(wanted), '*'), 0.30f, shvi::ui::font::Bold, shvi::ui::Align::Right});
                        }
                        // How the other one is doing, when it is not well.
                        const auto& friendSlot = indicators.slots[eye ? 0 : c.slotId + 1];
                        if (extra(Extra::Toasts) && friendSlot.gauge.maximum && friendSlot.gauge.fraction > 0.0f && friendSlot.gauge.fraction < 0.45f) {
                            const float x = place.x + 0.014f, y = place.y + 0.030f;
                            const auto accent = kPlayerColors[eye ? 0 : c.slotId + 1];
                            const coop_style::Painter paint{reticles};
                            paint.round(x, y - 0.016f, 0.066f, 0.040f, 0.007f, coop_style::glassTop, coop_style::glass, 3);
                            paint.words(std::string(eye ? "P1" : "P2") + " is hurt", x + 0.006f, y - 0.002f, 0.25f, accent, shvi::ui::font::Bold);
                            paint.rect(x + 0.006f, y + 0.013f, 0.054f, 0.0045f, {255, 255, 255, 34});
                            paint.sunset(x + 0.006f, y + 0.013f, 0.054f * friendSlot.gauge.fraction, 0.0045f, coop_style::bad, coop_style::orange, 6);
                        }
                        const auto announce = [&](const std::string& words, float height, float size, shvi::ui::Color ink) {
                            coop_style::Painter{reticles}.shadowed(words, place.x + place.w * 0.5f, place.y + place.h * height, size, ink);
                        };
                        const auto box = [&](const std::string& words, float height, float scale, shvi::ui::Color accent, std::uint64_t untilMs) {
                            const float left = untilMs > tNow ? static_cast<float>(untilMs - tNow) / 300.0f : 0.0f;
                            coop_style::Painter{reticles, std::min(1.0f, left)}.pill(words, place.x + place.w * 0.5f, place.y + place.h * height, scale, accent);
                        };
                        if (countdown.running(tNow)) {
                            const float left = 1.0f - countdown.phase(tNow);
                            announce(countdown.words(tNow), 0.26f, 0.80f + 0.35f * left, {255, 255, 255, static_cast<unsigned char>(90.0f + 160.0f * left)});
                        }
                        if (syncShot.armed()) box(eye ? "Fires when P1 fires" : "P2 fires with you", 0.67f, 0.29f, coop_style::blue, tNow + 1000);
                        if (extra(Extra::Toasts) && tNow < toast.untilMs)
                            box(toast.words, 0.19f, 0.34f, toast.bad ? coop_style::bad : coop_style::good, toast.untilMs);
                        downed.draw(reticles, place, static_cast<std::size_t>(eye));
                        if (crew.card && tNow < crew.cardUntilMs) append_job_card(reticles, *crew.card, crew.jobsWon, place, static_cast<float>(crew.cardUntilMs - tNow) / 400.0f);
                        if (eye) {
                            // What P2 has on his hands, at the bottom left of his half.
                            float y = place.y + place.h - 0.034f;
                            const auto chip = [&](const std::string& words, shvi::ui::Color accent) {
                                const coop_style::Painter paint{reticles};
                                const float wide = coop_style::width_of(words, 0.25f, shvi::ui::font::Bold) + 0.015f, x = place.x + 0.016f;
                                paint.round(x, y - 0.013f, wide, 0.026f, 0.006f, coop_style::glassTop, coop_style::glass, 3);
                                paint.rect(x + 0.0030f, y - 0.0065f, 0.0014f, 0.013f, accent);
                                paint.words(words, x + 0.0085f, y, 0.25f, coop_style::white, shvi::ui::font::Bold);
                                y -= 0.031f;
                            };
                            if (const auto things = crew.bag.carried()) chip("Bag  " + std::to_string(things) + " / " + std::to_string(coop_crew::Bag::kMost), coop_style::orange);
                            if (const auto held = holdups.count()) chip(holdups.nervous ? "Watch them!" : std::to_string(held) + " held up", holdups.nervous ? coop_style::bad : coop_style::good);
                        }
                        contracts.draw(reticles, place, tNow);
                        tracks.draw(reticles, place, static_cast<std::size_t>(eye), eye ? clonePositions[0] : ppos, (eye ? split.p2 : split.p1).forward.x, (eye ? split.p2 : split.p1).forward.y, coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Mark]),
                                    coop_keyboard::key_name(cloneKeys.bindings[coop_keyboard::Action::Team]));
                        house.draw(reticles, place, tNow, crew.card && tNow < crew.cardUntilMs);
                        if (tNow < split.slowUntilMs)
                            reticles.push_back({shvi::ui::DrawCmd::Text, place.x + place.w * 0.5f, place.y + place.h * 0.12f, 0, 0, {255, 192, 104, 255},
                                                "Low frame rate, and each player gets half of it. Try less traffic and fewer people in F10", 0.32f, 0, shvi::ui::Align::Center});
                    }
                    if (!wholeP1) in_pane(0, [&](const coop_split::Pane& pane) {
                        const auto& slot = indicators.slots[c.slotId + 1];
                        if (!nearby) append_head_badge(slot.actor, slot.inVehicle, color, coop_menu::kPlayerTags[c.slotId + 1], slot.gauge);
                        append_caller(reticles, crimes.caller(), tNow);
                        append_marks(reticles, marks, pane.source.y + pane.source.h * 0.045f);
                        append_ping(reticles, ping, ppos, tNow);
                        house.draw_world(reticles, ppos, false);
                        contracts.draw_world(reticles, ppos, false);
                        tracks.draw_world(reticles, 0, ppos, false);
                        if (hasScreenCoord) find_friend(pane, split.p1, c.actor, clonePositions[0], ppos, color, coop_menu::slot_tag(c.slotId), cloneInVehList[0]);
                    });
                    in_pane(1, [&](const coop_split::Pane& pane) {
                        const auto& slot = indicators.slots[0];
                        const Vec3 here = clonePositions[0];
                        const bool compass = extra(Extra::Compass) && finite(here);
                        if (compass) {
                            std::vector<CompassMark> items;
                            const auto add = [&](Vec3 there, shvi::ui::Color ink, std::string label) {
                                if (finite(there)) items.push_back({coop_tactics::heading_to(there.x - here.x, there.y - here.y), ink, std::move(label)});
                            };
                            for (const auto& mark : marks.marks())
                                add(A::GET_ENTITY_COORDS(Ref{mark.lo, mark.hi}, true), mark.alert ? shvi::ui::Color{255, 74, 62, 250} : shvi::ui::Color{255, 214, 70, 245}, {});
                            if (!contracts.leads()) house.compass(add);
                            contracts.compass(add);
                            tracks.compass(add);
                            if (ping.shown(tNow)) add({ping.x, ping.y, ping.z}, {96, 220, 255, 245}, {});
                            if (!nearby) add(ppos, kPlayerColors[0], "P1");
                            append_compass(reticles, pane.source, std::atan2(-split.p2.forward.x, split.p2.forward.y), items);
                        }
                        append_ping(reticles, ping, here, tNow, c.wasAiming);
                        house.draw_world(reticles, here, c.wasAiming);
                        contracts.draw_world(reticles, here, c.wasAiming);
                        tracks.draw_world(reticles, 1, here, c.wasAiming);
                        append_caller(reticles, crimes.caller(), tNow);
                        append_marks(reticles, marks, pane.source.y + pane.source.h * (compass ? 0.085f : 0.045f));
                        if (!nearby) append_head_badge(slot.actor, slot.inVehicle, kPlayerColors[0], coop_menu::kPlayerTags[0], slot.gauge);
                        find_friend(pane, split.p2, player, ppos, clonePositions[0], kPlayerColors[0], coop_menu::kPlayerTags[0], playerInVeh);
                        if (cursor)
                            append_mouse_crosshair(reticles, c, *cursor,
                                                   ammoDisplay && !split.cleanHud && c.wasAiming ? indicators.slots[c.slotId + 1].ammo : std::string(), tNow, extra(Extra::GunFeel) ? gunFeel.fight.bloom() : 0.0f);
                        if (split.autoAim && c.wasAiming && valid(c.lastAimLock) && A::DOES_ENTITY_EXIST(c.lastAimLock)) {
                            const Vec3 tp = c.aimPoint ? *c.aimPoint : target_aim_point(c.lastAimLock);
                            float sx = 0.0f, sy = 0.0f;
                            if (finite(tp) && screen_coord(tp, shvi_p2u(&sx), shvi_p2u(&sy)))
                                coop_menu::Menu::AppendReticle(reticles, sx, sy, color, coop_menu::slot_tag(c.slotId));
                        }
                        const auto& s = pane.source;
                        if (extra(Extra::TargetInfo) && c.wasAiming && valid(c.lastAimLock) && A::DOES_ENTITY_EXIST(c.lastAimLock)) {
                            const auto body = hunger_of(c.lastAimLock, hasMaxHealth);
                            const Vec3 there = A::GET_ENTITY_COORDS(c.lastAimLock, true);
                            if (body.health > 0 && finite(there) && finite(here)) {
                                const float part = std::clamp(static_cast<float>(body.health) / static_cast<float>(body.most), 0.0f, 1.0f), wide = 0.034f;
                                const float left = s.x + s.w * 0.5f - wide * 0.5f, top = s.y + s.h * 0.5f + 0.040f;
                                reticles.push_back({shvi::ui::DrawCmd::Rect, left, top, wide, 0.0040f, {0, 0, 0, 130}, {}});
                                reticles.push_back({shvi::ui::DrawCmd::Rect, left, top, wide * part, 0.0040f, {255, 88, 76, 235}, {}});
                                char words[24];
                                std::snprintf(words, sizeof(words), "%.0f m", std::sqrt(dist_sq(there, here)));
                                reticles.push_back({shvi::ui::DrawCmd::Text, s.x + s.w * 0.5f, top + 0.006f, 0, 0, {245, 246, 250, 210}, words, 0.23f, 0, shvi::ui::Align::Center});
                            }
                        }
                        if (extra(Extra::Hints) && !cloneInVehList[0]) {
                            using Key = coop_keyboard::Action;
                            const auto key = [&](Key a) { return coop_keyboard::key_name(cloneKeys.bindings[a]); };
                            if (focus.on() && split.camera.close > 0.0f) {
                                const bool angry = focus.angry();
                                coop_style::Painter{reticles}.pill(key(Key::Talk) + (angry ? ": calm down" : ": greet") + "     " + key(Key::Insult) + (angry ? ": provoke" : ": insult") + "     " + key(Key::Jump) + ": block",
                                                                   s.x + s.w * 0.5f, s.y + s.h * 0.72f, 0.28f, angry ? coop_style::orange : coop_style::blue);
                            } else if (g_magazines && c.magazine.low() && !c.magazine.reloading() && c.lastEquippedWeapon == c.magazine.weapon() && !c.fists)
                                coop_style::Painter{reticles}.pill(key(Key::Reload) + ": reload", s.x + s.w * 0.5f, s.y + s.h * 0.62f, 0.28f, coop_style::orange);
                            else if (c.wasAiming && !syncShot.armed() && valid(c.lastAimLock) && !marks.marks().empty() && !marks.alerted())
                                coop_style::Painter{reticles}.pill(key(Key::Team) + ": fire together with P1", s.x + s.w * 0.5f, s.y + s.h * 0.67f, 0.28f, coop_style::blue);
                        }
                        if (tNow < c.noticeUntilMs) coop_style::Painter{reticles}.pill(c.notice, s.x + s.w * 0.5f, s.y + s.h * 0.81f, 0.31f, color);
                        if (c.underCloseAttack && !c.fistFight) coop_style::Painter{reticles}.pill("Space: break free!", s.x + s.w * 0.5f, s.y + s.h * 0.72f, 0.33f, coop_style::orange);
                    });
                    if (keyboardPlays && keyboardInput.helpHeld) {
                        append_key_help(reticles, cloneKeys.bindings, color, coop_split::pane(split.layout, 1).screen);
                    }
                }
                // The picture is drawn after everything has moved one more step.
                auto drawn = split.p2;
                if (split.rideKnown) {
                    const float ahead = dt * split.steps.ahead();
                    drawn.position.x += split.rideGoes.x * ahead, drawn.position.y += split.rideGoes.y * ahead, drawn.position.z += split.rideGoes.z * ahead;
                } else {
                    const float ahead = dt * split.carried.share();
                    drawn.position.x += split.carried.vx * ahead;
                    drawn.position.y += split.carried.vy * ahead;
                    drawn.position.z += split.carried.vz * ahead;
                }
                // While P1's camera makes its own film there is no map to copy, only a piece of the street.
                coop_split::FrameInput frame{drawn, split.decoy, split.layout, split.minimap && !split.filming, {}, false, true, 0.0f, wholeP1, {}};
                if (split.live) {
                    frame.look[1] = gunFeel.fight.look();
                    if (!extra(Extra::GunFeel)) frame.look[1] = {}, frame.look[1].hurt.fill(split.hud[1].hurt);
                }
                const bool p1Aims = (hasFreeAimCheck && A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX())) || (hasShootingCheck && A::IS_PED_SHOOTING(player)) ||
                    (hasPadValue && !playerInVeh && (A::GET_CONTROL_NORMAL(0, 0xF84FA74Fu /* INPUT_AIM */) > 0.1f || A::GET_CONTROL_NORMAL(0, 0x07CE1E61u /* INPUT_ATTACK */) > 0.1f));
                if (p1Aims) split.p1BusyUntilMs = tNow + 350;
                frame.p1Busy = tNow < split.p1BusyUntilMs;
                frame.even = extra(Extra::EvenLight);
                // Shown pictures are a frame or two behind, and the wheel takes a moment to go.
                if (wheelShown) split.wheelUntilMs = tNow + 220;
                frame.seconds = dt;
                frame.holdP2 = split.live && tNow < split.wheelUntilMs;
                frame.p1Dot = !split.live ? 0.0f : p1Aims ? 64.0f : 18.0f;
                frame.p1Lens = split.p1Wider;
                if (split.live) frame.movers = std::move(livePoses.movers);
                livePoses.movers.clear();
                frame.sharpness = coop_split::sharp_amounts[static_cast<std::size_t>(split.sharpness)];
                frame.overlay.reserve(reticles.size());
                for (const auto& item : reticles) {
                    const bool text = item.kind == shvi::ui::DrawCmd::Text;
                    frame.overlay.push_back({text, item.x, item.y, item.w, text ? item.scale * 0.06f : item.h,
                                             {item.color.r, item.color.g, item.color.b, item.color.a}, item.text, item.font != 0,
                                             item.align == shvi::ui::Align::Center ? 1 : item.align == shvi::ui::Align::Right ? 2 : 0});
                }
                coop_split::Publish(std::move(frame));
                continue;
            }
            if (split.together && tNow - split.togetherMs < 9000 && !menu.IsOpen()) {
                reticles.push_back({shvi::ui::DrawCmd::Text, 0.5f, 0.075f, 0, 0, {255, 255, 255, 255}, "Taking turns: controller, mouse and keyboard all play P1", 0.40f, shvi::ui::font::Bold, shvi::ui::Align::Center});
                reticles.push_back({shvi::ui::DrawCmd::Text, 0.5f, 0.110f, 0, 0, {200, 200, 200, 255}, "Mouse: hold right to aim, left to shoot. F11 goes back", 0.32f, 0, shvi::ui::Align::Center});
            }
            if (!menu.IsOpen()) { // One picture: messages for both, and the safe house.
                const coop_split::Rect whole{0.0f, 0.0f, 1.0f, 1.0f};
                if (extra(Extra::Toasts) && tNow < toast.untilMs)
                    coop_style::Painter{reticles, std::min(1.0f, static_cast<float>(toast.untilMs - tNow) / 300.0f)}.pill(toast.words, 0.5f, 0.17f, 0.34f, toast.bad ? coop_style::bad : coop_style::good);
                contracts.draw(reticles, whole, tNow);
                house.draw(reticles, whole, tNow, false);
            }
            if (tNow < split.noticeUntilMs && !menu.IsOpen()) {
                const std::string words = split.problem.empty() ? "Split screen needs exactly one friend, on keyboard and mouse"
                                                                : "Split screen stopped: " + split.problem;
                reticles.push_back({shvi::ui::DrawCmd::Text, 0.5f, 0.12f, 0, 0, {255, 192, 104, 255}, words, 0.35f, 0, shvi::ui::Align::Center});
            }

            for (std::size_t i = 0; i < indicators.slots.size(); ++i) {
                const auto& slot = indicators.slots[i];
                append_head_badge(slot.actor, slot.inVehicle, kPlayerColors[i], coop_menu::kPlayerTags[i], slot.gauge);
            }

            if (hasScreenCoord && !menu.IsOpen()) {
                const auto append_lock_reticle = [&](Ref target, shvi::ui::Color color, const char* tag,
                                                     const std::optional<Vec3>& exact = std::nullopt) {
                    if (!valid(target) || !A::DOES_ENTITY_EXIST(target)) return;
                    const Vec3 tp = exact ? *exact : target_aim_point(target);
                    if (!finite(tp)) return;
                    float sx = 0.0f, sy = 0.0f;
                    if (screen_coord(tp, shvi_p2u(&sx), shvi_p2u(&sy)) &&
                        sx >= 0.02f && sx <= 0.98f && sy >= 0.02f && sy <= 0.98f) {
                        coop_menu::Menu::AppendReticle(reticles, sx, sy, color, tag);
                        if (same(target, protCombat.aimLock) && !protCombat.lookCursor) append_hit_marks(reticles, sx, sy, 16.0f / 9.0f, protCombat.hitMarker, tNow);
                    }
                };
                if (coopCam.active && protCombat.wasAiming && protCombat.lookCursor) {
                    const bool locked = valid(protCombat.aimLock) && A::DOES_ENTITY_EXIST(protCombat.aimLock);
                    auto look = *protCombat.lookCursor;
                    if (locked) {
                        const Vec3 at = protCombat.aimPoint ? *protCombat.aimPoint : target_aim_point(protCombat.aimLock);
                        float sx = 0.0f, sy = 0.0f;
                        if (finite(at) && A::GET_SCREEN_COORD_FROM_WORLD_COORD(at, shvi_p2u(&sx), shvi_p2u(&sy)) &&
                            sx >= 0.02f && sx <= 0.98f && sy >= 0.02f && sy <= 0.98f) {
                            look.x = sx;
                            look.y = sy;
                        }
                    }
                    protCombat.glide.update(look.x, look.y, dt);
                    look.x = protCombat.glide.x;
                    look.y = protCombat.glide.y;
                    const auto color = locked ? shvi::ui::Color{255, 88, 76, 245} : kPlayerColors[0];
                    coop_menu::Menu::AppendReticle(reticles, look.x, look.y, color,
                                                   protCombat.aimPoint ? "HEAD" : ammoDisplay ? indicators.slots[0].ammo.c_str() : "");
                    append_hit_marks(reticles, look.x, look.y, look.aspect, protCombat.hitMarker, tNow);
                } else {
                    protCombat.glide.reset();
                }
                if (tNow < aimModeNoticeUntilMs) {
                    reticles.push_back({shvi::ui::DrawCmd::Text, 0.44f, 0.80f, 0, 0, kPlayerColors[0],
                                        aimNotice});
                }
                if ((coopCam.active || assistPassengerAim) && valid(protCombat.aimLock) && !protCombat.lookCursor) {
                    append_lock_reticle(protCombat.aimLock, {80, 235, 255, 235},
                                        assistPassengerAim ? "P1" : protCombat.aimPoint ? "P1 HEAD" :
                                        protCombat.usingKeyboard ? "P1 [Q/E]" : "P1 [LB/RB]", protCombat.aimPoint);
                }
                for (const auto& c : clones) {
                    if (cursor && mouseSlot == c.slotId && c.slotId < 3) {
                        append_mouse_crosshair(reticles, c, *cursor,
                                               ammoDisplay && c.wasAiming ? indicators.slots[c.slotId + 1].ammo : std::string(), tNow);
                    }
                    if (tNow < c.noticeUntilMs && valid(c.actor) && A::DOES_ENTITY_EXIST(c.actor) && c.slotId < 3) {
                        const Vec3 at = A::GET_ENTITY_COORDS(c.actor, true);
                        float sx = 0.0f, sy = 0.0f;
                        if (finite(at) && screen_coord(Vec3{at.x, at.y, at.z - 1.0f},
                                                                               shvi_p2u(&sx), shvi_p2u(&sy)) &&
                            sx >= 0.02f && sx <= 0.90f && sy >= 0.05f && sy <= 0.95f) {
                            reticles.push_back({shvi::ui::DrawCmd::Text, sx, sy, 0, 0, kPlayerColors[c.slotId + 1], c.notice});
                        }
                    }
                    if (c.wasAiming && valid(c.lastAimLock) && c.slotId < 3) {
                        append_lock_reticle(c.lastAimLock, kPlayerColors[c.slotId + 1], coop_menu::slot_tag(c.slotId), c.aimPoint);
                    }
                    if (c.underCloseAttack && valid(c.actor) && A::DOES_ENTITY_EXIST(c.actor) && c.slotId < 3) {
                        const Vec3 cp = A::GET_ENTITY_COORDS(c.actor, true);
                        float sx = 0.0f, sy = 0.0f;
                        if (finite(cp) &&
                            screen_coord(Vec3{cp.x, cp.y, cp.z + 1.05f},
                                                                 shvi_p2u(&sx), shvi_p2u(&sy)) &&
                            sx >= 0.02f && sx <= 0.90f && sy >= 0.05f && sy <= 0.95f) {
                            char promptText[48];
                            std::snprintf(promptText, sizeof(promptText), "%s: Square/X/Space break free!", coop_menu::slot_tag(c.slotId));
                            reticles.push_back({shvi::ui::DrawCmd::Text, sx, sy, 0, 0, {255, 230, 80, 255}, promptText});
                        }
                    }
                }
            }
            if (hasScreenCoord && !menu.IsOpen() && finite(ppos) && (teammateXray || teammateTags != coop_locate::Tags::Off)) {
                const auto locate = [&](Ref actor, Vec3 position, Vec3 from, shvi::ui::Color color, const char* tag, bool riding) {
                    if (!valid(actor) || !finite(position)) return;
                    const float ox = position.x - from.x, oy = position.y - from.y;
                    const float distance = std::hypot(ox, oy);
                    float sx = 0.0f, sy = 0.0f;
                    const bool visible = screen_coord(position, shvi_p2u(&sx), shvi_p2u(&sy)) &&
                        sx > 0.0f && sx < 1.0f && sy > 0.0f && sy < 1.0f;
                    if (visible) {
                        if (teammateXray && !riding) {
                            // Faint in plain sight, bright once something is in the way.
                            const Vec3 eye = coopCam.active ? coopCam.camPos : hasFinalCamCoord ? A::GET_FINAL_RENDERED_CAM_COORD() : ppos;
                            auto ink = color;
                            if (hasSightTo && finite(eye) && A::HAS_ENTITY_CLEAR_LOS_TO_COORD(actor, eye, true, true)) ink.a = 70;
                            append_outline(reticles, actor, position, ink, hasBoneIndex && hasBonePos);
                        }
                        if (teammateTags == coop_locate::Tags::Always && distance >= 12.0f) {
                            append_teammate_tag(reticles, {clampf(sx, 0.04f, 0.96f), clampf(sy + 0.05f, 0.04f, 0.94f)}, distance, color, tag);
                        }
                    } else if (teammateTags != coop_locate::Tags::Off && distance >= 3.0f) {
                        append_teammate_tag(reticles, coop_locate::edge_spot(ox * camRx + oy * camRy, ox * camFx + oy * camFy),
                                            distance, color, tag);
                    }
                };
                for (std::size_t i = 0; i < clones.size(); ++i) {
                    const auto& c = clones[i];
                    if (c.slotId < 3) locate(c.actor, clonePositions[i], ppos, kPlayerColors[c.slotId + 1], coop_menu::slot_tag(c.slotId), cloneInVehList[i]);
                }
                // The shared camera can leave P1 behind too.
                if (coopCam.active && !clones.empty()) locate(player, ppos, clonePositions[0], kPlayerColors[0], coop_menu::kPlayerTags[0], playerInVeh);
            }
            if (hasScreenCoord && !menu.IsOpen()) append_marks(reticles, marks);
            if (keyboardPlays && gameFocused && keyboardInput.helpHeld && !menu.IsOpen()) {
                append_key_help(reticles, cloneKeys.bindings, kPlayerColors[(mouseSlot ? *mouseSlot : 0) + 1]);
            }
            if (!reticles.empty()) shvi::ui::Submit(menuRenderer, reticles);
            trace("done");
        }
    }
}

} // namespace

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!shvi_api_compatible(api) || !api->native_exists ||
        !SHVI_API_HAS(api, native_call_succeeded) || !api->native_call_succeeded)
        return SHVI_E_ABI_MISMATCH;
    shvi::api() = coop_split::KeepNotes(api);
    api->log("story_probe: NEO 5.4, split screen build 26");
    const char* demo = std::getenv("LARP_COOP_DEMO");
    g_demoEnabled = demo && std::string_view(demo) == "1";
    if (SHVI_API_HAS(api, keyboard_register) && api->keyboard_register) {
        g_keyboardRegistered = api->keyboard_register(&on_key, nullptr) == SHVI_OK;
    }
    api->log("story_probe: loaded (actor lifecycle, co-op ABI 1.8)");
    if (g_demoEnabled) api->log("story_probe: main input transfer enabled for testing");
    return api->script_register(SHVI_THIS_MODULE, run, nullptr);
}

// The host frees this module on reload: leave no hook or cursor clip behind.
extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload(void) {
    coop_split::Shutdown();
    coop_split::DropNotes();
    coop_input::ReleaseMouse();
}
