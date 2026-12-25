#include "../coop_triple.h"
#include "../coop_tactics.h"
#include <map>
#include "../coop_prompts.h"
#include "../coop_past.h"
#include "../coop_turns.h"
#include "../coop_quality.h"
#include "../coop_calls.h"
#include "../story_probe.cpp"
#include <functional>

extern "C" __declspec(dllimport) int __stdcall VirtualProtect(void*, std::size_t, unsigned long, unsigned long*);
bool test_input_page();
bool test_wheel_capture();

namespace {
std::uint64_t hash;
std::vector<std::uint64_t> args;
std::uint64_t result[2];
std::uint64_t occupants[4];
int cameraReleases = 0;
bool overlayDrawing = false;
std::vector<bool> aimTransitions;
bool freeAimConfirmed = false;
Ref animal{};
std::vector<Ref> shotOwners;
Vec3 shotStart{}, shotEnd{};
Ref bulletIgnored{};
int muzzleIndex = 4;
int spineIndex = 6, headIndex = 8, poseReads = 0, indexReads = 0;
Vec3 headPosition{};
Vec3 spinePosition{};
int passengers = 3;
int unavailableSeat = -2;
Ref deadPed{};
int ammoReads = 0, ammoWrites = 0, stock = 0, reloadCalls = 0;
int triggerCalls = 0;
bool targetHit = false;
int targetHealth = 100;
bool debitTrigger = false, failTrigger = false;
bool debitRay = false, reloading = false, failAmmoRead = false;
std::uint32_t equipped = 0, vehicleWeapon = 0, bestWeapon = 0, activeMockCollection = 0;
std::vector<std::pair<Ref, Ref>> pedVehicles;
Ref ammoOwner{};
int healthReads = 0, maxReads = 0;
struct TaskCall {
    std::uint64_t native;
    Ref actor;
};
std::vector<TaskCall> taskCalls;
bool captureTasks = false;
std::uint64_t rejectedTask = 0;

struct DamageCall {
    Ref actor;
    bool allowed;
    std::uint32_t group;
};
std::vector<DamageCall> damageCalls;

struct ExclusiveDriverCall {
    Ref vehicle;
    Ref driver;
    int index;
};
std::vector<ExclusiveDriverCall> exclusiveDriverCalls;
Ref missingEntity{};
bool failExclusiveDriver = false;

struct RemovalMock {
    Ref actor{31, 41};
    Ref protagonist{31, 99};
    Ref persistent{61, 71};
    Ref persistentActor{};
    bool exists = true;
    bool hasContextNative = true;
    bool validContext = true;
    bool alreadyOwned = false;
    bool claimed = false;
    bool refusesRemoval = false;
    bool mission = false, failExistence = false;
    int claims = 0, returns = 0, clearTasks = 0, keepOff = 0;
    int group = -1, defaultGroup = -1, blocked = -1, ambient = -1;
    int deleteCalls = 0;
    int despawnCalls = 0;
};
RemovalMock* removalMock = nullptr;

int native_exists(std::uint64_t name) {
    return removalMock && removalMock->hasContextNative &&
        name == shvi_engine_hash("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT");
}

std::vector<Ref> skinCandidates;

int list_mock_peds(std::uint32_t kind, Ref* out, int max) {
    if (kind != SHVI_ENTITY_PED) std::abort();
    if (!out) return static_cast<int>(skinCandidates.size());
    const int count = std::min(max, static_cast<int>(skinCandidates.size()));
    std::copy_n(skinCandidates.begin(), count, out);
    return count;
}

void native_init(std::uint64_t next) {
    hash = next;
    args.clear();
}
void native_push(std::uint64_t argument) {
    args.push_back(argument);
}
void expect(bool condition, const char* failure);

// A camera behind and above the origin looking north, one wall, and a record of the tasks issued.
struct KeyboardMock {
    std::vector<std::pair<Ref, Vec3>> peds;
    std::vector<std::string> tasks;
    bool probesHit = true, traversing = false;
    float wallY = 1.0f; // A wall facing south, crossed by rays that go north.
    float heading = -1.0f;
    Vec3 coverAt{};
    int probes = 0;
    bool hit = false;
    Vec3 hitPoint{};
    std::vector<Ref> hidden; // Behind something.
    std::optional<Vec3> head;
    std::vector<float> aimPace;
    std::uint32_t holding = 0, refuses = 0, groupBest = 0; // A weapon the character cannot draw.
    int setCalls = 0, damage = 0, enemyHealth = 100;
    std::function<void()> onGrant;
    int blipsAdded = 0, blipsRemoved = 0, blipMoves = 0;
    bool blipsWork = true, blipExists = false;

    static void project(Vec3 p, float& x, float& y) {
        constexpr float kPitch = 0.6f, kDistance = 14.0f, kFocal = 1.0f, kAspect = 16.0f / 9.0f;
        const float cy = -kDistance * std::cos(kPitch), cz = kDistance * std::sin(kPitch);
        const float ry = p.y - cy, rz = p.z - cz;
        const float depth = ry * std::cos(kPitch) - rz * std::sin(kPitch);
        const float up = ry * std::sin(kPitch) + rz * std::cos(kPitch);
        x = 0.5f + p.x / depth * kFocal / kAspect;
        y = 0.5f - up / depth * kFocal;
    }

    bool call();
};
KeyboardMock* keyboardMock = nullptr;

bool KeyboardMock::call() {
    const auto is = [](const char* name) { return hash == shvi_engine_hash(name); };
    const auto vec = [](std::size_t at) {
        return Vec3{shvi_u2f(static_cast<std::uint32_t>(args.at(at))),
                    shvi_u2f(static_cast<std::uint32_t>(args.at(at) >> 32)),
                    shvi_u2f(static_cast<std::uint32_t>(args.at(at + 1))), 0.0f};
    };
    if (is("TASK_JUMP")) tasks.push_back("jump");
    else if (is("TASK_CLIMB")) tasks.push_back("climb");
    else if (is("CLEAR_PED_TASKS")) tasks.push_back("clear");
    else if (is("TASK_PUT_PED_DIRECTLY_INTO_COVER")) {
        tasks.push_back("cover");
        coverAt = vec(2);
        expect(static_cast<std::int32_t>(args.at(4)) == -1 && args.at(5) == 1, "Cover must last and allow peeking.");
    } else if (is("SET_ENTITY_HEADING")) heading = shvi_u2f(static_cast<std::uint32_t>(args.at(2)));
    else if (is("IS_PED_JUMPING") || is("IS_PED_CLIMBING") || is("IS_PED_VAULTING") || is("IS_PED_FALLING")) {
        result[0] = traversing;
    } else if (is("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE")) {
        ++probes;
        const Vec3 from = vec(0), to = vec(2);
        hit = probesHit && from.y < wallY && to.y >= wallY;
        const float t = hit ? (wallY - from.y) / (to.y - from.y) : 1.0f;
        hitPoint = {from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t, from.z, 0.0f};
        result[0] = 7;
    } else if (is("GET_SHAPE_TEST_RESULT")) {
        *reinterpret_cast<std::int32_t*>(args.at(1)) = hit;
        *reinterpret_cast<Vec3*>(args.at(2)) = hitPoint;
        *reinterpret_cast<Vec3*>(args.at(3)) = {0.0f, -1.0f, 0.0f, 0.0f};
        result[0] = 2;
    } else if (is("GET_SCREEN_COORD_FROM_WORLD_COORD")) {
        project(vec(0), *reinterpret_cast<float*>(args.at(2)), *reinterpret_cast<float*>(args.at(3)));
        result[0] = 1;
    } else if (is("HAS_ENTITY_CLEAR_LOS_TO_ENTITY")) {
        const Ref ped{args.at(2), args.at(3)};
        result[0] = std::none_of(hidden.begin(), hidden.end(), [&](Ref other) { return same(ped, other); });
    } else if (is("GET_ENTITY_BONE_INDEX_BY_NAME")) {
        result[0] = static_cast<std::uint64_t>(static_cast<std::int64_t>(head ? 3 : -1));
    } else if (is("GET_WORLD_POSITION_OF_ENTITY_BONE")) {
        std::memcpy(result, &*head, sizeof(Vec3));
    } else if (is("TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD")) {
        aimPace.push_back(shvi_u2f(static_cast<std::uint32_t>(args.at(6))));
    } else if (is("GET_CURRENT_PED_WEAPON") && holding) {
        *reinterpret_cast<std::uint32_t*>(args.at(2)) = holding;
        result[0] = 1;
    } else if (is("SET_CURRENT_PED_WEAPON") && holding) {
        ++setCalls;
        if (static_cast<std::uint32_t>(args.at(2)) != refuses) holding = static_cast<std::uint32_t>(args.at(2));
    } else if (is("_GET_BEST_PED_WEAPON_IN_GROUP")) {
        result[0] = groupBest;
    } else if (is("GET_WEAPONTYPE_GROUP")) {
        result[0] = 0;
    } else if (is("_GIVE_WEAPON_COLLECTION_TO_PED") && holding) {
        tasks.push_back("grant");
        if (onGrant) onGrant();
    } else if (is("IS_PED_GOING_INTO_COVER")) {
        result[0] = 0;
    } else if (is("TASK_GO_TO_COORD_ANY_MEANS")) {
        tasks.push_back("walk");
    } else if (is("TASK_COMBAT_PED")) {
        tasks.push_back("fight");
    } else if (is("GET_ENTITY_HEALTH")) {
        result[0] = static_cast<std::uint64_t>(enemyHealth);
    } else if (is("APPLY_DAMAGE_TO_PED")) {
        damage += static_cast<int>(args.at(2));
        enemyHealth -= static_cast<int>(args.at(2));
    } else if (is("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS")) {
    } else if (is("BLIP_ADD_FOR_COORDS")) {
        ++blipsAdded;
        blipExists = blipsWork;
        result[0] = blipsWork ? 41 : 0;
    } else if (is("DOES_BLIP_EXIST")) {
        result[0] = blipExists && args.at(0) == 41;
    } else if (is("SET_BLIP_COORDS")) {
        ++blipMoves;
    } else if (is("REMOVE_BLIP")) {
        expect(*reinterpret_cast<std::int32_t*>(args.at(0)) == 41, "Only the blip that was made is removed.");
        ++blipsRemoved;
        blipExists = false;
    } else if (is("GET_ENTITY_COORDS")) {
        const Ref ped{args.at(0), args.at(1)};
        const auto it = std::find_if(peds.begin(), peds.end(), [&](const auto& p) { return same(p.first, ped); });
        if (it == peds.end()) return false;
        std::memcpy(result, &it->second, sizeof(Vec3));
    } else return false;
    return true;
}

std::uint64_t* native_call() {
    result[0] = result[1] = 0;
    if (keyboardMock && keyboardMock->call()) return result;
    if (captureTasks && (hash == shvi_engine_hash("TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD") ||
        hash == shvi_engine_hash("TASK_VEHICLE_AIM_AT_PED") || hash == shvi_engine_hash("TASK_VEHICLE_AIM_AT_COORD") ||
        hash == shvi_engine_hash("CLEAR_PED_TASKS") || hash == shvi_engine_hash("SET_PED_INTO_VEHICLE"))) {
        taskCalls.push_back({hash, {args.at(0), args.at(1)}});
        return result;
    }
    if (hash == shvi_engine_hash("GET_CURRENT_PED_WEAPON")) {
        *reinterpret_cast<std::uint32_t*>(args.at(2)) = equipped;
        result[0] = equipped != 0;
    } else if (hash == shvi_engine_hash("GET_CURRENT_PED_VEHICLE_WEAPON")) {
        *reinterpret_cast<std::uint32_t*>(args.at(2)) = vehicleWeapon;
        result[0] = vehicleWeapon != 0;
    } else if (hash == shvi_engine_hash("GET_BEST_PED_WEAPON")) {
        result[0] = bestWeapon;
    } else if (hash == shvi_engine_hash("_GIVE_WEAPON_COLLECTION_TO_PED")) {
        activeMockCollection = static_cast<std::uint32_t>(args.at(2));
        equipped = 0;
    } else if (hash == shvi_engine_hash("SET_CURRENT_PED_WEAPON")) {
        equipped = static_cast<std::uint32_t>(args.at(2));
    } else if (hash == shvi_engine_hash("_GET_CURRENT_PED_WEAPON_AMMO_TYPE")) {
        result[0] = 42;
    } else if (hash == shvi_engine_hash("GET_PED_AMMO_TYPE_FROM_WEAPON")) {
        result[0] = args.at(2) == 51 ? 42 : 0;
    } else if (hash == shvi_engine_hash("GET_PED_AMMO_BY_TYPE")) {
        ++ammoReads;
        result[0] = stock;
    } else if (hash == shvi_engine_hash("SET_PED_AMMO_BY_TYPE")) {
        ++ammoWrites;
        ammoOwner = {args.at(0), args.at(1)};
        stock = std::max(stock, static_cast<int>(args.at(3)));
    } else if (hash == shvi_engine_hash("IS_PED_RELOADING")) {
        result[0] = reloading;
    } else if (hash == shvi_engine_hash("MAKE_PED_RELOAD")) {
        ++reloadCalls;
        result[0] = 1;
    } else if (hash == shvi_engine_hash("GET_MAX_AMMO_IN_CLIP")) {
        result[0] = 2;
    } else if (hash == shvi_engine_hash("GET_ENTITY_HEALTH")) {
        ++healthReads;
        result[0] = targetHealth;
    } else if (hash == shvi_engine_hash("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY")) {
        result[0] = targetHit;
    } else if (hash == shvi_engine_hash("GET_ENTITY_MAX_HEALTH")) {
        ++maxReads;
        result[0] = args.at(0) == 4 ? 400 : 200;
    } else if (hash == shvi_engine_hash("IS_PED_HUMAN")) {
        result[0] = !same({args.at(0), args.at(1)}, animal);
    } else if (hash == shvi_engine_hash("IS_PLAYER_FREE_AIMING")) {
        result[0] = freeAimConfirmed;
    } else if (hash == shvi_engine_hash("_IS_WEAPON_BINOCULARS")) {
        result[0] = args.at(0) == 50;
    } else if (hash == shvi_engine_hash("IS_WEAPON_A_GUN")) {
        result[0] = args.at(0) == 51;
    } else if (hash == shvi_engine_hash("GET_PLAYER_INDEX")) {
        result[0] = 3;
    } else if (hash == shvi_engine_hash("SET_PLAYER_SIMULATE_AIMING")) {
        if (args.at(0) != 3) std::abort();
        aimTransitions.push_back(args.at(1) != 0);
    } else if (hash == shvi_engine_hash("_SHOOT_TRIGGER_AT_COORDS")) {
        ++triggerCalls;
        if (debitTrigger && !failTrigger && stock) --stock;
        // A trigger request is not an assisted projectile.
    } else if (hash == shvi_engine_hash("IS_PED_SHOOTING")) {
        result[0] = debitTrigger;
    } else if (hash == shvi_engine_hash("SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY")) {
        if (args.at(4) != 35) std::abort();
        shotOwners.push_back({args.at(7), args.at(8)});
        bulletIgnored = {args.at(12), args.at(13)};
        std::memcpy(&shotStart, args.data(), sizeof(shotStart));
        std::memcpy(&shotEnd, args.data() + 2, sizeof(shotEnd));
    } else if (hash == shvi_engine_hash("SHOOT_SINGLE_BULLET_BETWEEN_COORDS")) {
        if (debitRay && stock) --stock;
        shotOwners.push_back({args.at(7), args.at(8)});
        std::memcpy(&shotStart.x, &args.at(0), 8);
        std::memcpy(&shotStart.z, &args.at(1), 4);
    } else if (hash == shvi_engine_hash("GET_CURRENT_PED_WEAPON_ENTITY_INDEX")) {
        result[0] = 700;
        result[1] = 4;
    } else if (hash == shvi_engine_hash("GET_ENTITY_BONE_INDEX_BY_NAME")) {
        ++indexReads;
        if (static_cast<std::uint32_t>(args.at(2)) == joaat("skel_spine2")) {
            result[0] = spineIndex;
            return result;
        }
        if (static_cast<std::uint32_t>(args.at(2)) == joaat("skel_head")) {
            result[0] = headIndex;
            return result;
        }
        result[0] = args.at(0) == 700 ? muzzleIndex : 5;
    } else if (hash == shvi_engine_hash("GET_WORLD_POSITION_OF_ENTITY_BONE")) {
        ++poseReads;
        Vec3 point{3.5f, 0.1f, args.at(2) == 4 ? 0.75f : 0.5f};
        if (args.at(2) == spineIndex) point = spinePosition;
        if (args.at(2) == headIndex) point = headPosition;
        std::memcpy(result, &point, sizeof(point));
    } else if (hash == shvi_engine_hash("VI_COOP_OVERLAY_READY")) {
        result[0] = overlayDrawing;
    } else if (hash == kPublishCoopView && args.size() == 2 && args[0] == 0 && args[1] == 0) {
        ++cameraReleases;
    } else if (hash == shvi_engine_hash("DOES_ENTITY_EXIST")) {
        const Ref ref{args.at(0), args.at(1)};
        result[0] = valid(ref) && !same(ref, missingEntity) &&
            (!removalMock || !same(ref, removalMock->actor) || removalMock->exists);
    } else if (removalMock && hash == shvi_engine_hash("PLAYER_PED_ID")) {
        result[0] = removalMock->protagonist.lo;
        result[1] = removalMock->protagonist.hi;
    } else if (removalMock && hash == shvi_engine_hash("VI_COOP_REQUEST_PED_REMOVAL_CONTEXT")) {
        result[0] = removalMock->validContext;
    } else if (removalMock && hash == shvi_engine_hash("IS_ENTITY_A_MISSION_ENTITY")) {
        result[0] = removalMock->mission;
    } else if (removalMock && hash == shvi_engine_hash("DOES_ENTITY_BELONG_TO_THIS_SCRIPT")) {
        result[0] = removalMock->alreadyOwned || removalMock->claimed;
    } else if (removalMock && hash == shvi_engine_hash("_IS_PERSISTENT_CHARACTER_VALID")) {
        result[0] = same({args.at(0), args.at(1)}, removalMock->persistent);
    } else if (removalMock && hash == shvi_engine_hash("SET_ENTITY_AS_NO_LONGER_NEEDED")) {
        auto* ref = reinterpret_cast<Ref*>(args.at(0));
        if (!same(*ref, removalMock->actor)) std::abort();
        ++removalMock->returns;
        if (!removalMock->refusesRemoval) removalMock->mission = false;
        *ref = {};
    } else if (removalMock && hash == shvi_engine_hash("SET_PED_KEEP_TASK")) {
        if (!args.at(2)) ++removalMock->keepOff;
    } else if (removalMock && hash == shvi_engine_hash("CLEAR_PED_TASKS")) {
        ++removalMock->clearTasks;
    } else if (removalMock && hash == shvi_engine_hash("SET_PED_RELATIONSHIP_GROUP_HASH")) {
        removalMock->group = int(args.at(2));
    } else if (removalMock && hash == shvi_engine_hash("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH")) {
        removalMock->defaultGroup = int(args.at(2));
    } else if (removalMock && hash == shvi_engine_hash("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS")) {
        removalMock->blocked = int(args.at(2));
    } else if (removalMock && hash == shvi_engine_hash("SET_PED_CAN_PLAY_AMBIENT_ANIMS")) {
        removalMock->ambient = int(args.at(2));
    } else if (removalMock && hash == shvi_engine_hash("SET_ENTITY_AS_MISSION_ENTITY")) {
        if (!removalMock->validContext || !same({args.at(0), args.at(1)}, removalMock->actor) ||
            !args.at(2) || args.at(3)) std::abort();
        ++removalMock->claims;
        removalMock->claimed = true;
    } else if (removalMock && hash == shvi_engine_hash("DELETE_PED")) {
        auto* ref = reinterpret_cast<Ref*>(args.at(0));
        if (!same(*ref, removalMock->actor)) std::abort();
        ++removalMock->deleteCalls;
        if ((removalMock->alreadyOwned || removalMock->claimed) && !removalMock->refusesRemoval) {
            removalMock->exists = false;
        }
        *ref = {};
    } else if (removalMock && hash == shvi_engine_hash("_GET_PERSCHAR_PED_INDEX")) {
        if (!same({args.at(0), args.at(1)}, removalMock->persistent)) std::abort();
        result[0] = removalMock->persistentActor.lo;
        result[1] = removalMock->persistentActor.hi;
    } else if (removalMock && hash == shvi_engine_hash("_FORCE_DESPAWN_PERSCHAR")) {
        if (!same({args.at(0), args.at(1)}, removalMock->persistent)) std::abort();
        ++removalMock->despawnCalls;
        if (!removalMock->refusesRemoval) removalMock->exists = false;
    } else if (hash == shvi_engine_hash("GET_ENTITY_COORDS")) {
        const Vec3 position{static_cast<float>(args.at(1)), 0, 0};
        std::memcpy(result, &position, sizeof(position));
    } else if (hash == shvi_engine_hash("GET_SCREEN_COORD_FROM_WORLD_COORD")) {
        float x = 0.0f;
        std::memcpy(&x, args.data(), sizeof(x));
        *reinterpret_cast<float*>(args.at(2)) = x < 10.0f ? 0.85f - x / 10.0f : 1.1f;
        *reinterpret_cast<float*>(args.at(3)) = 0.5f;
        result[0] = 1;
    } else if (hash == shvi_engine_hash("GET_ENTITY_FORWARD_VECTOR")) {
        const Vec3 forward{1, 0, 0};
        std::memcpy(result, &forward, sizeof(forward));
    } else if (hash == shvi_engine_hash("GET_ENTITY_HEADING")) {
        return result;
    } else if (hash == shvi_engine_hash("IS_PED_IN_ANY_VEHICLE")) {
        const Ref ped{args.at(0), args.at(1)};
        result[0] = std::any_of(pedVehicles.begin(), pedVehicles.end(), [&](const auto& entry) {
            return same(entry.first, ped) && valid(entry.second);
        });
    } else if (hash == shvi_engine_hash("GET_VEHICLE_PED_IS_USING")) {
        const Ref ped{args.at(0), args.at(1)};
        for (const auto& [actor, vehicle] : pedVehicles) {
            if (same(actor, ped)) {
                result[0] = vehicle.lo;
                result[1] = vehicle.hi;
                break;
            }
        }
    } else if (hash == shvi_engine_hash("GET_MODEL_DIMENSIONS")) {
        *reinterpret_cast<Vec3*>(args.at(1)) = {-2.0f, -1.0f, -0.5f};
        *reinterpret_cast<Vec3*>(args.at(2)) = {2.0f, 1.0f, 1.0f};
    } else if (hash == shvi_engine_hash("GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS")) {
        result[0] = args.at(2);
        result[1] = args.at(3);
    } else if (hash == shvi_engine_hash("GET_ENTITY_MODEL")) {
        result[0] = 42;
    } else if (hash == shvi_engine_hash("IS_ENTITY_DEAD")) {
        result[0] = same({args.at(0), args.at(1)}, deadPed);
    } else if (hash == shvi_engine_hash("SET_ENTITY_CAN_BE_DAMAGED_BY_RELATIONSHIP_GROUP")) {
        damageCalls.push_back({{args.at(0), args.at(1)}, args.at(2) != 0, static_cast<std::uint32_t>(args.at(3))});
    } else if (hash == shvi_engine_hash("SET_VEHICLE_EXCLUSIVE_DRIVER")) {
        exclusiveDriverCalls.push_back({{args.at(0), args.at(1)}, {args.at(2), args.at(3)}, static_cast<int>(args.at(4))});
    } else if (hash == shvi_engine_hash("SET_ENTITY_COORDS") ||
               hash == shvi_engine_hash("SET_ENTITY_COORDS_NO_OFFSET")) {
        // Captured in `hash` and `args` for teleport_ped_safe(_exact) regression checks.
    }
    else if (hash == shvi_engine_hash("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS")) result[0] = passengers;
    else if (hash == shvi_engine_hash("GET_PED_IN_VEHICLE_SEAT")) {
        result[0] = occupants[static_cast<int>(args.at(2)) + 1];
    } else if (hash == shvi_engine_hash("IS_VEHICLE_SEAT_FREE")) {
        const int seat = static_cast<int>(args.at(2));
        result[0] = !occupants[seat + 1] && seat != unavailableSeat;
    } else {
        std::abort();
    }
    return result;
}

void expect(bool condition, const char* failure) {
    if (condition) return;
    std::fprintf(stderr, "%s\n", failure);
    std::exit(1);
}

void test_respawn_recovery() {
    RespawnRecovery r;
    using Step = RespawnRecovery::Step;
    const Vec3 spawn{500, 25, 0};
    expect(r.update(true, {}, true, 0) == Step::Normal, "Starting a session must not move the team.");
    expect(r.update(false, {}, false, 100) == Step::Waiting &&
           r.update(true, spawn, false, 9000) == Step::Waiting &&
           r.update(true, spawn, true, 9500) == Step::Waiting,
           "Death and loading time must not count as stable gameplay.");
    expect(r.update(true, spawn, false, 10000) == Step::Waiting &&
           r.update(true, spawn, true, 11000) == Step::Waiting &&
           r.update(true, spawn, true, 12499) == Step::Waiting &&
           r.update(true, spawn, true, 12500) == Step::Reunite,
           "A second fade must restart the recovery interval.");
    expect(r.reviveAt > 12500 && r.cameraAt > r.reviveAt &&
           r.update(true, spawn, true, 12550) == Step::Normal,
           "Reunion must happen once, before revive and camera restoration.");
    expect(r.update(true, {}, true, 17000) == Step::Waiting &&
           r.update(true, spawn, true, 18300) == Step::Waiting &&
           r.update(true, spawn, true, 18600) == Step::Waiting &&
           r.update(true, spawn, true, 19800) == Step::Reunite,
           "A second teleport must invalidate the previous destination.");
}

void test_overlay_input() {
    using shvi::ui::Action;
    coop_menu::Menu menu;
    menu.Update({});
    expect(menu_can_draw(menu, false), "A legacy core must still support the menu.");
    expect(!menu_can_draw(menu, true), "An unattached overlay must not open a hidden menu.");
    overlayDrawing = true;
    expect(menu_can_draw(menu, true), "The menu must work after the first rendered frame.");
    menu.Handle(Action::Open);
    g_menuOpen.store(menu.IsOpen());
    on_key(shvi::ui::vk::Return, 1, nullptr);
    expect(g_menuOpen.load(), "The visible menu should accept keyboard input.");
    overlayDrawing = false;
    expect(!menu_can_draw(menu, true) && !menu.IsOpen() && !g_menuOpen.load() &&
           g_menuInput.Pop() == Action::None, "Overlay failure must release gameplay controls and discard input.");
    on_key(shvi::ui::vk::Return, 0, nullptr);
}

void test_friendly_fire_preferences() {
    const auto dir = std::filesystem::current_path() / ("coop-regression-" + std::to_string(now_ms()));
    expect(std::filesystem::create_directory(dir), "The regression test must have an isolated preferences directory.");
    const auto path = dir / "coop.ini";
    const auto friendly_fire_on = [&] { return coop_setting_is(path, "friendly_fire", "on"); };
    const auto auto_revive_on = [&] { return coop_setting_is(path, "clone_revive", "auto"); };
    expect(!friendly_fire_on() && !auto_revive_on(), "A missing coop.ini must default to OFF and Manual.");
    const std::string legacy = "# Co-op settings\nclones = 3\ncustom = keep\n";
    std::ofstream(path) << legacy;
    expect(!friendly_fire_on() && !auto_revive_on(), "Older config files must default to OFF and Manual.");
    expect(save_coop_setting(path, "friendly_fire", "on") && friendly_fire_on(), "Friendly Fire ON must round-trip.");
    {
        std::ifstream saved(path);
        const std::string contents((std::istreambuf_iterator<char>(saved)), {});
        expect(contents == legacy + "friendly_fire = on\n", "Saving must retain legacy settings and comments.");
    }
    std::ofstream(path) << legacy << "friendly_fire = on # keep this comment\n";
    expect(save_coop_setting(path, "friendly_fire", "off") && !friendly_fire_on(), "Friendly Fire OFF must round-trip.");
    {
        std::ifstream saved(path);
        const std::string contents((std::istreambuf_iterator<char>(saved)), {});
        expect(contents == legacy + "friendly_fire = off # keep this comment\n",
               "Toggling must update the existing assignment and keep its inline comment.");
    }
    expect(save_coop_setting(path, "clone_revive", "auto") && auto_revive_on() &&
           coop_setting_is(path, "friendly_fire", "off"),
           "Auto revive must round-trip without changing the saved Friendly Fire setting.");
    expect(save_coop_setting(path, "clone_revive", "manual") && !auto_revive_on(), "Manual revive must round-trip.");
    std::ofstream(path) << "friendly_fire = invalid\n";
    expect(!friendly_fire_on(), "An invalid Friendly Fire value must default to OFF.");
    std::filesystem::remove(path);
    std::filesystem::remove(dir);
}

void test_clone_creation_recovery() {
    using coop_menu::SlotState;
    RemovalMock engine;
    removalMock = &engine;
    engine.protagonist = {11, 1};
    engine.actor = {12, 9};
    engine.exists = false;
    const Ref created{12, 7};
    // Keep status readable while denying access to the result on the next page.
    constexpr std::size_t pageSize = 4096; // Windows x64
    constexpr unsigned long noAccess = 0x01, readWrite = 0x04;
    alignas(pageSize) static unsigned char pages[2 * pageSize]{};
    auto* resultPage = pages + pageSize;
    auto* words = reinterpret_cast<std::uint64_t*>(resultPage - 0x28);
    auto setTask = [&](int status, Ref actor) {
        words[2] = std::uint64_t(status) << 16;
        words[5] = actor.lo;
        words[6] = actor.hi;
    };
    auto task = reinterpret_cast<std::uint64_t>(words);
    std::uint32_t clock = 1000;
    int calls = 0, pins = 0, releases = 0, pinStatus = SHVI_OK, callStatus = SHVI_OK;
    std::uint64_t pinId = 1;
    std::vector<PendingSpawn> queue(2);
    auto& first = queue.front();
    queue.back().slotId = 1;
    auto start = [&] {
        first.sample = std::make_unique<trainer::Trainer>();
        auto& t = *first.sample;
        t.settings.showStatus = false;
        t.settings.requireSpawnTaskResult = true;
        t.SetClock([&] { return clock; });
        t.SetExists([](const char*) { return true; });
        t.SetScriptCall([] { return true; }, [&](std::uint32_t, std::uint32_t, const std::uint64_t*,
                                                 std::uint32_t, std::uint64_t* out, std::uint32_t) {
            ++calls;
            *out = task;
            return callStatus;
        });
        t.SetPin([&](std::uint64_t object, std::uint64_t* out) {
            expect(object == task, "Pin only the task returned by this request.");
            ++pins;
            *out = pinId;
            return pinStatus;
        }, [&](std::uint64_t id) {
            expect(id == 1, "Release only successfully acquired pins.");
            ++releases;
            return SHVI_OK;
        });
        t.Refresh();
        t.Tick();
        expect(t.Activate(*t.Find("spawn.clone")), "Start clone creation.");
    };
    auto tick = [&] { clock += 1100; first.sample->Tick(); };

    setTask(3, {});
    start();
    expect(next_spawn(queue) == queue.end(), "Serialize ordinary creation requests.");
    setTask(5, created);
    tick();
    expect(same(first.sample->ConfirmedSpawn(), created) && !first.queueRetry() && releases == 1,
           "Normal creation must consume its own result once.");

    setTask(3, {});
    start();
    setTask(5, engine.actor);
    engine.failExistence = true;
    tick();
    expect(first.state() == SlotState::Waiting && !first.queueRetry() && releases == 1 &&
           next_spawn(queue) == queue.begin() + 1, "Failed dispatch must keep the pin and allow another slot.");
    engine.failExistence = false;
    tick();
    expect(first.endedWithoutActor() && releases == 2 && !valid(first.sample->ConfirmedSpawn()),
           "A terminal reference to a nonexistent actor must permit recovery.");
    expect(first.queueRetry() && first.retriesLeft == 2, "Recover the slot using one retry.");
    expect(next_spawn(queue) == queue.begin(), "The failed slot must be eligible for retry.");
    setTask(3, {});
    start();
    setTask(5, created);
    unsigned long old = 0;
    expect(VirtualProtect(resultPage, pageSize, noAccess, &old) != 0, "Hide task result.");
    tick();
    clock += 120000;
    tick();
    expect(first.state() == SlotState::Waiting && !first.queueRetry() && next_spawn(queue) == queue.begin() + 1 &&
           releases == 2 && calls == 3, "Lost observation cannot prove failure or block another slot.");
    expect(VirtualProtect(resultPage, pageSize, readWrite, &old) != 0, "Restore task result.");
    tick();
    tick();
    expect(same(first.sample->ConfirmedSpawn(), created) && releases == 3 && calls == 3 && !first.queueRetry(),
           "A late result on retry must be adopted exactly once without a duplicate.");

    for (int failure : {SHVI_E_NOT_READY, SHVI_OK}) {
        pinStatus = failure;
        pinId = failure == SHVI_OK ? 0 : 99;
        setTask(3, {});
        start();
        const int before = calls;
        setTask(5, created);
        clock += 120000;
        tick();
        first.sample->Activate(*first.sample->Find("spawn.clone"));
        expect(first.state() == SlotState::Untracked && !first.queueRetry() && !first.sample->SpawnPending() &&
               next_spawn(queue) == queue.begin() + 1 && !valid(first.sample->ConfirmedSpawn()) &&
               calls == before && releases == 3, "Failed or zero pin must never permit a second request or stale adoption.");
    }
    task = 0;
    start();
    expect(first.state() == SlotState::Untracked && pins == 5 && !first.queueRetry(),
           "A successful call without a task cannot establish failure.");
    callStatus = SHVI_E_NOT_READY;
    start();
    expect(first.sample->SpawnPending() && !first.queueRetry(), "Retry a pre-dispatch refusal.");
    callStatus = pinStatus = SHVI_OK;
    pinId = 1;
    task = reinterpret_cast<std::uint64_t>(words);
    setTask(3, {});
    tick();
    setTask(5, created);
    tick();
    expect(same(first.sample->ConfirmedSpawn(), created) && calls == 8 && releases == 4,
           "A refused request can recover on a later tick.");
    setTask(5, {});
    start();
    expect(first.sample->SpawnPending() && releases == 5, "Release a refused task before its fast retry.");
    setTask(3, {});
    clock += 101;
    first.sample->Tick();
    setTask(5, created);
    tick();
    expect(calls == 10 && releases == 6 && same(first.sample->ConfirmedSpawn(), created),
           "Immediate terminal refusal must preserve the bounded fast retry.");
    removalMock = nullptr;
}

void test_slow_clone_creation(std::size_t slot, float expectedY) {
    RemovalMock engine;
    removalMock = &engine;
    engine.protagonist = {11, 1};
    const Ref bystander{12, 6}, created{12, 7};
    // Model the runtime's pinned task, with the result at +0x28 and state at +0x10.
    std::array<std::uint64_t, 12> words{};
    words[6] = std::uint64_t{3} << 16;
    const auto task = reinterpret_cast<std::uint64_t>(words.data() + 4);
    std::uint32_t clock = 1000;
    int requests = 0, pins = 0, unpins = 0;
    trainer::Trainer sample;
    sample.settings.showStatus = false;
    sample.settings.requireSpawnTaskResult = true;
    sample.SetClock([&] { return clock; });
    sample.SetExists([](const char*) { return true; });
    sample.SetScriptCall([] { return true; }, clone_creation(slot,
        [&](std::uint32_t, std::uint32_t, const std::uint64_t* args,
            std::uint32_t count, std::uint64_t* result, std::uint32_t) {
            expect(count == 13 && args[0] == 42 && args[6] == 1 && args[10] == 1,
                   "Clone placement must preserve model and creation flags.");
            expect(args[1] == (shvi_f2u(3.5f) | (shvi_f2u(expectedY) << 32)) && args[2] == 0,
                   "Each slot must use its formation position in the original request.");
            ++requests;
            *result = task;
            return SHVI_OK;
        }));
    sample.SetPin([&](std::uint64_t object, std::uint64_t* pin) {
        expect(object == task, "The trainer must pin the exact creation request.");
        ++pins;
        *pin = 1;
        return SHVI_OK;
    }, [&](std::uint64_t) {
        ++unpins;
        return SHVI_OK;
    });
    skinCandidates.clear();
    sample.Refresh();
    sample.Tick();
    auto* spawn = sample.Find("spawn.clone");
    expect(spawn && sample.Activate(*spawn) && sample.SpawnPending(), "An accepted spawn must reserve its slot.");
    skinCandidates = {bystander};
    clock = 93000;
    sample.Tick();
    expect(sample.SpawnPending() && !valid(sample.ConfirmedSpawn()) && requests == 1 && pins == 1 && unpins == 0,
           "Neither a matching nearby ped nor elapsed time may replace a pending task with a retry.");
    words[6] = std::uint64_t{5} << 16;
    words[9] = created.lo;
    words[10] = created.hi;
    clock += 1100;
    sample.Tick();
    expect(!sample.SpawnPending() && same(sample.ConfirmedSpawn(), created) && requests == 1 && unpins == 1,
           "A late task must accept its own actor exactly once and release the pin.");

    trainer::Trainer failed;
    failed.settings = sample.settings;
    failed.SetClock([&] { return clock; });
    failed.SetExists([](const char*) { return true; });
    failed.SetScriptCall([] { return true; }, [&](std::uint32_t, std::uint32_t, const std::uint64_t*,
                                                std::uint32_t, std::uint64_t* result, std::uint32_t) {
        *result = task;
        return SHVI_OK;
    });
    failed.SetPin([](std::uint64_t, std::uint64_t* pin) { *pin = 2; return SHVI_OK; },
                  [&](std::uint64_t) { ++unpins; return SHVI_OK; });
    words[6] = std::uint64_t{3} << 16;
    words[9] = words[10] = 0;
    failed.Refresh();
    failed.Tick();
    expect(failed.Activate(*failed.Find("spawn.clone")) && failed.SpawnPending(),
           "The failure case must begin with a pinned pending task.");
    words[6] = std::uint64_t{5} << 16;
    clock += 1100;
    failed.Tick();
    expect(!failed.SpawnPending() && !valid(failed.ConfirmedSpawn()) && unpins == 2,
           "A terminal task with no actor must release the pin and allow a safe retry.");
    skinCandidates.clear();
    removalMock = nullptr;
}

void test_device_recovery() {
    using D = InputDevice;
    const auto dir = std::filesystem::current_path() / ("coop-devices-" + std::to_string(now_ms()));
    const auto* data = _wgetenv(L"LARP_DATA_DIR");
    const std::wstring previous = data ? data : L"";
    expect(std::filesystem::create_directory(dir) && !_wputenv_s(L"LARP_DATA_DIR", dir.c_str()),
           "Isolate the device profile.");
    RemovalMock engine;
    removalMock = &engine;
    std::vector<CloneSlot> clones(2), corpses;
    clones[0].actor = engine.actor;
    clones[0].device = D::Pad1;
    clones[1].actor = {12, 3};
    clones[1].slotId = 2;
    clones[1].device = D::Pad0;
    std::vector<PendingSpawn> pending(1);
    pending[0].slotId = 1;
    std::array<ClonePreferences, kMaxClones> prefs{};
    prefs[0] = {D::Pad1, false};
    prefs[1] = {D::Pad2, false};
    bool connected[4]{true, true, true, true};
    WinMmPadInfo joy[kMaxWinMmPads]{};
    const auto available = [&](std::size_t slot, D device) {
        return can_assign_device(slot, device, clones, prefs, connected, joy, D::Keyboard);
    };
    const auto prune = [&] {
        prune_missing_clones(engine.protagonist, clones, corpses, pending,
            [](auto& slots, auto it) { return slots.erase(it); },
            [&](std::size_t slot) {
                expect(set_clone_preference(prefs, slot, {}, D::Keyboard, true), "Persist device release.");
            });
    };
    deadPed = engine.actor;
    move_dead_clones(clones, corpses, 100, true, false);
    deadPed = {};
    prune();
    const auto next = cycle_device_for_clone(clones.front(), available);
    expect(next == D::Pad3 && !available(2, D::Keyboard) && !available(1, D::Pad0),
           "Cycling skips P1, live devices, the dead player and the pending spawn.");
    expect(set_clone_preference(prefs, 2, {next, false}, D::Keyboard, true), "Save the hotkey selection.");
    std::array<ClonePreferences, kMaxClones> saved{};
    D primary = D::None;
    read_input_preferences(primary, saved);
    expect(primary == D::Keyboard && saved[0].device == D::Pad1 && saved[2].device == next,
           "Reload the physical assignment without losing the revivable player's controller.");
    engine.exists = false;
    engine.failExistence = true;
    prune();
    expect(corpses.size() == 1 && !available(2, D::Pad1), "An unreadable body retains its reservation.");
    engine.failExistence = false;
    prune();
    read_input_preferences(primary, saved);
    expect(corpses.empty() && available(2, D::Pad1) && saved[0].autoAssignDevice &&
           saved[1].device == D::Pad2 && saved[2].device == next, "Only the missing body releases its device.");
    clones.front().actor = engine.actor;
    prune();
    expect(clones.empty() && available(0, next), "A vanished live player releases its controller too.");
    prefs = {};
    expect(set_clone_preference(prefs, 1, {D::Keyboard, false}, D::Pad0, true),
           "Save a permanent P3 keyboard assignment.");
    saved = {};
    read_input_preferences(primary, saved);
    expect(primary == D::Pad0 && !saved[1].autoAssignDevice && saved[1].device == D::Keyboard &&
           !can_assign_device(0, D::Keyboard, clones, saved, connected, joy, primary),
           "Reloading P3's keyboard must keep it reserved even before P3 spawns.");
    removalMock = nullptr;
    expect(!_wputenv_s(L"LARP_DATA_DIR", previous.c_str()), "Restore the data directory.");
    std::filesystem::remove(dir / "coop-input.cfg");
    std::filesystem::remove(dir);
}

void test_dead_clone() {
    const Ref fallen{12, 2}, survivor{12, 3};
    std::vector<CloneSlot> clones(2), corpses;
    clones[0].actor = fallen;
    clones[0].device = InputDevice::Keyboard;
    clones[0].usesNpcAppearance = true;
    clones[1].actor = survivor;
    clones[1].slotId = 1;
    deadPed = fallen;
    move_dead_clones(clones, corpses, 100, true, false);
    deadPed = {};
    expect(clones.size() == 1 && same(clones[0].actor, survivor) &&
           !device_in_use(clones, InputDevice::Keyboard) && corpses.size() == 1 &&
           same(corpses[0].actor, fallen) && corpses[0].slotId == 0 && corpses[0].usesNpcAppearance,
           "Death removes the clone from the live team and keeps its exact body and slot for revival.");
    const auto& corpse = corpses[0];
    expect(!auto_revive_due(corpse, false, 20000) && !auto_revive_due(corpse, true, 5099) &&
           auto_revive_due(corpse, true, 5100), "Only Auto may revive the corpse after five seconds.");
    removals.emplace_back(corpse, Cleanup::Remove, 500);
    expect(!auto_revive_due(corpse, true, 5100), "A body being removed must not be automatically revived.");
    removals.clear();

    using shvi::ui::Action;
    coop_menu::Menu menu;
    coop_menu::View view{};
    view.clones[0].state = coop_menu::SlotState::Dead;
    menu.Update(view);
    menu.Handle(Action::Open);
    menu.Handle(Action::Down);
    menu.Handle(Action::Select);
    const auto revive = menu.Handle(Action::Select);
    expect(revive && revive->operation == coop_menu::Operation::Revive && revive->slot == 0,
           "The dead clone's own page must offer Revive as its first action.");
    menu.Handle(Action::Back);
    view.hasClones = true;
    view.cameraAvailable = true;
    menu.Update(view);
    for (int i = 0; i < 14; ++i) menu.Handle(Action::Down); // P2 -> Revive
    const auto mode = menu.Handle(Action::Select);
    expect(mode && mode->operation == coop_menu::Operation::ToggleCloneRevive,
           "The main menu must expose the Manual/Auto revive option.");
}

void test_friendly_fire_damage() {
    const std::array<Ref, 4> team{{{11, 1}, {12, 2}, {13, 3}, {14, 4}}};
    constexpr std::uint32_t group = 17;
    CoopDamageRules rules(true);
    const auto apply = [&](bool enabled) {
        rules.ApplyProtagonist(team[0], group, enabled);
        for (std::size_t i = 1; i < team.size(); ++i) rules.Apply(team[i], group, enabled);
    };
    for (const bool enabled : {false, true, false}) {
        damageCalls.clear();
        apply(enabled);
        expect(damageCalls.size() == team.size(), "A live toggle must update all four co-op peds.");
        for (std::size_t i = 0; i < team.size(); ++i) {
            const auto& call = damageCalls[i];
            expect(same(call.actor, team[i]) && call.allowed == enabled && call.group == group,
                   "Only team peds and their relationship group may receive the damage override.");
        }
    }
    damageCalls.clear();
    rules.Apply(team[1], group, false);
    expect(damageCalls.size() == 1 && !damageCalls[0].allowed,
           "Reapplying the rule after revive must preserve Friendly Fire OFF.");
    damageCalls.clear();
    const Ref respawned{15, 5};
    rules.ApplyProtagonist(respawned, group + 1, false);
    expect(damageCalls.size() == 2 && same(damageCalls[0].actor, team[0]) &&
           damageCalls[0].allowed && damageCalls[0].group == group &&
           same(damageCalls[1].actor, respawned) && !damageCalls[1].allowed && damageCalls[1].group == group + 1,
           "Protagonist replacement must restore the old ped and protect the new one.");
    damageCalls.clear();
    rules.Release(team[1]);
    expect(damageCalls.size() == 1 && same(damageCalls[0].actor, team[1]) && damageCalls[0].allowed,
           "Returning a borrowed clone to the world must clear the co-op damage rule.");
}

void test_team_aim_pose() {
    const Ref players[] = {{100, 3}, {101, 9}, {102, 20}, {103, 40}};
    std::vector<CloneSlot> clones(3);
    for (int i = 0; i < 3; ++i) clones[i].actor = players[i + 1];
    for (Ref self : players) for (Ref target : players) {
        if (same(self, target)) continue;
        const Vec3 origin = A::GET_ENTITY_COORDS(self, true);
        Ref lock = target;
        bool held = false;
        float dx = 0, dy = 0;
        Vec3 previous{};
        for (float height : {0.25f, 0.05f, -0.25f, 0.25f}) {
            PedAimFrame frame{true};
            spineIndex = spineIndex == 6 ? 7 : 6;
            spinePosition = {static_cast<float>(target.hi) + height, -height, height};
            expect(same(update_aim_lock(lock, held, self, origin, 0, 0, 1, 0, 0, 1,
                   42, players[0], clones, false, true, true, true, dx, dy), target),
                   "Posture changes must preserve a valid teammate lock.");
            indexReads = poseReads = 0;
            const Vec3 point = frame.resolve(lock);
            expect(dist_sq(point, spinePosition) == 0 && dist_sq(frame.resolve(lock), point) == 0 &&
                   indexReads == 1 && poseReads == 1, "Sample the current rig once per target per tick.");
            expect(aim_task_moved(point, previous, true), "Follow crouching and standing promptly.");
            previous = point;
        }
        expect(!is_valid_combat_target(target, self, origin, 42, players[0], clones, true, false),
               "Friendly Fire OFF must reject every teammate.");
        deadPed = target;
        expect(!is_valid_combat_target(target, self, origin, 42, players[0], clones, true, true),
               "Dead teammates cannot retain a lock.");
        deadPed = {};
        expect(is_valid_combat_target(target, self, origin, 42, players[0], clones, true, true),
               "Revived teammates must be eligible again.");
    }
    indexReads = poseReads = 0;
    expect(!aim_task_moved({0, 0, 0.05f}, {}, true) && !aim_task_moved({0, 0, 0.5f}, {}, false),
           "Ignore small animation changes and preserve NPC task cadence.");
    expect(PedAimFrame{false}.resolve(players[0]).z == 0.25f && !indexReads && !poseReads,
           "Missing bone natives retain the human fallback height.");
    const Ref npc{201, 8};
    spinePosition = {8.2f, 0.1f, -0.18f};
    PedAimFrame humanNpcFrame{true, true};
    expect(dist_sq(humanNpcFrame.resolve(npc), spinePosition) == 0 &&
           dist_sq(humanNpcFrame.resolve(npc), spinePosition) == 0 && poseReads == 1,
           "A prone human NPC uses the same cached torso for shooting and the reticle.");
    animal = npc;
    indexReads = poseReads = 0;
    expect(PedAimFrame{true, true}.resolve(npc).z == 0.0f && !indexReads && !poseReads,
           "An animal uses its entity position without human bone queries.");
    animal = {};
    headPosition = {8.1f, 0.05f, 0.70f};
    pedVehicles = {{npc, {301, 0}}};
    indexReads = poseReads = 0;
    PedAimFrame seatedFrame{true, true, true};
    expect(dist_sq(seatedFrame.resolve(npc), headPosition) == 0 &&
           dist_sq(seatedFrame.resolve(npc), headPosition) == 0 && indexReads == 1 && poseReads == 1,
           "Seated humans use the cached head point for both the reticle and shot.");
    headIndex = -1;
    const Vec3 raisedTorso{spinePosition.x, spinePosition.y, spinePosition.z + 0.26f};
    expect(dist_sq(PedAimFrame{true, true, true}.resolve(npc), raisedTorso) == 0,
           "A missing seated head bone falls back to the torso plus 0.26 m.");
    headIndex = 8;
    headPosition = {};
    expect(dist_sq(PedAimFrame{true, true, true}.resolve(npc), raisedTorso) == 0,
           "An invalid seated head sample falls back to the raised torso.");
    pedVehicles.clear();
    expect(dist_sq(PedAimFrame{true, true, true}.resolve(npc), spinePosition) == 0,
           "An on-foot NPC still uses the unmodified torso point.");
    spineIndex = 6;
    for (Vec3 bad : {Vec3{}, Vec3{99, 0, 0}, Vec3{9, 0, NAN}}) {
        spinePosition = bad;
        expect(PedAimFrame{true}.resolve(players[1]).z == 0.25f,
               "Reject invalid or distant rig samples.");
    }
}

void test_friendly_fire_aim() {
    const Ref protagonist{100, 3}, clone{101, 4}, npc{201, 8};
    std::vector<CloneSlot> clones(1);
    clones[0].actor = clone;
    PlayerAimPose pose;
    pose.update(true);
    pose.update(true);
    pose.update(false);
    pose.update(false);
    expect(aimTransitions == std::vector<bool>{true, false}, "Aim pose must start and stop once.");
    expect(!supports_player_aim(50, false, true) && !supports_player_aim(52, true, true) &&
           supports_player_aim(51, true, true), "Leave binoculars and non-gun equipment to the game.");
    aimTransitions.clear();
    pose.update(true, 51, 100, true);
    pose.update(true, 51, 150, true);
    pose.update(true, 51, 500, true);
    freeAimConfirmed = true;
    pose.update(true, 51, 900, true);
    pose.update(true, 53, 950, true);
    pose.update(false);
    expect(aimTransitions == std::vector<bool>{true, true, false, true, false},
           "Retry a missed initial pose, leave confirmed aim alone and reset on equipment changes.");
    expect(team_aim(clone, protagonist, clones, true) && team_aim(protagonist, protagonist, clones, true) &&
           !team_aim(npc, protagonist, clones, true) && !team_aim(clone, protagonist, clones, false),
           "Only friendly fire on a teammate should use teammate animations.");
    std::uint64_t shot = 0;
    const auto weapon = joaat("WEAPON_PISTOL");
    PlayerShotOrigin originResolver{true, true};
    muzzleIndex = -1;
    expect(originResolver.resolve(protagonist).x == 4, "Missing muzzle must use the held entity.");
    originResolver.weaponEntity = false;
    expect(originResolver.resolve(protagonist).z == 0.5f, "Missing weapon must use the right hand.");
    originResolver.weaponEntity = true;
    muzzleIndex = 4;
    equipped = weapon;
    for (auto now : {1000, 1010, 1300}) {
        fire_assisted_bullet(originResolver, protagonist, weapon, {}, shot, now, false, false, true);
        if (now != 1010) expect(shotStart.x == 3.5f && shotStart.z == 0.75f,
                                "P1 must emit from the exact muzzle without a second forward offset.");
        fire_clone_weapon(clones[0], weapon, {}, now, false, false, false, false, false, true,
                          {false, false, false, false, true}, true);
        expect(shotOwners.size() == (now == 1300 ? 4 : 2) &&
               same(shotOwners[0], protagonist) && same(shotOwners[1], clone),
               "P1 and P2 must fire immediately and only repeat after the cooldown.");
    }
    fire_assisted_bullet(originResolver, protagonist, weapon, {}, shot, 1600, false, false, true, true);
    expect(shotOwners.size() == 5 && !valid(shotOwners.back()) && shotStart.x == 3.5f,
           "Ownerless friendly fire must still fire from P1's muzzle.");
    equipped = 0;
    ProtagonistCombatState freeAim{};
    freeAim.wasAiming = true;
    freeAim.freeAimUntil = 1300;
    expect(freeAim.holdFreeAim(1050) && !freeAim.holdFreeAim(1300),
           "A short untargeted tap should hold the pose briefly without repeating the shot.");
    skinCandidates = {protagonist, clone, npc};
    const Vec3 origin{};
    expect(same(find_combat_target(protagonist, origin, 1, 0, 40, protagonist, clones, true, false), npc) &&
           same(find_combat_target(clone, origin, 1, 0, 40, protagonist, clones, true, false), npc),
           "Friendly Fire OFF must keep both protagonist and clone locks on NPCs.");
    expect(same(find_combat_target(protagonist, origin, 1, 0, 40, protagonist, clones, true, true), clone) &&
           same(find_combat_target(clone, origin, 1, 0, 40, protagonist, clones, true, true), protagonist),
           "Friendly Fire ON must allow both directions of targeting without self-lock.");
    expect(same(switch_aim_target_directional(npc, 1, clone, origin, 1, 0, 40,
                protagonist, clones, true, true), protagonist),
           "Directional target selection must include teammates with Friendly Fire ON.");
    Ref lock = protagonist;
    bool stickHeld = false;
    float dx = 0, dy = 0;
    expect(same(update_aim_lock(lock, stickHeld, clone, origin, 0, 0, 1, 0, 0, 1,
                40, protagonist, clones, false, true, false, true, dx, dy), npc),
           "Turning Friendly Fire OFF must invalidate a sticky teammate lock immediately.");
    animal = Ref{250, 1};
    const Ref nearbyNpc{251, 2};
    skinCandidates = {animal, nearbyNpc, npc, protagonist, clone};
    expect(same(find_combat_target(protagonist, origin, 1, 0, 40, protagonist, clones, true, false), nearbyNpc),
           "A nearby bird must not displace a human target.");
    expect(same(find_combat_target(protagonist, origin, 1, 0, 40, protagonist, clones, true, true), nearbyNpc),
           "At equal angles the closer NPC must beat a teammate even with Friendly Fire on.");
    // Mock peds lie on the X axis at 2, 4 and 8. Offset the shooter to separate their bearings.
    const Vec3 offset{0, -1, 0};
    expect(same(find_combat_target(protagonist, offset, 8 / std::sqrt(65.f), 1 / std::sqrt(65.f),
                40, protagonist, clones, true, true), npc),
           "A well-aligned NPC must beat a closer teammate inside the former priority cone.");
    expect(same(find_combat_target(protagonist, offset, 4 / std::sqrt(17.f), 1 / std::sqrt(17.f),
                40, protagonist, clones, true, true), clone),
           "A well-aligned teammate must also beat a closer NPC.");
    const Ref middleNpc{252, 3};
    skinCandidates.push_back(middleNpc);
    expect(same(switch_aim_target_directional(nearbyNpc, 1, protagonist, origin, 1, 0, 40,
                protagonist, clones, true, true), middleNpc),
           "Right cycling must visit the intervening NPC before the clone.");
    skinCandidates.pop_back();
    expect(same(find_combat_target(protagonist, origin, 1, 0, 2.4f, protagonist, clones, true, false, {}, false), animal),
           "The separate break-free search must still detect animal attacks.");
    lock = animal;
    expect(same(update_aim_lock(lock, stickHeld, protagonist, origin, 0, 0, 1, 0, 0, 1,
                40, protagonist, clones, false, true, false, true, dx, dy), nearbyNpc),
           "Sticky lock must discard a non-human target.");
    for (int i = 0; i < 3; ++i) {
        expect(same(update_aim_lock(lock, stickHeld, protagonist, origin, 0, 1, 1, 0, 0, 1,
                    40, protagonist, clones, false, true, true, true, dx, dy), clone),
               "A held stick must switch once to the next best target without cycling away.");
    }
    update_aim_lock(lock, stickHeld, protagonist, origin, 0, 0, 1, 0, 0, 1,
                    40, protagonist, clones, false, true, true, true, dx, dy);
    expect(same(update_aim_lock(lock, stickHeld, protagonist, origin, 0, 1, 1, 0, 0, 1,
                40, protagonist, clones, false, true, true, true, dx, dy), nearbyNpc),
           "A second flick must leave the clone and select the NPC in the same direction.");
    expect(same(switch_aim_target_directional(nearbyNpc, -1, protagonist, origin, 1, 0, 40,
                protagonist, clones, true, false), npc), "Manual cycling must skip animals.");
    for (float range : {42.f, 45.f}) {
        CloneKeyboardEdges keys;
        XInputState pads[4]{};
        bool connected[4]{};
        WinMmPadInfo joy[kMaxWinMmPads]{};
        constexpr int count = static_cast<int>(InputDevice::Count);
        bool jump[count]{}, vehicle[count]{}, weaponCycle[count]{}, interaction[count]{};
        auto press = [&](std::initializer_list<int> down) {
            const auto frame = keys.sample([&](int vk) { return std::find(down.begin(), down.end(), vk) != down.end(); });
            return read_device_input(InputDevice::Keyboard, pads, connected, joy, jump, vehicle,
                                     weaponCycle, interaction, frame);
        };
        auto cycle = [&](CloneInput in, bool ff) {
            return update_aim_lock(lock, stickHeld, clone, origin, in.aimRight, in.aimUp, 0, 1, 1, 0,
                                   range, protagonist, clones, false, true, ff, true, dx, dy, in.manualSwitchDir);
        };
        lock = nearbyNpc;
        auto e = press({kVkRButton, 'E'});
        expect(e.aim && !e.interactPressed && !clone_break_free_requested(e, false, true) &&
               same(cycle(e, true), protagonist), "Aiming E selects the next teammate without interacting.");
        expect(same(cycle(press({kVkRButton, 'E'}), true), protagonist) && !press({'E'}).interactPressed,
               "Holding E keeps the lock and releasing aim must not trigger pickup.");
        expect(same(cycle(press({kVkRButton, 'Q'}), true), nearbyNpc) &&
               same(cycle(press({kVkRButton, 'Q'}), true), nearbyNpc),
               "Q selects the previous NPC once per press.");
        expect(same(cycle(press({kVkC, 'E'}), false), npc),
               "Alternate aim with Friendly Fire off skips teammates.");
        press({});
        auto interact = press({'E'});
        expect(interact.interactPressed && !interact.manualSwitchDir &&
               clone_break_free_requested(interact, false, true) && !press({'E'}).interactPressed &&
               !press({kVkRButton, 'E'}).manualSwitchDir, "Interaction stays on the original E edge.");
        press({});
        auto grab = press({kVkRButton, 'E'});
        expect(clone_break_free_requested(grab, true, false) && !grab.manualSwitchDir && !grab.interactPressed,
               "Escaping a grab consumes aiming E even during the cooldown.");
        press({});
        auto shortcut = press({kVkCtrl, kVkRButton, 'E'});
        expect(!shortcut.aim && !shortcut.interactPressed && !shortcut.manualSwitchDir &&
               !press({kVkRButton, 'E'}).manualSwitchDir, "Releasing Ctrl must not synthesize E.");
        expect(!press({'Q'}).manualSwitchDir && !press({'Q', kVkRButton}).manualSwitchDir,
               "Q held before aiming must not switch.");
    }
    animal = {};
    skinCandidates = {protagonist, clone, npc};
    deadPed = protagonist;
    expect(same(find_combat_target(clone, origin, 1, 0, 40, protagonist, clones, true, true), npc),
           "Friendly Fire ON must still exclude dead targets.");
    deadPed = {};
    skinCandidates.assign(128, npc);
    expect(same(find_combat_target(protagonist, origin, 1, 0, 40, protagonist, clones, true, true), clone),
           "A crowded scene must not hide a clone outside the first 128 peds.");
    expect(is_live_clone_target(clone, clones) && !is_live_clone_target({clone.lo, 9}, clones),
           "Interaction overrides must match the entire clone reference.");
    removals.emplace_back(clones[0], Cleanup::Remove, 0);
    expect(!is_live_clone_target(clone, clones) &&
           same(find_combat_target(protagonist, origin, 1, 0, 40, protagonist, clones, true, true), npc),
           "Pending removal must exclude a clone from both targeting paths.");
    removals.clear();
    skinCandidates.clear();
}

void test_phone_camera() {
    using namespace coop_phone;
    using shvi::ui::Action;

    CameraEligibility eligibility{true, false, true, true};
    expect(eligibility.view(Mode::Overlay, false) == CameraView::Aerial, "The normal view allows Dynamic Camera with the phone closed.");
    eligibility.normalView = false;
    expect(eligibility.view(Mode::Overlay, true) == CameraView::Aerial, "An open overlay phone allows Dynamic Camera through a view transition.");
    expect(eligibility.view(Mode::Overlay, false) == CameraView::Native, "A view transition with the phone closed releases the camera.");
    expect(eligibility.view(Mode::Pause, true) == CameraView::Native && eligibility.view(Mode::Off, true) == CameraView::Native,
           "Only Overlay mode can keep the camera without a normal view.");
    eligibility.screenFadedIn = false;
    expect(eligibility.view(Mode::Overlay, true) == CameraView::Native, "A screen fade releases the camera even with an open overlay phone.");
    eligibility.screenFadedIn = true;
    eligibility.ready = false;
    expect(eligibility.view(Mode::Overlay, true) == CameraView::Native, "An open phone cannot bypass the other camera prerequisites.");

    CameraPolicy camera;
    auto decision = camera.update(Mode::Overlay, true, false, false, 0);
    expect(!decision.overlay && !decision.pause, "Closing the phone leaves Dynamic Camera in control.");
    decision = camera.update(Mode::Overlay, true, true, false, 0);
    expect(decision.overlay && !decision.pause, "An open phone starts trying to capture before pausing.");
    decision = camera.update(Mode::Overlay, true, true, false, 1000);
    expect(decision.overlay && !decision.pause, "Wait the full capture startup interval.");
    decision = camera.update(Mode::Overlay, true, true, true, 1001);
    expect(decision.overlay && !decision.pause, "A fresh capture keeps Dynamic Camera active.");
    decision = camera.update(Mode::Overlay, true, true, false, 4000);
    expect(decision.overlay && !decision.pause, "A missing capture starts a new grace interval.");
    decision = camera.update(Mode::Overlay, true, true, false, 5001);
    expect(!decision.overlay && decision.pause, "A missing capture pauses Dynamic Camera.");
    decision = camera.update(Mode::Overlay, true, true, true, 5200);
    expect(!decision.overlay && decision.pause, "A capture from gameplay camera must not oscillate the camera.");
    decision = camera.update(Mode::Overlay, true, false, false, 5300);
    expect(!decision.overlay && !decision.pause, "Closing after a fallback resumes Dynamic Camera.");
    decision = camera.update(Mode::Overlay, true, true, false, 5310);
    expect(decision.overlay && !decision.pause, "Reopening retries the overlay.");
    decision = camera.update(Mode::Overlay, false, true, false, 5500);
    expect(!decision.overlay && !decision.pause, "A deselected camera leaves the normal phone visible.");
    decision = camera.update(Mode::Pause, true, true, true, 5600);
    expect(!decision.overlay && decision.pause, "Pause Camera pauses immediately even if a capture exists.");
    decision = camera.update(Mode::Pause, true, false, false, 5700);
    expect(!decision.overlay && !decision.pause, "Pause Camera resumes when the phone closes.");
    decision = camera.update(Mode::Off, true, true, true, 5800);
    expect(!decision.overlay && !decision.pause, "Off leaves Dynamic Camera in control with the phone open.");

    CameraPolicy inCar;
    const CameraEligibility chaseView{true, true, true, true};
    expect(chaseView.view(Mode::Overlay, false) == CameraView::Native,
           "A shared car uses the native chase camera while the phone is closed.");
    const CameraEligibility phoneView{true, true, true, false};
    const auto openView = phoneView.view(Mode::Overlay, true);
    const bool eligibleWithPhone = openView != CameraView::Native;
    decision = inCar.update(Mode::Overlay, eligibleWithPhone, true, false, 100);
    expect(openView == CameraView::VehicleChase && decision.overlay && !decision.pause,
           "Opening the overlay phone uses the captured chase view and starts capture immediately.");
    decision = inCar.update(Mode::Overlay, eligibleWithPhone, true, false, 100 + kFallbackMs + 1);
    expect(!decision.overlay && decision.pause, "A missing capture restores the native phone camera inside a shared car.");
    decision = inCar.update(Mode::Overlay, eligibleWithPhone, true, true, 1200);
    expect(!decision.overlay && decision.pause, "A delayed capture must not switch the camera back during fallback.");
    const auto closedView = phoneView.view(Mode::Overlay, false);
    decision = inCar.update(Mode::Overlay, closedView != CameraView::Native, false, false, 1300);
    expect(closedView == CameraView::Native &&
           !decision.overlay && !decision.pause, "Closing the phone restores the shared-vehicle pause immediately.");
    decision = inCar.update(Mode::Overlay, eligibleWithPhone, true, true, 1400);
    expect(decision.overlay && !decision.pause, "Reopening the phone retries the overlay in the same car.");
    for (const auto mode : {Mode::Pause, Mode::Off}) {
        expect(chaseView.view(mode, true) == CameraView::Native,
               "Pause and Off keep the native driving camera even when the phone opens.");
    }

    const Vec3 north{0, 1, 0.1f}, east{1, 0, 0.1f};
    const auto pose = VehicleChasePose::capture({10, 20, 3}, north, {12, 14, 5}, {-0.2f, 0.1f, 0.3f}, 62.0f);
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.001f; };
    expect(pose && near(pose->back, 6) && near(pose->right, 2) && near(pose->height, 2) &&
           near(pose->relativeYaw, 0.3f) && pose->lookAheadHeight < 0,
           "Capture keeps the chase offset, yaw and downward pitch relative to the vehicle.");
    const auto initial = pose ? pose->track({10, 20, 3}, north) : std::nullopt;
    const auto turned = pose ? pose->track({30, 40, 4}, east) : std::nullopt;
    expect(initial && turned && near(initial->pose[3][0], 12) && near(initial->pose[3][1], 14) &&
           near(turned->pose[3][0], 24) && near(turned->pose[3][1], 38) && near(turned->pose[3][2], 6) &&
           near(turned->pose[1][0], initial->pose[1][1]) && near(turned->pose[1][1], -initial->pose[1][0]) &&
           near(turned->pose[1][2], std::sin(-0.2f)) && turned->fovDegrees == 62.0f,
           "The chase view follows translation and heading changes without changing pitch or FOV.");
    auto orbit = *pose;
    orbit.update_orbit(1.0f, -1.0f, 0.10f, true, false);
    const auto offCenter = orbit.track({10, 20, 3}, north);
    expect(offCenter && !near(offCenter->pose[3][0], initial->pose[3][0]) &&
           !near(offCenter->pose[3][2], initial->pose[3][2]) && offCenter->fovDegrees == initial->fovDegrees,
           "The driver can orbit in yaw and pitch while the chase view retains its FOV.");
    const float parkedYaw = orbit.orbitYaw;
    orbit.update_orbit(0.0f, 0.0f, 0.10f, false, false);
    expect(near(orbit.orbitYaw, parkedYaw), "A parked vehicle holds the driver's orbit.");
    for (int i = 0; i < 45; ++i) orbit.update_orbit(0.0f, 0.0f, 0.10f, true, false);
    expect(std::abs(orbit.orbitYaw) < 0.01f && std::abs(orbit.orbitPitch) < 0.01f,
           "An idle stick gradually recenters the chase view on the moving vehicle.");
    for (int i = 0; i < 10; ++i) orbit.update_orbit(0.0f, 0.0f, 0.10f, true, true);
    const auto rear = orbit.track({10, 20, 3}, north);
    expect(rear && rear->pose[3][1] > 20 && rear->pose[1][1] < 0,
           "Look Behind brings the camera in front of the vehicle and faces backward.");
    expect(!VehicleChasePose::capture({}, {0, 0, 1}, {}, {}, 62.0f),
           "A vehicle with no horizontal heading cannot produce a chase pose.");
    expect(!VehicleChasePose::capture({}, north, {0, -3.49f, 4}, {}, 62.0f) &&
           VehicleChasePose::capture({}, north, {0, -3.5f, 4}, {}, 62.0f).has_value(),
           "Reject the phone zoom inside 3.5 horizontal meters and accept the boundary.");
    if (initial) {
        auto predicted = *initial;
        extrapolate_coop_camera(predicted, 0.05f);
        expect(predicted.pose[3][0] == initial->pose[3][0] && predicted.pose[3][1] == initial->pose[3][1],
               "A stationary camera keeps its published position.");
        predicted.velocity[0] = 30.0f;
        predicted.velocity[1] = -10.0f;
        predicted.velocity[2] = 2.0f;
        extrapolate_coop_camera(predicted, -0.02f);
        expect(predicted.pose[3][0] == initial->pose[3][0], "A frame cannot extrapolate backward.");
        extrapolate_coop_camera(predicted, 0.025f);
        expect(near(predicted.pose[3][0], initial->pose[3][0] + 0.75f) &&
               near(predicted.pose[3][1], initial->pose[3][1] - 0.25f),
               "A render frame advances the chase pose by world velocity.");
        predicted.pose[3][0] = initial->pose[3][0];
        predicted.pose[3][1] = initial->pose[3][1];
        predicted.pose[3][2] = initial->pose[3][2];
        extrapolate_coop_camera(predicted, 0.2f);
        expect(near(predicted.pose[3][0], initial->pose[3][0] + 1.5f) &&
               near(predicted.pose[3][1], initial->pose[3][1] - 0.5f) &&
               near(predicted.pose[3][2], initial->pose[3][2] + 0.1f) &&
               predicted.pose[3][3] == 1.0f && predicted.fovDegrees == initial->fovDegrees,
               "Chase extrapolation clamps to 50 ms while preserving FOV and pose layout.");
    }

    const auto dir = std::filesystem::current_path() / ("phone-regression-" + std::to_string(now_ms()));
    expect(std::filesystem::create_directory(dir), "Create isolated phone preferences.");
    const auto path = dir / "coop.ini";
    const auto load = [&] { return parse(load_coop_setting(path, setting)); };
    expect(load() == Mode::Overlay && parse("invalid") == Mode::Overlay, "Overlay is the default phone mode.");
    std::ofstream(path) << "friendly_fire = on\n";
    coop_menu::View view{};
    view.cameraAvailable = view.hasClones = true;
    coop_menu::Menu menu;
    menu.Update(view);
    menu.Handle(Action::Open);
    for (int i = 0; i < 8; ++i) menu.Handle(Action::Down);
    for (const auto mode : {Mode::Overlay, Mode::Pause, Mode::Off}) {
        const auto layout = menu.Layout();
        const auto index = static_cast<unsigned>(mode);
        expect(view.phoneCameraMode == mode && std::any_of(layout.begin(), layout.end(), [&](const auto& item) {
            return item.text == labels[index];
        }), "Phone camera mode appears in the menu.");
        const auto command = menu.Handle(Action::Select);
        expect(command && command->operation == coop_menu::Operation::CyclePhoneCamera, "Select cycles phone camera modes.");
        view.phoneCameraMode = next(mode);
        menu.Update(view);
        expect(save_coop_setting(path, setting, keys[static_cast<unsigned>(view.phoneCameraMode)]) &&
               load() == view.phoneCameraMode && coop_setting_is(path, "friendly_fire", "on"),
               "All phone camera modes round-trip with existing settings.");
    }
    std::filesystem::remove(path);
    std::filesystem::remove(dir);
}

void test_controller_shortcuts() {
    using namespace coop_shortcuts;
    const std::array<std::uint16_t, 5> xbox{
        kXInputLeftShoulder | kXInputDpadLeft, kXInputRightShoulder | kXInputDpadLeft,
        kXInputLeftShoulder | kXInputDpadDown, kXInputRightShoulder | kXInputRightThumb,
        kXInputLeftThumb | kXInputRightThumb
    };
    const unsigned psButtons[]{1u << 4, 1u << 5, 1u << 4, (1u << 5) | (1u << 11), (1u << 10) | (1u << 11)};
    const unsigned psPov[]{27000, 27000, 18000, 0xffff, 0xffff};
    const auto dir = std::filesystem::current_path() / ("shortcuts-regression-" + std::to_string(now_ms()));
    expect(std::filesystem::create_directory(dir), "Create isolated shortcut preferences.");
    const auto path = dir / "coop.ini";
    std::ofstream(path) << "friendly_fire = on\n";
    expect(parse(load_coop_setting(path, setting)) == Menu::LbLeft && parse("invalid") == Menu::LbLeft,
           "Missing and invalid menu shortcut settings use LB/L1 + D-pad Left.");
    auto mode = Menu::LbLeft;
    for (std::size_t i = 0; i < presets.size(); ++i, mode = next(mode)) {
        expect(save_coop_setting(path, setting, preset(mode).key) &&
               parse(load_coop_setting(path, setting)) == mode && coop_setting_is(path, "friendly_fire", "on"),
               "Every shortcut round-trips without changing unrelated settings.");
        for (std::size_t j = 0; j < xbox.size(); ++j) {
            XInputState pads[4]{};
            const bool connected[4]{true};
            WinMmPadInfo winmm[kMaxWinMmPads]{};
            pads[0].Gamepad.wButtons = xbox[j];
            GamepadMenuPoller xboxPoll;
            expect(xboxPoll.poll(pads, connected, winmm, 1000, true, mode).toggleMenu == (i == j) &&
                   !xboxPoll.poll(pads, connected, winmm, 1050, true, mode).toggleMenu,
                   "Only the selected Xbox combo toggles the menu, on its rising edge.");
            const bool none[4]{};
            winmm[0].connected = true;
            winmm[0].state.dwButtons = psButtons[j];
            winmm[0].state.dwPOV = psPov[j];
            GamepadMenuPoller psPoll;
            expect(psPoll.poll(pads, none, winmm, 1000, true, mode).toggleMenu == (i == j) &&
                   !psPoll.poll(pads, none, winmm, 1050, true, mode).toggleMenu,
                   "Only the selected PlayStation combo toggles the menu, on its rising edge.");
        }
        for (const bool usePs : {false, true}) {
            XInputState pads[4]{};
            const bool connected[4]{!usePs};
            WinMmPadInfo winmm[kMaxWinMmPads]{};
            winmm[0].connected = usePs;
            winmm[0].state.dwPOV = 27000;
            pads[0].Gamepad.wButtons = kXInputLeftShoulder | kXInputRightThumb | xbox[std::min(i, xbox.size() - 1)];
            winmm[0].state.dwButtons = (1u << 4) | (1u << 11) | psButtons[std::min(i, xbox.size() - 1)];
            GamepadMenuPoller poller;
            const auto ev = poller.poll(pads, connected, winmm, 1000, true, mode);
            expect(ev.toggleCamera && !ev.toggleMenu &&
                   !poller.poll(pads, connected, winmm, 1050, true, mode).toggleCamera,
                   "LB/L1 + R3 toggles only the camera and only on the rising edge.");
            const auto buttons = device_shortcuts(usePs ? InputDevice::Joy0 : InputDevice::Pad0, pads, connected, winmm);
            expect(!buttons.shoulder_available(mode) && !buttons.look_behind(),
                   "The camera combo suppresses driver shooting and Look Behind.");
        }
    }
    const auto lb = shortcut_buttons(kXInputLeftShoulder);
    const auto r3 = shortcut_buttons(kXInputRightThumb);
    const auto menu = shortcut_buttons(static_cast<std::uint16_t>(kXInputLeftShoulder | kXInputDpadLeft));
    expect(mode == Menu::LbLeft && lb.shoulder_available(mode) && !menu.shoulder_available(mode) && r3.look_behind(),
           "On the default preset, LB shoots, LB + Left opens the menu and R3 looks behind.");
    std::filesystem::remove(path);
    std::filesystem::remove(dir);
}

void test_vehicle_combat() {
    const auto is_suppressed = [](std::uint32_t control) {
        return std::find(std::begin(kPassengerCombatControls), std::end(kPassengerCombatControls), control) !=
            std::end(kPassengerCombatControls);
    };
    expect(!is_suppressed(0xB6F3E4FEu) && !is_suppressed(0x482560EEu),
           "Passenger combat leaves VEH_GUN_LR and VEH_GUN_UD available for driver look.");
    using coop_shortcuts::driver_combat;
    using coop_shortcuts::Menu;
    const auto input = [](std::uint16_t keys) {
        return driver_combat(shortcut_buttons(keys), Menu::LbLeft, false, false, false,
                             (keys & (kXInputRightShoulder | kXInputA)) != 0, true);
    };
    const auto aim = input(kXInputLeftShoulder);
    const auto rb = input(kXInputLeftShoulder | kXInputRightShoulder);
    const auto b = input(kXInputLeftShoulder | kXInputB | kXInputA);
    expect(aim.aim && !aim.fire && rb.aim && rb.fire && !rb.handbrake &&
           b.fire && b.handbrake && input(kXInputRightShoulder).handbrake,
           "LB aims, LB+RB/B fires, and handbrake uses A while aiming.");
    JoyInfoEx sony{};
    sony.dwButtons = (1u << 4) | (1u << 2);
    sony.dwPOV = 0xFFFF;
    expect(driver_combat(shortcut_buttons(sony), Menu::LbLeft, false, false, false, false, true).fire,
           "PlayStation L1+Circle fires.");
    expect(!input(kXInputLeftShoulder | kXInputDpadLeft).aim &&
           !input(kXInputLeftShoulder | kXInputRightThumb | kXInputRightShoulder).fire,
           "The menu and camera combos do not shoot.");
    const auto rmb = driver_combat({}, Menu::LbLeft, true, true, false, false, true);
    const auto lmb = driver_combat({}, Menu::LbLeft, true, false, true, true, true);
    expect(rmb.aim && !rmb.fire && !lmb.aim && lmb.fire && lmb.handbrake,
           "Keyboard aim, fire and handbrake are independent.");

    const Ref player{90, 0}, ownCar{91, 0}, otherCar{93, 0};
    const Ref cabin{51, 1}, driver{52, 3}, pedestrian{53, 6};
    skinCandidates = {cabin, driver, pedestrian};
    pedVehicles = {{cabin, ownCar}, {driver, otherCar}};
    Ref lock = cabin;
    bool held = false;
    float dx = 0, dy = 0;
    expect(same(update_aim_lock(lock, held, player, {}, 0, 0, 1, 0, 0, 1, 45,
                    player, {}, false, false, true, false, dx, dy, 0, ownCar), pedestrian),
           "A cabin lock is cleared and a nearby pedestrian outranks a nearby vehicle occupant.");
    expect(same(update_aim_lock(lock, held, player, {}, 0, 0, 1, 0, 1, 0, 45,
                    player, {}, false, false, true, false, dx, dy, 1, ownCar), driver),
           "Directional switching reaches another vehicle while skipping the shooter's vehicle.");
    const Ref leftPed{54, 7}, offScreen{55, 11};
    skinCandidates = {offScreen, driver, leftPed, cabin, pedestrian};
    lock = driver;
    expect(same(update_aim_lock(lock, held, player, {}, 0, 0, 1, 0, 1, 0, 45,
                    player, {}, false, false, true, false, dx, dy, 1, ownCar, true), leftPed),
           "Screen-space switching starts at the leftmost visible pedestrian, ignoring car occupants.");
    expect(same(update_aim_lock(lock, held, player, {}, 0.9f, 0, 1, 0, 1, 0, 45,
                    player, {}, false, false, true, false, dx, dy, 0, ownCar, true), pedestrian),
           "A right-stick flick selects the next pedestrian in projected screen order.");
    expect(same(update_aim_lock(lock, held, player, {}, 0.9f, 0, 1, 0, 1, 0, 45,
                    player, {}, false, false, true, false, dx, dy, 0, ownCar, true), pedestrian),
           "A held stick preserves the choice instead of cycling or reacquiring the car occupant.");
    pedVehicles.clear();
    skinCandidates.clear();
    emit_bullet_ray(player, joaat("WEAPON_PISTOL"), {0, 0, 0.5f}, {8, 0, 0.5f},
                    true, false, true, true, ownCar);
    expect(same(bulletIgnored, ownCar) && !valid(shotOwners.back()) &&
           std::abs(shotStart.x - 2.10f) < 0.001f && shotEnd.x == 8.0f,
           "A seated shot starts outside the bodywork, ignores the car, and ends at the selected aim point.");
    shotOwners.clear();

    const auto& first = kCloneLoadouts[1];
    const auto& second = kCloneLoadouts[2];
    const auto unarmed = joaat("WEAPON_UNARMED");
    expect(resolve_passenger_firearm(player, unarmed, first.fallbackWeaponHash, true, true) == first.fallbackWeaponHash,
           "A seated unarmed reading falls back to the remembered gun.");
    bestWeapon = second.fallbackWeaponHash;
    expect(resolve_passenger_firearm(player, unarmed, first.fallbackWeaponHash, true, true) == bestWeapon,
           "Best owned gun takes precedence over the remembered fallback.");
    vehicleWeapon = first.fallbackWeaponHash;
    expect(resolve_passenger_firearm(player, unarmed, second.fallbackWeaponHash, true, true) == vehicleWeapon &&
           resolve_passenger_firearm(player, second.fallbackWeaponHash, 0, true, true) == second.fallbackWeaponHash,
           "Current firearm, then vehicle firearm, take precedence.");
    const auto stickyBomb = joaat("WEAPON_STICKYBOMB");
    bestWeapon = vehicleWeapon = 51; // The mock weapon classified as a gun.
    const auto throwableFallback = resolve_passenger_firearm(player, stickyBomb, 51, true, true, true);
    PlayerShotOrigin origin{false, false};
    std::uint64_t lastShot = 0;
    fire_assisted_bullet(origin, player, throwableFallback, {8, 0, 0.5f}, lastShot, 1000, false, true, false);
    expect(!seated_firearm_fallback(stickyBomb) && !throwableFallback && shotOwners.empty() && !lastShot,
           "An explicitly equipped sticky bomb never selects a gun or dispatches a phantom shot.");
    bestWeapon = vehicleWeapon = equipped = 0;

    CloneSlot clone{};
    clone.actor = {94, 0};
    const auto grant = [&](std::uint32_t hash) {
        set_clone_weapon(clone, hash, 1000, true, true, false, false, false, false, false, true, false, false);
    };
    grant(first.loadoutHash);
    grant(second.loadoutHash);
    expect(clone.arsenal.size() == 2 && equipped == second.fallbackWeaponHash,
           "Granting B preserves A after the engine replaces the collection.");
    cycle_clone_weapon(clone, true, false, true, true, false, false, true, false, 1100);
    expect(activeMockCollection == first.loadoutHash && equipped == first.fallbackWeaponHash,
           "Driving cycle wraps to A and reloads A's collection.");
    cycle_clone_weapon(clone, true, false, true, true, false, false, true, false, 1200);
    expect(activeMockCollection == second.loadoutHash && equipped == second.fallbackWeaponHash,
           "Driving cycle reapplies B after A.");
    grant(unarmed);
    expect(equipped == unarmed && clone.arsenal.size() == 2, "Unarmed keeps the arsenal intact.");
    equipped = activeMockCollection = 0;
}

void test_keyboard_input() {
    using Slot = coop_keyboard::WeaponSlot;
    CloneKeyboardEdges keys;
    const auto press = [&](std::initializer_list<int> down) {
        return keys.sample([&](int vk) { return std::find(down.begin(), down.end(), vk) != down.end(); });
    };
    auto in = press({'Q'});
    expect(in.coverPressed && !in.manualSwitchDir && !press({'Q'}).coverPressed, "Q takes cover once per press.");
    press({});
    in = press({kVkRButton, 'Q'});
    expect(!in.coverPressed && in.manualSwitchDir == -1 && in.aim && in.mouseAim, "Q still switches targets while aiming.");
    press({});
    in = press({kVkC});
    expect(in.aim && !in.mouseAim, "C keeps the automatic lock.");
    in = press({kVkLButton});
    expect(!in.aim && in.mouseAim, "Shooting from the hip goes to the cursor.");
    press({});
    in = press({'4'});
    expect(in.weaponSlot == Slot::Shotgun && press({'4'}).weaponSlot == Slot::None, "A number key selects once per press.");
    expect(press({'4', '2'}).weaponSlot == Slot::Pistol, "A second number works while the first is still down.");
    press({});
    expect(press({'R'}).reloadPressed && !press({'R'}).reloadPressed, "R reloads once per press.");
    press({});
    in = press({kVkCtrl, '3', 'Q', 'R'});
    expect(in.weaponSlot == Slot::None && !in.coverPressed && !in.reloadPressed, "Ctrl shortcuts do not reach the character.");
    in = press({'3', 'Q', 'R'});
    expect(in.weaponSlot == Slot::None && !in.coverPressed && !in.reloadPressed, "Releasing Ctrl first does not replay them.");
}

void test_key_bindings() {
    using Key = coop_keyboard::Action;
    using Slot = coop_keyboard::WeaponSlot;
    expect(coop_keyboard::parse_key("k") == 'K' && coop_keyboard::parse_key("Mouse4") == 0x05 &&
           coop_keyboard::parse_key("SPACE") == kVkSpace, "Key names ignore case.");
    expect(!coop_keyboard::parse_key("ctrl") && !coop_keyboard::parse_key("4") && !coop_keyboard::parse_key("") &&
           !coop_keyboard::parse_key("banana"), "Reserved and unknown keys are refused.");
    CloneKeyboardEdges keys;
    const auto press = [&](std::initializer_list<int> down) {
        return keys.sample([&](int vk) { return std::find(down.begin(), down.end(), vk) != down.end(); });
    };
    const auto bind = [&](Key key, const char* name) { return keys.bindings.set(static_cast<std::size_t>(key), name); };
    expect(bind(Key::Jump, "j") && bind(Key::Cover, "mouse4") && !bind(Key::Reload, "nope"), "Bindings load by name.");
    expect(press({'J'}).jumpDown && !press({kVkSpace}).jumpDown && press({0x05}).coverPressed && !press({'Q'}).coverPressed &&
           press({'R'}).reloadPressed, "A new key replaces the default, and a bad name keeps it.");
    press({});
    expect(press({'Q', kVkRButton}).manualSwitchDir == -1, "Actions that share a default key move separately.");
    press({});
    press({kVkCtrl});
    expect(press({}).crouchPressed, "Tapping Ctrl crouches.");
    press({kVkCtrl});
    press({kVkCtrl, '6'});
    expect(!press({}).crouchPressed, "A Ctrl shortcut does not.");
    expect(press({'Z'}).crouchPressed && !press({'Z'}).crouchPressed, "Z crouches once per press.");
    expect(press({0x04}).markPressed && !press({0x04}).markPressed, "The middle mouse button marks once per press.");
    expect(press({'V'}).talkPressed && !press({'V'}).talkPressed && press({'B'}).insultPressed, "V talks and B insults, once per press.");
    const auto moving = press({kVkCtrl, 'W', kVkF});
    expect(moving.moveFwd == 1.0f && !moving.vehicleDown, "Ctrl keeps movement and holds back everything else.");
    expect(press({kVkTab}).nextWeaponDown && !press({kVkTab, kVkAlt}).nextWeaponDown, "Alt+Tab is not a weapon change.");
    for (std::size_t i = 0; i < coop_keyboard::defaults.size(); ++i) {
        const auto& binding = coop_keyboard::defaults[i];
        expect(binding.setting && binding.label && coop_keyboard::key_name(binding.key) != "?",
               "Every action needs a setting, a label and a printable default key.");
    }

    // The wheel becomes one cycle press with a direction.
    XInputState pads[4]{};
    bool connected[4]{};
    WinMmPadInfo joy[kMaxWinMmPads]{};
    constexpr int count = static_cast<int>(InputDevice::Count);
    bool jump[count]{}, vehicle[count]{}, cycle[count]{}, interaction[count]{};
    KeyboardFrame frame{};
    frame.wheel = 2;
    auto in = read_device_input(InputDevice::Keyboard, pads, connected, joy, jump, vehicle, cycle, interaction, frame);
    expect(in.weaponCyclePressed && in.weaponStep == -1, "Wheel up steps back.");
    frame.wheel = -1;
    in = read_device_input(InputDevice::Keyboard, pads, connected, joy, jump, vehicle, cycle, interaction, frame);
    expect(in.weaponCyclePressed && in.weaponStep == 1, "Wheel down steps forward.");

    for (const auto& weapon : coop_weapons::catalog) {
        expect(coop_weapons::find(weapon.hash) == &weapon && weapon.slot != Slot::None && weapon.slot != Slot::Unarmed,
               "The weapon list has no duplicates and no missing number key.");
    }

    coop_keyboard::HoldKey hold;
    using Step = coop_keyboard::HoldKey::Step;
    expect(hold.update(true, 1000, 700) == Step::Started && hold.update(true, 1600, 700) == Step::Holding &&
           hold.update(true, 1700, 700) == Step::Completed && hold.update(true, 9000, 700) == Step::Idle &&
           hold.update(false, 9010, 700) == Step::Idle && hold.update(true, 9020, 700) == Step::Started,
           "A hold completes once and needs a release.");

    coop_keyboard::HitMarker marker;
    marker.aim_at(1, 2, 200);
    marker.sample(150, false, false, 1000);
    expect(!marker.hitUntilMs, "Damage from someone else does not mark the crosshair.");
    marker.sample(120, false, true, 1100);
    expect(marker.hitUntilMs > 1100 && !marker.killUntilMs, "A hit marks the crosshair.");
    marker.sample(0, true, true, 1200);
    expect(marker.killUntilMs > 1200 && !marker.tracking(), "A kill marks it once.");
    marker.aim_at(1, 3, 200);
    expect(marker.tracking(), "The next target starts fresh.");
}

void test_keyboard_traversal() {
    KeyboardMock mock;
    keyboardMock = &mock;
    const TraversalNatives natives{true, true, true, true, true, true, true, true};
    using Tasks = std::vector<std::string>;
    CloneSlot c{};
    c.actor = {97, 1};
    CloneInput idle{};
    const auto tick = [&](const CloneInput& in, Vec3 pos, float dx, float dy, bool steering, std::uint64_t now) {
        return update_traversal_and_cover(c, in, pos, dx, dy, steering, natives, true, now);
    };

    // Open ground, holding D: face right first, then jump, then hands off until landing.
    start_traversal(c, {0, -20, 0}, 1, 0, true, false, natives, true, 1000);
    expect(mock.tasks == Tasks{"jump"} && std::fabs(mock.heading - wrap_rad(-kPi / 2)) < 0.001f,
           "A jump must launch in the direction of the held keys.");
    mock.traversing = true;
    expect(tick(idle, {1, -20, 1}, 1, 0, true, 1400) && tick(idle, {3, -20, 1}, 1, 0, true, 2100),
           "Walking must not replace a jump in the air.");
    mock.traversing = false;
    expect(!tick(idle, {4, -20, 0}, 1, 0, true, 2200) && !tick(idle, {4, -20, 0}, 1, 0, true, 2210),
           "Movement returns on landing.");

    // A wall ahead: climb, and keep hold of it for longer than a jump.
    mock.tasks.clear();
    start_traversal(c, {0, 0, 0}, 0, 1, true, false, natives, true, 5000);
    mock.traversing = true;
    expect(mock.tasks == Tasks{"climb"} && tick(idle, {}, 0, 1, true, 5400) && tick(idle, {}, 0, 1, true, 9500),
           "Space in front of an obstacle climbs without being interrupted.");
    mock.traversing = false;
    expect(!tick(idle, {}, 0, 1, true, 9600), "Movement returns after the climb.");

    // The engine finds nothing to climb: jump instead.
    mock.tasks.clear();
    start_traversal(c, {0, 0, 0}, 0, 1, true, false, natives, true, 12000);
    expect(tick(idle, {}, 0, 1, true, 12100) && mock.tasks == Tasks{"climb"} &&
           tick(idle, {}, 0, 1, true, 12310) && mock.tasks == (Tasks{"climb", "jump"}),
           "An unclimbable wall falls back to a jump.");
    expect(!tick(idle, {}, 0, 1, true, 12700), "The fallback jump ends.");

    // Even if the line test never reports anything, being stuck is enough to climb.
    mock.probesHit = false;
    mock.tasks.clear();
    for (std::uint64_t now = 15000; now <= 15600; now += 16) c.push.update({0, 0.9f}, {0, 1}, now);
    start_traversal(c, {0, 0.9f, 0}, 0, 1, true, false, natives, true, 15600);
    expect(mock.tasks == Tasks{"climb"}, "Pushing against something climbs it.");
    c.traversal = {};
    for (std::uint64_t now = 16000; now <= 16600; now += 16) {
        c.push.update({0, static_cast<float>(now - 16000) * 0.004f}, {0, 1}, now);
    }
    expect(!c.push.blocked(16600), "Running freely is not pushing.");
    c.push.update({0, 2.4f}, {0, 1}, 30000);
    expect(!c.push.blocked(30000), "A long pause is not pushing.");

    // Cover.
    mock.probesHit = true;
    mock.tasks.clear();
    CloneInput q{};
    q.coverPressed = true;
    g_engineCoverFails = g_engineCoverWorks = 0;
    expect(tick(q, {0, 0, 1}, 0, 1, false, 40000) && c.cover.active && mock.tasks == Tasks{"cover"} &&
           std::fabs(mock.coverAt.y - 0.65f) < 0.001f && c.cover.into.y > 0.99f, "Q goes to the wall in front.");
    expect(tick(idle, {0, 0.6f, 1}, 0, 1, false, 40100) && tick(idle, {0, 0.6f, 1}, 0, 1, true, 41000) && c.cover.active,
           "Holding W into the wall stays in cover.");
    CloneInput aim{};
    aim.aim = true;
    expect(!tick(aim, {0, 0.6f, 1}, 0, 1, false, 41100) && c.cover.active, "Aiming steps out of cover.");
    expect(tick(idle, {0.5f, 0.6f, 1}, 0, 1, false, 42000) && c.cover.active && mock.tasks == (Tasks{"cover", "cover"}),
           "Releasing aim goes back behind the same wall.");
    expect(tick(idle, {0, 0.6f, 1}, 0, -1, true, 43000) && c.cover.active, "A brief tap does not leave cover.");
    expect(tick(idle, {0, 0.6f, 1}, 0, -1, true, 43200) && !c.cover.active && mock.tasks.back() == "clear",
           "Walking away leaves cover.");
    expect(tick(q, {0, 0, 1}, 0, -1, false, 44000) && c.cover.active && c.cover.into.y > 0.99f,
           "Q finds the wall behind the character.");
    expect(tick(q, {0, 0.6f, 1}, 0, -1, false, 45000) && !c.cover.active, "Q again leaves cover.");
    tick(q, {0, 0, 1}, 0, 1, false, 46000);
    CloneInput jump{};
    jump.jumpPressed = true;
    expect(c.cover.active && !tick(jump, {0, 0.6f, 1}, 0, 1, false, 47000) && !c.cover.active, "Space leaves cover and jumps.");
    // Along the wall.
    tick(q, {0, 0, 1}, 0, 1, false, 47500);
    const auto covers = std::count(mock.tasks.begin(), mock.tasks.end(), "cover");
    expect(tick(idle, {0, 0.6f, 1}, 1, 0, true, 47600) && c.cover.active && c.cover.sliding && c.cover.manual && c.cover.slide.x > 0.9f && c.crouch.on, "Keys along the wall go along it, low.");
    expect(tick(idle, {1.2f, 0.6f, 1}, 1, 0, true, 47700) && c.cover.active && std::fabs(c.coverPos.x - 1.2f) < 0.01f, "And the cover comes along.");
    expect(tick(idle, {1.2f, 0.6f, 1}, 1, 0, false, 47800) && !c.cover.sliding && tick(idle, {1.2f, 0.6f, 1}, 1, 0, false, 48200) && !c.cover.manual &&
           std::count(mock.tasks.begin(), mock.tasks.end(), "cover") == covers + 1, "Standing still again it is the game's own cover.");
    mock.probesHit = false;
    expect(tick(idle, {1.2f, 0.6f, 1}, 1, 0, true, 48400) && c.cover.atEdge && !c.cover.sliding && c.cover.active, "Where the wall ends he stops.");
    mock.probesHit = true;
    tick(q, {1.2f, 0.6f, 1}, 0, 1, false, 48900);
    expect(!c.cover.active, "Q leaves.");
    tick(q, {0, 0, 1}, 0, 1, false, 48950);
    expect(c.cover.active && !tick(idle, {60, 0, 1}, 0, 1, false, 49000) && !c.cover.active, "Being moved away drops cover.");
    expect(!tick(q, {0, -30, 1}, 0, 1, false, 50000) && !c.cover.active && c.notice == "No cover here",
           "Open ground says so instead of freezing the character.");
    keyboardMock = nullptr;
}

void test_keyboard_movement() {
    expect(keyboard_walk_reach(1.0f, false) == 4.5f && keyboard_walk_reach(2.0f, false) == 4.5f,
           "Walking and jogging keep the goal that is known to work next to obstacles.");
    expect(keyboard_walk_reach(3.0f, false) > 7.0f * 0.34f + 8.0f && keyboard_walk_reach(3.0f, true) == 4.5f,
           "A sprint has room to run until the next refresh, and gives up on it when stuck.");

    coop_keyboard::SprintBoost boost;
    expect(!boost.update(true, true, 1000) && !boost.update(true, true, 5000) && !boost.update(false, false, 5010),
           "A real sprint is left alone.");
    expect(!boost.update(true, false, 6000) && !boost.update(true, false, 6800) &&
           boost.update(true, false, 6900) == 1.3f && boost.update(true, true, 7000) == 1.3f &&
           boost.update(false, false, 7100) == 1.0f && !boost.update(false, false, 7200),
           "A jog that never becomes a sprint is sped up, then restored once.");
}

void test_keyboard_fallbacks() {
    using Slot = coop_keyboard::WeaponSlot;
    using Mode = coop_keyboard::WalkTrial::Mode;
    using coop_keyboard::Point;
    // Walking: speeds along the keys for each mode, and which one is left in use.
    const auto walk = [](float relative, float path) {
        coop_keyboard::WalkTrial trial;
        trial.mode = Mode::Relative;
        for (int hold = 0; hold < 3; ++hold) {
            Point at{};
            trial.stop();
            for (std::uint64_t now = 1000; now < 4000; now += 16) {
                trial.update(at, {0, 1}, now);
                const auto mode = trial.current();
                at.y += 0.016f * (mode == Mode::Relative ? relative : path);
            }
        }
        return trial;
    };
    expect(coop_keyboard::WalkTrial{}.mode == Mode::Path, "Walking starts with the task that is known to work.");
    expect(walk(4, 4).mode == Mode::Relative && walk(4, 4).proven, "A direct task that works is kept.");
    expect(walk(0, 4).mode == Mode::Path, "A direct task that does not move is dropped.");
    expect(walk(0, 0).mode == Mode::Relative, "A wall says nothing about the task.");
    {
        auto slow = walk(0, 4); // Dropped, then tried again later.
        Point at{};
        slow.stop();
        for (std::uint64_t now = 20000; now < 23000; now += 16) {
            slow.update(at, {0, 1}, now);
            at.y += 0.064f;
        }
        expect(slow.mode == Mode::Relative && slow.proven, "The direct task gets another try, and stays once it works.");
        coop_keyboard::WalkTrial turning;
        turning.mode = Mode::Relative;
        at = {};
        for (std::uint64_t now = 1000; now < 3000; now += 16) {
            turning.update(at, {0, 1}, now);
            if (now > 1600) at.y += 0.05f;
        }
        expect(turning.mode == Mode::Relative && !turning.dropped, "Half a second of turning around is no reason to drop it.");
        coop_keyboard::WalkTrial off;
        for (std::uint64_t now = 1000; now < 60000; now += 100) off.update({}, {0, 1}, now);
        expect(off.mode == Mode::Path, "Switched off stays off.");
    }

    coop_keyboard::WarpGuard warp;
    bool jumped = false;
    Point runner{};
    for (std::uint64_t now = 1000; now < 3000; now += 33, runner.y += 0.033f * 9.0f) jumped |= warp.update(runner, now);
    expect(!jumped, "A sprint is not a teleport.");
    expect(warp.update({runner.x, runner.y + 14.0f}, 3010) && warp.last.y < runner.y + 1.0f,
           "A jump to the goal is noticed, and the spot before it is kept.");
    warp.reset();
    expect(!warp.update({500, 500}, 3020), "A teleport the player asked for is not counted.");

    coop_keyboard::DetourGuard guard;
    Point at{};
    bool held = false;
    for (std::uint64_t now = 1000; now < 2500; now += 16) {
        held |= guard.update(at, {0, 1}, now);
        at.y += 0.06f;
    }
    expect(!held, "Walking where the keys point is not a detour.");
    guard.reset();
    std::uint64_t heldAt = 0;
    for (std::uint64_t now = 1000; now < 2500 && !heldAt; now += 16) {
        if (guard.update(at, {0, 1}, now)) heldAt = now;
        at.x += 0.06f;
    }
    expect(heldAt >= 1500 && heldAt < 2100, "Sliding sideways is stopped, after time to turn around.");

    // Crouching: go through the ways until the head comes down.
    using Method = coop_keyboard::Crouch::Method;
    const auto crouch = [](Method works) {
        coop_keyboard::Crouch state;
        state.set(true, 0.7f, 1000);
        float head = 0.7f;
        for (std::uint64_t now = 1000; now < 6000; now += 16) {
            if (state.update(head, false, now) == works && works != Method::None) head = 0.4f;
        }
        return state;
    };
    expect(crouch(Method::MotionState).method == Method::MotionState && crouch(Method::MotionState).proven &&
           crouch(Method::Duck).method == Method::Duck && crouch(Method::Duck).proven, "The way that lowers the head is kept.");
    expect(!crouch(Method::None).on && !crouch(Method::None).proven, "Give up cleanly when nothing works.");

    KeyboardMock mock;
    keyboardMock = &mock;
    const std::uint32_t pistol = 0x5875B5DCu, shotgun = 0xA4C51AAEu, otherShotgun = 0xF238661Cu;
    const EquipNatives natives{true, true, true, true, true};
    CloneSlot c{};
    c.actor = {96, 1};
    c.armed = true;
    c.arsenal = {{0xC9EF4BC7u, pistol}, {0x301C9F50u, shotgun}};
    std::uint64_t now = 1000;
    const auto settle = [&] {
        for (int i = 0; i < 400 && c.equip.active; ++i) update_equip(c, natives, now += 16);
    };
    const auto select = [&](Slot slot) {
        select_clone_weapon_slot(c, slot, true, false, true, true, false, false, true, now += 16, true);
        settle();
    };
    mock.holding = pistol;
    select(Slot::Shotgun);
    expect(mock.holding == shotgun && c.lastEquippedWeapon == shotgun && !c.equip.active, "A weapon that draws is confirmed.");
    expect(!c.pendingEquipUntilMs, "The request is not repeated every tick.");
    mock.holding = pistol;
    mock.refuses = shotgun;
    mock.setCalls = 0;
    mock.onGrant = [&] { mock.groupBest = otherShotgun; };
    select(Slot::Shotgun);
    expect(mock.holding == otherShotgun && c.lastEquippedWeapon == otherShotgun && mock.setCalls < 8,
           "A missing weapon is granted again, and whatever shotgun it brings is used.");
    mock.holding = pistol;
    mock.groupBest = 0;
    mock.onGrant = nullptr;
    c.arsenal = {{0xC9EF4BC7u, pistol}, {0x301C9F50u, shotgun}};
    select(Slot::Shotgun);
    expect(mock.holding == pistol && c.lastEquippedWeapon == pistol && c.notice.find("not available") != std::string::npos,
           "A weapon that never draws is reported, and the real one stays in use.");
    mock.refuses = joaat("WEAPON_UNARMED");
    select(Slot::Unarmed);
    expect(c.fists, "Fists stay chosen even if the gun is still in hand.");

    // Fists.
    const Ref player{96, 9}, foe{96, 3};
    const std::vector<CloneSlot> clones{c};
    const BrawlNatives brawl{true, true, true, true, true};
    skinCandidates = {foe};
    mock.peds = {{c.actor, {0, 0, 0}}, {foe, {0, 1.2f, 0}}};
    mock.tasks.clear();
    const auto fight = [&](bool swing, bool steering, std::uint64_t at) {
        return update_brawl(c, swing, steering, {0, 0, 0}, 0, 1, player, clones, false, false, false, brawl, 0, at);
    };
    expect(fight(true, false, 50000) && fight(false, false, 50100) && mock.damage == 0 && fight(false, false, 50300) &&
           mock.damage == 18 && fight(false, false, 50400) && mock.damage == 18, "One click lands one punch.");
    expect(fight(true, false, 50500) && std::count(mock.tasks.begin(), mock.tasks.end(), "fight") == 1,
           "Another click keeps the same fight going.");
    mock.enemyHealth -= 10;
    fight(false, false, 50900);
    expect(mock.damage == 18, "A punch the engine landed is not counted twice.");
    expect(fight(false, true, 51100) && valid(c.brawl.target), "The last swing plays out before its task goes.");
    expect(!fight(false, true, 51250) && !valid(c.brawl.target), "Walking away ends the fight.");
    mock.peds[1].second = {0, 9, 0};
    expect(!fight(true, false, 60000) && c.notice == "Nobody in reach", "Punching air says so.");
    skinCandidates.clear();

    // Cover the engine ignores.
    const TraversalNatives moves{true, true, true, true, true, true, true, true, true, true};
    c = {};
    c.actor = {97, 1};
    mock.tasks.clear();
    CloneInput q{}, idle{};
    q.coverPressed = true;
    const auto cover = [&](const CloneInput& in, std::uint64_t at) {
        return update_traversal_and_cover(c, in, {0, 0.4f, 1}, 0, 1, false, moves, true, at, 0.7f);
    };
    expect(cover(q, 70000) && !c.cover.manual && cover(idle, 70700) && !c.cover.manual && cover(idle, 70900) &&
           c.cover.manual && c.crouch.on, "Ignored cover turns into crouching at the wall.");
    expect(cover(q, 72000) && !c.cover.active && !c.crouch.on && cover(q, 73000) && !c.cover.manual,
           "Q leaves it, and the next wall gets its chance again.");
    g_engineCoverFails = 3, g_engineCoverWorks = 0;
    expect(cover(q, 74000) && !c.cover.active && cover(q, 75000) && c.cover.manual, "Only when it never works is the game no longer asked.");
    g_engineCoverFails = g_engineCoverWorks = 0;
    keyboardMock = nullptr;
}

void test_mouse_aim() {
    KeyboardMock mock;
    keyboardMock = &mock;
    const Ref player{98, 1}, foeNear{98, 3}, foeFar{98, 4}, foeSide{98, 5};
    CloneSlot c{};
    c.actor = {98, 2};
    const std::vector<CloneSlot> clones{c};
    const Vec3 self{2, 1, 0};
    mock.peds = {{player, {-3, 0, 0}}, {c.actor, self}, {foeNear, {2, 6, 0}}, {foeFar, {2, 14, 0}}, {foeSide, {8, 1, 0}}};
    skinCandidates = {player, c.actor, foeNear, foeFar, foeSide};
    const auto cursor_on = [](Vec3 at) {
        coop_input::Cursor cursor{0, 0, 16.0f / 9.0f};
        KeyboardMock::project(at, cursor.x, cursor.y);
        return std::optional{cursor};
    };
    // The direction must be right all around the character and at any distance.
    for (int i = 0; i < 16; ++i) {
        for (const float distance : {1.5f, 4.0f, 7.0f}) {
            const float angle = static_cast<float>(i) * kPi / 8.0f;
            const auto aim = resolve_mouse_aim(cursor_on({self.x + std::cos(angle) * distance, self.y + std::sin(angle) * distance, 0}),
                                               self, 0, 1, 1, 0);
            const float dot = aim ? aim->dx * std::cos(angle) + aim->dy * std::sin(angle) : -1.0f;
            expect(dot > std::cos(3.0f * kPi / 180.0f), "The character must aim at the spot under the cursor.");
        }
    }
    expect(!resolve_mouse_aim(cursor_on(self), self, 0, 1, 1, 0) && !resolve_mouse_aim(std::nullopt, self, 0, 1, 1, 0),
           "A cursor on the character, or no cursor, has no direction.");

    std::uint64_t now = 1000;
    const auto lock = [&](Vec3 at, int switchDir = 0) {
        now += 100;
        const auto aim = resolve_mouse_aim(cursor_on(at), self, 0, 1, 1, 0);
        return update_mouse_lock(c, *aim, switchDir, self, 1, 0, 42.0f, player, clones, false, false, false, now);
    };
    expect(same(lock({2, 6, 0.25f}), foeNear) && same(lock({2, 14, 0.25f}), foeFar), "Point at someone to lock them, near or far.");
    expect(same(lock({6, 1, 0}), foeSide), "Pointing along a line at someone locks them too.");
    expect(!valid(lock({-6, 7, 0})), "Pointing at nobody is free aim, not a lock on the closest person.");
    expect(!valid(lock({-3, 0, 0})), "Teammates are never locked with Friendly Fire off.");
    lock({2, 6, 0.25f});
    const Ref switched = lock({2, 6, 0.25f}, 1);
    expect(valid(switched) && !same(switched, foeNear) && same(lock({2, 6, 0.25f}), switched),
           "Q/E overrides the cursor until the mouse moves.");
    expect(same(lock({2, 14, 0.25f}), foeFar), "Moving the mouse takes over again.");

    // Two people side by side, one behind a wall.
    const Ref foeHidden{98, 6}, foeSeen{98, 7};
    mock.peds = {{c.actor, self}, {foeHidden, {2, 8, 0}}, {foeSeen, {2.5f, 8, 0}}};
    skinCandidates = {foeHidden, foeSeen};
    mock.hidden = {foeHidden};
    const auto lock_seen = [&](Vec3 at) {
        now += 100;
        c.lastAimLock = {};
        return update_mouse_lock(c, *resolve_mouse_aim(cursor_on(at), self, 0, 1, 1, 0), 0, self, 1, 0, 42.0f, player, clones,
                                 false, false, false, now, true);
    };
    expect(same(lock_seen({2.1f, 8, 0.25f}), foeSeen), "Prefer the target that can be hit.");
    skinCandidates = {foeHidden};
    expect(same(lock_seen({2, 8, 0.25f}), foeHidden), "A lone target can always be locked.");

    mock.head = Vec3{2, 8, 0.75f};
    const Vec3 torso{2, 8, 0.2f};
    const auto head = [&](Vec3 at) { return mouse_head_point(*resolve_mouse_aim(cursor_on(at), self, 0, 1, 1, 0), foeHidden, torso); };
    expect(head({2, 8, 0.8f}) && !head({2, 8, 0.1f}) && !head({5, 8, 0.75f}), "Only pointing at the head aims at the head.");
    mock.head.reset();
    expect(!head({2, 8, 0.8f}), "No head bone keeps the torso.");

    // Run and gun: Shift replaces the walking pace at once.
    AimWalkTask task{};
    task.update(c.actor, self, {2, 20, 0}, {1, 0, 0}, foeHidden, 51, false, 1000, 3500);
    task.update(c.actor, self, {2, 20, 0}, {1, 0, 0}, foeHidden, 51, false, 1200, 3500, 2.0f);
    task.update(c.actor, self, {2, 20, 0}, {1, 0, 0}, foeHidden, 51, false, 1400, 3500, 2.0f);
    expect(mock.aimPace == std::vector<float>{1.0f, 2.0f}, "Aiming walks, Shift jogs, and holding it reissues nothing.");
    skinCandidates.clear();
    keyboardMock = nullptr;
}

void test_split_screen() {
    using namespace coop_split;
    expect(parse_mode("") == Mode::Off && parse_mode("apart") == Mode::Apart && parse_layout("junk") == Layout::Sides &&
           next(Mode::Always) == Mode::Off && parse_speed("") == 100 && parse_speed("9999") == 400 && parse_speed("x") == 100 &&
           next_speed(200) == 50 && next_speed(100) == 125, "Split screen is off unless chosen, and bad settings are harmless.");

    for (const Layout layout : {Layout::Sides, Layout::Stacked, Layout::Whole}) {
        for (int eye = 0; eye < 2; ++eye) {
            const Pane at = pane(layout, eye);
            expect(std::fabs(at.screen.w / at.source.w - at.screen.h / at.source.h) < 1e-5f, "Pictures are never stretched.");
            expect(at.screen.x >= 0 && at.screen.y >= 0 && at.screen.x + at.screen.w <= 1.0001f && at.screen.y + at.screen.h <= 1.0001f &&
                   at.source.x >= 0 && at.source.y >= 0 && at.source.x + at.source.w <= 1.0001f && at.source.y + at.source.h <= 1.0001f,
                   "Panes stay inside the window and the frame.");
            expect(std::fabs(at.map_x(0.5f) - (at.screen.x + at.screen.w / 2)) < 1e-5f &&
                   std::fabs(at.map_y(0.5f) - (at.screen.y + at.screen.h / 2)) < 1e-5f, "The crosshair is in the middle of its pane.");
        }
        const Rect a = pane(layout, 0).screen, b = pane(layout, 1).screen;
        expect(a.x + a.w <= b.x + 1e-5f || a.y + a.h <= b.y + 1e-5f, "Panes do not overlap.");
    }
    float x = 0.45f, y = 0.5f, w = 0.4f, h = 0.1f;
    expect(into_pane(pane(Layout::Sides, 0), x, y, w, h) && std::fabs(x - 0.2f) < 1e-5f && x + w <= 0.5001f, "Boxes are cut at the edge of the pane.");
    x = 0.05f, y = 0.5f, w = 0.1f, h = 0.1f;
    expect(!into_pane(pane(Layout::Sides, 1), x, y, w, h), "Things outside the picture are dropped.");

    const View ahead = View::from_angles({0, 0, 2}, 0.0f, 0.0f, 60.0f, 2.0f);
    expect(ahead.project({0, 10, 2}, x, y) && std::fabs(x - 0.5f) < 1e-5f && std::fabs(y - 0.5f) < 1e-5f, "Straight ahead is the middle.");
    expect(ahead.project({1, 10, 3}, x, y) && x > 0.5f && y < 0.5f && !ahead.project({0, -1, 2}, x, y), "Right is right, up is up, behind is nowhere.");
    expect(ahead.project({0, 10, 2 + 10 * std::tan(30 / kDegrees)}, x, y) && std::fabs(y) < 1e-4f, "The lens is vertical.");
    const View turned = View::from_angles({5, 6, 7}, 1.1f, -0.4f, 60.0f, 2.0f);
    const auto point = turned.along(25.0f);
    expect(turned.project(point, x, y) && std::fabs(x - 0.5f) < 1e-4f && std::fabs(y - 0.5f) < 1e-4f, "The aim line runs through the crosshair.");
    const auto dot = [](Point3 a, Point3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    expect(std::fabs(dot(turned.right, turned.up)) < 1e-5f && std::fabs(dot(turned.forward, turned.up)) < 1e-5f &&
           std::fabs(dot(turned.up, turned.up) - 1) < 1e-5f && turned.up.z > 0, "The camera is square and upright.");
    expect(std::fabs(upright(90.0f, 16.0f / 9.0f) - 58.7f) < 0.1f && parse_fov("") == 1 && parse_fov("game") == 0 && parse_fov("110") == 3, "90 degrees across is 59 upwards.");
    {
        P1Lens lens;
        float wider = 1.0f;
        for (int i = 0; i < 200; ++i) wider = lens.update(45.0f, false, 90.0f, 16.0f / 9.0f, 0.016f);
        expect(std::fabs(widen(45.0f, wider) - 58.7f) < 0.3f, "P1 sees 90 degrees, whatever the game's own lens is.");
        for (int i = 0; i < 100; ++i) wider = lens.update(22.0f, true, 90.0f, 16.0f / 9.0f, 0.016f);
        expect(wider < 1.02f, "Zoomed in, the game's lens stays.");
        for (int i = 0; i < 100; ++i) wider = lens.update(45.0f, false, 0.0f, 16.0f / 9.0f, 0.016f);
        expect(std::fabs(wider - 1.0f) < 0.01f, "And it can be left alone.");
    }
    expect(widen(50, 1.0f) == 50 && widen(50, 1.22f) > 58 && widen(85, 3) <= 88, "The wider lens stays sane.");

    const auto open = [](Point3, Point3) { return 1.0f; };
    FollowCamera camera;
    camera.start(0.0f);
    View view = camera.place({0, 0, 1}, false, false, 0.016f, 1.0f, 1.78f, open);
    expect(view.position.y < -2.5f && view.position.x > 0.2f && view.forward.y > 0.9f, "The camera starts behind the right shoulder.");
    camera.look(200, 0, 1.0f, false, 0.016f);
    expect(camera.yaw < -0.3f, "Mouse right turns right.");
    const float level = camera.pitch;
    camera.look(0, 100, 1.0f, false, 0.016f);
    expect(camera.pitch < level, "Mouse down looks down.");
    camera.look(0, -100000, 1.0f, false, 0.016f);
    expect(camera.pitch == FollowCamera::kMaxPitch, "The camera cannot turn over.");
    camera.start(0.0f);
    camera.place({0, 0, 1}, false, false, 0.016f, 1.0f, 1.78f, open);
    camera.place({0, 0, 1}, false, false, 0.016f, 1.0f, 1.78f, [](Point3, Point3) { return 0.4f; });
    const float squeezed = camera.distance;
    camera.place({0, 0, 1}, false, false, 0.016f, 1.0f, 1.78f, open);
    expect(squeezed < 1.4f && squeezed > 0.3f && camera.distance > squeezed && camera.distance < 2.0f, "Walls pull it in at once, and it eases back.");
    camera.start(2.0f);
    for (int i = 0; i < 400; ++i) {
        camera.look(0, 0, 1, false, 0.016f);
        camera.trail(0.5f, true, 0.016f);
    }
    expect(std::fabs(camera.yaw - 0.5f) < 0.05f, "While driving it swings back behind the car.");
    {
        // Into a corner it looks ahead a little, more so when fast, and never swings at once.
        const auto drive = [&](float speed, float turning, float seconds) {
            FollowCamera car;
            car.start(0.0f);
            car.speed = speed;
            float heading = 0.0f, most = 0.0f, last = car.yaw;
            for (float t = 0.0f; t < seconds; t += 0.033f) {
                heading += turning * 0.033f;
                car.look(0, 0, 1, false, 0.033f);
                car.trail(heading, true, 0.033f, turning);
                most = std::max(most, std::fabs(car.yaw - last)), last = car.yaw;
            }
            return std::pair{std::remainder(heading - car.yaw, 6.2831853f), most};
        };
        const auto [lagFast, jerkFast] = drive(30.0f, 0.5f, 5.0f);
        const auto [lagSlow, jerkSlow] = drive(6.0f, 0.5f, 5.0f);
        expect(lagFast > -0.05f && lagFast < 0.10f && lagSlow > lagFast + 0.05f && lagSlow < 0.4f, "Fast, the view keeps up with a corner.");
        expect(jerkFast < 0.06f && jerkSlow < 0.06f, "It never jumps to get there.");
        FollowCamera car;
        car.start(1.0f);
        car.speed = 20.0f;
        for (int i = 0; i < 10; ++i) car.look(3, 0, 1, false, 0.033f), car.trail(0.0f, true, 0.033f, 0.0f);
        const float held = car.yaw;
        for (int i = 0; i < 16; ++i) car.look(0, 0, 1, false, 0.033f), car.trail(0.0f, true, 0.033f, 0.0f);
        expect(std::fabs(car.yaw - held) < 0.001f, "For a moment after the mouse it stays where the player looked.");
    }

    for (const auto layout : {Layout::Sides, Layout::Stacked}) {
        const auto map = map_inset(layout);
        const auto home = pane(layout, 0).screen;
        expect(map && map->screen.x > home.x && map->screen.y > home.y && map->screen.x + map->screen.w < home.x + home.w &&
               map->screen.y + map->screen.h < home.y + home.h && map->source.x + map->source.w < 0.18f, "Only the map itself is copied, inside P1's half.");
        for (int eye = 0; eye < 2; ++eye) {
            const auto place = pane(layout, eye);
            const auto all = whole_in(place);
            expect(all.screen.w == all.screen.h && all.source.w == 1.0f && all.screen.x >= place.screen.x && all.screen.y >= place.screen.y &&
                   all.screen.x + all.screen.w <= place.screen.x + place.screen.w + 1e-6f && all.screen.y + all.screen.h <= place.screen.y + place.screen.h + 1e-6f,
                   "P1's whole frame fits in his half, in its own shape.");
        }
    }
    {
        using namespace coop_dlss;
        const auto camera = [](float x, float turn) {
            Camera c{};
            const float s = std::sin(turn), k = std::cos(turn);
            const float rows[4][3]{{k, s, 0}, {0, 0, 1}, {s, -k, 0}, {x, 0, 0}};
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) c.rows[i][j] = rows[i][j];
            c.nearPlane = 0.1f, c.farPlane = 5000, c.fovDegrees = 50, c.aspect = 16.0f / 9;
            return c;
        };
        auto broken = camera(0, 0);
        broken.rows[1][1] = 3;
        auto flat = camera(0, 0);
        flat.fovDegrees = 0;
        expect(Eye::from(camera(0, 0)) && !Eye::from(broken) && !Eye::from(flat), "A half-written camera is not used.");
        const auto a = *Eye::from(camera(0, 0)), b = *Eye::from(camera(4, 1));
        {
            using namespace coop_actions;
            SteadyPace pace;
            for (int n = 0; n < 60; ++n) pace.update(6.0f, true, 0.016f);
            expect(pace.update(6.0f, true, 0.016f) == 1.0f, "A steady run needs no help.");
            float rate = 1.0f;
            for (int n = 0; n < 12; ++n) rate = pace.update(4.6f, true, 0.016f);
            expect(rate > 1.2f && rate <= 1.31f, "Speed lost in a turn is made up for.");
            expect(pace.update(0.0f, false, 0.016f) == 1.0f && pace.top == 0.0f, "Stopping forgets it.");
            expect(!refresh_run(0.1f, 100) && refresh_run(0.2f, 100) && refresh_run(1.2f, 0) && refresh_run(0.0f, 400), "A run is steered gently.");
            FreeLook look;
            float yaw = 1.0f, pitch = -0.1f;
            look.update(true, false, yaw, pitch, 0.016f);
            yaw = 2.6f, pitch = 0.3f;
            look.update(true, false, yaw, pitch, 0.016f);
            expect(look.active && look.heading(yaw) == 1.0f && yaw == 2.6f, "Looking around keeps the way he runs.");
            for (int n = 0; n < 60; ++n) look.update(false, false, yaw, pitch, 0.016f);
            expect(!look.active && std::fabs(yaw - 1.0f) < 0.04f && std::fabs(pitch + 0.1f) < 0.04f, "Letting go swings the view back.");
            look.update(true, false, yaw, pitch, 0.016f);
            yaw = 2.0f;
            look.update(true, true, yaw, pitch, 0.016f);
            expect(!look.active && yaw == 2.0f, "Aiming goes where he looks.");
            Snacks food;
            food.add(9);
            expect(food.left == Snacks::kMost && healed(100, 200) == 200 && healed(20, 200) == 120 && hungry(100, 200) && !hungry(190, 200) && !hungry(0, 200),
                   "Food heals half, never past full and never the dead.");
            FarAway away;
            expect(!away.update(28) && away.update(32) && away.update(24) && !away.update(21) && !away.update(14, true) && away.update(16, true) && !away.update(10, true), "Far away starts and ends without flicker, and in a car sooner.");
            expect(away.ask(1000) && !away.ask(1050) && away.ask(1100), "Ground is asked for ten times a second.");
            expect(!away.stuck(true, 0.0f, 2000) && away.stuck(true, 0.1f, 2900) == 900 && !away.stuck(true, 5.0f, 3000) && !away.stuck(false, 0.0f, 3100),
                   "Stuck means wanting to go and not moving.");
using Way = coop_scene::Mode;
            for (const auto mode : {Way::Most, Way::More, Way::Nearly, Way::Deep, Way::Off})
                expect(coop_scene::parse(coop_scene::keys[static_cast<unsigned>(mode)]) == mode, "Every way is saved by its own name.");
            expect(coop_scene::parse("full") == Way::Deep && coop_scene::parse("4") == Way::Deep && coop_scene::parse("5") == Way::Deep && coop_scene::next(Way::Off) == Way::Most, "Unknown names mean the way that works.");
            expect(coop_scene::hold_ms(Way::Deep, 12.0, 12.0) == 0.0 && std::fabs(coop_scene::hold_ms(Way::Nearly, 12.0, 10.0) - 9.4) < 1e-9 && coop_scene::hold_ms(Way::Most, 0.0, 0.0) == 0.0, "The shorter ways go by the shorter time.");
            Carried ground;
            for (int n = 0; n < 200; ++n) ground.update(30.0f * 0.016f * static_cast<float>(n), 5.0f, 1.0f, 0.016f);
            expect(std::fabs(ground.vx - 30.0f) < 0.1f && ground.riding(true) && ground.riding(false) && ground.share() == 1.0f, "A train is noticed.");
            ground.update(9000.0f, 5.0f, 1.0f, 0.016f);
            expect(ground.speed() == 0.0f, "Being put somewhere else is no speed.");
            ground = {};
            for (int n = 0; n < 200; ++n) ground.update(5.0f * 0.016f * static_cast<float>(n), 0.0f, 1.0f, 0.016f);
            expect(!ground.riding(false) && ground.share() == 0.0f, "Running changes nothing.");
            using Go = Rejoin::Step;
            Rejoin back;
            back.start();
            expect(back.update(true, 300, 1000) == Go::Leave && back.update(true, 300, 1100) == Go::Wait && back.update(false, 300, 1200) == Go::Move && back.update(false, 300, 1300) == Go::Wait &&
                   back.update(false, 3, 1400) == Go::Done && !back.active(), "Out of the car, over to P1, done.");
            back.start();
            expect(back.update(false, 300, 1000) == Go::Move && back.update(false, 300, 2000) == Go::Move && back.update(false, 300, 3000) == Go::Move && back.update(false, 300, 4000) == Go::Failed &&
                   !back.active(), "It gives up after three tries.");
            Sit seat;
            seat.start(1000);
            expect(seat.update(false, 3000) == Sit::Step::Nothing && seat.update(true, 3100) == Sit::Step::Settled && seat.active(), "A free seat is taken.");
            seat.start(1000);
            expect(seat.update(false, 6100) == Sit::Step::TryGround && seat.update(false, 9000) == Sit::Step::Failed && !seat.active(), "Then the ground, then nothing.");
        }
        {
            namespace inputs = coop_prompts::inputs;
            using coop_prompts::joaat, coop_prompts::Moment, coop_prompts::Reason, coop_prompts::why, coop_prompts::Watch;
            using Shown = coop_prompts::Mode;
            static_assert(joaat("INPUT_SCRIPT_LT") == 0x2b314a1e && joaat("INPUT_SCRIPT_RT") == 0x26e9cd17);
            expect(coop_prompts::parse("always") == Shown::Always && coop_prompts::parse("") == Shown::Automatic && coop_prompts::next(Shown::ByHand) == Shown::Automatic, "P1's prompts have three settings.");
            Moment m;
            m.person = true, m.speed = 1.6f;
            expect(why(m) == Reason::None, "Walking past people changes nothing.");
            m.speed = 0.2f;
            expect(why(m) == Reason::Person, "Standing by them does.");
            m.aiming = true, m.controls = true;
            expect(why(m) == Reason::None, "Never with a gun up.");
            m.aiming = false;
            expect(why(m) == Reason::Controls, "An activity comes first.");
            Watch w;
            expect(!w.update(Reason::Person, false, 1000) && !w.update(Reason::Person, false, 1400) && w.update(Reason::Person, false, 1500), "It waits a moment.");
            expect(w.update(Reason::None, false, 4400) && !w.update(Reason::None, false, 4500), "And stays a moment.");
            w.update(Reason::Activity, false, 3000);
            expect(w.update(Reason::Activity, false, 3300) && !w.update(Reason::None, true, 3316), "Guns out: gone at once.");
            // The game's table of buttons, laid out in a small memory of our own.
            std::vector<std::uint8_t> memory(0x40000, 0), scratch;
            const std::uint64_t home = 0x10000000;
            const auto put = [&](std::uint64_t at, auto value) { std::memcpy(memory.data() + (at - home), &value, sizeof(value)); };
            const auto read = [&](std::uint64_t at, void* to, std::size_t bytes) {
                if (at >= home + inputs::kControls && at < home + inputs::kSources + 16) at -= inputs::kControls; // The header, moved to the front.
                if (at < home || at + bytes > home + memory.size()) return false;
                std::memcpy(to, memory.data() + (at - home), bytes);
                return true;
            };
            const std::uint64_t controls = home + 0x1000, groupsAt = home + 0x8000, lists = home + 0x10000, maps = home + 0x11000;
            put(home, std::uint32_t{4}), put(home + 4, controls);
            put(home + (inputs::kSources - inputs::kControls), std::uint32_t{0x80000001u}), put(home + (inputs::kSources - inputs::kControls) + 8, groupsAt);
            for (int j = 0; j < 16; ++j) put(groupsAt + j, std::uint8_t{0x80});
            const auto bind = [&](int j, std::uint32_t key, std::uint32_t name, bool active, bool enabled) {
                const auto record = groupsAt + 0x10 + j * inputs::kRecord;
                put(groupsAt + j, std::uint8_t{1}), put(record, key), put(record + 0x0c, std::uint32_t{1}), put(record + 0x10, lists + j * 8);
                put(lists + j * 8, maps + j * 0x80), put(maps + j * 0x80 + 0x18, static_cast<std::uint16_t>(j)), put(maps + j * 0x80 + 0x41, static_cast<std::uint8_t>(active));
                put(controls + j * inputs::kControlSize + 0x128, name), put(controls + j * inputs::kControlSize + 0x158, static_cast<std::uint8_t>(enabled ? 2 : 0));
            };
            bind(0, inputs::kRightX, joaat("INPUT_LOOK_LR"), true, true);
            bind(1, inputs::kRightY, 0x1234u, true, true);
            expect(!inputs::scan(home, read, scratch).any(), "Looking around is not an activity.");
            bind(0, inputs::kRightX, joaat("INPUT_LOOK_LR"), true, false);
            expect(inputs::scan(home, read, scratch).control == 0x1234u, "The stick doing something else is.");
            bind(1, inputs::kRightY, inputs::kRadio, true, true);
            expect(!inputs::scan(home, read, scratch).any(), "The radio is not.");
            bind(2, inputs::kLeftTrigger, joaat("INPUT_SCRIPT_LT"), true, true);
            expect(!inputs::scan(home, read, scratch).any(), "One trigger is not enough.");
            bind(3, inputs::kRightTrigger, joaat("INPUT_SCRIPT_RT"), true, true);
            expect(inputs::scan(home, read, scratch).triggers, "Both are.");
            expect(!inputs::scan(home + 0x100000, read, scratch).any(), "Nothing readable, nothing found.");
        }
        {
            using coop_screens::Screen;
            constexpr std::uint64_t home = 0x10000000, hud = 0x20000000, list = 0x20001000, part = 0x20002000, type = 0x20003000;
            std::map<std::uint64_t, std::uint64_t> memory;
            const auto read = [&](std::uint64_t at, void* to, std::size_t bytes) {
                const auto found = memory.find(at);
                if (found == memory.end()) return false;
                std::memcpy(to, &found->second, bytes);
                return true;
            };
            expect(coop_screens::look(home, read) == Screen::World, "Nothing readable: no menu.");
            memory = {{home + coop_screens::kHud, hud}, {hud + 0x20, list}, {hud + 0x28, 3}, {list, coop_screens::kPauseMenu}, {list + 8, part}, {list + 16, 0x2c790e9cu},
                      {list + 32, coop_screens::kShopMenu}, {list + 40, part + 0x100}, {part, type}, {part + 0x100, type}, {type + 0x28, home + coop_screens::kShown},
                      {part + 0x3a, 1}, {part + 0x38, 0}, {part + 0x34, 2}, {part + 0x13a, 1}, {part + 0x138, 0}, {part + 0x134, 2}};
            expect(coop_screens::look(home, read) == Screen::World, "Parts that do not show yet are no menu.");
            memory[part + 0x13a] = 2;
            expect(coop_screens::look(home, read) == Screen::Shop, "A shop.");
            memory[part + 0x3a] = 2;
            expect(coop_screens::look(home, read) == Screen::Menu, "The pause menu comes before it.");
            memory[part + 0x3a] = 1;
            memory[home + 0x0abbe2e1] = 1;
            expect(coop_screens::look(home, read) == Screen::Menu, "And so does a paused game.");
        }
        {
            using coop_actions::Workout;
            Workout w;
            w.start(1000);
            expect(w.active() && w.update(false, 1500) == Workout::Step::Nothing && w.update(false, 2900) == Workout::Step::Next && w.at == 1, "An exercise this game does not have is skipped.");
            expect(w.update(true, 3500) == Workout::Step::Going && w.update(true, 9000) == Workout::Step::Nothing && w.active(), "The next one works and goes on.");
            w.stop();
            w.start(20000);
            expect(w.at == 2, "The next time he does another one.");
            for (int i = 0; i < 20 && w.active(); ++i) w.update(false, 22000 + 2000 * i);
            expect(!w.active() && !w.none, "One that worked before means there is something to do.");
            Workout never;
            never.start(1000);
            Workout::Step last{};
            for (int i = 1; i < 20 && never.active(); ++i) last = never.update(false, 1000 + 2000 * i);
            expect(last == Workout::Step::Failed && never.none, "None at all: say so and stop trying.");
        }
        {
            using namespace coop_tactics;
            expect(std::fabs(*on_compass(0.5f, 0.0f, 2.0f, false) + 0.5f) < 1e-4f && !on_compass(2.0f, 0.0f, 2.0f, false) && *on_compass(2.0f, 0.0f, 2.0f, true) == -1.0f,
                   "Left is left on the compass, and far off things stop at its ends.");
            expect(std::fabs(*on_compass(3.1f, -3.1f, 2.0f, false)) < 0.1f && heading_to(0.0f, 1.0f) == 0.0f && heading_to(-1.0f, 0.0f) > 1.5f, "It wraps around south.");
            Countdown count;
            count.toggle(1000);
            expect(std::string(count.words(1000)) == "3" && std::string(count.words(2700)) == "1" && std::string(count.words(3500)) == "GO" && !count.running(4400), "3, 2, 1, go.");
            count.toggle(5000);
            count.toggle(5200);
            expect(!count.running(5200), "Pressed again, it stops.");
            SyncShot sync;
            sync.toggle(1000);
            expect(!sync.update(true, false, 1100) && sync.update(true, true, 1200) && sync.update(true, false, 1300) && !sync.update(true, false, 1400) && !sync.armed(), "P2 fires once, with P1.");
            sync.toggle(2000);
            sync.update(false, false, 2100);
            expect(!sync.update(false, true, 2300) && !sync.update(false, true, 2800) && !sync.armed(), "Lowering the gun calls it off.");
            Raid raid;
            expect(raid.update(3, 0, 0, 1000) == Raid::News::None && raid.update(2, 0, 1, 9000) == Raid::News::None && raid.update(0, 0, 2, 66000) == Raid::News::Done &&
                   raid.summary(66000) == "All 3 down in 1:05. Nobody noticed a thing", "The last one down ends it.");
            raid = {};
            raid.update(2, 0, 0, 1000);
            expect(raid.update(2, 1, 0, 2000) == Raid::News::Noticed && raid.update(2, 2, 0, 3000) == Raid::News::None, "Being noticed is said once.");
            raid = {};
            raid.update(1, 0, 0, 1000);
            expect(raid.update(0, 0, 0, 2000) == Raid::News::None && !raid.startedMs, "Taking a mark away is no victory.");
            Heal heal;
            expect(!heal.update(40, 200, 1000) && !heal.update(40, 200, 7000) && *heal.update(40, 200, 8001) == 44 && !heal.update(44, 200, 8100), "Health waits for quiet.");
            expect(!heal.update(30, 200, 9000) && !heal.update(30, 200, 12000) && !heal.update(120, 200, 30000), "A hit starts the wait again, and half is enough.");
            Lure lure;
            lure.start(0, 0, 0, 1000);
            expect(lure.update(9.0f, 2000) == Lure::Step::Nothing && lure.update(1.0f, 3000) == Lure::Step::Look && lure.update(1.0f, 8000) == Lure::Step::Release && !lure.ready(3000) && lure.ready(8000),
                   "He walks over, looks around and leaves.");
            expect(detail_reach(120, 20, 60) == 220 && detail_reach(30, 28, 60) == 60 && detail_reach(9000, 10, 100) == 1500, "Detail reaches past P1.");
            expect(next_cap(60) == 90 && next_cap(90) == 120 && next_cap(120) == 60, "The frame cap goes round.");
            coop_split::Evener even;
            coop_split::Thumb dim, bright;
            dim.fill(14), bright.fill(150);
            for (int n = 0; n < 200; ++n) even.sample(0, dim), even.sample(1, bright);
            expect(even.curve(0) < 0.85f && even.curve(0) >= 0.70f && even.curve(1) >= 1.0f && even.curve(1) < 1.2f, "A dark half is lifted, the other barely changes.");
            for (int n = 0; n < 200; ++n) even.sample(0, dim), even.sample(1, dim);
            expect(even.curve(0) == 1.0f && even.curve(1) == 1.0f, "Night for both stays night.");
        }
        {
            // The first place always shows P2, as the game's own side may. The second takes turns.
            Teller teller;
            int right = 0;
            for (int n = 0; n < 40; ++n) {
                const auto from = teller.choose({true, (n & 1) != 0, (n & 1) == 0});
                right += n >= 8 && from && *from == 1;
            }
            expect(right == 32, "A camera that never changes hands is not believed.");
            teller.clear();
            for (int n = 0; n < 40; ++n) expect(teller.choose({(n & 1) != 0, true, true}) == std::optional<std::size_t>(0), "The drawing camera comes first.");
            teller.clear();
            std::optional<std::size_t> last{9};
            for (int n = 0; n < 40; ++n) last = teller.choose({true, {}, true});
            expect(!last, "When nothing takes turns, nobody is guessed.");
        }
        Views views;
        views.add(b);
        expect(views.is_p2(b) && !views.is_p2(a), "P2's frames are known by their camera.");
        History history;
        expect(history.advance(0, a).reset && history.advance(1, b).reset, "Both players start fresh.");
        const auto next = history.advance(0, a);
        expect(!next.reset && next.steps == 2 && next.same.at[0] == a.at[0] && next.other.at[0] == b.at[0], "After that each follows their own picture.");
        history.advance(1, b);
        expect(history.advance(0, *Eye::from(camera(80, 0))).reset && !history.advance(1, b).reset, "A jump starts over for that player only.");
        const auto there = carry(a, b), back = carry(b, a);
        for (int r = 0; r < 3; ++r) {
            float sum = back[r][3];
            for (int i = 0; i < 3; ++i) sum += back[r][i] * there[i][3];
            expect(std::fabs(sum) < 1e-4f, "There and back again ends at the start.");
        }
    }

    for (const auto layout : {Layout::Sides, Layout::Stacked, Layout::Whole}) {
        for (int eye = 0; eye < 2; ++eye) {
            const auto end = opening(layout, eye, slide(1.0f)), start = opening(layout, eye, slide(0.0f)), place = pane(layout, eye);
            expect(end.screen.x == place.screen.x && end.screen.h == place.screen.h && end.source.y == place.source.y, "The slide ends in the right place.");
            expect(eye ? start.screen.x >= 1.0f || start.screen.y >= 0.75f : start.screen.w == 1.0f && start.source.h == 1.0f,
                   "It starts with P1's whole picture.");
            for (float t = 0; t <= 0.5f; t += 0.05f) {
                const auto now = opening(layout, eye, slide(t));
                expect(std::fabs(now.screen.w / now.source.w - now.screen.h / now.source.h) < 1e-4f, "Nothing is stretched on the way.");
            }
        }
    }
    {
        FollowCamera calm;
        calm.start(0.0f);
        const auto clear = [](Point3, Point3) { return 1.0f; };
        for (int i = 0; i < 60; ++i) calm.place({0, 0, 0}, false, true, 0.016f, 1.0f, 1.78f, clear);
        const float before = calm.pitch;
        calm.kick(2.0f, 0.0f);
        for (int i = 0; i < 6; ++i) calm.place({0, 0, 0}, false, true, 0.016f, 1.0f, 1.78f, clear);
        const float up = calm.place({0, 0, 0}, false, true, 0.016f, 1.0f, 1.78f, clear).forward.z;
        for (int i = 0; i < 90; ++i) calm.place({0, 0, 0}, false, true, 0.016f, 1.0f, 1.78f, clear);
        expect(up > std::sin(before) + 0.02f && calm.pitch > before && calm.pitch < before + 1.0f / kDegrees, "Recoil lifts the view and mostly settles again.");
    }
    {
        coop_weapons::DropWatch watch;
        bool owned = true;
        const auto owns = [&](std::uint32_t) { return owned; };
        watch.update(51, 10, 20, 1, 1000, owns);
        watch.update(0, 10, 20, 1, 1100, owns);
        watch.update(0, 11, 20, 1, 1500, owns);
        expect(!watch.drop, "Putting a gun away is not dropping it.");
        watch.update(51, 10, 20, 1, 2000, owns);
        owned = false;
        watch.update(0, 10, 20, 1, 2100, owns);
        expect(!watch.drop, "It waits a moment to be sure.");
        watch.update(0, 14, 20, 1, 2500, owns);
        expect(watch.drop && watch.in_reach(11, 20, 1) && !watch.in_reach(14, 20, 1), "A dropped gun stays where it fell.");
        expect(watch.take() == 51 && !watch.take(), "It can be taken once.");
        watch.update(51, 10, 20, 1, 3000, owns);
        watch.update(0, 10, 20, 1, 3100, owns);
        watch.update(0, 10, 20, 1, 3500, owns);
        watch.update(51, 10, 20, 1, 3600, owns);
        expect(!watch.drop, "Picked up again by P1: nothing left to take.");
    }
    ApartGate gate;
    expect(!gate.update(20) && gate.update(25) && gate.update(18) && !gate.update(14) && !gate.update(20), "Splitting and joining do not flicker.");

    const auto thumb = [](int shade, int noise) {
        Thumb out;
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(shade + (i * 7 + static_cast<std::size_t>(noise) * 3) % 5);
        return out;
    };
    for (const int parity : {0, 1}) {
        EyeTracker eyes;
        eyes.settle(thumb(60, 0));
        eyes.begin(100);
        std::uint64_t n = 100;
        for (; !eyes.learned() && n < 200; ++n) eyes.sample(n, n < 103 ? thumb(60, 1) : (n & 1) == static_cast<unsigned>(parity) ? thumb(150, 2) : thumb(61, 3));
        expect(eyes.learned() && eyes.clear() && eyes.eye(100 + static_cast<unsigned>(parity)) == 1, "The frames that look away are P2's.");
        for (int i = 0; i < 40; ++i, ++n) eyes.sample(n, eyes.eye(n) ? thumb(90, i) : thumb(60, i));
        expect(eyes.flips() == 0, "A steady game never swaps.");
        const int before = eyes.eye(n);
        int wrong = 0;
        for (int i = 0; i < 20; ++i, ++n) { // One present went missing.
            const int truth = (static_cast<int>(i) + before + 1) & 1;
            wrong += eyes.eye(n) != truth;
            eyes.sample(n, truth ? thumb(90, i) : thumb(60, i));
        }
        expect(eyes.flips() == 1 && wrong <= 5, "A lost frame is noticed within a few frames, once.");
        for (int i = 0; i < 40; ++i, ++n) eyes.sample(n, thumb(75, i));
        expect(eyes.flips() == 1, "Views that look alike cause no swaps.");
    }

    { // Two views that look alike while learning are not told apart clearly.
        EyeTracker eyes;
        eyes.settle(thumb(60, 0));
        eyes.begin(100);
        for (std::uint64_t n = 100; !eyes.learned() && n < 200; ++n) eyes.sample(n, thumb(61, static_cast<int>(n)));
        expect(eyes.learned() && !eyes.clear(), "Alike is not clear.");
    }
    for (const bool later : {false, true}) { // The upscaler works for the frame on screen, or already for the next one.
        EyeCheck check;
        const auto scaled = [later](int truth) { return later ? 1 - truth : truth; };
        bool swapped = false;
        for (int i = 0; i < 400; ++i) swapped |= check.update(i & 1, scaled(i & 1), false);
        expect(!swapped && !check.knows(), "A guess teaches nothing.");
        for (int i = 0; i < 400; ++i) swapped |= check.update(i & 1, i % 40 ? scaled(i & 1) : -1, true);
        expect(!swapped && check.knows(), "Learned while they were told apart clearly.");
        int until = 0;
        for (; until < 400 && !swapped; ++until) swapped = check.update(until & 1, scaled(1 - (until & 1)), false);
        expect(swapped && until <= EyeCheck::kWindow * 2, "The wrong way round is noticed in about a second.");
        swapped = false;
        for (int i = 0; i < 400; ++i) swapped |= check.update(i & 1, i % 3 ? scaled(i & 1) : 1 - scaled(i & 1), false);
        expect(!swapped, "Mixed answers change nothing.");
    }
    {
        const auto usual = pane(Layout::Stacked, 0);
        const auto none = towards_whole(usual, 0.0f), half = towards_whole(usual, 0.5f), all = towards_whole(usual, 1.0f);
        expect(none.screen.w == usual.screen.w && all.source.h == 1.0f && half.screen.w > all.screen.w && half.screen.w < usual.screen.w, "The whole picture glides in.");
        expect(std::fabs(half.screen.w / half.source.w - half.screen.h / half.source.h) < 0.001f, "Without stretching.");
    }
    {
        FollowCamera car, truck;
        truck.length = 6.0f, truck.height = 2.4f, truck.roof = 1.4f;
        const auto free = [](Point3, Point3) { return 1.0f; };
        View a{}, b{};
        for (int i = 0; i < 200; ++i) a = car.place({0, 0, 1}, true, false, 0.016f, 1.0f, 16.0f / 9.0f, free), b = truck.place({0, 0, 1}, true, false, 0.016f, 1.0f, 16.0f / 9.0f, free);
        expect(std::hypot(b.position.x, b.position.y) > std::hypot(a.position.x, a.position.y) + 1.5f && b.position.z > a.position.z + 0.4f, "Further back and higher behind a truck.");
    }
    {
        using namespace coop_magazine;
        Magazine m;
        m.hold(5, 12);
        expect(m.counts(5) && m.left() == 12 && !m.start(1000, 1500), "A full one is not reloaded.");
        for (int i = 0; i < 9; ++i) m.fired();
        expect(m.left() == 3 && m.low() && m.left(2) == 2, "Counts down, never past what he has.");
        m.hold(6, 30);
        m.fired();
        expect(m.left() == 29, "Another gun has its own.");
        m.hold(5, 12);
        expect(m.left() == 3 && m.start(1000, 1500) && m.reloading() && !m.start(1100, 1500), "And the first one remembers.");
        expect(m.update(false, 1500, 1200) == Magazine::Step::None && m.update(false, 1500, 1360) == Magazine::Step::Look && m.update(false, 1500, 1400) == Magazine::Step::None, "Looks whether the game plays it.");
        expect(m.way() == Magazine::Aimed && m.update(false, 1500, 1820) == Magazine::Step::Look && m.way() == Magazine::Asked && !m.shown(), "Then asks for it in another way.");
        expect(m.update(false, 1500, 3219) == Magazine::Step::None && m.update(false, 1500, 3220) == Magazine::Step::Done && m.left() == 12 && !m.reloading(), "Full after its time.");
        m.fired();
        m.start(5000, 1500);
        m.update(true, 1500, 5100);
        expect(m.update(true, 1500, 7000) != Magazine::Step::Done && m.update(false, 1500, 7100) == Magazine::Step::Done, "As long as the game shows it.");
        m.fired();
        m.start(7200, 1500, -1, Magazine::Aimed);
        expect(m.way() == Magazine::Aimed && m.update(true, 1500, 7300) == Magazine::Step::None && m.shown() && m.update(true, 1500, 8000) == Magazine::Step::None && m.way() == Magazine::Aimed &&
               m.update(false, 1500, 8100) == Magazine::Step::Done, "The way that worked comes first, and stays while it is shown.");
        m.fired();
        expect(m.update(true, 1500, 9000) == Magazine::Step::Begun && m.reloading(), "The game's own reload counts too.");
        m.hold(6, 30);
        expect(!m.reloading() && m.left() == 29, "Changing guns stops it.");
        m.hold(7, 1);
        m.fired();
        expect(!m.counts(7) && !m.empty(), "Single rounds are the game's business.");
        expect(door_like({0.12f, 1.0f, 2.1f}) && door_like({0.9f, 0.08f, 2.0f}) && !door_like({1.0f, 1.0f, 2.0f}) && !door_like({0.1f, 1.0f, 1.0f}) && !door_like({0.2f, 4.0f, 3.0f}), "What a door looks like.");
        coop_keyboard::Squeeze squeeze;
        expect(!squeeze.start(500, true, 1000) && !squeeze.start(900, false, 1000) && squeeze.start(900, true, 1000) && squeeze.pushing(1100) && !squeeze.pushing(1300), "Stuck with a free way: a push.");
        expect(!squeeze.start(900, true, 1300) && squeeze.start(900, true, 1500) && squeeze.start(900, true, 2000) && !squeeze.start(900, true, 3000) && squeeze.start(900, true, 7100), "Three, then a rest.");
        QuickExit quick;
        expect(!quick.second(900), "Not without a first one.");
        quick.first(1000);
        expect(quick.second(1300) && quick.running(1400) && !quick.second(1350) && !quick.running(7000), "F twice.");
        quick.first(1000);
        expect(!quick.second(1600), "Too slow is not twice.");
        coop_study::ActionWatch watch;
        watch.start();
        int rounds = 0;
        while (!watch.look([](int number) { return number == 35 || number == 160; }) && rounds < 100) ++rounds;
        expect(rounds < 100 && !watch.running() && watch.words() == " 35x6 160x6", "Which actions run.");
    }

    PaceCheck pace;
    std::uint64_t shown = 0, built = 0;
    PaceCheck::Result result = PaceCheck::Result::Fine;
    for (int i = 0; i < 400; ++i) result = pace.update(++built, ++shown);
    expect(result == PaceCheck::Result::Fine, "One present per frame is normal.");
    pace.reset();
    bool noticed = false;
    for (int i = 0; i < 400; ++i) noticed |= pace.update(built += i & 1, ++shown) == PaceCheck::Result::ExtraFrames;
    expect(noticed, "Generated frames are noticed.");
}

void test_find_teammates() {
    using namespace coop_locate;
    expect(parse("") == Tags::OffScreen && parse("always") == Tags::Always && parse("off") == Tags::Off &&
           next(Tags::Always) == Tags::Off, "Tags default to off screen only and cycle.");
    const auto right = edge_spot(30, 5), behind = edge_spot(-2, -40), here = edge_spot(0, 0);
    expect(right.x > 0.9f && std::fabs(right.y - 0.5f) < 0.1f && behind.y > 0.9f && std::fabs(behind.x - 0.5f) < 0.05f &&
           std::isfinite(here.x), "Tags sit on the edge in the teammate's direction.");
    for (float angle = 0; angle < 6.3f; angle += 0.1f) {
        const auto spot = edge_spot(std::sin(angle), std::cos(angle));
        expect(spot.x > 0.03f && spot.x < 0.97f && spot.y > 0.06f && spot.y < 0.94f, "Tags stay on the screen.");
    }

    KeyboardMock mock;
    keyboardMock = &mock;
    TeammateBlip blip;
    for (std::uint64_t now = 1000; now < 2000; now += 16) blip.update(true, {5, 5, 0}, now);
    expect(mock.blipsAdded == 1 && mock.blipMoves > 5 && mock.blipMoves < 20, "One blip follows the teammate at a steady rate.");
    blip.update(false, {5, 5, 0}, 2000);
    blip.update(false, {5, 5, 0}, 2016);
    expect(mock.blipsRemoved == 1 && !blip.handle, "The blip goes away once.");
    mock.blipsWork = false;
    mock.blipsAdded = 0;
    for (std::uint64_t now = 3000; now < 60000; now += 16) blip.update(true, {5, 5, 0}, now);
    expect(mock.blipsAdded == 4, "A map that refuses blips is not asked forever.");

    // The outline follows the pose, and falls back to a box without bones.
    mock.head = Vec3{0, 0, 0.7f};
    shvi::ui::DrawList drawn;
    append_outline(drawn, Ref{98, 1}, {0, 0, 0}, {95, 245, 130, 245}, true);
    const auto pose = drawn.size();
    mock.head.reset();
    drawn.clear();
    append_outline(drawn, Ref{98, 1}, {0, 0, 0}, {95, 245, 130, 245}, true);
    expect(pose > 0 && drawn.size() == 8, "The outline always has something to show.");
    for (const auto& limb : limbs) {
        expect(limb.from >= 0 && limb.to < static_cast<int>(bones.size()) && limb.from != limb.to, "Limbs join real bones.");
    }
    keyboardMock = nullptr;
}

void test_marks() {
    using coop_marks::Board;
    using coop_marks::TapOrHold;
    Board board;
    expect(board.toggle(1, 1) == Board::Change::Added && board.toggle(2, 1) == Board::Change::Added &&
           board.toggle(3, 1) == Board::Change::Added && board.marks()[2].number == 3, "Marks are numbered.");
    expect(board.toggle(2, 1) == Board::Change::Removed && board.toggle(4, 1) == Board::Change::Added &&
           board.marks()[2].number == 2 && board.marks()[1].number == 3, "A freed number is used again and others keep theirs.");
    board.update(1000, [](coop_marks::Mark& mark) { mark.alert = mark.lo == 3; return mark.lo != 1; });
    expect(board.marks().size() == 2 && board.alerted() == 1, "The dead leave the board, and noticing shows.");
    board.update(1100, [](coop_marks::Mark&) { return false; });
    expect(board.marks().size() == 2, "Checks are spaced out.");
    for (std::uint64_t i = 10; i < 30; ++i) board.toggle(i, 1);
    expect(board.marks().size() == Board::kMax && board.toggle(99, 1) == Board::Change::Full, "The board has a limit.");

    using Result = TapOrHold::Result;
    TapOrHold button;
    expect(button.update(true, 1000, 450) == Result::None && button.update(false, 1100, 450) == Result::Tap &&
           button.update(false, 1110, 450) == Result::None, "A short press is a tap.");
    expect(button.update(true, 2000, 450) == Result::None && button.update(true, 2450, 450) == Result::Hold &&
           button.update(true, 2900, 450) == Result::None && button.update(false, 3000, 450) == Result::None,
           "A long press is a hold, once, and not also a tap.");
}

void test_look_aim() {
    KeyboardMock mock;
    keyboardMock = &mock;
    const Ref player{99, 1}, ahead{99, 2}, side{99, 3};
    const std::vector<CloneSlot> clones;
    const Vec3 self{0, 0, 0};
    mock.peds = {{player, self}, {ahead, {0.6f, 10, 0}}, {side, {9, 3, 0}}};
    skinCandidates = {player, ahead, side};
    ProtagonistCombatState state;
    std::uint64_t now = 1000;
    const auto look = [&](float degrees, float pitch = kLevelLookPitch) { // Clockwise from north.
        const float angle = degrees * kPi / 180.0f;
        now += 100;
        return update_look_lock(state, player, self, std::sin(angle), std::cos(angle), pitch, clones, false, false, false, false, now);
    };
    expect(same(look(0), ahead) && state.lookCursor, "Looking in someone's general direction takes them.");
    expect(!valid(look(-60)), "Looking away lets go at once and fires freely.");
    expect(same(look(71), side) && same(look(0), ahead), "Turning the camera moves from one target to the next.");
    const Vec3 level = look_point(self, 0, 1, kLevelLookPitch, 25), up = look_point(self, 0, 1, kLevelLookPitch + 0.3f, 25),
        down = look_point(self, 0, 1, -1.5f, 25);
    expect(std::fabs(level.z - 0.45f) < 0.001f && up.z > 7.0f && down.z < 0.0f && down.z > -13.0f && level.y == 25.0f,
           "The resting camera fires level, and looking up or down tilts the shot within limits.");

    // The trigger reaches further for a moment, and what it takes stays while the camera rests.
    using coop_aim::Assist;
    mock.peds = {{player, self}, {ahead, {2.6f, 10, 0}}}; // About 15 degrees to the right.
    const auto aim = [&](Assist assist, float degrees, bool trigger, std::uint64_t step = 60) {
        const float angle = degrees * kPi / 180.0f;
        now += step;
        if (trigger) state.magnet.snap(now, coop_aim::kSnapMs);
        return update_look_lock(state, player, self, std::sin(angle), std::cos(angle), kLevelLookPitch, clones, false,
                                false, false, false, now, assist);
    };
    state = {};
    expect(!valid(aim(Assist::Normal, -6, false)), "Without the trigger, 21 degrees off is out of reach.");
    expect(!valid(aim(Assist::Light, 0, true)), "Light never snaps.");
    expect(!valid(aim(Assist::Off, 0, true)) && !valid(aim(Assist::Off, 0, false)), "Off never takes anyone.");
    state = {};
    expect(same(aim(Assist::Normal, 0, true), ahead), "Pulling the trigger grabs someone nearby.");
    bool kept = true;
    for (int i = 0; i < 20; ++i) kept &= same(aim(Assist::Normal, 0, false), ahead);
    expect(kept, "The grabbed target stays after the snap ends.");
    expect(!valid(aim(Assist::Normal, -60, false)), "Looking right away still lets go at once.");
    state = {};
    aim(Assist::Normal, 0, true);
    aim(Assist::Normal, 0, false, 400);
    expect(same(aim(Assist::Normal, -8, false), ahead) && !valid(aim(Assist::Normal, -8, false, 300)),
           "Drifting off lets go after a moment.");

    coop_aim::Vibration vibration;
    expect(!vibration.update(0, 0, 0, false, 1000), "Nothing to feel yet.");
    const auto shot = vibration.update(1016, 0, 0, false, 1016), heavy = vibration.update(1100, 0, 0, true, 1100),
        hit = vibration.update(1200, 1360, 0, false, 1200), kill = vibration.update(1300, 1360, 1750, false, 1300);
    expect(shot && heavy && hit && kill && shot->strength < hit->strength && hit->strength < kill->strength &&
           heavy->strength > shot->strength, "Hits feel stronger than shots, and kills strongest.");
    expect(!vibration.update(1350, 1360, 1750, false, 1350) && vibration.update(1500, 1360, 1750, false, 1500),
           "A kill is felt to its end.");
    expect(coop_aim::parse("strong") == Assist::Strong && coop_aim::parse("") == Assist::Normal &&
           coop_aim::next(Assist::Strong) == Assist::Off && coop_aim::next(Assist::Off) == Assist::Light &&
           coop_aim::parse("off") == Assist::Off, "Aim assist defaults to normal and cycles.");
    coop_aim::Glide glide;
    glide.update(0.2f, 0.2f, 0.016f);
    glide.update(0.6f, 0.2f, 0.016f);
    const bool sliding = glide.x > 0.2f && glide.x < 0.5f;
    for (int i = 0; i < 40; ++i) glide.update(0.6f, 0.2f, 0.016f);
    expect(sliding && std::fabs(glide.x - 0.6f) < 0.001f, "The crosshair slides onto a target and settles there.");
    skinCandidates.clear();
    keyboardMock = nullptr;
}

void test_weapon_slots() {
    using Slot = coop_keyboard::WeaponSlot;
    const std::uint32_t pistol = 0x5875B5DCu, magnum = 0x63900E61u, rifle = 0x298D4E30u;
    CloneSlot c{};
    c.actor = {94, 0};
    c.armed = true;
    for (const auto weapon : {rifle, pistol, magnum}) remember_arsenal_weapon(c, weapon, loadout_for_weapon_group(weapon, false));
    std::uint64_t now = 1000;
    const auto select = [&](Slot slot) {
        now += 100;
        select_clone_weapon_slot(c, slot, true, false, true, false, false, false, false, now);
        return equipped;
    };
    expect(select(Slot::Rifle) == rifle && select(Slot::Pistol) == pistol && c.notice == "Klose K17 (Pistol)",
           "Number keys go straight to a kind of weapon and name it.");
    expect(select(Slot::Pistol) == magnum && select(Slot::Pistol) == pistol && select(Slot::Pistol) == magnum,
           "Pressing it again steps through that kind only.");
    expect(select(Slot::Rifle) == rifle && select(Slot::Pistol) == magnum, "Each key remembers its last weapon.");
    expect(select(Slot::Sniper) == magnum && c.notice == "No sniper", "A missing kind keeps the current weapon and says so.");
    expect(select(Slot::Unarmed) == joaat("WEAPON_UNARMED") && c.weaponIdx == -1 && select(Slot::Rifle) == rifle,
           "1 puts the weapon away without losing it.");
    const auto swap = [&] {
        now += 100;
        swap_to_last_weapon(c, true, false, true, false, false, false, false, now);
        return equipped;
    };
    select(Slot::Pistol);
    const auto handgun = equipped;
    expect(swap() == rifle && swap() == handgun, "X goes back and forth between two weapons.");
    select(Slot::Unarmed);
    expect(swap() == handgun && swap() == joaat("WEAPON_UNARMED"), "X also draws and holsters.");
    const auto cycle = [&](int step) {
        now += 100;
        cycle_clone_weapon(c, true, false, true, false, false, false, false, false, now, step);
        return equipped;
    };
    std::vector<std::uint32_t> forward, back;
    for (int i = 0; i < 4; ++i) forward.push_back(cycle(1));
    expect(forward.back() == joaat("WEAPON_UNARMED"), "The full cycle ends where it began.");
    for (int i = 0; i < 4; ++i) back.push_back(cycle(-1));
    expect(back[0] == forward[2] && back[1] == forward[1] && back[2] == forward[0] && back[3] == forward[3],
           "Stepping back visits the same weapons in reverse.");
    for (const auto& known : kKnownCloneWeapons) {
        expect(weapon_slot(known.hash, false) != Slot::None, "Every listed weapon needs a number key.");
    }
    equipped = activeMockCollection = 0;
}

void test_vehicle_ammo() {
    const AmmoNatives natives{true, true, true, true, true};
    CloneSlot driver{};
    driver.actor = {94, 0};
    const Ref vehicle{95, 0};
    equipped = 51;
    stock = 3;
    triggerCalls = ammoWrites = reloadCalls = 0;
    debitTrigger = true;
    const auto fire = [&](std::uint64_t now) {
        update_magazine(driver, {true, true}, false, true, true, now);
        fire_clone_weapon(driver, 51, {8, 0, 0.5f}, now, false, true, true, false,
                          true, false, natives, false, {}, vehicle);
        observe_clone_shot(driver, natives, false, now + 1);
    };
    fire(1000);
    fire(1300);
    expect(read_ammo(driver.actor, 51).total == 1 && triggerCalls == 2 && shotOwners.size() == 2 && !ammoWrites,
           "Two finite driver volleys spend two rounds through native trigger debits and the HUD stock reader.");
    fire(1600);
    fire(2000);
    expect(reloadCalls == 1 && stock == 1 && triggerCalls == 2,
           "Driver firing pauses at clip capacity and does not spend a round while reloading.");
    fire(3400);
    fire(3700);
    expect(read_ammo(driver.actor, 51).total == 0 && triggerCalls == 3 && shotOwners.size() == 3,
           "The last vehicle round fires exactly once and empty ammo blocks later requests.");
    debitTrigger = false;
    equipped = stock = 0;
    shotOwners.clear();
}

void test_parked_car_locks() {
    expect(prefer_protagonist_vehicle(100.0f, std::nullopt) &&
           prefer_protagonist_vehicle(64.0f, 9.1f) &&
           !prefer_protagonist_vehicle(64.0f, 9.0f) &&
           !prefer_protagonist_vehicle(100.1f, std::nullopt),
           "Prefer the shared car within 10 meters unless another car is within 3 meters.");
    for (int status : {0, 1, 2, 3, 7, 10}) {
        const auto parked = vehicle_entry_lock_actions(status, kDriverSeat, false);
        const auto carjack = vehicle_entry_lock_actions(status, kDriverSeat, true);
        const auto passenger = vehicle_entry_lock_actions(status, 0, false);
        const bool locked = status != 0 && status != 1;
        expect(parked.unlock == locked && carjack.unlock == locked && passenger.unlock == locked,
               "A clone can unlock any locked car from either seat.");
        expect(parked.breakWindow == (status == 2 || status == 7) && !carjack.breakWindow && !passenger.breakWindow,
               "Only locked, parked driver entry should break the front-left window.");
    }
}

void test_main_menu_layout() {
    using namespace shvi::ui;
    using coop_menu::Operation;
    const std::array<const char*, 19> labels{
        "P1", "P2", "P3", "P4", "Reunite team", "Dynamic camera", "Health Bars", "Ammo Display",
        "Phone (Dynamic Cam)", "Find teammates", "Split screen (test)", "Crew", "Weapons & pickups", "Friendly Fire", "Infinite Ammo", "P2-P4 Revive",
        "Appearance borrowing", "Testing", "Menu shortcut"};
    for (int clones = 0; clones <= 3; ++clones) {
        coop_menu::View view{};
        view.hasClones = clones != 0;
        view.cameraAvailable = clones != 0;
        for (int i = 0; i < clones; ++i) view.clones[i].state = coop_menu::SlotState::Active;
        coop_menu::Menu menu;
        menu.Update(view);
        menu.Handle(Action::Open);
        const int total = clones ? 19 : 17;
        auto checkPosition = [&](int n) {
            const auto layout = menu.Layout();
            const auto count = std::to_string(n) + " / " + std::to_string(total);
            expect(std::any_of(layout.begin(), layout.end(), [&](const auto& cmd) { return cmd.text == count; }),
                   "Root counter must track selectable rows only.");
            int next = 0;
            float lowest = 0.0f, row = 0.0f;
            constexpr const char* headings[]{"PLAYERS", "DISPLAY", "GAMEPLAY", "ADVANCED"};
            for (const auto& cmd : layout) {
                if (next < 4 && cmd.kind == DrawCmd::Text && cmd.text == headings[next]) {
                    expect(cmd.y > row, "Headings go down the page in order.");
                    row = cmd.y;
                    ++next;
                }
                lowest = std::max(lowest, cmd.y + cmd.h);
            }
            expect(next == 4, "Every group has its heading.");
            expect(lowest < 0.97f, "The menu must fit on the screen.");
        };
        if (clones) {
            const auto layout = menu.Layout();
            auto it = layout.begin();
            for (const auto label : labels) {
                it = std::find_if(it, layout.end(), [&](const auto& cmd) { return cmd.text == label; });
                expect(it != layout.end(), "Root labels must appear in the expected order.");
                if (it == layout.end()) return;
                ++it;
            }
        }
        KeyMap keys;
        menu.Handle(keys.Map(vk::Up));
        checkPosition(total);
        menu.Handle(keys.Map(vk::Down));
        int position = 0;
        for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
            if (!clones && (i == 4 || i == 5)) continue;
            checkPosition(++position);
            const auto command = menu.Handle(keys.Map(vk::Return));
            if (i == 4 || i == 5 || i == 6 || i == 7 || i == 8 || i == 13 || i == 14 || i == 15 || i == 18) {
                const auto expected = i == 4 ? Operation::Reunite : i == 5 ? Operation::Camera :
                    i == 6 ? Operation::CycleHealthBars : i == 7 ? Operation::ToggleAmmoDisplay :
                    i == 8 ? Operation::CyclePhoneCamera : i == 13 ? Operation::ToggleFriendlyFire :
                    i == 14 ? Operation::ToggleInfiniteAmmo :
                    i == 15 ? Operation::ToggleCloneRevive : Operation::CycleMenuShortcut;
                expect(command && command->operation == expected, "Root action must match the selected label.");
            } else {
                expect(!command && menu.IsOnTestingPage() == (i == 17), "Only Testing enables live control.");
                view.cameraSelected = !view.cameraSelected;
                menu.Update(view);
                const auto page = menu.Layout();
                expect(std::any_of(page.begin(), page.end(), [&](const auto& cmd) {
                    return cmd.text.rfind(labels[i], 0) == 0;
                }), "The matching submenu must stay open after updating state.");
                menu.Handle(keys.Map(vk::Back));
                checkPosition(position);
            }
            menu.Handle(keys.Map(vk::Down));
        }
        checkPosition(1);
    }
}

void test_crew() {
    using namespace coop_crew;
    Job job;
    for (int i = 0; i < 3; ++i) job.down(1, true, i == 0);
    job.down(0, true, false);
    auto r = job.finish(false, 90000);
    expect(r.grade == 'S' && r.carried == 1 && r.seconds == 90, "Four quiet ones in a minute and a half is the best grade, and P2 did more.");
    Job loud;
    for (int i = 0; i < 4; ++i) loud.down(i % 2, false, false);
    loud.lost(0, 150);
    loud.lost(1, 200);
    r = loud.finish(true, 600000);
    expect(r.score < 40 && r.grade == 'D' && r.carried == -1, "Loud, slow and shot to pieces is the worst.");
    expect(Job{}.finish(false, 0).score <= 100, "Nobody down is no division by zero.");

    SlowMoment slow;
    expect(!slow.update(1000), "Nothing to set at first.");
    expect(slow.start(0.3f, 900, 1000) && !slow.start(0.3f, 900, 3000), "Not one after the other.");
    expect(slow.update(1010) == 0.3f && !slow.update(1500), "Set once.");
    const auto easing = slow.update(1000 + 900 + 175);
    expect(easing && *easing > 0.5f && *easing < 0.8f, "Eases back.");
    expect(slow.update(3000) == 1.0f && !slow.update(3100), "And ends at exactly the usual speed.");

    Bag bag;
    for (std::size_t i = 0; i < Bag::kMost; ++i) bag.add({i + 1, 0, 5}, 0);
    expect(bag.full() && !bag.next(true, 1000), "Fresh things are not handed over yet.");
    for (auto& i : bag.items()) i.state = Bag::State::Carried;
    int given = 0;
    for (std::uint64_t t = 2000; t < 9000; t += 16) given += bag.next(true, t) != nullptr;
    expect(given == 4 && bag.offered() == 4 && !bag.full(), "Four at a time.");
    expect(!bag.next(false, 9100) && !bag.next(true, 9116), "Only after standing together for a moment.");

    Learned learned;
    expect(learned.learn(7) && learned.learn(3) && !learned.learn(7) && !learned.learn(0) && learned.knows(3) && !learned.knows(4), "Each kind once.");

    Race race;
    expect(race.update(1, 1, 5) == -1, "No race, no winner.");
    race.prepare(1, 2, 3);
    expect(race.update(1, 1, 5) == -1, "Not before go.");
    race.go(10);
    expect(race.update(20, 9, 20) == -1 && race.update(20, 5, 30) == 1 && race.wins[1] == 1 && !race.running, "First there wins, once.");

    Limp limp;
    expect(!limp.update(100, 200) && limp.update(60, 200) && limp.on && !limp.update(90, 200) && limp.update(110, 200) && !limp.on, "Limps until clearly better.");

    Chaos chaos;
    expect(chaos.update(true, 0, 1000) == Chaos::Step::Nothing && chaos.update(true, 0, 17000) == Chaos::Step::Begin, "The first one after a while.");
    expect(chaos.update(true, 0, 20000) == Chaos::Step::Nothing && chaos.update(true, 0, 40000) == Chaos::Step::End, "Each one ends.");
    expect(chaos.update(true, 0, 40000 + Chaos::kEveryMs) == Chaos::Step::Begin && chaos.event != chaos.last && chaos.update(false, 0, 120000) == Chaos::Step::End,
           "Never twice the same, and off ends it.");

    Watched watched;
    expect(watched.update(true, 1000) == Watched::Mood::Calm && watched.update(false, 6000) == Watched::Mood::Calm && watched.update(false, 8000) == Watched::Mood::Nervous &&
           watched.update(true, 9000) == Watched::Mood::Calm && watched.update(false, 22000) == Watched::Mood::Runs, "Runs when nobody looks.");
    expect(in_view(0, 5, 0, 1, 20) && !in_view(0, -5, 0, 1, 20) && in_view(0, -2, 0, 1, 20) && !in_view(0, 30, 0, 1, 20), "In front, or right beside.");
    for (int i = 0; i < 5; ++i) expect(most_health(static_cast<Role>(i), 200) >= 150 && move_rate(static_cast<Role>(i)) > 0.8f, "Every role can play.");

    const auto lines = coop_style::wrap("one two three four five six seven", 0.05f, 0.27f, 0, 3);
    expect(lines.size() == 3 && lines.back().size() > 3 && coop_style::wrap("", 0.1f, 0.3f, 0, 3).empty() && coop_style::wrap("word", 0.1f, 0.3f, 0, 3).size() == 1,
           "Long hints go over three lines at most.");
}

#include "coop_house_tests.inl"
#include "coop_contract_tests.inl"
#include "coop_more_tests.inl"
#include "coop_ears_tests.inl"
#include "coop_things_tests.inl"
#include "coop_ride_tests.inl"

void test_solo_camera_and_testing() {
    using shvi::ui::Action;
    coop_menu::View view{};
    view.cameraAvailable = true;
    view.testingEnabled = true;
    coop_menu::Menu solo;
    solo.Update(view);
    solo.Handle(Action::Open);
    for (int i = 0; i < 4; ++i) solo.Handle(Action::Down);
    const auto camera = solo.Handle(Action::Select);
    expect(camera && camera->operation == coop_menu::Operation::Camera, "Solo camera must be selectable.");
    CoopCamera cam{};
    cam.supported = true;
    cam.set_selected(true);
    cam.enable({Vec3{1, 2, 3}}, Vec3{1, -5, 7}, 56, false, {});
    cam.update_clone_session(false, true);
    cam.update_clone_session(true, false);
    expect(cam.selected && cam.active && cam.hasPose, "Preserve solo camera after the last clone leaves.");

    coop_menu::Menu menu;
    view.hasClones = view.testingAvailable = true;
    view.clones[1].state = coop_menu::SlotState::Active;
    menu.Update(view);
    menu.Handle(Action::Open);
    for (int i = 0; i < 17; ++i) menu.Handle(Action::Down);
    menu.Handle(Action::Select);
    menu.Handle(Action::Down);
    const auto control = menu.Handle(Action::Select);
    expect(control && control->operation == coop_menu::Operation::SetTestingTarget && control->slot == 2,
           "Testing must offer an active clone without a dedicated device.");
    const auto items = menu.Layout();
    expect(std::any_of(items.begin(), items.end(), [](const auto& item) {
        return item.text == "Control P3";
    }), "A lone second clone must still be labelled P3.");
    std::vector<CloneSlot> reordered(3);
    reordered[0].slotId = 2;
    reordered[1].slotId = 0;
    reordered[2].slotId = 1;
    std::size_t target = 0;
    for (std::size_t n = 1; n <= 3; ++n) {
        target = next_demo_target(target, reordered);
        expect(target == n && coop_menu::slot_tag(target - 1) == "P" + std::to_string(n + 1),
               "Cycling after revival must use slot numbers, regardless of actor order.");
    }
    expect(std::string(coop_menu::kPlayerTags.at(next_demo_target(target, reordered))) == "P1",
           "Cycling after P4 must return to the protagonist.");
}

void test_friendly_fire_menu() {
    using shvi::ui::Action;
    coop_menu::Menu menu;
    coop_menu::View view{};
    view.hasClones = true;
    view.cameraAvailable = true;
    menu.Update(view);
    menu.Handle(Action::Open);
    for (int i = 0; i < 13; ++i) menu.Handle(Action::Down);
    const auto shows = [&](std::string_view text) {
        const auto layout = menu.Layout();
        return std::any_of(layout.begin(), layout.end(), [text](const auto& cmd) { return cmd.text == text; });
    };
    const auto lit = [&] { // The switch beside Friendly Fire.
        const auto layout = menu.Layout();
        const auto row = std::find_if(layout.begin(), layout.end(), [](const auto& cmd) { return cmd.text == "Friendly Fire"; });
        return row != layout.end() && std::any_of(layout.begin(), layout.end(), [&](const auto& cmd) {
            return cmd.kind == shvi::ui::DrawCmd::Rect && cmd.color == shvi::ui::Color{255, 112, 122, 255} && std::fabs(cmd.y - row->y) < 0.014f;
        });
    };
    expect(shows("Friendly Fire") && !lit(), "The main menu must show Friendly Fire OFF by default.");
    shvi::ui::InputQueue keyboard(shvi::ui::KeyMap{{}});
    shvi::ui::InputQueue::OnKey(shvi::ui::vk::Return, 1, &keyboard);
    const auto keyCommand = menu.Handle(keyboard.Pop());
    expect(keyCommand && keyCommand->operation == coop_menu::Operation::ToggleFriendlyFire,
           "Keyboard Enter must select the Friendly Fire toggle.");
    view.friendlyFireEnabled = true;
    menu.Update(view);
    expect(lit(), "The Friendly Fire tag must update without reopening the menu.");
    GamepadMenuPoller poller;
    XInputState pads[4]{};
    const bool connected[4]{true, false, false, false};
    WinMmPadInfo joy[kMaxWinMmPads]{};
    pads[0].Gamepad.wButtons = kXInputA;
    const auto event = poller.poll(pads, connected, joy, 1000);
    const auto padCommand = menu.Handle(event.select ? Action::Select : Action::None);
    expect(padCommand && padCommand->operation == coop_menu::Operation::ToggleFriendlyFire,
           "Controller A must select the same Friendly Fire toggle after refreshing the menu.");
}

void test_ammo() {
    const AmmoNatives natives{true, true, true, true, true, false, true, true};
    const Ref player{1, 1};
    std::vector<CloneSlot> clones(1);
    auto& c = clones.front();
    c.actor = {2, 2};
    c.slotId = 2;
    g_magazines = false; // These count what the game charges, round by round.
    struct Again { ~Again() { g_magazines = true; } } again;
    PlayerIndicators hud;
    shvi::ui::DrawList draw;
    auto render = [&](bool infinite = false, bool dead = false) {
        hud.refresh(player, false, clones, {}, false, .016f);
        hud.sample_ammo(51, dead, infinite, natives, true, false, true, 2000);
        draw.clear();
        append_health_hud(draw, hud, false);
    };
    equipped = 51;
    stock = 0;
    render();
    expect(draw.size() == 6 && draw.back().text == "OUT OF AMMO" && draw.back().color.g < 100 &&
           draw[4].text == "P4", "Ammo-only HUD uses stable slots and red for native zero.");
    failAmmoRead = true;
    render();
    expect(draw.empty(), "Failed dispatch cannot report an empty inventory.");
    failAmmoRead = false;
    stock = 9;
    reloading = true;
    render();
    expect(draw.back().text == "RELOADING", "A reload with stock is distinct from exhaustion.");
    reloading = false;
    g_magazines = true;
    clones.front().magazine.hold(51, 6);
    clones.front().magazine.fired();
    render();
    expect(draw.back().text == "5 / 4", "The magazine, and what is left besides.");
    clones.front().magazine.forget();
    g_magazines = false;
    reloading = true;
    reloading = false;
    equipped = joaat("WEAPON_UNARMED");
    render();
    expect(draw.back().text == "UNARMED", "Weapon changes discard old ammo.");
    equipped = 51;
    ammoReads = 0;
    render(true);
    expect(hud.slots[3].unlimited && !hud.slots[0].unlimited && draw[2].text == "9" &&
           ammoReads == 1 && draw.size() > 6, "Infinity glyph belongs to clones only.");
    render(false, true);
    expect(draw.size() == 3 && draw.back().text == "9", "Dead protagonist has no stale ammo.");
    ammoReads = 0;
    hud.refresh(player, false, clones, {}, false, .016f);
    draw.clear();
    append_health_hud(draw, hud, false);
    expect(draw.empty() && !ammoReads, "Both displays disabled skip reads and clear the previous row.");
    auto fire = [&](int time, bool infinite) {
        fire_clone_weapon(c, 51, {}, time, false, true, true, false, false, true, natives, infinite);
    };
    shotOwners.clear();
    ammoWrites = triggerCalls = 0;
    stock = 300;
    debitTrigger = true;
    fire(1000, false);
    expect(stock == 299 && triggerCalls == 1 && shotOwners.empty() && c.pendingShot.immediate == 299,
           "Finite mode uses just the clone trigger and reads its actual debit.");
    observe_clone_shot(c, natives, false, 1005);
    observe_clone_shot(c, natives, false, 1007);
    expect(shotOwners.size() == 1 && same(shotOwners.front(), c.actor), "One confirmed ray from P4 only.");
    fire(1010, false);
    expect(stock == 299 && !ammoWrites && triggerCalls == 1, "Held input cannot charge a second time.");
    debitTrigger = false;
    fire(1300, false);
    expect(stock == 299 && c.pendingShot.immediate == 299, "Dispatch alone cannot prove a shot.");
    observe_clone_shot(c, natives, false, 1310);
    observe_clone_shot(c, natives, false, 1320);
    expect(c.pendingShot.type && shotOwners.size() == 1, "An unchanged tick is not a hit.");
    --stock; // the mock engine posts the actual inventory change a frame later
    observe_clone_shot(c, natives, false, 1340);
    render();
    expect(draw.back().text == "298" && !ammoWrites, "Delayed debit is never duplicated.");
    fire(1600, false);
    observe_clone_shot(c, natives, false, 1851);
    expect(shotOwners.size() == 2 && stock == 298 && !ammoWrites, "A rejected trigger must not cost ammunition.");
    failTrigger = true;
    fire(1900, false);
    failTrigger = false;
    expect(!c.pendingShot.type && shotOwners.size() == 2 && !ammoWrites,
           "A dispatch error cannot fall back to an extra ray or spend inventory.");
    reloading = true;
    fire(2200, false);
    reloading = false;
    failAmmoRead = true;
    fire(2500, false);
    failAmmoRead = false;
    stock = 0;
    fire(2800, false);
    expect(triggerCalls == 4, "No finite trigger while reloading, on unreadable stock or at zero.");
    stock = 1;
    debitTrigger = true;
    fire(3100, false);
    observe_clone_shot(c, natives, false, c.lastShotMs + 16);
    fire(3400, false);
    expect(shotOwners.size() == 3 && stock == 0 && triggerCalls == 5 && !ammoWrites, "Pickup permits exactly one last round.");
    debitTrigger = false;
    fire(3700, true);
    observe_clone_shot(c, natives, true, c.lastShotMs + 16);
    expect(shotOwners.size() == 4 && !stock && !ammoWrites, "Infinite mode fires at zero without a grant.");
    stock = 5;
    debitRay = true;
    fire(4000, true);
    observe_clone_shot(c, natives, true, c.lastShotMs + 16);
    expect(stock == 5 && ammoWrites == 1 && same(ammoOwner, c.actor), "Only restore the clone debit.");
    fire(4300, true);
    expect(shotOwners.size() == 6, "Unlimited keeps firing.");
    debitRay = false;
    fire(6400, true);
    --stock;
    observe_clone_shot(c, natives, true, c.lastShotMs + 16);
    expect(stock == 5 && ammoWrites == 3, "A delayed clone debit is restored once.");
    fire(6700, true);
    stock = 8;
    observe_clone_shot(c, natives, true, c.lastShotMs + 16);
    expect(stock == 8 && ammoWrites == 3, "Preserve pickups across observation.");
    debitTrigger = true;
    fire(7000, false);
    observe_clone_shot(c, natives, false, c.lastShotMs + 16);
    expect(stock == 7 && ammoWrites == 3, "Live OFF stops restoration immediately.");
    {
        // Infinite Ammo with the real gun: same trigger as finite mode, and the round comes back.
        const auto keepStock = stock;
        const auto rays = shotOwners.size();
        const auto pulls = triggerCalls, writes = ammoWrites;
        const auto real = [&](int time) {
            fire_clone_weapon(c, 51, {}, time, false, true, true, false, false, true, natives, true, {}, {}, false, true);
        };
        stock = 30;
        c.silentTriggers = 0;
        debitTrigger = true;
        debitRay = false;
        real(7050 + 250);
        expect(triggerCalls == pulls + 1 && stock == 29 && c.pendingShot.refill, "Infinite Ammo fires the real gun.");
        observe_clone_shot(c, natives, true, c.lastShotMs + 16);
        expect(stock == 30 && ammoWrites == writes + 1 && !c.pendingShot.type && !c.silentTriggers, "The round is given back.");
        debitTrigger = false;
        for (int i = 0; i < 3; ++i) {
            real(7600 + i * 600);
            expect(c.pendingShot.refill, "Still trying the real gun.");
            observe_clone_shot(c, natives, true, c.lastShotMs + 100);
            expect(c.pendingShot.type != 0, "The charge may arrive late.");
            observe_clone_shot(c, natives, true, c.lastShotMs + 260);
        }
        const auto before = shotOwners.size();
        real(9600);
        expect(c.silentTriggers == 3 && triggerCalls == pulls + 4 && shotOwners.size() == before + 1,
               "A gun that never answers goes back to bare bullets, so no shot is lost for long.");
        observe_clone_shot(c, natives, true, c.lastShotMs + 16);
        c.silentTriggers = 0;
        debitTrigger = true;
        c.lastShotMs = 7016;
        c.magazine.forget();
        stock = keepStock;
        triggerCalls = pulls;
        ammoWrites = writes;
        shotOwners.resize(rays);
    }
    const Ref target{8, 2};
    auto aimed = [&](int time) {
        fire_clone_weapon(c, 51, {10, 2, 1}, time, false, true, true, false, true, true, natives, false, target);
    };
    const auto rays = shotOwners.size();
    aimed(7300);
    targetHit = true;
    observe_clone_shot(c, natives, false, 7320);
    expect(shotOwners.size() == rays && stock == 6, "Newly attributed native hit suppresses extra damage.");
    aimed(7600);
    targetHealth = 80;
    observe_clone_shot(c, natives, false, 7620);
    expect(shotOwners.size() == rays && stock == 5, "Repeated native damage must not stack with a ray.");
    aimed(7900);
    observe_clone_shot(c, natives, false, 7920);
    expect(shotOwners.size() == rays + 1 && stock == 4, "Old attribution cannot suppress fresh assisted damage.");
    targetHit = false;
    targetHealth = 100;
    debitRay = true;
    fire(8200, false);
    observe_clone_shot(c, natives, false, 8220);
    expect(stock == 3 && ammoWrites == 4 && same(ammoOwner, c.actor), "Restore only a second synchronous debit.");
    debitRay = false;
    debitTrigger = false;
    fire(8500, false);
    stock = 9;
    observe_clone_shot(c, natives, false, 8510);
    expect(!c.pendingShot.type && shotOwners.size() == rays + 2 && stock == 9, "Pickup cancels ambiguous debit.");
    clones.clear();
    render();
    expect(draw.empty(), "Last removal clears ammo too.");
    clones.emplace_back();
    clones.front().slotId = 2;
    clones.front().actor = {3, 3};
    stock = 17;
    render();
    expect(draw.back().text == "17", "A reused slot reads the new actor after a pickup or respawn.");
    stock = 4;
    render();
    expect(draw.back().text == "4", "An external stock change must be visible on the next frame.");
    equipped = 0;
    shotOwners.clear();
}

void test_health_bars() {
    using namespace coop_health;
    using shvi::ui::Action;
    const auto dir = std::filesystem::current_path() / ("health-regression-" + std::to_string(now_ms()));
    expect(std::filesystem::create_directory(dir), "Create isolated health preferences.");
    const auto path = dir / "coop.ini";
    expect(coop_menu::View{}.ammoDisplay && !coop_menu::View{}.infiniteAmmo, "Default ammo settings.");
    expect(load_health_bars(path) == Mode::Both, "Missing config defaults to Both.");
    std::ofstream(path) << "friendly_fire = on\nclone_revive = auto\n";
    expect(save_coop_setting(path, "ammo_display", "off") && save_coop_setting(path, "infinite_ammo", "on") &&
           coop_setting_is(path, "ammo_display", "off") && coop_setting_is(path, "infinite_ammo", "on"),
           "Both ammo preferences round-trip in a legacy file.");
    expect(load_health_bars(path) == Mode::Both && parse("bogus") == Mode::Both, "Legacy and invalid default to Both.");

    coop_menu::Menu menu;
    coop_menu::View view{};
    view.hasClones = view.cameraAvailable = true;
    menu.Update(view);
    menu.Handle(Action::Open);
    for (int i = 0; i < 6; ++i) menu.Handle(Action::Down);
    PlayerIndicators players;
    std::vector<CloneSlot> clones(1);
    clones[0].actor = {4, 8};
    clones[0].slotId = 2;
    const Ref player{1, 7};
    shvi::ui::InputQueue keyboard(shvi::ui::KeyMap{{}});
    GamepadMenuPoller poller;
    XInputState pads[4]{};
    const bool connected[4]{true};
    WinMmPadInfo joy[kMaxWinMmPads]{};
    int tick = 1000;
    for (const auto mode : {Mode::Both, Mode::Off, Mode::Hud, Mode::Overhead}) {
        const auto index = static_cast<unsigned>(mode);
        const auto layout = menu.Layout();
        const auto shows = [&](std::string_view text) {
            return std::any_of(layout.begin(), layout.end(), [&](const auto& cmd) { return cmd.text == text; });
        };
        expect(view.healthBars == mode && shows("Health Bars") && shows(labels[index]), "Live menu mode.");
        expect(save_coop_setting(path, "health_bars", keys[index]) && load_health_bars(path) == mode &&
               coop_setting_is(path, "friendly_fire", "on") && coop_setting_is(path, "clone_revive", "auto"),
               "All modes round-trip alongside gameplay settings.");
        healthReads = maxReads = 0;
        players.refresh(player, false, clones, {true}, mode != Mode::Off, .033f);
        expect(healthReads == (mode == Mode::Off ? 0 : 2) && maxReads == healthReads, "One pair per actor or none.");
        shvi::ui::DrawList draw;
        if (hud(mode)) append_health_hud(draw, players);
        if (mode == Mode::Hud || mode == Mode::Both) {
            expect(draw.size() == 10 && draw[1].text == "P1" && draw[4].text == "50%" &&
                   draw[6].text == "P4" && draw[9].text == "25%", "Compact HUD uses permanent slots and real maxima.");
        } else expect(draw.empty(), "No HUD in Overhead or OFF.");
        draw.clear();
        const auto& slot = players.slots[3];
        expect(slot.inVehicle && same(slot.actor, clones[0].actor), "Vehicle state follows the actor.");
        append_badge(draw, .5f, .5f, kPlayerColors[3], "P4", slot.gauge, mode);
        const bool bar = mode == Mode::Both || mode == Mode::Overhead;
        expect(draw.size() == (bar ? 7 : 4) && draw.back().text == "P4", "Only overhead modes extend the open-menu tag.");
        if (bar) expect(draw[3].y > draw[0].y + draw[0].h && draw[4].w == draw[3].w * .25f, "Fill below badge.");
        expect(healthReads == (mode == Mode::Off ? 0 : 2) && maxReads == healthReads, "Rendering never samples health.");

        pads[0].Gamepad.wButtons = index % 2 ? kXInputA : 0;
        const auto event = poller.poll(pads, connected, joy, tick += 300);
        if (!event.select) shvi::ui::InputQueue::OnKey(shvi::ui::vk::Return, 1, &keyboard);
        expect(event.select == (index % 2 == 1), "Controller selects alternating modes.");
        const auto command = menu.Handle(event.select ? Action::Select : keyboard.Pop());
        expect(command && command->operation == coop_menu::Operation::CycleHealthBars, "Select cycles without closing.");
        view.healthBars = next(mode);
        menu.Update(view);
    }
    expect(view.healthBars == Mode::Both, "A full cycle returns to Both.");
    std::filesystem::remove(path);
    std::filesystem::remove(dir);
    for (int i = 0; i < 20; ++i) {
        removals.clear();
        players.refresh(player, false, clones, {}, true, .033f);
        expect(players.slots[3].gauge.fill == .25f, "Recreated slot starts at current health.");
        removals.emplace_back(clones[0], Cleanup::Remove, 0);
        players.refresh(player, false, clones, {}, true, .033f);
        expect(!valid(players.slots[0].actor) && !valid(players.slots[3].actor), "Last removal hides P1 too.");
    }
    clones.resize(3);
    removals.clear();
    clones[1].actor = {2, 9};
    clones[1].slotId = 0;
    clones[2].actor = {3, 10};
    clones[2].slotId = 1;
    const std::vector<bool> vehicles{false, true, false};
    shvi::ui::DrawList frame;
    frame.reserve(64);
    const auto capacity = frame.capacity();
    const auto start = std::chrono::steady_clock::now();
    healthReads = maxReads = 0;
    constexpr int frames = 10000;
    for (int n = 0; n < frames; ++n) {
        players.refresh(player, false, clones, vehicles, true, .033f);
        frame.clear();
        append_health_hud(frame, players);
        for (std::size_t i = 0; i < players.slots.size(); ++i) {
            const auto& slot = players.slots[i];
            append_badge(frame, .2f * (i + 1), .5f, kPlayerColors[i], coop_menu::kPlayerTags[i],
                         slot.gauge, Mode::Both);
        }
    }
    const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start);
    std::printf("Four players, Both (mock natives, CPU only): %.2f us/frame over %d frames\n",
                elapsed.count() / frames, frames);
    expect(healthReads == 4 * frames && maxReads == healthReads && frame.size() == 48 &&
           frame.capacity() == capacity, "Four players share samples and reuse the draw buffer.");
    expect(frame[6].text == "P2" && frame[11].text == "P3" && frame[16].text == "P4" &&
           players.slots[1].inVehicle, "Creation order and vehicles cannot reorder the HUD.");
    struct Size { int w, h; };
    for (auto size : {Size{1280, 720}, Size{1920, 1080}, Size{3440, 1440}, Size{1024, 768}, Size{3840, 2160}}) {
        for (std::size_t i = 0; i < frame.size(); ++i) {
            const auto& cmd = frame[i];
            expect(std::floor(cmd.x * size.w) >= 0 && std::ceil((cmd.x + cmd.w) * size.w) <= size.w &&
                   std::floor(cmd.y * size.h) >= 0 && std::ceil((cmd.y + cmd.h) * size.h) <= size.h,
                   "Draw geometry fits the viewport.");
            if (i < 20) {
                expect(cmd.x >= .83f && cmd.x + cmd.w <= .971f && cmd.y >= .27f && cmd.y + cmd.h < .40f,
                       "HUD stays in the right margin below the counters and clears the center and menu.");
            }
            if (cmd.kind == shvi::ui::DrawCmd::Rect)
                expect(cmd.h * size.h >= 1, "Rectangles remain visible at low resolutions.");
        }
    }
    Gauge gauge;
    gauge.update(200, 200, .033f, true);
    gauge.update(50, 200, .033f, false);
    expect(gauge.fraction == .25f && gauge.fill > .25f && gauge.fill < .7f, "Smooth damage with immediate percentage.");
    gauge.update(200, 200, .033f, false);
    expect(gauge.fill > .7f && gauge.fill < 1.f, "Smooth healing.");
    gauge.update(-1, 200, .033f, false);
    expect(gauge.fill == 0, "Dead health clamps immediately.");
    gauge.update(80, 200, .033f, false);
    expect(gauge.fill == .4f, "Revival resets interpolation.");
    gauge.update(80, 100, .033f, false);
    expect(gauge.fill == .8f, "New maximum resets interpolation.");
    gauge.update(500, 100, .033f, true);
    expect(gauge.fill == 1, "Replacement clamps over-heal.");
    gauge.update(100, 0, .033f, false);
    expect(!gauge.maximum && !gauge.fill, "Invalid maximum suppresses stale health.");
    expect(health_color(0).g < health_color(.5f).g && health_color(1).r < health_color(.5f).r,
           "Red through yellow to green.");
}

void test_protagonist_input() {
    using coop_input::Route;
    expect(protagonist_route(InputDevice::Pad0, true, true, false) == Route::Legacy,
           "Solo automatic play must leave keyboard and controller routing to the host.");
    for (const int key : std::array<int, 4>{shvi::ui::vk::Return, kVkEscape, shvi::ui::vk::Left, kVkW}) {
        expect(keyboard_gameplay_active([key](int vk) { return vk == key; }),
               "Game menu and movement keys must be able to take over from an idle controller.");
    }
    expect(!keyboard_gameplay_active([](int vk) { return vk == kVkCtrl || vk == kVkW; }),
           "Co-op shortcuts must not switch the protagonist to the keyboard.");
    const auto controller = protagonist_route(InputDevice::Pad1, false, true, false);
    expect(controller != Route::Keyboard && controller != Route::Muted && controller != Route::Legacy,
           "Explicit controller selection must still route to the selected controller.");
    expect(protagonist_route(InputDevice::Pad1, false, true, true) == Route::Keyboard,
           "An unused keyboard must be available even with a controller assigned to the protagonist.");
    expect(protagonist_route(InputDevice::Pad1, false, false, true) == controller &&
           protagonist_route(InputDevice::Keyboard, false, false, true) == Route::Muted,
           "An active clone's keyboard must never also feed the protagonist.");
    expect(protagonist_route(InputDevice::Pad1, false, true, true) == Route::Keyboard,
           "The protagonist must regain keyboard input when the keyboard clone is gone.");

    using D = InputDevice;
    std::vector<CloneSlot> team(kMaxClones);
    for (std::size_t i = 0; i < team.size(); ++i) team[i].slotId = i;
    for (const int key : {kVkW, kVkRButton, kVkLButton, int('Q'), int('E')}) {
        const bool active = keyboard_gameplay_active([key](int vk) { return vk == key; });
        expect(active, "Exercise a key or mouse button that could otherwise activate P1.");
        for (auto& owner : team) {
            owner.device = D::Keyboard;
            const bool free = !device_in_use(team, D::Keyboard);
            expect(protagonist_route(D::Pad0, false, free, active) == Route::Controller1 &&
                   protagonist_gameplay_device(D::Pad0, free, active) == D::Pad0 &&
                   protagonist_gameplay_device(D::Keyboard, free, active) == D::None,
                   "A clone taking the keyboard must immediately exclude native and custom P1 input.");
            for (const auto& c : team)
                expect((clone_gameplay_device(c, 0, D::Pad0) == D::Keyboard) == (&c == &owner),
                       "Only the permanently assigned clone may read the keyboard and mouse.");
            owner.device = D::None;
        }
        for (std::size_t target : {1u, 2u, 3u, 0u}) {
            expect(protagonist_route(D::Keyboard, false, true, active, target != 0) ==
                   (target ? Route::Muted : Route::Keyboard), "Testing must mute P1 until control returns.");
            for (const auto& c : team)
                expect((clone_gameplay_device(c, target, D::Keyboard) == D::Keyboard) == (target == c.slotId + 1) &&
                       c.device == D::None, "Testing transfers only the main device without saving it.");
        }
    }
}

void test_clone_removal() {
    RemovalMock engine;
    removalMock = &engine;
    const RemovalSupport cap{true,true,true,true,true,true,true,true,false,true,true,true,true};
    CloneSlot clone{};
    clone.actor = engine.actor;
    clone.wasInVeh = clone.wasMoving = clone.wasAiming = true;
    Removal r(clone, Cleanup::Remove, 0);
    auto poll = [&](std::uint64_t now) { return poll_removal(r, engine.protagonist, cap, now); };
    auto missing = cap;
    missing.context = false;
    expect(!poll_removal(r, engine.protagonist, missing, 0) && !engine.deleteCalls, "Missing bridge must fail closed.");
    engine.validContext = false;
    expect(!poll(1) && !engine.deleteCalls && !engine.claimed, "No deletion outside a mission context.");
    engine.validContext = engine.alreadyOwned = true;
    expect(poll(16) && engine.deleteCalls == 1 && !engine.claimed && !engine.exists,
           "Consume the next eligible tick without waiting 100 ms.");
    expect(poll(17) && engine.deleteCalls == 1, "Already absent requires no additional writes.");

    engine = {};
    engine.refusesRemoval = true;
    r = Removal(clone, Cleanup::Replace, 0);
    expect(!poll(0) && !poll(249) && engine.deleteCalls == 1 && same(r.actor, engine.actor),
           "Pointer clearing cannot confirm deletion or destroy the original reference.");
    expect(!poll(250) && engine.claims == 1 && !poll(749) && engine.deleteCalls == 2,
           "One non-transferring claim and bounded backoff after refusal.");
    expect(!poll(750) && !poll(4999) && !r.removalFailed && !poll(5000) && r.removalFailed,
           "Timeout must preserve the full five seconds.");
    const int writes = engine.deleteCalls;
    expect(!poll(6500) && engine.deleteCalls == writes && engine.clearTasks == 1 && engine.keepOff == 1,
           "Failed removal must stop writes and avoid repeatedly interrupting tasks.");
    removals.push_back(r);
    expect(detaching(engine.actor) && !detaching(engine.protagonist) &&
           !is_combat_candidate(engine.actor, {}, engine.protagonist, {}, true, true) &&
           find_active_clone(removals, 0) != removals.end(), "Failed replacement reserves its slot and excludes world targets.");
    removals.clear();
    r.start(7000);
    expect(!poll(7000) && !poll(12000) && r.removalFailed, "A second refusal remains recoverable.");
    r.start(13000);
    engine.refusesRemoval = false;
    expect(poll(13000) && engine.claims == 1 && engine.clearTasks == 1, "Retries reuse identity and preparation.");
    engine = {};
    engine.mission = true;
    r = Removal(clone, Cleanup::Remove, 100);
    expect(!poll(100) && !poll(340) && !engine.claims && !engine.deleteCalls && r.ownerMisses == 2,
           "An unrelated mission context must not mutate an actor or trigger backoff.");
    engine.alreadyOwned = engine.refusesRemoval = true;
    expect(!poll(350) && engine.deleteCalls == 1, "The first matching mission owner can request deletion.");
    engine.exists = false;
    engine.failExistence = true;
    expect(!poll(351) && r.faults == 1, "A zero result from a failed dispatch must not confirm deletion.");
    engine.failExistence = false;
    expect(poll(352) && engine.deleteCalls == 1, "Delayed disappearance is observed during backoff.");

    engine = {};
    clone.usesNpcAppearance = true;
    clone.npcRelationship = 5;
    clone.npcDefaultRelationship = 8;
    clone.npcBlockedEvents = true;
    engine.mission = engine.refusesRemoval = true;
    r = Removal(clone, Cleanup::Reset, 0);
    expect(!poll(0) && !engine.returns, "Do not release an NPC in a foreign mission context.");
    engine.alreadyOwned = true;
    expect(!poll(1) && engine.returns == 1 && engine.exists && same(r.actor, engine.actor) &&
           engine.group == 5 && engine.defaultGroup == 8 && engine.blocked == 1 && engine.ambient == 1 &&
           engine.keepOff == 1 && !engine.claims && !engine.deleteCalls, "Return a borrowed NPC with its saved AI and groups.");
    expect(!poll(5000) && r.removalFailed, "An NPC still on mission cannot free the slot.");
    engine.mission = false;
    expect(poll(6000) && engine.exists && engine.returns == 1 && !engine.deleteCalls,
           "Late NPC release is confirmed without deleting the NPC.");
    clone.usesNpcAppearance = false;
    clone.persChar = engine.persistent;
    r = Removal(clone, Cleanup::Replace, 0);
    expect(!poll(0) && !engine.despawnCalls, "A changed persistent mapping must not despawn another actor.");
    engine.persistentActor = engine.actor;
    expect(!poll(10) && engine.despawnCalls == 1, "Keep a rejected persistent despawn pending.");
    engine.refusesRemoval = false;
    expect(poll(260) && engine.despawnCalls == 2 && !engine.deleteCalls, "Only use mapped persistent despawn.");
    engine = {};
    clone = {};
    clone.actor = engine.protagonist;
    r = Removal(clone, Cleanup::Remove, 0);
    expect(!poll_removal(r, engine.actor, cap, 0) && !engine.deleteCalls, "Protect the live protagonist.");
    PlayerAimPose pose;
    pose.update(true, 42);
    ProtagonistCombatState combat{};
    combat.wasAiming = true;
    combat.aimLock = engine.actor;
    PassengerEntry passenger;
    passenger.nearest = {22, 41};
    passenger.checkAgainMs = 123;
    passenger.redirect(true);
    PlayerIndicators indicators{};
    indicators.slots[0].actor = engine.protagonist;
    indicators.slots[1].actor = engine.actor;
    shvi::ui::DrawList marks(2);
    CoopCamera camera{};
    camera.supported = true;
    camera.update_clone_session(false, true);
    camera.resume();
    const auto releases = cameraReleases;
    set_demo_target(1);
    restore_solo(engine.protagonist, true, pose, combat, passenger, camera, indicators, marks);
    expect(!pose.active && !combat.wasAiming && !valid(combat.aimLock) && !g_demoTarget &&
           !passenger.redirecting && !valid(passenger.nearest) && !passenger.checkAgainMs &&
           !camera.active && !camera.selected && cameraReleases == releases + 1 &&
           !valid(indicators.slots[0].actor) && !valid(indicators.slots[1].actor) && marks.empty(),
           "Last detachment restores P1 aim, camera, controls, vehicle cache, tags and health HUD.");
    aimTransitions.clear();
    cameraReleases = releases;
    int freed = 0, created = 0;
    const auto advance = [&](std::uint64_t now) {
        advance_cleanup(removals.begin(), engine.protagonist, cap, now,
            [&](std::size_t slot) { expect(!cleaning(slot), "Release only after confirmation."); ++freed; },
            [&](std::size_t slot) { expect(!cleaning(slot), "Reset requires an empty slot."); ++created; return true; });
    };
    clone.actor = engine.actor;
    removals.emplace_back(clone, Cleanup::Replace, 0);
    advance(0);
    expect(cleaning(0) && !freed && !created, "A live predecessor blocks a second replacement.");
    engine.exists = false;
    advance(1);
    expect(!cleaning(0) && !freed && !created, "Retiring an appearance preserves the successor and device.");
    removals.emplace_back(clone, Cleanup::Reset, 0);
    advance(2);
    expect(created == 1 && !freed && !cleaning(0), "Default appearance is queued exactly once.");
    engine.deleteCalls = 0;
    for (int cycle = 0; cycle < 32; ++cycle) {
        engine.exists = engine.alreadyOwned = true;
        ++engine.actor.hi;
        clone.actor = engine.actor;
        removals.emplace_back(clone, Cleanup::Remove, 0);
        advance(0);
        expect(!cleaning(0) && freed == cycle + 1 && !engine.exists, "Fresh actor releases one device.");
        expect(!detaching(clone.actor) && engine.deleteCalls == cycle + 1, "No stale references across generations.");
    }
    removalMock = nullptr;
}

void test_exclusive_driver_guard() {
    exclusiveDriverCalls.clear();
    missingEntity = {};
    failExclusiveDriver = false;

    const Ref carA{10, 1}, carB{10, 2}, p2{20, 1}, p3{20, 2};
    ExclusiveDriverGuard unsupported(false);
    unsupported.sync({{carA, p2}});
    unsupported.release_driver(p2);
    unsupported.release_all();
    expect(exclusiveDriverCalls.empty() && !unsupported.active_for(carA, p2),
           "Unsupported exclusive driver guard must not dispatch natives.");

    ExclusiveDriverGuard guard(true);
    guard.sync({{carA, p2}});
    expect(exclusiveDriverCalls.size() == 1 &&
           same(exclusiveDriverCalls[0].vehicle, carA) &&
           same(exclusiveDriverCalls[0].driver, p2) &&
           exclusiveDriverCalls[0].index == 0 &&
           guard.active_for(carA, p2),
           "Acquire exclusive driver once for a protected clone vehicle.");

    guard.sync({{carA, p2}});
    expect(exclusiveDriverCalls.size() == 1,
           "Steady-state sync must not spam SET_VEHICLE_EXCLUSIVE_DRIVER.");

    guard.sync({{carA, p3}, {carB, p2}});
    expect(exclusiveDriverCalls.size() == 3 &&
           same(exclusiveDriverCalls[1].vehicle, carA) && same(exclusiveDriverCalls[1].driver, p3) &&
           same(exclusiveDriverCalls[2].vehicle, carB) && same(exclusiveDriverCalls[2].driver, p2) &&
           guard.active_for(carA, p3) && guard.active_for(carB, p2),
           "Driver swap and second vehicle must update cleanly.");

    guard.release_driver(p3);
    expect(exclusiveDriverCalls.size() == 4 &&
           same(exclusiveDriverCalls[3].vehicle, carA) && !valid(exclusiveDriverCalls[3].driver) &&
           exclusiveDriverCalls[3].index == 0 &&
           !guard.active_for(carA, p3) && guard.active_for(carB, p2),
           "Releasing one departing driver must clear only its vehicle with Ref{}.");

    missingEntity = carB;
    guard.release_all();
    expect(exclusiveDriverCalls.size() == 4 && !guard.active_for(carB, p2),
           "Releasing a nonexistent vehicle must clear tracking without calling the native.");
    missingEntity = {};

    failExclusiveDriver = true;
    guard.sync({{carA, p2}});
    expect(exclusiveDriverCalls.size() == 5 && !guard.active_for(carA, p2),
           "Failed dispatch must not mark exclusive driver as active.");
    failExclusiveDriver = false;

    guard.sync({{carA, p2}});
    expect(guard.active_for(carA, p2), "Acquire must succeed once dispatch recovers.");
    guard.sync({});
    expect(exclusiveDriverCalls.size() == 7 &&
           same(exclusiveDriverCalls[6].vehicle, carA) && !valid(exclusiveDriverCalls[6].driver) &&
           !guard.active_for(carA, p2),
           "Empty desired set must release exclusive driver so no permanent vehicle state remains.");
    guard.sync({{carA, p2}});
    failExclusiveDriver = true;
    guard.release_driver(p2);
    expect(guard.active_for(carA, p2), "Failed release must stay tracked.");
    guard.sync({{carA, p3}});
    expect(guard.active_for(carA, p2) && !guard.active_for(carA, p3),
           "Failed replacement must retain the previous guard.");
    failExclusiveDriver = false;
    guard.release_all();
    expect(!guard.active_for(carA, p2) && !valid(exclusiveDriverCalls.back().driver),
           "Retry release once dispatch recovers.");

    // Passenger seat-hold retention after the clone driver steps out.
    const Ref p1{20, 0};
    std::vector<CloneSlot> team(2);
    team[0].actor = p2;
    team[1].actor = p3;
    guard.sync({{carA, p2}});
    expect(same(guard.driver_for(carA), p2) && !valid(guard.driver_for(carB)),
           "driver_for must report the current holder only for guarded vehicles.");

    std::vector<ExclusiveDriverGuard::Entry> desired;
    retain_passenger_driver_guard(true, carA, Ref{}, p1, team, 1000, guard, desired);
    expect(desired.size() == 1 && same(desired[0].vehicle, carA) && same(desired[0].driver, p2),
           "P1 seated as passenger must retain the departed driver's exclusive reservation.");

    std::array<std::uint64_t, 4> savedOccupants{};
    std::copy_n(occupants, savedOccupants.size(), savedOccupants.begin());
    const auto savedUnavailableSeat = unavailableSeat;
    const auto savedPassengerCount = passengers;
    passengers = 2;
    occupants[0] = 0;
    occupants[1] = p1.lo;
    occupants[2] = 0;
    unavailableSeat = kDriverSeat;
    expect(choose_vehicle_seat(carA, true, {}, p1, team, p2, 1000, false, guard.active_for(carA, p2)) == kDriverSeat,
           "The exiting P2 can reboard the guarded, empty driver seat while P1 stays in front.");
    expect(choose_vehicle_seat(carA, true, {carA, kDriverSeat}, p1, team, p2, 1000, false, true) == 1,
           "The returning driver still respects P1's voluntary driver-seat reservation.");
    occupants[0] = p1.lo;
    occupants[1] = 0;
    expect(choose_vehicle_seat(carA, true, {}, p1, team, p2, 1000, false, true) == kFrontPassengerSeat,
           "When P1 drives, even the former exclusive driver reboards a passenger seat.");
    std::copy(savedOccupants.begin(), savedOccupants.end(), occupants);
    unavailableSeat = savedUnavailableSeat;
    passengers = savedPassengerCount;

    // Unrelated vehicles without an active guard must remain untouched.
    desired.clear();
    retain_passenger_driver_guard(true, carB, Ref{}, p1, team, 1000, guard, desired);
    expect(desired.empty(), "Unrelated passenger vehicles must not acquire an exclusive driver.");

    // Another live clone boarding the vacant driver seat must receive the reservation seamlessly.
    team[1].targetVeh = carA;
    team[1].targetSeat = kDriverSeat;
    team[1].targetVehUntilMs = 5000;
    desired.clear();
    retain_passenger_driver_guard(true, carA, Ref{}, p1, team, 1000, guard, desired);
    expect(desired.size() == 1 && same(desired[0].vehicle, carA) && same(desired[0].driver, p3),
           "Another clone boarding the driver seat must supersede the departed driver's hold.");
    expect(guard.claim_driver(carA, p3) && same(guard.driver_for(carA), p3),
           "claim_driver must transfer exclusive ownership immediately without releasing first.");
    team[1].targetVeh = {};
    team[1].targetSeat = -2;
    team[1].targetVehUntilMs = 0;

    // Exiting as P1 or losing the held clone must stop retaining the reservation.
    desired.clear();
    retain_passenger_driver_guard(false, carA, Ref{}, p1, team, 1000, guard, desired);
    expect(desired.empty(), "Once P1 exits the vehicle, the departed driver's hold must end.");
    desired.clear();
    retain_passenger_driver_guard(true, carA, p1, p1, team, 1000, guard, desired);
    expect(desired.empty(), "If P1 is already driving, passenger retention must not apply.");
    team.pop_back(); // remove P3 (current holder)
    desired.clear();
    retain_passenger_driver_guard(true, carA, Ref{}, p1, team, 1000, guard, desired);
    expect(desired.empty(), "A dead or removed holder must not permanently lock the vehicle.");

    // Voluntary front-passenger shuffle: release_for_vehicle + input & rising-edge rules.
    guard.sync({{carA, p2}, {carB, p3}});
    failExclusiveDriver = true;
    expect(!guard.release_for_vehicle(carA) && guard.active_for(carA, p2),
           "Failed vehicle release must keep guard active so shuffle is not dispatched prematurely.");
    failExclusiveDriver = false;
    expect(guard.release_for_vehicle(carA) && !valid(guard.driver_for(carA)) && guard.active_for(carB, p3),
           "release_for_vehicle must release only the requested vehicle.");
    expect(guard.release_for_vehicle(carA),
           "release_for_vehicle on an unguarded vehicle must succeed as a no-op.");

    XInputState shufPads[4]{};
    bool shufConn[4]{true, false, false, false};
    WinMmPadInfo shufJoy[kMaxWinMmPads]{};
    expect(read_protagonist_accel(InputDevice::Keyboard, true, shufPads, shufConn, shufJoy, false, true) &&
           !read_protagonist_accel(InputDevice::Keyboard, true, shufPads, shufConn, shufJoy, true, true) &&
           !read_protagonist_accel(InputDevice::None, false, shufPads, shufConn, shufJoy, false, true),
           "Keyboard accelerate must respect Ctrl and keyboard ownership.");
    shufPads[0].Gamepad.bRightTrigger = 200;
    expect(read_protagonist_accel(InputDevice::Pad0, true, shufPads, shufConn, shufJoy, false, false),
           "Gamepad RT without LT must trigger voluntary shuffle.");
    shufPads[0].Gamepad.bLeftTrigger = 180;
    expect(!read_protagonist_accel(InputDevice::Pad0, true, shufPads, shufConn, shufJoy, false, false),
           "Aiming with LT+RT must not trigger voluntary shuffle.");
    shufJoy[0].connected = true;
    shufJoy[0].state.dwButtons = (1u << 7);
    expect(read_protagonist_accel(InputDevice::Joy0, true, shufPads, shufConn, shufJoy, false, false),
           "HID R2 without L2 must trigger voluntary shuffle.");
    shufJoy[0].state.dwButtons = (1u << 7) | (1u << 6);
    expect(!read_protagonist_accel(InputDevice::Joy0, true, shufPads, shufConn, shufJoy, false, false),
           "HID L2+R2 drive-by aim must not trigger voluntary shuffle.");

    bool prevAccel = false;
    expect(!should_shuffle_to_driver(true, false, true, prevAccel, 1000, 0),
           "Pressing accelerate while driver seat is occupied must not trigger shuffle.");
    expect(!should_shuffle_to_driver(true, true, true, prevAccel, 1050, 0),
           "Holding accelerate across driver exit must not accidentally trigger shuffle.");
    expect(!should_shuffle_to_driver(true, true, false, prevAccel, 1100, 0),
           "Releasing accelerate must arm the rising-edge detector.");
    expect(!should_shuffle_to_driver(false, true, true, prevAccel, 1150, 0),
           "Rear passengers must not shuffle to the driver seat.");
    should_shuffle_to_driver(true, true, false, prevAccel, 1200, 0);
    expect(should_shuffle_to_driver(true, true, true, prevAccel, 1250, 0),
           "Fresh accelerate press by front passenger with vacant driver seat must trigger shuffle.");
    should_shuffle_to_driver(true, true, false, prevAccel, 1300, 2650);
    expect(!should_shuffle_to_driver(true, true, true, prevAccel, 1500, 2650),
           "Cooldown must prevent repeated shuffle triggers mid-animation.");

    // Character swap planner and model/position override in clone_creation.
    const Ref pcChester{90, 1};
    const std::uint64_t chesterModel = 0x979140B54D3C357Bull;
    const std::uint64_t bareMale = 0x64C136F030398043ull;
    const auto defPlan = plan_character_swap(0u, kModelPlayerLucia, true, true, {}, false, 0);
    expect(defPlan && defPlan->mode == CharacterSwapMode::ModelSpawn &&
           defPlan->modelKey == kModelPlayerLucia && defPlan->fallbackModelKey == 0,
           "Default character swap must spawn a fresh clone matching P1's current protagonist model.");
    const auto luciaPlan = plan_character_swap(kPersCharPlayerLucia, kModelPlayerJason, true, true, pcChester, true, kModelPlayerLucia);
    expect(luciaPlan && luciaPlan->mode == CharacterSwapMode::ModelSpawn && luciaPlan->modelKey == kModelPlayerLucia,
           "Protagonist swaps (Jason/Lucia) must use direct 64-bit ModelSpawn even when perschar is busy.");
    const auto jasonPlan = plan_character_swap(kPersCharPlayerJason, kModelPlayerLucia, false, false, {}, false, kModelPlayerJason);
    expect(jasonPlan && jasonPlan->mode == CharacterSwapMode::ModelSpawn && jasonPlan->modelKey == kModelPlayerJason,
           "Jason swap must work via direct 64-bit ModelSpawn without perschar natives.");
    const auto chesterPers = plan_character_swap(0x89F3B0F2u, kModelPlayerLucia, true, true, pcChester, false, chesterModel);
    expect(chesterPers && chesterPers->mode == CharacterSwapMode::PersChar &&
           same(chesterPers->persChar, pcChester) && chesterPers->fallbackModelKey == chesterModel,
           "Available story characters must try async PersChar first and retain their ModelKey fallback.");
    const auto chesterBusy = plan_character_swap(0x89F3B0F2u, kModelPlayerLucia, true, true, pcChester, true, chesterModel);
    expect(chesterBusy && chesterBusy->mode == CharacterSwapMode::ModelSpawn && chesterBusy->modelKey == chesterModel,
           "Busy or unregistered story perschar must fall back immediately to a valid non-bare ModelKey.");
    const auto bareOnly = plan_character_swap(0x03114189u, kModelPlayerLucia, true, true, pcChester, true, bareMale);
    expect(!bareOnly, "Bare ambient body meshes must never be spawned directly via ModelSpawn.");
    const auto bareWithPers = plan_character_swap(0x03114189u, kModelPlayerLucia, true, true, pcChester, false, bareMale);
    expect(bareWithPers && bareWithPers->mode == CharacterSwapMode::PersChar && bareWithPers->fallbackModelKey == 0,
           "PersChar with a bare ambient model must use PersChar without a bare-body fallback.");
    expect(std::string(default_character_name_for_model(kModelPlayerLucia)) == "Lucia" &&
           std::string(default_character_name_for_model(kModelPlayerJason)) == "Jason" &&
           std::string(default_character_name_for_model(0x1234ull)) == "Default",
           "Default character label must match the active protagonist model.");
    const auto* jasonDef = find_story_skin_def(kPersCharPlayerJason);
    const auto* luciaDef = find_story_skin_def(kPersCharPlayerLucia);
    const auto* storyLuciaDef = find_story_skin_def(kPersCharStoryLucia);
    expect(jasonDef && jasonDef->fallbackModel == kModelPlayerJason &&
           luciaDef && luciaDef->fallbackModel == kModelPlayerLucia &&
           storyLuciaDef && storyLuciaDef->fallbackModel == kModelPlayerLucia,
           "Protagonist fallback model keys must map Jason to player_story000_01 and Lucia to player_story000_00.");

    std::array<std::uint64_t, 13> rawArgs{};
    rawArgs[0] = kModelPlayerJason;
    std::array<std::uint64_t, 13> capturedArgs{};
    auto captureCall = [&](std::uint32_t, std::uint32_t, const std::uint64_t* a, std::uint32_t n,
                           std::uint64_t*, std::uint32_t) -> int {
        std::copy_n(a, n, capturedArgs.begin());
        return SHVI_OK;
    };
    const Vec3 fixedSpot{12.5f, -4.25f, 3.5f};
    std::uint64_t dummyRes = 0;
    RemovalMock swapMock{};
    swapMock.protagonist = p1;
    removalMock = &swapMock;
    const auto wrappedSwap = clone_creation(0, captureCall, kModelPlayerLucia, fixedSpot);
    const int swapRc = wrappedSwap(0x48391B87u, 0x18247u, rawArgs.data(), static_cast<std::uint32_t>(rawArgs.size()), &dummyRes, 1);
    removalMock = nullptr;
    expect(swapRc == SHVI_OK &&
           capturedArgs[0] == kModelPlayerLucia &&
           capturedArgs[1] == (shvi_f2u(fixedSpot.x) | (shvi_f2u(fixedSpot.y) << 32)) &&
           capturedArgs[2] == shvi_f2u(fixedSpot.z),
           "clone_creation must apply explicit 64-bit model override and fixed spawn position when provided.");

    hash = 0;
    args.clear();
    teleport_ped_safe(p2, fixedSpot);
    expect(hash == shvi_engine_hash("SET_ENTITY_COORDS") && args.size() >= 9 &&
           args[0] == p2.lo && args[1] == p2.hi && args[4] == 1u &&
           args[5] == 0u && args[6] == 0u && args[7] == 0u,
           "teleport_ped_safe must set keepTasks=true (arg 3) to skip the blocking task-teardown wait on VODKA.");

    hash = 0;
    args.clear();
    teleport_ped_safe_exact(p2, fixedSpot, true);
    expect(hash == shvi_engine_hash("SET_ENTITY_COORDS_NO_OFFSET") && args.size() >= 8 &&
           args[0] == p2.lo && args[1] == p2.hi && args[4] == 1u &&
           args[5] == 0u && args[6] == 0u,
           "teleport_ped_safe_exact must use SET_ENTITY_COORDS_NO_OFFSET with keepTasks=true (arg 3) for exact center Z.");

    for (std::size_t slot = 0; slot < kControllerSlots.size(); ++slot) {
        const auto route = vehicle_camera_route(true, false, kControllerSlots[slot]);
        expect(static_cast<std::uint32_t>(route) == static_cast<std::uint32_t>(coop_input::Route::Controller1) + slot,
               "Vehicle look follows the driver's assigned controller.");
        for (std::size_t index = 0; index < kMaxClones; ++index) {
            CloneSlot driver{};
            driver.slotId = index;
            driver.device = InputDevice::Keyboard;
            expect(vehicle_camera_route(true, false, clone_gameplay_device(driver, index + 1, kControllerSlots[slot])) == route &&
                   vehicle_camera_route(true, false, clone_gameplay_device(driver, 0, kControllerSlots[slot])) == coop_input::Route::Keyboard,
                   "Testing lends the driver both sticks and restores the original mouse on return.");
        }
    }
    expect(vehicle_camera_route(true, false, InputDevice::Pad1, true) == coop_input::Route::Legacy &&
           vehicle_camera_route(true, false, InputDevice::Keyboard, true) == coop_input::Route::Legacy,
           "An active phone chase view suppresses driver look injection into native controls.");
    const auto cloneRoute = static_cast<coop_input::Route>(static_cast<unsigned>(coop_input::Route::Controller1) + 1u);
    expect(vehicle_camera_route(true, true, InputDevice::Pad1) == coop_input::Route::Legacy &&
           vehicle_camera_route(true, false, InputDevice::Pad1) == cloneRoute,
           "Opening the weapon wheel restores P1 look and releasing it restores clone driver look.");
    expect(vehicle_camera_route(false, false, InputDevice::Pad1) == coop_input::Route::Legacy &&
           vehicle_camera_route(true, true, InputDevice::Pad1) == coop_input::Route::Legacy &&
           vehicle_camera_route(true, false, InputDevice::None) == coop_input::Route::Legacy,
           "Native look when P1 is outside the vehicle, using the wheel, or no clone drives P1's vehicle.");
    {
        DriverSpeed speed;
        const Vec3 nose{0.0f, 1.0f, 0.0f};
        const Vec3 first{0.0f, 0.0f, 0.0f};
        const Vec3 next{0.0f, 3.1f, 0.0f};
        expect(speed.sample(nose, Vec3{4.0f, 31.0f, 2.0f}, first, 1000) == 31.0f &&
               speed.sample(nose, std::nullopt, first, 1081) == 31.0f &&
               std::fabs(speed.sample(nose, std::nullopt, next, 1100) - 31.0f) < 0.001f,
               "A repeated physics position preserves forward speed until the next movement sample.");
        expect(speed.sample(nose, std::nullopt, next, 1620) > 1.5f &&
               speed.sample(nose, std::nullopt, next, 1739) > 1.5f &&
               speed.sample(nose, std::nullopt, next, 1740) == 0.0f,
               "Position fallback permits reverse only after stationary samples span the grace period.");
        expect(speed.sample(nose, Vec3{4.0f, -2.0f, 1.0f}, next, 1760) == -2.0f &&
               speed.sample(nose, Vec3{}, next, 1780) == 0.0f,
               "Native velocity reports signed forward motion and an immediate real standstill.");
    }
    {
        using namespace coop_driving;
        const float base = wheelbase(4.8f);
        const auto hold = [&](float input, float speed, float slide, int frames, Wheel& w) {
            float angle = 0;
            for (int i = 0; i < frames; ++i) angle = w.update(input, speed, slide, base, false, 0.025f);
            return angle;
        };
        Wheel w;
        const float first = hold(1, 25, 0, 1, w), full = hold(1, 25, 0, 40, w);
        expect(first < 0 && first > full * 0.2f && full > -0.13f && full < -0.08f, "D steers right, builds up, and never more than the tires hold.");
        expect(std::fabs(hold(0, 25, 0, 8, w)) < 0.001f, "Letting go straightens up quickly.");
        Wheel slow;
        expect(hold(-1, 3, 0, 30, slow) > 0.6f, "Parking has the full lock.");
        for (float v = 1; v < 60; v += 1) expect(most_angle(v + 1, base) <= most_angle(v, base), "Faster means less.");
        Wheel sliding;
        expect(hold(0, 20, 0.4f, 1, sliding) > 0.15f && hold(0, 20, -0.4f, 1, sliding) < -0.15f && hold(0, 20, 0.03f, 1, sliding) == 0.0f, "A slide is caught, and only a slide.");
        expect(hold(0, 3, 0.9f, 1, sliding) == 0.0f, "Not at walking speed.");
        { // The game takes most of the angle back: held for a while, the car gets to where it should be, and not beyond.
            const auto drive = [&](float takes, float seconds, float v, float side) {
                Wheel own;
                float turning = 0, asked = v * std::tan(most_angle(v, base)) / base;
                for (float t = 0; t < seconds; t += 0.025f) turning = v * std::tan(takes * own.update(-side, v, 0, base, false, 0.025f, turning)) / base;
                return std::fabs(turning) / asked;
            };
            expect(drive(0.55f, 0.4f, 15, 1) < 0.6f && drive(0.65f, 4, 15, 1) > 0.88f && drive(0.65f, 4, 15, -1) > 0.88f && drive(0.65f, 20, 15, 1) < 1.02f, "What is taken off the wheel comes back while the key is held.");
            expect(std::fabs(drive(1, 6, 15, 1) - 1) < 0.02f && drive(0.2f, 20, 15, 1) < 0.36f, "A car that does as it is told is left alone, and there is a limit.");
            Wheel skids;
            for (int i = 0; i < 200; ++i) skids.update(1, 20, -0.3f, base, false, 0.025f, 0.0f);
            expect(skids.more(20) == 1.0f, "Not while it slides.");
            CarStudy car;
            for (float t = 0, v = 0, h = 0; t < 10; t += 0.02f) v = std::min(20.0f, t * 4), h += (v > 10 ? 0.5f : 0.0f) * 0.02f, car.sample(v, h, 0.02f, t > 0);
            expect(car.words().find("at most 72 km/h, to 50 km/h in 3.") != std::string::npos && car.words().find("turns up to 29 deg/s") != std::string::npos, "How a car goes, for the log.");
        }
        {
            Stall stall;
            using Do = Stall::Do;
            expect(stall.update(true, 0, 1000) == Do::Nothing && stall.update(true, 0, 1300) == Do::Engine && stall.update(true, 0, 1400) == Do::Nothing && stall.update(true, 0, 1950) == Do::Wake &&
                   stall.update(true, 0.1f, 2650) == Do::Push && stall.update(true, 0.1f, 2700) == Do::Nothing && stall.update(true, 0.1f, 3450) == Do::Push && stall.spent(3450) == 2450, "A car that does not go: the engine, the car, a push.");
            expect(stall.update(true, 3, 3500) == Do::Nothing && stall.went(3500) && !stall.went(3516) && stall.update(false, 0, 3600) == Do::Nothing && !stall.went(3600), "And then it goes.");
            expect(stall.update(true, 0, 4000) == Do::Nothing && stall.update(true, 6, 4200) == Do::Nothing && !stall.went(4200), "A car that sets off by itself is left alone.");
        }
        SteerStudy study;
        for (int i = 0; i < 10; ++i) study.sample(20, -0.1f, -0.6f, 0.02f, base);
        expect(study.any() && study.words().find("72 km/h") != std::string::npos && study.words().find("it turns 34") != std::string::npos, "The log says what the car makes of it.");

        coop_fight::Dodge d;
        expect(d.ready(10) && !d.stepping(10) && !d.safe(10), "No dodge yet.");
        d.start(0, -1, 1000);
        float way = 0;
        for (std::uint64_t t = 1000; t < 1600; t += 10) way += d.speed(t) * 0.01f;
        expect(way > 0.9f && way < 1.5f && d.safe(1500) && !d.safe(1530) && !d.ready(1700) && d.ready(1800), "A quick step of about a meter.");
        expect(coop_fight::given_back(20, true, false) == 20 && coop_fight::given_back(20, false, true) == 15 && coop_fight::given_back(1, false, true) == 1 &&
               !coop_fight::given_back(20, false, false) && !coop_fight::given_back(90, true, true) && !coop_fight::given_back(-5, true, true), "What a hit leaves behind.");
        expect(coop_fight::given_back(20, false, true, true) == 20 && !coop_fight::given_back(90, false, true, true), "A parry gives all of it back.");
        expect(coop_fight::parries(true, 1000, 1300) && !coop_fight::parries(true, 1000, 1500) && !coop_fight::parries(false, 1000, 1100) && !coop_fight::parries(true, 0, 100), "Only a guard that just went up parries.");
        {
            using namespace coop_aim;
            const auto head = passes({0, 0, 0}, {0, 1, 0}, {0.1f, 10, 0});
            expect(std::fabs(head.by - 0.1f) < 1e-4f && std::fabs(head.along - 10) < 1e-4f && passes({0, 0, 0}, {0, 1, 0}, {0, -3, 0}).along < 0, "How far the crosshair is beside something.");
            expect(passes_body({0, 0, 1.6f}, {0, 1, 0}, {0.3f, 2, 1.0f}).by < 0.36f && passes_body({0, 0, 1.6f}, {0, 1, 0}, {0.9f, 2, 1.0f}).by > 0.8f, "And beside somebody, from head to foot.");
        }
        {
            using namespace coop_lens;
            expect(std::fabs(std::tan(narrower(50, 2) / 114.591559f) * 2 - std::tan(50 / 114.591559f)) < 1e-5f && narrower(50, 1) == 50, "A squeezed lens sees half the height.");
            expect(into(0.25f, 2) == 0 && into(0.75f, 2) == 1 && out_of(into(0.6f, 2), 2) == 0.6f, "The middle of the picture fills it.");
            const Lens plain{0.1f, 1000, 50, 16.0f / 9.0f};
            expect((Lens{0.1f, 1000, narrower(50, 2), 32.0f / 9.0f}.squeezed_from(plain, 2)) && !plain.squeezed_from(plain, 2) && !(Lens{0.1f, 1000, narrower(50, 2), 16.0f / 9.0f}.squeezed_from(plain, 2)), "Both the angle and the shape have to be taken.");
            expect(measured(1, 32.0 / 9.0, 16.0f / 9.0f) == 2 && measured(1, 16.0 / 9.0, 16.0f / 9.0f) == 1 && measured(1, 1, 0) == 1, "How much a picture was squeezed.");
            Follows yes, no;
            for (int i = 0; i < 60; ++i) yes.note(2, 2), no.note(2, 1), no.note(1, 1);
            expect(yes.note(0, 0) == Follows::Verdict::Yes && no.note(0, 0) == Follows::Verdict::No, "Light has to see through the same lens.");
        }
        {
            coop_dlss::Spans spans;
            expect(spans.between(3, 5, 5) == 2.0f, "Nothing known: just the number of frames.");
            for (std::uint64_t f = 1; f < 60; ++f) spans.note(f, f & 1 ? 0.050f : 0.025f); // P1's frames take twice as long.
            expect(std::fabs(spans.between(41, 43, 43) - 1.5f) < 1e-4f && std::fabs(spans.between(42, 44, 44) - 3.0f) < 1e-4f, "In the length of the frame it was measured in.");
            expect(std::fabs(spans.between(43, 44, 43) - 0.5f) < 1e-4f && std::fabs(spans.between(44, 45, 44) - 2.0f) < 1e-4f, "And on to the next one.");
            expect(spans.between(1, 3, 3) == 2.0f && spans.between(58, 60, 58) == 2.0f, "Long gone, or not there yet.");
            // A car at 20 m/s stays where it is drawn, whoever's frame it is.
            float worst = 0;
            for (std::uint64_t f = 40; f < 58; ++f) {
                const float moved = 20 * (f & 1 ? 0.050f : 0.025f); // What the game measures in frame f.
                worst = std::max(worst, std::fabs(moved * spans.between(f - 2, f, f) - 20 * 0.075f));
            }
            expect(worst < 1e-3f, "No jumping forwards and back.");
        }
        coop_fight::FlagWatch flags;
        expect(!flags.look([](int) { return false; }, 100) && flags.look([](int f) { return f == 4; }, 200) && flags.mask() == 4u && flags.look([](int) { return false; }, 500) &&
               flags.before() == 4u && flags.lasted() == 300, "Melee flags, as they change.");
    }
    expect(vehicle_steer_bias(0.0f) == 0.0f && vehicle_steer_bias(0.02f) == 0.0f &&
           std::fabs(vehicle_steer_bias(0.15f)) > 0.04f &&
           std::fabs(vehicle_steer_bias(1.f, 0.f) - (-0.68f)) < 0.001f &&
           std::fabs(vehicle_steer_bias(-1.f, 0.f) - 0.68f) < 0.001f &&
           vehicle_steer_bias(0.5f, 10.f) == -vehicle_steer_bias(-0.5f, 10.f) &&
           std::fabs(vehicle_steer_bias(1.f, 30.f)) < 0.22f &&
           std::fabs(vehicle_steer_bias(1.f, 30.f)) > 0.14f,
           "Steering outputs radians with no double deadzone, realistic low-speed lock, and smooth high-speed attenuation.");
    {
        const float firstStep = step_vehicle_steer(0.0f, -0.68f, 0.016f);
        const float returnStep = step_vehicle_steer(-0.4f, 0.0f, 0.016f);
        expect(firstStep < 0.0f && firstStep > -0.10f &&
               std::fabs(returnStep - (-0.4f)) > std::fabs(firstStep),
               "Steering rate-limits sudden key/stick inputs and returns to center faster than it turns in.");
        for (const auto& [previous, next] : {std::pair{34, 9}, std::pair{9, 0}, std::pair{34, 0}}) {
            const bool released = driver_released_throttle(previous, next);
            expect(released && step_vehicle_steer(-0.4f, 0.0f, 0.016f, released) == 0.0f &&
                   step_vehicle_steer(0.4f, 0.0f, 0.016f, released) == 0.0f,
                   "Partial and complete throttle release discard stale steering on either side when the stick is centered.");
            expect(step_vehicle_steer(0.0f, -0.68f, 0.016f, released) == firstStep,
                   "Steering input keeps its existing smoothing through a throttle release.");
        }
        expect(!driver_released_throttle(34, 34) && !driver_released_throttle(9, 34) &&
               !driver_released_throttle(34, 24),
               "Task refresh, acceleration and braking do not trigger the neutral steering reset.");
    }
    expect(desired_walk_pace(0.10f, false, false) < 0.50f &&
           desired_walk_pace(1.0f, false, false) == 2.0f &&
           desired_walk_pace(1.0f, false, true) == 1.0f &&
           desired_walk_pace(0.5f, true, false) == 3.0f,
           "Analog walking supports slow strolls, full jog, walk modifier, and sprint.");
    {
        CloneSlot walker{};
        walker.wasMoving = true;
        walker.lastTaskHdgRad = 0.0f;
        walker.lastWalkPace = 1.5f;
        walker.lastWalkTaskMs = 1000;
        expect(!refresh_walk_task(walker, 0.0f, 1.5f, 1250) &&
               refresh_walk_task(walker, 0.0f, 1.5f, 1340) &&
               !refresh_walk_task(walker, 0.05f, 1.6f, 1100) &&
               !refresh_walk_task(walker, 0.16f, 1.5f, 1034) &&
               refresh_walk_task(walker, 0.16f, 1.5f, 1035) &&
               refresh_walk_task(walker, 0.23f, 1.5f, 1001),
               "Walk task refreshes responsively around obstacles and turns without spamming every frame.");
    }

    guard.release_all();
}
}

void test_task_registry_pressure() {
    const Ref p1{91, 1}, p2{91, 2}, p3{91, 3}, p4{91, 4};
    const Ref car{92, 1}, nextCar{92, 2}, target{93, 1}, nextTarget{93, 2};
    const auto footNative = shvi_engine_hash("TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD");
    const auto pedNative = shvi_engine_hash("TASK_VEHICLE_AIM_AT_PED");
    const auto coordNative = shvi_engine_hash("TASK_VEHICLE_AIM_AT_COORD");
    const auto clearNative = shvi_engine_hash("CLEAR_PED_TASKS");
    const auto seatNative = shvi_engine_hash("SET_PED_INTO_VEHICLE");
    const auto calls = [&](std::uint64_t native, Ref actor) {
        return std::count_if(taskCalls.begin(), taskCalls.end(), [&](const TaskCall& call) {
            return call.native == native && same(call.actor, actor);
        });
    };
    captureTasks = true;
    AimWalkTask p1Aim{}, p4Aim{};
    PassengerAimTask p2Aim{}, p3Aim{};
    p2Aim.update_seat(car, 0);
    p3Aim.update_seat(car, 1);
    // 80 simulated seconds at 125 Hz. The old foot path rewrote every frame
    // for these aim deltas; both old passenger paths rewrote every 1200 ms.
    for (int frame = 0; frame < 10000; ++frame) {
        const auto now = 1000 + static_cast<std::uint64_t>(frame) * 8;
        const Vec3 aim{10.0f + static_cast<float>(frame % 2) * 4.0f, 20, 0.5f};
        // A steadily advancing target stresses both walking goal and aim point.
        const Vec3 advancing{static_cast<float>(frame) * 2.0f, 20, 0.5f};
        p1Aim.update(p1, {}, advancing, {1, 0, 0}, target, 51, false, now, 2500);
        p4Aim.update(p4, {}, advancing, {}, target, 51, false, now, 3500);
        p2Aim.update(p2, target, aim, 51, true, true, now);
        p3Aim.update(p3, {}, {10, 20, 0.5f}, 51, true, true, now);
        p2Aim.release(p2, true, now);
        p3Aim.release(p3, true, now);
    }
    expect(calls(footNative, p1) == 625 && calls(footNative, p4) == 625 &&
           calls(pedNative, p2) == 1 && calls(coordNative, p3) == 1 &&
           calls(clearNative, p2) == 0 && calls(clearNative, p3) == 0,
           "Bound replacements during P1/P4 strafing and tracked aim, and keep stable passenger tasks.");
    std::printf("Task stress, old policy vs current dispatches per actor: P1/P4 10000 -> 625, P2/P3 67 -> 1.\n");

    taskCalls.clear();
    p1Aim = {};
    p1Aim.update(p1, {}, {0, 25, 0.5f}, {}, {}, 51, true, 1000, 2500);
    p1Aim.update(p1, {5, 0, 0}, {5, 25, 0.5f}, {}, {}, 51, true, 4000, 2500);
    expect(calls(footNative, p1) == 1, "Stationary free aim ignores matching origin motion and timer churn.");
    p1Aim.update(p1, {}, {10, 20, 0.5f}, {}, target, 51, false, 4016, 2500);
    p1Aim.update(p1, {}, {10, 20, 0.5f}, {}, nextTarget, 51, false, 4024, 2500);
    p1Aim.update(p1, {}, {10, 20, 0.5f}, {}, nextTarget, 51, false, 4141, 2500);
    expect(calls(footNative, p1) == 3 && same(p1Aim.target, nextTarget),
           "A lock change within the interval is coalesced and applied when the interval ends.");
    p1Aim.release(p1, false);
    p1Aim.release(p1, true);
    expect(calls(clearNative, p1) == 0, "P1 entering or seated drops ownership without a late clear.");
    rejectedTask = footNative;
    p1Aim.update(p1, {}, {0, 25, 0.5f}, {}, {}, 51, true, 5000, 2500);
    p1Aim.release(p1, true);
    expect(calls(clearNative, p1) == 0, "Failed foot task dispatch does not confer cleanup ownership.");
    rejectedTask = 0;
    p1Aim.update(p1, {}, {0, 25, 0.5f}, {1, 0, 0}, {}, 51, true, 5125, 2500);
    p1Aim.release(p1, true);
    p1Aim.release(p1, true);
    expect(calls(clearNative, p1) == 1, "P1 still releases a real foot task exactly once.");

    taskCalls.clear();
    p3Aim = {};
    p3Aim.update_seat(car, 1);
    rejectedTask = pedNative;
    p3Aim.update(p3, target, {10, 20, 0.5f}, 51, true, true, 1000);
    p3Aim.release(p3, true, 1160);
    expect(calls(clearNative, p3) == 0, "A failed passenger aim dispatch cannot trigger a global clear.");
    rejectedTask = 0;
    p3Aim.update(p3, target, {10, 20, 0.5f}, 51, true, true, 1200);
    p3Aim.release(p3, true, 1300);
    p3Aim.update(p3, target, {11, 20, 0.5f}, 51, true, true, 1340);
    p3Aim.release(p3, true, 1499);
    expect(calls(pedNative, p3) == 2 && calls(clearNative, p3) == 0,
           "A brief passenger trigger gap neither replaces pose nor clears the ped.");
    p3Aim.release(p3, true, 1500);
    p3Aim.release(p3, true, 1700);
    expect(calls(clearNative, p3) == 1, "A settled passenger release clears the issued pose once.");
    p3Aim.update(p3, target, {10, 20, 0.5f}, 51, true, true, 1800);
    p3Aim.update_seat(car, 2);
    p3Aim.release(p3, true, 2000);
    p3Aim.update(p3, target, {10, 20, 0.5f}, 51, true, true, 2010);
    p3Aim.update_seat(car, -2);
    p3Aim.release(p3, true, 2200);
    p3Aim.update_seat(nextCar, 0);
    p3Aim.update(p3, target, {10, 20, 0.5f}, 51, false, true, 2210);
    p3Aim.update(p3, target, {13, 20, 0.5f}, 51, false, true, 2300);
    p3Aim.update(p3, target, {13, 20, 0.5f}, 51, false, true, 2410);
    expect(calls(pedNative, p3) == 4 && calls(coordNative, p3) == 2 && calls(clearNative, p3) == 1,
           "Seat swaps and drive takeover retire old ownership. A new car accepts coordinate fallback and material movement.");

    {
        std::vector<CloneSlot> team(1);
        team[0].actor = {77, 0};
        const auto before = occupants[0];
        occupants[0] = 0;
        expect(!teammate_at_wheel(car, team), "An empty car is nobody's.");
        occupants[0] = 78;
        expect(!teammate_at_wheel(car, team), "An NPC's car is carjacked by the game, not boarded as a passenger.");
        occupants[0] = 77;
        expect(teammate_at_wheel(car, team), "A teammate's car is boarded as a passenger.");
        occupants[0] = before;
    }
    const Ref rearRider{95, 0};
    occupants[2] = rearRider.lo;
    expect(occupied_passenger_seat(car, rearRider, true, -2) == 1 &&
           occupied_passenger_seat(car, rearRider, true, 1) == 1,
           "Resolve a confirmed rear seat with or without a cached seat.");
    rejectedTask = shvi_engine_hash("GET_PED_IN_VEHICLE_SEAT");
    expect(!occupied_passenger_seat(car, rearRider, true, 1),
           "A rejected seat read must remain inconclusive even if it returned an occupant.");
    occupants[2] = 0;
    rejectedTask = 0;
    expect(occupied_passenger_seat(car, rearRider, true, 1) == -2,
           "A completed scan can verify that the previous passenger is unseated.");

    CloneSlot rider{};
    rider.actor = p3;
    rider.usesNpcAppearance = true;
    expect(seat_clone(rider, car, 1, 3000), "A fresh direct seat assignment must dispatch.");
    expect(!assigned_seat_retry_due(rider, 3199) && assigned_seat_retry_due(rider, 3200),
           "Wait for the initial direct seat assignment to settle before trying again.");
    rejectedTask = seatNative;
    expect(!retry_assigned_seat(rider, 2) && rider.assignedSeat == 1 && !assigned_seat_retry_due(rider, 3500) &&
           calls(seatNative, p3) == 2 && calls(clearNative, p3) == 1,
           "A rejected corrective seat assignment consumes its single retry without clearing the ped.");
    rejectedTask = 0;
    taskCalls.clear();
    captureTasks = false;
}

void test_fight_feel() {
    using namespace coop_feel;
    Now calm;
    std::array<float, 2> peaks{};
    for (const int rate : {30, 120}) {
        Fight fight;
        const float dt = 1.0f / static_cast<float>(rate);
        for (int i = 0; i < rate; ++i) {
            const auto e = fight.update(calm, dt);
            expect(std::fabs(e.yaw) + std::fabs(e.pitch) + std::fabs(e.roll) < 1e-5f, "Nothing happens, nothing moves.");
        }
        fight.hit(0.12f, {0.9f, 0.4f, true});
        fight.update(calm, dt);
        const auto look = fight.look();
        expect(look.hurt[1] > 0.7f && look.hurt[0] < 0.1f && look.hurt[2] > look.hurt[3], "Red shows on the side a shot came from.");
        expect(look.punch > 0.5f, "A hit blurs his picture.");
        float peak = 0.0f, end = 1.0f;
        for (int i = 0; i < rate * 2; ++i) {
            const auto e = fight.update(calm, dt);
            peak = std::max(peak, std::fabs(e.pitch) * 57.3f);
            end = std::fabs(e.pitch) + std::fabs(e.roll) + std::fabs(e.yaw);
        }
        expect(peak > 0.5f && peak < 3.0f && end < 0.002f, "The camera flinches and settles.");
        peaks[rate == 120] = peak;
        for (int i = 0; i < 40; ++i) fight.hit(1.0f, {1.0f, 1.0f, true}), fight.blast(0.0f, 38.0f);
        const auto wild = fight.update(calm, 0.05f);
        expect(std::fabs(wild.pitch) < 0.13f && std::fabs(wild.roll) < 0.11f && std::fabs(wild.lens) <= 5.0f, "It never throws him around.");
    }
    expect(std::fabs(peaks[0] - peaks[1]) < 0.25f, "The same at any frame rate.");
    Fight low;
    Now hurt;
    hurt.health = 0.08f;
    for (int i = 0; i < 120; ++i) low.update(hurt, 0.016f);
    expect(low.look().grey > 0.4f && low.look().dark > 0.2f, "Badly hurt, the colour drains away.");
    for (int i = 0; i < 400; ++i) low.update(calm, 0.016f);
    expect(low.look().grey < 0.02f && low.look().hurt[0] < 0.02f, "And comes back.");
    expect(low.shot(Gun::Shotgun, false, 1.0f).up > low.shot(Gun::Smg, false, 1.0f).up * 4.0f, "A shotgun kicks harder than an SMG.");

    const auto takes = [](float away, bool sees, bool pointed, bool crouched) {
        Patience p;
        float t = 0.0f;
        while (t < 40.0f && p.update(away, sees, true, pointed, crouched, 0.15f) != Patience::Act::Attack) t += 0.15f;
        return t;
    };
    expect(takes(8, true, true, false) < 1.0f && takes(4, true, false, false) > 1.5f && takes(4, true, false, false) < 4.0f, "A guard minds a gun pointed at him at once, and one beside him soon.");
    expect(takes(9, true, false, true) > takes(9, true, false, false) + 2.0f && takes(4, false, false, false) >= 40.0f, "Crouching helps, and nobody sees behind him.");

    coop_split::View view = coop_split::View::from_angles({0, 0, 0}, 0.3f, 0.2f, 50, 1.78f);
    view.roll(0.1f);
    expect(std::fabs(view.right.x * view.up.x + view.right.y * view.up.y + view.right.z * view.up.z) < 1e-5f && view.right.z < 0.0f, "Leaning to the right lowers the right side.");

    std::array<std::uint8_t, coop_quality::kBlock> block{};
    for (const auto& f : coop_quality::fields) {
        coop_quality::write(block.data(), f, 1.0f);
        const float better = coop_quality::better(f, 1.0f);
        expect(f.less ? better < 1.0f : better > 1.0f, "Detail only goes up.");
        expect(coop_quality::read(block.data(), f) == 1.0f && f.at + 4 <= coop_quality::kBlock, "Settings are read back as written.");
        expect(coop_quality::better(f, -3.0f) == -3.0f && coop_quality::better(f, 900.0f) == 900.0f, "Anything unexpected stays.");
    }
    {
        using namespace coop_hits;
        // Standing with his arms down, looked at from ten metres in front.
        Body body;
        const auto put = [&](int i, float x, float z) { body[static_cast<std::size_t>(i)] = Point{x, 0, z}; };
        put(0, 0, 1.65f), put(1, 0, 1.35f), put(2, 0, 0.95f);
        put(3, -.2f, 1.4f), put(4, -.28f, 1.12f), put(5, -.3f, .88f), put(6, .2f, 1.4f), put(7, .28f, 1.12f), put(8, .3f, .88f);
        put(9, -.1f, .9f), put(10, -.12f, .48f), put(11, -.13f, .08f), put(12, .1f, .9f), put(13, .12f, .48f), put(14, .13f, .08f);
        const auto at = [&](float x, float z) { return struck(body, {0, -10, 1.4f}, {x, 0, z}); };
        expect(at(0, 1.68f) == Part::Head && at(0, 1.36f) == Part::Chest && at(0, 1.0f) == Part::Belly, "Head, chest and belly.");
        expect(at(-.12f, .48f) == Part::LeftLeg && at(.13f, .2f) == Part::RightLeg, "Knees and shins.");
        expect(at(-.3f, 1.0f) == Part::LeftArm && at(.29f, 1.1f) == Part::RightArm, "Arms.");
        expect(at(.7f, 1.2f) == Part::None && struck(body, {0, 10, 1.4f}, {0, 20, 1.4f}) == Part::None, "Past him and the other way: nothing.");
        expect(effect(Part::LeftLeg, true, false).down > effect(Part::LeftLeg, false, false).down && effect(Part::RightArm, false, false).drops && effect(Part::Head, false, false).damage > 200, "What it does.");
    }
    coop_tactics::BeforeAfter pace;
    float off = 0, on = 0;
    for (int i = 0; i < 1500; ++i) pace.update(false, 1.0f / 60.0f, [&](float, float) { off = -1; });
    for (int i = 0; i < 1500; ++i) pace.update(true, 1.0f / 50.0f, [&](float a, float b) { off = a, on = b; });
    expect(std::fabs(off - 60) < 1 && std::fabs(on - 50) < 1, "The log says what detail costs.");
    {
        coop_quality::Afford a;
        std::string said;
        const auto run = [&](float seconds, float withIt, float without) {
            for (float t = 0; t < seconds;) {
                const float dt = 1.0f / (a.on() ? withIt : without);
                a.update(true, a.on(), dt, [&](const char* what, float, float) { said += what[0] == 'r' ? 'r' : what[0] == 's' ? 's' : what[9] == 't' ? 'n' : 'b'; });
                t += dt;
            }
        };
        run(60, 45, 60);
        expect(a.on() && said.empty(), "Fast enough: the detail stays.");
        run(30, 30, 42);
        expect(!a.on() && said == "rs", "Too slow: the detail rests, because that helps.");
        run(60, 30, 42);
        expect(!a.on() && said == "rs", "And stays off while there is no room for it.");
        run(20, 50, 60);
        expect(a.on() && said.size() == 3, "It comes back when there is.");
        a = {}, said.clear();
        run(200, 28, 28.5f);
        expect(a.on() && said.size() == 2 && said[0] == 'r', "It did not help: the detail stays, without trying all the time.");
        a.update(false, false, 0.02f, [&](const char*, float, float) {});
        expect(a.on(), "Switched off and on again: starts over.");
    }
    expect(coop_past::tiny({1, 1, 1, 1, 41, 0}) && !coop_past::tiny({64, 64, 1, 1, 41, 0}) && !coop_past::tiny({1, 1, 1, 1, 28, 0}), "How bright it was is kept per player.");
}

void test_what_p2_did() {
    using namespace coop_crime;
    Reports r;
    expect(!r.open(r.fresh(100), 100) && r.stars() == 0 && !r.known(), "Nothing happened.");
    r.crime(Kind::Threat, false, 1000);
    expect(r.fresh(1100) == bit(Kind::Threat) && !r.fresh(1100, true) && r.open(r.fresh(1100), 1100) && !r.fresh(8000), "It is worth a call while it is fresh, for whoever saw it.");
    r.call(5, 6, r.fresh(1200), 1200);
    expect(r.calling() && r.is(5, 6) && !r.is(5, 7) && !r.open(r.fresh(1300), 1300) && r.update(true, 5000) == Reports::Do::Nothing && r.update(false, 6000) == Reports::Do::HungUp && !r.calling() && !r.known(),
           "Whoever is stopped in time tells nothing.");
    r.crime(Kind::Robbery, false, 6500);
    expect(!r.open(r.fresh(6600), 6600), "The next one needs a moment.");
    r.crime(Kind::Robbery, false, 19000);
    r.crime(Kind::Shots, true, 19000);
    expect(r.fresh(19100, true) == bit(Kind::Shots), "Shots are heard, a robbery has to be seen.");
    r.call(7, 8, bit(Kind::Robbery), 20000);
    expect(r.update(true, 28900) == Reports::Do::Nothing && r.update(true, 29000) == Reports::Do::Told && r.update(true, 29001) == Reports::Do::Nothing, "After nine seconds he has told it.");
    expect(r.seen(r.caller(), 29000) == bit(Kind::Robbery) && r.known() == bit(Kind::Robbery) && r.stars() == 1, "The police know what he saw, and nothing of the shots.");
    r.crime(Kind::Robbery, false, 30000);
    expect(!r.open(r.fresh(30100), 30100), "The same again is no news.");
    r.crime(Kind::Kill, false, 31000);
    expect(r.open(r.fresh(31100), 31100) && r.seen(r.fresh(31100), 31100) == bit(Kind::Kill) && r.stars() == 2 && worst(r.known()) == Kind::Kill && words(r.known()) == "murder, armed robbery", "Something worse is, and it is added.");
    for (int i = 0; i < 3; ++i) r.crime(Kind::Kill, false, 33000);
    expect(r.open(r.fresh(33100), 33100) && !r.seen(r.fresh(33100), 33100) && r.stars() == 3 && r.count(Kind::Kill) == 4, "A massacre brings one star more.");
    r.crime(Kind::Officer, true, 200000);
    expect(r.known() & bit(Kind::Robbery), "As long as they look for him they forget nothing.");
    r.forget();
    expect(!r.known() && !r.stars() && !r.count(Kind::Kill) && !r.fresh(200100), "When it is over they do.");
    r.crime(Kind::CarTheft, false, 300000);
    r.call(1, 2, r.fresh(300100), 300100);
    r.sees(bit(Kind::RunOver));
    r.forget();
    expect(r.calling() && r.caller() == (bit(Kind::CarTheft) | bit(Kind::RunOver)), "Whoever is on the phone meanwhile goes on.");

    Blame b;
    b.update(0, 0, 0, false, 0, 1000);
    b.update(1, 1, 9000, false, 1000, 9100);
    expect(!b.p1(), "Stars the mod asked for because of P2 are his.");
    b.update(1, 1, 9000, true, 1000, 12000);
    b.update(1, 1, 9000, false, 1000, 13000);
    expect(b.p1(), "P1 shoots: now it is both, and it stays so.");
    b.update(0, 1, 9000, false, 1000, 60000);
    expect(!b.p1(), "Over.");
    b.update(2, 1, 9000, false, 1000, 90000);
    expect(b.p1(), "Stars out of nowhere are P1's.");
    b.update(0, 1, 9000, false, 1000, 100000);
    b.update(2, 1, 9000, false, 95000, 101000);
    expect(!b.p1(), "The game gave them right after something P2 did.");
    b.update(3, 1, 9000, false, 95000, 110000);
    expect(!b.p1(), "More of them while he goes on.");
    b.update(4, 1, 9000, false, 95000, 160000);
    expect(b.p1(), "And more with P2 quiet: P1.");

    expect(order(true, false, false, false, 60, 0) == Order::Shoot && order(false, true, false, true, 20, 0) == Order::Shoot, "A killer, or a gun in their face: they shoot.");
    expect(order(false, false, false, true, 40, 0) == Order::Come && order(false, false, false, true, 8, 1000) == Order::Hold && order(false, false, false, true, 8, 5000) == Order::Shoot, "Something small: come, talk, and not for long with a gun in his hand.");
    expect(order(false, false, false, false, 8, 60000) == Order::Hold && order(false, false, true, false, 30, 0) == Order::Shoot && order(false, false, true, false, 60, 0) == Order::Come, "Empty hands are left whole. Running away is not.");
}

void test_getting_up() {
    using coop_down::Fall;
    using Do = Fall::Do;
    Fall f;
    expect(!f.nearly_dead(0.9f, 0.1f, 1000) && !f.nearly_dead(0.3f, 0, 1100) && f.nearly_dead(0.2f, 0.1f, 1200) && !f.nearly_dead(0.1f, 0, 1300), "Down with the hit that leaves next to nothing.");
    Fall big;
    expect(!big.nearly_dead(0.75f, 0.25f, 1000) && !big.nearly_dead(0.5f, 0.25f, 1300) && big.nearly_dead(0.27f, 0.23f, 1600), "Big hits: before the one that would be too much.");
    Fall late;
    expect(!late.nearly_dead(0.6f, 0.4f, 1000) && !late.nearly_dead(0.35f, 0.05f, 9000), "What hit him long ago does not count.");
    f.fall();
    std::uint64_t now = 2000;
    for (int i = 0; i < 20; ++i) expect(f.update(5.0f, 50, now += 50) == Do::Lies, "He lies there.");
    expect(f.down() && f.left() == 29 && f.helped() == 0, "And waits.");
    for (int i = 0; i < 30; ++i) f.update(1.0f, 50, now += 50);
    expect(f.helped() > 0.55f && f.helped() < 0.65f, "The other one is with him.");
    for (int i = 0; i < 10; ++i) f.update(4.0f, 50, now += 50);
    expect(f.helped() < 0.25f, "And leaves again.");
    Do last = Do::Lies;
    for (int i = 0; i < 60 && last == Do::Lies; ++i) last = f.update(1.0f, 50, now += 50);
    expect(last == Do::GetsUp && !f.down() && f.safe(now + 1000) && !f.safe(now + 3000), "Up again, and safe for a moment.");
    expect(!f.nearly_dead(0.1f, 0.1f, now + 3000) && f.nearly_dead(0.1f, 0.1f, now + 13000), "Not twice in a row.");
    f.fall();
    for (int i = 0; i < 100; ++i) f.update(9.0f, 0, now += 50);
    expect(f.left() == 30, "No time passes in a menu.");
    last = Do::Lies;
    for (int i = 0; i < 700 && last == Do::Lies; ++i) last = f.update(9.0f, 50, now += 50);
    expect(last == Do::Dies, "Nobody came.");
    Fall both;
    both.fall();
    expect(both.update(-1.0f, 50, 5000) == Do::Dies, "Nobody is left to come.");
}

void test_tackle() {
    using coop_tackle::Tackle;
    using Step = Tackle::Step;
    // Someone who runs away at 5 m/s, 4 m ahead and a little to the side.
    for (const float dt : {0.016f, 0.034f, 0.07f}) {
        Tackle t;
        expect(t.ready(5000) && !t.running(), "A tackle is ready at first.");
        float x = 0, y = 0, hx = 0.6f, hy = 3.4f;
        t.start(0.17f, 0.98f, 5000);
        std::uint64_t now = 5000;
        Step step = Step::Flies;
        for (int i = 0; i < 200 && step == Step::Flies; ++i) {
            now += static_cast<std::uint64_t>(dt * 1000), hy += 3.0f * dt;
            step = t.update(hx - x, hy - y, true, false, now);
            const float speed = Tackle::speed(std::hypot(hx - x, hy - y));
            x += t.dx * speed * dt, y += t.dy * speed * dt;
        }
        expect(step == Step::Hits && now < 5800, "He catches somebody who runs away.");
        expect(t.update(0.5f, 0, true, true, now + 700) == Step::Lies && t.update(0.5f, 0, true, true, now + 1500) == Step::Lies, "He stays down as long as the game has him down.");
        expect(t.update(0.5f, 0, true, false, now + 1600) == Step::Done && !t.running(), "Then he is up again.");
        expect(!t.ready(5000 + 1000) && t.ready(5000 + 5000), "It takes a breath.");
    }
    Tackle t;
    t.start(0, 1, 1000);
    expect(t.update(0, 4.0f, true, false, 1040) == Step::Flies && t.update(0, 1.0f, true, false, 1050) == Step::Flies && t.update(0, 1.0f, true, false, 1100) == Step::Hits, "Nobody falls before the leap.");
    expect(t.update(0, 1, true, true, 1100 + Tackle::kHelpMs) == Step::StuckDown && t.update(0, 1, true, true, 1200 + Tackle::kHelpMs) == Step::Done, "Nobody stays down for good.");
    t.start(0, 1, 9000);
    expect(t.update(0, 5.0f, true, false, 9100) == Step::Flies && t.update(0, 4.5f, true, false, 9800) == Step::Misses && !t.running(), "Too far is a miss.");
    t.start(0, 1, 20000);
    expect(t.update(NAN, NAN, false, false, 20050) == Step::Misses, "Someone who is gone is a miss.");
    t.start(0, 1, 30000);
    expect(t.update(0.2f, -0.5f, true, false, 30200) == Step::Hits, "Flying over him counts, when it was close.");
}

void test_gun_pose() {
    using namespace coop_gun_pose;
    // The order is given again by angle, near and far alike.
    Settle s;
    std::uint64_t now = 1000;
    s.again({0, 10, 0}, {0, 10, 0}, now);
    expect(!s.again({0, 4, 0}, {0, 4, -0.1f}, now += 10) && s.again({0, 4, 0}, {0, 4, -0.2f}, now += 10) && !s.again({0, 40, 0}, {0, 40, -1.0f}, now += 10), "A little waits, more does not.");
    expect(!s.again({0, 4, 0}, {0, 4, -0.1f}, now += 10) && s.again({0, 4, 0}, {0, 4, -0.1f}, now += 200) && !s.again({0, 4, -0.1f}, {0, 4, -0.1f}, now += 200), "Once the mouse rests the last bit is made good, once.");
    s.raises(now);
    expect(!s.again({0, 10, 0}, {0, 10, 1}, now + 10) && s.again({0, 10, 0}, {0, 10, 2}, now + 20) && s.again({0, 10, 0}, {0, 10, 1}, now + 400), "The gun comes up in peace.");
    s.hurt(now + 1000);
    expect(!s.again({0, 10, 0}, {0, 10, 1}, now + 1100) && s.again({0, 10, 0}, {0, 10, 1}, now + 1300), "Whoever is hit flinches first.");

    // Half behind instead of all behind, at 60 degrees a second.
    Lead lead;
    const auto at = [](float degrees) { return V{std::cos(degrees / 57.29578f) * 10, std::sin(degrees / 57.29578f) * 10, 0}; };
    for (int i = 0; i <= 40; ++i) lead.update(at(static_cast<float>(i) * 2.0f), 1000 + static_cast<std::uint64_t>(i) * 33);
    const float ahead = degrees_apart(at(80), lead.ahead(at(80)));
    expect(ahead > 2.5f && ahead < 4.2f && degrees_apart(at(84), lead.ahead(at(80))) < 1.6f, "The gun leads the way the mouse goes.");
    for (int i = 1; i <= 12; ++i) lead.update(at(80), 2320 + static_cast<std::uint64_t>(i) * 33);
    expect(degrees_apart(at(80), lead.ahead(at(80))) == 0.0f, "And not when it rests.");
    Lead wild;
    wild.update(at(0), 1000), wild.update(at(170), 1016);
    expect(degrees_apart(at(170), wild.ahead(at(170))) < 5.2f, "Never far.");

    // Hips: the arms first, then all the way, never faster than a person.
    Hips hips;
    expect(hips.update(15, false, false, 0.03f) == 0.0f, "Standing, the arms do a little by themselves.");
    float off = 90;
    float fastest = 0;
    int ticks = 0;
    for (; ticks < 200 && std::fabs(off) >= Hips::kThere; ++ticks) {
        const float step = hips.update(off, false, false, 0.033f);
        fastest = std::max(fastest, std::fabs(step) / 0.033f);
        off -= step;
    }
    expect(ticks > 6 && ticks < 25 && fastest <= Hips::kMostRate + 1 && off >= 0 && hips.update(1.0f, false, false, 0.03f) == 0.0f, "A quarter turn takes a moment, and ends.");
    Hips fast;
    expect(fast.update(-15, true, false, 0.03f) < 0.0f && fast.update(NAN, true, true, 0.03f) == 0.0f, "Walking they follow at once.");

    expect(walks_on(0, 5, 0, 1) && !walks_on(0, 1, 0, 1) && !walks_on(5, 0, 0, 1) && !walks_on(0, -5, 0, 1) && walks_on(0.5f, 5, 0, 1), "One order lasts for metres.");

    // A gun that points 4 degrees too low, in a game that does what it is told.
    Level level;
    level.take(7);
    const auto pitched = [](float degrees) { return V{0, std::cos(degrees / 57.29578f), std::sin(degrees / 57.29578f)}; };
    for (int i = 0; i < 200; ++i) level.sample(pitched(-4.0f + level.lift), {0, 10, 0});
    expect(level.done && std::fabs(level.lift - 4.0f) < Level::kGood, "The gun is raised to where it shoots.");
    level.take(8);
    expect(level.lift == 0.0f && !level.done, "Another gun, another measure.");
    for (int i = 0; i < 200; ++i) level.sample(pitched(-4.0f), {0, 10, 0});
    expect(level.done && level.lift == 0.0f, "One that does not follow is left alone.");
    level.take(9);
    for (int i = 0; i < 200; ++i) level.sample({0, 0, 1}, {0, 10, 0});
    expect(!level.done && level.lift == 0.0f, "A shape that makes no sense changes nothing.");
    const V up = raised({0, 0, 1}, {0, 10, 1}, 5.0f);
    expect(std::fabs(up.z - 1.875f) < 0.01f && up.y == 10 && raised({0, 0, 0}, {0, 0.1f, 1}, 5.0f).z == 1, "Raised by degrees.");
    expect(barrel({0, 1, 0}, {1, 0, 0}, {-3, 0.2f, 0}).x == -1, "The barrel is the side that looks there.");
    Look look;
    expect(look.update(70) && look.update(85) && !look.update(95) && !look.update(80), "A neck turns only so far.");

    // The task itself: an order in one piece while he walks on, and not one for every metre.
    KeyboardMock mock;
    keyboardMock = &mock;
    AimWalkTask task{};
    const Ref me{77, 1};
    std::uint64_t t = 1000;
    float y = 0;
    for (int i = 0; i < 60; ++i, t += 33, y += 0.05f) task.update(me, {0, y, 0}, {0, y + 30, 0.45f}, {0, 1, 0}, {}, 51, true, t, 3500, 1.0f, false, true);
    expect(mock.aimPace.size() == 1, "Two seconds straight ahead are one order.");
    task.update(me, {0, y, 0}, {0, y + 30, 0.45f}, {1, 0, 0}, {}, 51, true, t, 3500, 1.0f, false, true);
    expect(mock.aimPace.size() == 2, "Another way is another order.");
    keyboardMock = nullptr;
}

void test_watched_calls() {
    using namespace coop_calls;
    for (const auto& w : watched) {
        std::vector<std::uint8_t> code(0x60, 0x90);
        const std::uint8_t load[]{0x48, 0x8B, 0x08, 0xE8};
        std::memcpy(code.data() + 0x21, load, 4);
        const auto jump = static_cast<std::int32_t>(static_cast<std::intptr_t>(w.inner) - static_cast<std::intptr_t>(w.entry + 0x21 + 8));
        std::memcpy(code.data() + 0x25, &jump, 4);
        expect(!is_it(code.data(), code.size(), w), "Without its name it is not the one.");
        std::memcpy(code.data() + 0x40, &w.hash, 8);
        expect(is_it(code.data(), code.size(), w), "The code that was read is known again.");
        code[0x25] ^= 1;
        expect(!is_it(code.data(), code.size(), w), "Nor when it goes elsewhere.");
    }
    Seen s;
    s.which = 0, s.nth = 2, s.bytes = 0x40;
    s.words[2] = 5, s.words[3] = 6, s.words[4] = 7, s.words[5] = 8, s.words[7] = 0x3F800000, s.words[8] = 0xFFFFFFFF;
    const auto line = words(s, {5, 6, 7, 8}, {});
    expect(line.find("REPORT_CRIME 2, 64 bytes, P1 at 8:") != std::string::npos && line.find("1C=1.000") != std::string::npos && line.find("20=FFFFFFFF") != std::string::npos && line.find("P2") == std::string::npos,
           "The line says who is where.");
}

void test_three_pictures() {
    using namespace coop_triple;
    // What each half shows, in thirds of the way from a player's last picture to his new one, over two frames of the game.
    int shown[2][6]{};
    for (int step = 0; step < 6; ++step) {
        const int frame = step / 3, tick = step % 3, eye = frame & 1;
        for (int player = 0; player < 2; ++player) {
            const Part what = part(tick, player == eye);
            // P1's new picture comes with step 0, and P2's with step 3.
            shown[player][(step + (player ? 3 : 0)) % 6] = what == Part::Early ? 1 : what == Part::Late ? 2 : 3;
        }
    }
    for (const auto& half : shown) expect(half[0] == 1 && half[1] == 1 && half[2] == 2 && half[3] == 2 && half[4] == 3 && half[5] == 3, "Every half goes on by a third with every other picture.");

    // Everything sent comes out late, behind what the game had sent already.
    Pacer pacer;
    expect(pacer.send(1) < pacer.send(2), "The first goes first.");
    for (int i = 0; i < 200; ++i) pacer.learn(std::min(pacer.send(1) + 0.2f, 1.0f), std::min(pacer.send(2) + 0.2f, 1.0f));
    expect(std::fabs(pacer.send(1) + 0.2f - 1.0f / 3.0f) < 0.02f && std::fabs(pacer.send(2) + 0.2f - 2.0f / 3.0f) < 0.02f, "They are sent sooner until they come out on time.");
    pacer.recount();
    for (int i = 0; i < 60; ++i) pacer.learn(1.0f / 3.0f, 2.0f / 3.0f);
    expect(pacer.widest() < 0.36f, "Evenly spread.");
    const float before = pacer.send(1);
    pacer.learn(NAN, 0.5f), pacer.learn(0.6f, 0.4f), pacer.learn(-1.0f, 0.5f);
    expect(pacer.send(1) == before, "Readings that make no sense change nothing.");
    for (int i = 0; i < 500; ++i) pacer.learn(0.9f, 0.95f);
    expect(pacer.send(1) >= 0.03f && pacer.send(2) >= pacer.send(1) + 0.079f && pacer.widest() > 0.8f, "What cannot be evened out stays in bounds, and is known to be uneven.");

    const auto asked = [&](float with, int went, const Pacer& how) {
        Judge judge;
        int frames = 0;
        while (!judge.frame(judge.on() ? 30.0f * with : 30.0f, judge.on() ? went : 0, how) && frames < 5000) ++frames;
        expect(frames < 700, "It takes less than 700 frames.");
        return judge;
    };
    Pacer even;
    for (int i = 0; i < 100; ++i) even.learn(0.3f, 0.7f);
    expect(!Judge{}.on(), "It starts with 2x.");
    expect(asked(1.03f, 2, even).answer() == Judge::Answer::Yes, "Good and cheap: 3x.");
    expect(asked(1.2f, 2, even).answer() == Judge::Answer::Slower, "It slows the game down: 2x.");
    expect(asked(1.0f, 1, even).answer() == Judge::Answer::NoRoom, "Half of them find no room: 2x.");
    expect(asked(1.0f, 2, pacer).answer() == Judge::Answer::Uneven, "They come out in a bunch: 2x.");
    {
        auto judge = asked(1.0f, 2, even);
        for (int i = 0; i < 3000; ++i) judge.frame(30.0f, 2, even);
        expect(judge.on(), "It stays while it goes well.");
        for (int i = 0; i < 2000; ++i) judge.frame(30.0f, 2, pacer);
        expect(!judge.on() && judge.answer() == Judge::Answer::Uneven, "And goes when it no longer does.");
        judge.again();
        expect(judge.answer() == Judge::Answer::Asking, "It can be asked again.");
    }

    Turns turns;
    for (int i = 0; i < Turns::kSure; ++i) {
        expect(!turns.sure(), "Not sure yet.");
        turns.asked(static_cast<std::uint32_t>(i % 3));
        expect(turns.open(), "The game is drawing.");
        turns.shows(static_cast<std::uint32_t>(i % 3));
    }
    expect(turns.sure() && !turns.open(), "The game asks for every frame.");
    turns.shows(1);
    expect(!turns.sure() && turns.missed() == 1, "It did not ask this time, so it cannot be relied on.");
    turns.asked(0), turns.shows(2);
    expect(!turns.sure() && turns.missed() == 2, "It drew on another one than it was told.");
}

int main(int argc, char** argv) {
    shvi_api api{};
    api.size = sizeof(api);
    api.log = [](const char*) {};
    api.native_init = native_init;
    api.native_push64 = native_push;
    api.native_call = native_call;
    api.native_exists = native_exists;
    api.native_call_succeeded = [] {
        if (rejectedTask && hash == rejectedTask) return 0;
        if (failTrigger && hash == shvi_engine_hash("_SHOOT_TRIGGER_AT_COORDS")) return 0;
        if (failAmmoRead && hash == shvi_engine_hash("GET_PED_AMMO_BY_TYPE")) return 0;
        if (failExclusiveDriver && hash == shvi_engine_hash("SET_VEHICLE_EXCLUSIVE_DRIVER")) return 0;
        return removalMock && removalMock->failExistence && hash == shvi_engine_hash("DOES_ENTITY_EXIST") ? 0 : 1;
    };
    api.world_get_all = list_mock_peds;
    shvi::api() = &api;
    if (argc == 2 && std::string_view(argv[1]) == "--ammo") {
        test_friendly_fire_damage();
        test_friendly_fire_aim();
        test_ammo();
        std::puts("Ammo, assisted fire and P1 isolation checks passed.");
        return 0;
    }
    PassengerEntry passenger;
    SetEnvironmentVariableA("LARP_COOP_PASSENGER_REQUEST", "1");
    expect(passenger.take_request() && !passenger.take_request(), "Consume each boarding edge exactly once.");
    SetEnvironmentVariableA("LARP_COOP_CAMERA_REQUEST", "1");
    expect(take_host_request("LARP_COOP_CAMERA_REQUEST") && !take_host_request("LARP_COOP_CAMERA_REQUEST"),
           "A host camera request must trigger once.");
    CloneInput moving{};
    moving.moveFwd = moving.steer = 0.75f;
    moving.sprint = moving.interactPressed = moving.handbrake = moving.weaponCyclePressed = true;
    reserve_menu_buttons(moving);
    expect(moving.moveFwd == 0.75f && moving.steer == 0.75f && !moving.sprint && !moving.interactPressed &&
           !moving.handbrake && !moving.weaponCyclePressed, "Menu navigation preserves walking and steering.");
    expect(test_input_page(), "The plugin must use a supported, coherent host input page and update its route.");
    test_protagonist_input();
    test_keyboard_input();
    test_key_bindings();
    expect(test_wheel_capture(), "The wheel must reach the keyboard player only while captured.");
    test_keyboard_traversal();
    test_keyboard_movement();
    test_keyboard_fallbacks();
    test_mouse_aim();
    test_split_screen();
    test_find_teammates();
    test_marks();
    test_look_aim();
    test_weapon_slots();
    const auto pad = host_gamepad({0x0000800100ff1020, 0x7fff0000});
    expect(pad.wButtons == (kXInputLeftThumb | kXInputY) &&
        pad.bLeftTrigger == 255 && pad.sThumbLX == -32767 && pad.sThumbRY == 32767,
        "The plugin must decode the host's normalized controller frame.");
    for (std::size_t slot = 0; slot < kControllerSlots.size(); ++slot) {
        expect(input_preference_device(input_preference_value(kControllerSlots[slot], false)) == kControllerSlots[slot],
            "Saved controller numbers must round-trip in physical host order.");
    }
    expect(input_preference_value(InputDevice::None, true) != input_preference_value(InputDevice::None, false),
        "Automatic and unassigned must remain distinct in the profile.");
    const auto borrow = coop_menu::Menu::AppearancePrompt(1, "Aim at an NPC");
    expect(std::any_of(borrow.begin(), borrow.end(), [](const auto& cmd) { return cmd.text == "Borrow appearance for P3"; }), "Confirmation must name the receiving clone.");
    test_overlay_input();
    test_respawn_recovery();
    test_clone_removal();
    test_friendly_fire_preferences();
    test_friendly_fire_damage();
    test_friendly_fire_aim();
    test_team_aim_pose();
    test_task_registry_pressure();
    test_crew();
    test_house();
    test_notice();
    test_contracts();
    test_wheel();
    test_clean();
    test_breach();
    test_decoy();
    test_long_walk();
    test_tracks();
    test_season();
    test_wanted();
    test_friendly_fire_menu();
    test_phone_camera();
    test_controller_shortcuts();
    test_fight_feel();
    test_vehicle_combat();
    test_vehicle_ammo();
    test_health_bars();
    test_ammo();
    test_main_menu_layout();
    test_solo_camera_and_testing();
    test_parked_car_locks();
    test_slow_clone_creation(0, 0.0f);
    test_slow_clone_creation(1, -1.6f);
    test_slow_clone_creation(2, 1.6f);
    test_clone_creation_recovery();
    test_dead_clone();
    test_device_recovery();
    skinCandidates.resize(257, Ref{11, 30});
    skinCandidates.push_back({11, 1});
    skinCandidates.push_back({11, 3});
    const Ref exact = find_nearest_skin_source(Vec3{0, 0, 0}, 25, [](Ref candidate) {
        return candidate.hi != 1;
    });
    expect(same(exact, Ref{11, 3}), "Skin selection must preserve both halves of the eligible NPC reference.");
    expect(!valid(find_nearest_skin_source(Vec3{0, 0, 0}, 2, [](Ref candidate) {
        return candidate.hi != 1;
    })), "Skin selection must not substitute an NPC outside the requested radius.");
    const Ref car{1, 0}, actor{2, 0}, teammate{3, 0};
    std::vector<CloneSlot> clones;
    PassengerBoarding boarding;
    using Outcome = PassengerBoarding::Result;
    expect(!boarding.begin(true, car, -1, teammate, 0), "Never request the wheel for P1.");
    int requests = 0;
    for (int cycle = 0; cycle < 23; ++cycle) {
        const auto now = 3200ull * cycle;
        if (boarding.begin(cycle == 0, car, 0, teammate, now)) ++requests;
        const auto result = boarding.observe(now + 1900, {}, false, true, true);
        expect(result == (cycle == 0 ? Outcome::Cancel : Outcome::Idle),
               "An interrupted entry must stop without triggering another entry.");
    }
    expect(requests == 1, "One P1 press cannot start another task in any of 23 cycles.");
    expect(boarding.begin(true, car, 0, teammate, 80000) &&
           !boarding.begin(true, car, 1, teammate, 80100) &&
           boarding.observe(80200, {}, false, true, false) == Outcome::Waiting &&
           boarding.observe(80500, car, true, true, false) == Outcome::Seated &&
           !boarding.pending(), "Reserve one passenger seat until confirmed.");
    expect(boarding.begin(true, car, 1, teammate, 81000) &&
           boarding.observe(81100, {}, false, false, false) == Outcome::Cancel,
           "A departing driver must never be forced back into the car.");
    expect(boarding.begin(true, car, 0, teammate, 82000) &&
           boarding.observe(82000 + kVehicleEntryTimeoutMs, {}, false, true, false) == Outcome::Cancel &&
           !boarding.pending(), "Timeout releases the passenger reservation.");
    expect(boarding.begin(true, car, 0, teammate, 90000) &&
           boarding.observe(90100, {}, false, true, false, true) == Outcome::Waiting &&
           boarding.observe(91000, {}, false, true, false) == Outcome::Waiting &&
           boarding.observe(91500, car, true, true, false) == Outcome::Seated,
           "Never warp over an observed entry animation.");
    expect(boarding.begin(true, car, 0, teammate, 92000), "Start an unacknowledged request.");
    int fallbacks = 0;
    for (int i = 0; i < 23; ++i) {
        if (boarding.observe(92000 + 320 * i, {}, false, true, false) == Outcome::FallbackSeat) ++fallbacks;
    }
    expect(fallbacks == 1 && boarding.observe(100000, {}, false, true, false) == Outcome::Cancel,
           "A stalled native request gets only one fallback and must still expire.");
    expect(boarding.begin(true, car, 1, teammate, 101000) &&
           boarding.observe(101649, {}, false, true, false) == Outcome::Waiting &&
           boarding.observe(101650, {}, false, true, false) == Outcome::FallbackSeat &&
           boarding.observe(101700, car, true, true, false) == Outcome::Seated && !boarding.pending(),
           "One fallback may confirm the requested passenger seat.");
    for (const int action : {0, 6, 9, 24, 28, 34}) {
        expect(!refresh_driver_task(action, action, 1000, 1549) &&
               refresh_driver_task(action, action, 1000, 1550),
               "Renew each held driving task at 550 ms.");
    }
    expect(refresh_driver_task(-1, 0, 0, 100) && refresh_driver_task(34, 0, 1000, 1001) &&
           refresh_driver_task(0, 24, 1000, 1001) && refresh_driver_task(24, 28, 1000, 1001) &&
           kDriveTaskDurationMs > kDriveTaskRefreshMs,
           "Apply driving transitions immediately and renew before task expiration.");
    test_exclusive_driver_guard();
    const Ref seatProtagonist{77, 0};
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100) == -1,
           "Empty vehicle should allow a driver.");
    occupants[0] = 4;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100) == -1,
           "NPC driver must be targeted for carjacking in seat -1.");
    occupants[0] = seatProtagonist.lo;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100) == 0,
           "Protagonist driver must keep the wheel while clones board as passengers.");
    occupants[0] = teammate.lo;
    expect(unseated_rider(car, actor, teammate, clones), "An unseated rider may join an ally driver.");
    expect(!unseated_rider(car, teammate, actor, clones), "Driver must be able to exit.");
    occupants[1] = actor.lo;
    expect(!unseated_rider(car, actor, teammate, clones), "A seated passenger must be able to exit.");
    occupants[0] = seatProtagonist.lo;
    occupants[1] = 9;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100) == 1,
           "Skip an occupied passenger seat.");
    expect(free_passenger_seat(car, true, {car, 1}, clones, actor, 100) == 2,
           "Honor protagonist's seat reservation.");
    occupants[2] = occupants[3] = 9;
    expect(!choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100),
           "Reject a full ally-driven vehicle.");
    occupants[0] = 4;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100) == -1,
           "Carjack an NPC driver even when all passenger seats are full.");
    occupants[0] = occupants[1] = occupants[2] = occupants[3] = 0;
    expect(choose_vehicle_seat(car, true, {car, -1}, seatProtagonist, clones, actor, 100) == 0,
           "Honor incoming protagonist.");
    CloneSlot clone{};
    clone.actor = teammate;
    clone.targetVeh = car;
    clone.targetSeat = -1;
    clone.targetVehUntilMs = 200;
    clones.push_back(clone);
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 100) == 0,
           "Honor incoming clone.");
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 200) == -1,
           "Expire a clone's reservation.");
    occupants[0] = teammate.lo;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 200) == 0,
           "Teammate clone driver must keep the wheel while other clones board as passengers.");
    occupants[0] = 0;
    clones[0].recentDriverVeh = car;
    clones[0].recentDriverUntilMs = 400;
    clones[0].assignedVeh = car;
    clones[0].assignedSeat = 0;
    clones[0].assignedVehUntilMs = 300;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 220) == 1,
           "A momentarily empty wheel and a just-assigned passenger must both stay reserved.");
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 300) == 0,
           "A stale passenger reservation expires independently of the protected driver.");
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 400) == -1,
           "Driver protection must expire.");
    clones[0].recentDriverVeh = {};
    clones[0].assignedVeh = {};
    unavailableSeat = -1;
    expect(choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 200) == 0,
           "Respect the engine's free-seat result when no NPC occupies the driver seat.");
    passengers = 0;
    expect(!choose_vehicle_seat(car, true, {}, seatProtagonist, clones, actor, 200),
           "Reject a vehicle without a passenger seat.");
    std::vector<CloneSlot> sparseClones(2);
    sparseClones[0].slotId = 2;
    sparseClones[1].slotId = 0;
    expect(find_active_clone(sparseClones, 1) == sparseClones.end(), "A vacant slot must not refer to another clone.");
    expect(next_demo_target(0, sparseClones) == 1 && next_demo_target(1, sparseClones) == 3 &&
           next_demo_target(3, sparseClones) == 0, "Controller transfer must skip empty slots.");
    expect(demo_device(0, 1, InputDevice::Joy0, sparseClones) == InputDevice::Joy0,
           "The main controller must use the selected slot.");
    expect(demo_device(2, 1, InputDevice::Joy0, sparseClones) == InputDevice::Keyboard,
           "The keyboard must go to the next active slot.");
    XInputState pads[4]{};
    const bool connected[4]{true, true, false, false};
    WinMmPadInfo joy[4]{};
    bool prevJump[static_cast<int>(InputDevice::Count)]{}, prevVeh[static_cast<int>(InputDevice::Count)]{},
         prevWeapon[static_cast<int>(InputDevice::Count)]{};
    pads[1].Gamepad.sThumbLY = 32767;
    pads[1].Gamepad.wButtons = kXInputA;
    auto input = read_device_input(InputDevice::Pad1, pads, connected, joy, prevJump, prevVeh, prevWeapon);
    expect(input.moveFwd > 0.99f && input.sprint && !input.jumpPressed, "A sprints while analog movement remains active.");
    pads[1].Gamepad.wButtons = kXInputX | kXInputY;
    input = read_device_input(InputDevice::Pad1, pads, connected, joy, prevJump, prevVeh, prevWeapon);
    expect(input.jumpPressed && input.vehTogglePressed, "X jumps and Y enters on the press.");
    input = read_device_input(InputDevice::Pad1, pads, connected, joy, prevJump, prevVeh, prevWeapon);
    expect(!input.jumpPressed && !input.vehTogglePressed, "Held input must not repeat.");
    CoopCamera camera{};
    camera.enable({Vec3{1, 2, 3}, Vec3{2, 3, 3}}, Vec3{1, -5, 7}, 56, true, Vec3{0, 0, 1.25f});
    camera.active = false;
    camera.renderConfirmed = true;
    camera.timeWithoutViewport = 3.0f;
    camera.resume();
    expect(camera.active && camera.hasPose && !camera.renderConfirmed && camera.timeWithoutViewport == 0,
           "A resumed camera must retry its viewport.");
    expect(std::fabs(camera.yawRad - 1.25f) < 0.001f, "A resumed camera must retain its orbit.");

    CoopCamera sessionCamera{};
    sessionCamera.update_clone_session(false, true);
    expect(!sessionCamera.selected, "An unsupported camera must stay off when the first clone appears.");
    sessionCamera.supported = true;
    sessionCamera.update_clone_session(false, false);
    expect(!sessionCamera.selected, "An empty session must leave the camera off.");
    sessionCamera.update_clone_session(false, true);
    expect(sessionCamera.selected, "The first active clone must select Dynamic Camera.");
    sessionCamera.enable({Vec3{1, 2, 3}, Vec3{2, 3, 3}}, Vec3{1, -5, 7}, 56, false, {});
    sessionCamera.renderConfirmed = true;
    sessionCamera.nextAttemptMs = 3000;
    sessionCamera.update_clone_session(true, true);
    expect(sessionCamera.selected && sessionCamera.active && sessionCamera.hasPose &&
           sessionCamera.renderConfirmed && sessionCamera.nextAttemptMs == 3000 && cameraReleases == 0,
           "Adding or removing a clone within the session must preserve the active camera.");
    sessionCamera.set_selected(false);
    expect(!sessionCamera.selected && !sessionCamera.active && !sessionCamera.renderConfirmed &&
           !sessionCamera.hasPose && cameraReleases == 1,
           "Turning Dynamic Camera off manually must release the gameplay view.");
    sessionCamera.update_clone_session(true, true);
    expect(!sessionCamera.selected && cameraReleases == 1,
           "Adding or removing a clone within the session must preserve a manual off selection.");
    sessionCamera.set_selected(true);
    expect(sessionCamera.selected && sessionCamera.nextAttemptMs == 0,
           "Turning Dynamic Camera on manually must allow an immediate attempt.");
    sessionCamera.set_selected(false);
    sessionCamera.update_clone_session(true, false);
    expect(!sessionCamera.selected && cameraReleases == 1,
           "Removing the last clone while Dynamic Camera is off must keep the original view.");
    sessionCamera.update_clone_session(false, true);
    expect(sessionCamera.selected, "A new clone session must select the camera after a manual override.");
    sessionCamera.enable({Vec3{1, 2, 3}, Vec3{2, 3, 3}}, Vec3{1, -5, 7}, 56, false, {});
    sessionCamera.renderConfirmed = true;
    sessionCamera.nextAttemptMs = 3000;
    sessionCamera.update_clone_session(true, false);
    expect(!sessionCamera.selected && !sessionCamera.active && !sessionCamera.renderConfirmed &&
           !sessionCamera.hasPose && sessionCamera.nextAttemptMs == 0 && cameraReleases == 2,
           "Removing the last clone must clear the selection and restore the original camera.");
    sessionCamera.update_clone_session(false, true);
    sessionCamera.hasPose = true;
    sessionCamera.pausedForVehicle = true;
    sessionCamera.update_clone_session(true, false);
    expect(!sessionCamera.selected && !sessionCamera.hasPose && !sessionCamera.pausedForVehicle &&
           cameraReleases == 2, "Ending a paused session must discard its saved camera pose.");

    expect(trainer::ParseHashEntry("0xA1B2C3D4E5F60718") == 0xA1B2C3D4E5F60718ull,
           "Skin models must retain the full 64-bit model key.");
    coop_menu::Menu menu;
    coop_menu::View view{};
    view.protagonist = "Controller 1";
    view.clones[1].devices = {{-1, "Automatic", true}, {1, "Keyboard", true}};
    menu.Update(view);
    using shvi::ui::Action;
    menu.Handle(Action::Open);
    expect(!menu.Layout().empty(), "Opening the co-op menu must produce draw commands.");
    menu.Handle(Action::Down);
    menu.Handle(Action::Down);
    menu.Handle(Action::Select);
    const auto creation = menu.Layout();
    expect(std::any_of(creation.begin(), creation.end(), [](const auto& item) {
        return item.text == "Create P3";
    }), "The creation button must name the same player as Testing.");
    const auto create = menu.Handle(Action::Select);
    expect(create && create->operation == coop_menu::Operation::Create && create->slot == 1,
           "Create must target the selected clone slot.");
    view.clones[1].state = coop_menu::SlotState::Creating;
    menu.Update(view);
    expect(!menu.Handle(Action::Select), "A pending clone must not offer a second create command.");
    menu.Handle(Action::Down);
    menu.Handle(Action::Select);
    const auto assign = menu.Handle(Action::Select);
    expect(assign && assign->operation == coop_menu::Operation::Assign && assign->slot == 1,
           "Assignment must target the selected clone slot.");
    menu.Handle(Action::Back);
    menu.Handle(Action::Back);
    view.clones[1].state = coop_menu::SlotState::Active;
    menu.Update(view);
    menu.Handle(Action::Select);
    const auto remove = menu.Handle(Action::Select);
    expect(remove && remove->operation == coop_menu::Operation::Remove && remove->slot == 1,
           "Remove must target the same slot used for creation and assignment.");
    const auto menu_shows = [&](std::string_view text) {
        const auto layout = menu.Layout();
        return std::any_of(layout.begin(), layout.end(), [&](const auto& item) { return item.text == text; });
    };
    view.clones[1].state = coop_menu::SlotState::Removing;
    menu.Update(view);
    expect(menu_shows("Removing...") && !menu_shows("Remove P3") && !menu_shows("Create P3"),
           "A pending removal must show progress in the slot page without offering another remove.");
    expect(!menu.Handle(Action::Select) && menu_shows("Removing..."),
           "Pressing Select again during removal must leave the progress page in place.");
    menu.Handle(Action::Back);
    expect(menu_shows("Removing..."), "A pending removal must also be visible in the main menu.");
    menu.Handle(Action::Select);
    view.clones[1].removalFailed = true;
    menu.Update(view);
    expect(menu_shows("Retry removal") && !menu_shows("Device") && !menu_shows("Revive P3"),
           "Timeout offers only retry for the reserved slot.");
    const auto retry = menu.Handle(Action::Select);
    expect(retry && retry->operation == coop_menu::Operation::RetryCleanup && retry->slot == 1,
           "Retry must resolve the reserved slot.");
    view.clones[1].retiringAppearance = true;
    menu.Update(view);
    expect(menu_shows("Retry previous actor cleanup") && !menu_shows("Remove P3"),
           "A failed replacement cannot delete its successor.");
    view.clones[1].retiringAppearance = false;
    view.clones[1].state = coop_menu::SlotState::Empty;
    view.clones[1].removalFailed = false;
    menu.Update(view);
    const auto recreate = menu.Handle(Action::Select);
    expect(recreate && recreate->operation == coop_menu::Operation::Create && recreate->slot == 1,
           "After removal the same menu page must offer creation again.");
    for (auto state : {coop_menu::SlotState::Waiting, coop_menu::SlotState::Untracked}) {
        view.clones[1].state = state;
        menu.Update(view);
        expect(!menu_shows("Create P3") && !menu_shows("Retry creation") && !menu_shows("Retry removal") &&
               !menu_shows("Remove P3"), "A new unresolved task must reserve the previously removed slot.");
    }
    view.clones[1].state = coop_menu::SlotState::Failed;
    menu.Update(view);
    expect(menu_shows("Retry creation") && !menu_shows("Retry removal"),
           "A terminal creation failure must only retry creation.");
    shvi::ui::DrawList reticleList;
    coop_menu::Menu::AppendReticle(reticleList, 0.5f, 0.5f, {80, 235, 255, 235}, "P1");
    expect(reticleList.size() == 7, "Three marks, a dark edge around each, and a label.");
    expect(std::string(weapon_display_name(0x298D4E30u)) == "Duke 556 (Carbine)" &&
           std::string(weapon_display_name(joaat("WEAPON_UNARMED"))) == "Unarmed",
           "Weapon display names must resolve real GTA VI weapons and unarmed.");
    // Sticky auto-aim & stick-flick target switching test
    skinCandidates.clear();
    const Ref prot{100, 0};
    const Ref foeA{201, 5};
    const Ref foeB{202, 12};
    skinCandidates.push_back(prot);
    skinCandidates.push_back(teammate);
    skinCandidates.push_back(foeA);
    skinCandidates.push_back(foeB);
    Ref lock{};
    bool stickHeld = false;
    float aimDx = 0.0f, aimDy = 0.0f;
    const Ref locked1 = update_aim_lock(lock, stickHeld, prot, Vec3{0, 0, 0}, 0.0f, 0.0f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, false, true, aimDx, aimDy);
    expect(same(locked1, foeA), "Auto-aim must lock onto the closest non-teammate foe.");
    const Ref locked2 = update_aim_lock(lock, stickHeld, prot, Vec3{0, 0, 0}, 0.1f, 0.0f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, false, true, aimDx, aimDy);
    expect(same(locked2, foeA), "Sticky auto-aim must hold the current lock while aiming.");
    const Ref locked3 = update_aim_lock(lock, stickHeld, prot, Vec3{0, 0, 0}, 0.0f, 0.9f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, false, true, aimDx, aimDy);
    expect(same(locked3, foeB), "Flicking the right stick must switch auto-aim to another target.");
    // Controller menu navigation + host_gamepad D-pad/Back/B/L3/R3 mapping test
    const auto menuPad = host_gamepad({0x0000000000003048ull, 0}); // B(0x8) | UP(0x40) | L3(0x1000) | R3(0x2000)
    expect((menuPad.wButtons & (kXInputB | kXInputDpadUp | kXInputLeftThumb | kXInputRightThumb)) ==
           (kXInputB | kXInputDpadUp | kXInputLeftThumb | kXInputRightThumb),
           "host_gamepad must decode B, D-Pad Up, L3, and R3 for controller menu navigation.");
    GamepadMenuPoller poller{};
    XInputState menuPads[4]{};
    menuPads[0].Gamepad = menuPad;
    const bool menuConn[4]{true, false, false, false};
    const auto ev1 = poller.poll(menuPads, menuConn, joy, 1000);
    expect(!ev1.toggleMenu && ev1.up && ev1.back, "The default ignores L3+R3 and retains D-pad/B edge events.");
    const auto ev2 = poller.poll(menuPads, menuConn, joy, 1050);
    expect(!ev2.toggleMenu && !ev2.up && !ev2.back, "Held menu buttons must not immediately repeat.");
    const auto ev3 = poller.poll(menuPads, menuConn, joy, 1350);
    expect(ev3.up && !ev3.toggleMenu && !ev3.back, "Held D-Pad Up must auto-repeat after the initial delay.");
    menuPads[0].Gamepad = {};
    poller.poll(menuPads, menuConn, joy, 1400);
    menuPads[0].Gamepad.wButtons = kXInputRightShoulder | kXInputDpadLeft;
    menuPads[0].Gamepad.sThumbLY = 30000;
    const auto ev4 = poller.poll(menuPads, menuConn, joy, 1500, true, coop_shortcuts::Menu::RbLeft);
    expect(ev4.toggleMenu && !ev4.up, "RB+D-Pad Left must toggle menu and Left Stick must be ignored in Testing live control.");
    {
        const auto file = std::filesystem::temp_directory_path() / "coop_trial_test.txt";
        std::error_code error;
        std::filesystem::remove(file, error);
        {
            TrialMark trial(file);
            expect(trial.take_last().empty(), "A clean start has nothing on trial.");
            trial.begin("teammate_blips", 1000);
            trial.update(2000);
            expect(std::filesystem::exists(file), "A feature that just started is marked on disk.");
            TrialMark afterCrash(file);
            expect(afterCrash.take_last() == "teammate_blips" && !std::filesystem::exists(file),
                   "A mark left behind names the feature once.");
            trial.begin("teammate_blips", 3000);
            trial.update(3000 + TrialMark::kSurvivedMs);
            expect(!std::filesystem::exists(file), "A feature that survives loses its mark.");
            trial.begin("teammate_blips", 90000);
        }
        expect(!std::filesystem::exists(file), "Leaving normally clears the mark.");
    }
    test_things();
    test_steady_light();
    test_frame_numbers();
    test_side_by_side();
    test_p2_feel();
    test_turns_that_slip();
    test_one_punch();
    test_far_detail();
    test_same_detail();
    test_bullets_on_body();
    test_ride();
    test_strides();
    test_sway();
    test_focus();
    test_what_p2_did();
    test_getting_up();
    test_tackle();
    test_gun_pose();
    test_watched_calls();
    test_ears();
    test_three_pictures();
    std::puts("All co-op regression checks passed.");
}
