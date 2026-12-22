// The engine side of coop_hits.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_house.inl.
struct HitReport {
    Ref target{}, by{};
    std::uint32_t weapon = 0;
    coop_hits::Part part = coop_hits::Part::None;
    Vec3 way{};
};
std::vector<HitReport> g_hits; // Filled when a shot is settled, emptied every frame.

coop_hits::Part struck_part(Ref target, Vec3 from, Vec3 to) {
    static const auto names = [] {
        std::array<std::int32_t, coop_hits::bones.size()> out{};
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::int32_t>(joaat(coop_hits::bones[i]));
        return out;
    }();
    const Vec3 base = A::GET_ENTITY_COORDS(target, true);
    if (!finite(base) || !finite(from) || !finite(to)) return coop_hits::Part::None;
    coop_hits::Body body{};
    for (std::size_t i = 0; i < body.size(); ++i) {
        const auto index = A::GET_ENTITY_BONE_INDEX_BY_NAME(target, names[i]);
        if (!dispatched() || index < 0) continue;
        const Vec3 at = A::GET_WORLD_POSITION_OF_ENTITY_BONE(target, index);
        if (dispatched() && finite(at) && dist_sq(at, base) < 4.0f) body[i] = coop_hits::Point{at.x, at.y, at.z};
    }
    return coop_hits::struck(body, {from.x, from.y, from.z}, {to.x, to.y, to.z});
}

// Legs give way, hands let go of the gun, a head is the end of it. For whoever P2 shoots.
class HitParts {
public:
    FirstSteps steps;
    struct Natives {
        bool bones = false, damage = false, dead = false, knockOut = false, ragdoll = false, limp = false, drop = false, accuracy = false, force = false, mission = false,
             human = false, vehicle = false, lastBone = false, group = false;
    } natives;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"hit_legs", "hit_arms"}); }

    template <typename Begin, typename Say>
    void update(bool on, Ref player, const std::vector<CloneSlot>& clones, bool trialActive, std::uint64_t now, const Begin& begin, const Say& say) {
        hurt_.erase(std::remove_if(hurt_.begin(), hurt_.end(), [&](const Hurt& h) { return now - h.sinceMs > 60000; }), hurt_.end());
        auto hits = std::move(g_hits);
        g_hits.clear();
        if (!on || !natives.damage) return;
        for (const auto& hit : hits) {
            using coop_hits::Part;
            const Ref who = hit.target;
            if (hit.part == Part::None || !valid(who) || same(who, player) || !A::DOES_ENTITY_EXIST(who)) continue;
            if (std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& c) { return same(c.actor, who); })) continue;
            if (natives.human && !A::IS_PED_HUMAN(who)) continue;
            auto known = std::find_if(hurt_.begin(), hurt_.end(), [&](const Hurt& h) { return same(h.who, who); });
            const bool legAlready = known != hurt_.end() && known->leg;
            const auto group = natives.group ? A::GET_WEAPONTYPE_GROUP(hit.weapon) : 0u;
            const bool heavy = group == joaat("GROUP_SHOTGUN") || group == joaat("GROUP_SNIPER");
            const auto what = coop_hits::effect(hit.part, legAlready, heavy);
            if (lines_++ < 40) {
                std::int64_t bone = 0;
                const bool told = natives.lastBone && A::GET_PED_LAST_DAMAGE_BONE(who, static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&bone)));
                char line[128];
                std::snprintf(line, sizeof(line), "story_probe: P2 hit somebody in the %s, the game says bone %d", coop_hits::names[static_cast<std::size_t>(hit.part)], told ? static_cast<int>(bone) : -1);
                shvi::api()->log(line);
            }
            if (what.damage) A::APPLY_DAMAGE_TO_PED(who, what.damage, 0, hit.by, false, hit.weapon);
            if (natives.dead && A::IS_ENTITY_DEAD(who)) {
                if (hit.part == Part::Head) say("Headshot");
                continue;
            }
            if (what.push > 0.0f && natives.force) A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(who, 1, Vec3{hit.way.x * what.push, hit.way.y * what.push, 0.1f}, false, false, true, false);
            // Whoever a mission needs stays on his feet, and nobody falls inside a car.
            if (natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(who)) continue;
            if (natives.vehicle && A::IS_PED_IN_ANY_VEHICLE(who, false, false, true)) continue;
            if (known == hurt_.end() && (what.limps || what.drops)) hurt_.push_back({who, now, false, false}), known = std::prev(hurt_.end());
            if (what.limps && natives.knockOut && (now - known->downMs > 2500 || !known->downMs) && steps.ready("hit_legs", trialActive, begin)) {
                known->leg = true, known->downMs = now;
                if (natives.ragdoll) A::SET_PED_CAN_RAGDOLL(who, true);
                A::TASK_KNOCKED_OUT(who, what.down, false);
                if (natives.limp) A::_FAKE_SET_PED_LOCO_INJURED(who, true, 1.0f);
                say("Leg shot");
            }
            if (what.drops && !known->arm && steps.ready("hit_arms", trialActive, begin)) {
                known->arm = true;
                if (natives.accuracy) A::SET_PED_ACCURACY(who, 8);
                if (natives.drop) A::MAKE_PED_DROP_WEAPON(who, true, 0, true, false);
                say("Shot the gun away");
            }
        }
    }

private:
    struct Hurt {
        Ref who{};
        std::uint64_t sinceMs = 0;
        bool leg = false, arm = false;
        std::uint64_t downMs = 0;
    };
    std::vector<Hurt> hurt_;
    int lines_ = 0;
};
