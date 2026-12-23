// The engine side of coop_feel.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_contract.inl.

// Watches what happens to P2 and tells his camera.
class GunFeel {
public:
    struct Natives {
        bool health = false, combat = false, shooting = false, dead = false, flinch = false, blast = false, bullets = false, damaged = false;
    } natives;
    FirstSteps steps;
    coop_feel::Fight fight;
    float blast = 0.0f; // How far away one just went off, until somebody took note of it.

    void load(const std::filesystem::path& ini) { steps.load(ini, {"p2_flinch", "p2_blasts", "p2_near_miss"}); }
    struct Frame {
        const CloneSlot* p2;
        Ref player;
        Vec3 at;                  // P2.
        float rx, ry, fx, fy;     // His camera along the ground: right and ahead.
        float fall;               // Metres per second, up is positive.
        bool aiming, riding, sprinting, trialActive;
        std::uint32_t group;      // Of his weapon.
        bool hasMaxHealth;
        std::uint64_t now;
    };

    template <typename Begin>
    coop_feel::Extra update(bool on, const Frame& f, const std::vector<CloneSlot>& clones, float dt, const Begin& begin) {
        if (!on || !f.p2 || !valid(f.p2->actor)) {
            if (std::exchange(on_, false)) fight = {};
            health_ = -1;
            return {};
        }
        if (!std::exchange(on_, true)) fight = {}, shotMs_ = f.p2->firedMs;
        const auto first = [&](const char* name) { return steps.ready(name, f.trialActive, begin); };
        const Ref p2 = f.p2->actor;
        const float luck = static_cast<float>(std::rand() % 2001) / 1000.0f - 1.0f;
        const auto body = natives.health ? hunger_of(p2, f.hasMaxHealth) : Hunger{100, 100};
        const float part = static_cast<float>(body.health) / static_cast<float>(std::max(body.most, 1));
        if (!same(p2, who_) || health_ < 0) who_ = p2, health_ = body.health;
        if (body.health < health_ && body.health > 0) struck(f, clones, static_cast<float>(health_ - body.health) / static_cast<float>(std::max(body.most, 1)), first);
        health_ = body.health;

        if (natives.blast && f.now >= blastMs_ && finite(f.at) && first("p2_blasts")) {
            blastMs_ = f.now + 90;
            // A few rings instead of a distance: the game only says yes or no.
            float away = -1.0f;
            for (const float ring : {5.0f, 11.0f, 20.0f, 34.0f})
                if (A::IS_EXPLOSION_IN_SPHERE(-1, f.at, ring)) {
                    away = ring;
                    break;
                }
            if (away > 0.0f && f.now - blastSeenMs_ > 1200) {
                fight.blast(away - 3.0f, 38.0f);
                blast = away;
                if (lines_++ < 30) say("an explosion within %.0f m of P2", away);
            }
            if (away > 0.0f) blastSeenMs_ = f.now;
        }
        // His own bullets count for the game as well, so only while he does not shoot.
        if (natives.bullets && f.now >= missMs_ && f.now - f.p2->lastShotMs > 350 && finite(f.at) && first("p2_near_miss")) {
            missMs_ = f.now + 80;
            if (A::HAS_BULLET_IMPACTED_IN_AREA(Vec3{f.at.x, f.at.y, f.at.z + 0.5f}, 2.2f, false, true) && f.now - hitMs_ > 200) {
                fight.near_miss(luck);
                missMs_ = f.now + 220;
                if (misses_++ < 6) say("a bullet struck close to P2 (%.0f)", 2.2f);
            }
        }
        if (f.riding) {
            fall_ = 0.0f;
        } else {
            if (fall_ < -3.0f && f.fall > fall_ * 0.35f) fight.land(-fall_), fall_ = 0.0f;
            fall_ = std::min(fall_, f.fall);
            if (f.fall > -1.0f) fall_ = 0.0f;
        }
        coop_feel::Now now;
        now.aiming = f.aiming && !f.p2->fists, now.riding = f.riding, now.sprinting = f.sprinting, now.moving = f.p2->wasMoving, now.crouching = f.p2->crouch.on;
        now.health = part, now.down = body.health <= 0;
        return fight.update(now, dt);
    }

    // A shot of his. Gives back how far the camera climbs.
    std::optional<coop_feel::Recoil> shot(const CloneSlot& c, std::uint32_t group, std::uint64_t now) {
        if (c.firedMs == std::exchange(shotMs_, c.firedMs) || now - c.firedMs >= 120) return {};
        const float luck = static_cast<float>(std::rand() % 2001) / 1000.0f - 1.0f;
        return fight.shot(kind(group), c.crouch.on, std::fabs(luck) < 0.25f ? (luck < 0 ? -0.25f : 0.25f) : luck);
    }
    static coop_feel::Gun kind(std::uint32_t group) {
        using coop_feel::Gun;
        static const std::uint32_t shotgun = joaat("GROUP_SHOTGUN"), sniper = joaat("GROUP_SNIPER"), pistol = joaat("GROUP_PISTOL"), smg = joaat("GROUP_SMG"), heavy = joaat("GROUP_MG"), big = joaat("GROUP_HEAVY");
        return group == shotgun ? Gun::Shotgun : group == sniper ? Gun::Sniper : group == pistol ? Gun::Pistol : group == smg ? Gun::Smg : group == heavy || group == big ? Gun::Heavy : Gun::Rifle;
    }

private:
    template <typename... V>
    static void say(const char* words, V... values) {
        char line[200];
        std::snprintf(line, sizeof(line), words, static_cast<double>(values)...);
        shvi::api()->log((std::string("story_probe: ") + line).c_str());
    }
    template <typename First>
    void struck(const Frame& f, const std::vector<CloneSlot>& clones, float part, const First& first) {
        hitMs_ = f.now;
        const Ref p2 = f.p2->actor;
        // Whoever fights him, the ones who shoot right now before the others, the closest of those.
        Vec3 source{NAN, NAN, NAN};
        float best = 1e9f;
        if (finite(f.at) && natives.combat)
            for (const Ref person : combat_candidates(f.player, clones, false)) {
                if (!valid(person) || same(person, p2) || same(person, f.player) || !A::DOES_ENTITY_EXIST(person) || (natives.dead && A::IS_ENTITY_DEAD(person))) continue;
                if (!A::IS_PED_IN_COMBAT(person, p2)) continue;
                const Vec3 there = A::GET_ENTITY_COORDS(person, true);
                if (!finite(there)) continue;
                const float away = std::sqrt(dist_sq(there, f.at)), rank = away + (natives.shooting && A::IS_PED_SHOOTING(person) ? 0.0f : 60.0f);
                if (away < 120.0f && rank < best) best = rank, source = there;
            }
        coop_feel::From from;
        if (finite(source)) {
            const float dx = source.x - f.at.x, dy = source.y - f.at.y, away = std::max(std::hypot(dx, dy), 0.05f);
            from = {(dx * f.rx + dy * f.ry) / away, (dx * f.fx + dy * f.fy) / away, true};
        }
        fight.hit(part, from);
        // His body takes it too, but not so often that he cannot shoot back.
        bool body = false;
        if (natives.flinch && !f.riding && f.now - flinchMs_ > 650 && !f.p2->cover.active && !f.p2->magazine.reloading() && first("p2_flinch")) {
            flinchMs_ = f.now;
            const Vec3 at = finite(source) ? Vec3{source.x, source.y, source.z + 0.5f} : Vec3{f.at.x + f.fx * 2.0f, f.at.y + f.fy * 2.0f, f.at.z + 0.5f};
            A::_TOGGLE_PLAYER_PED_FLINCH(p2, at, std::clamp(0.5f + part * 3.0f, 0.5f, 1.0f));
            body = dispatched();
        }
        if (lines_++ < 30)
            say("P2 was hit for %.0f%% of his health, from %.1f right and %.1f ahead (known %.0f, flinched %.0f)", part * 100.0f, from.right, from.ahead, from.known ? 1.0f : 0.0f, body ? 1.0f : 0.0f);
    }

    bool on_ = false;
    Ref who_{};
    int health_ = -1, lines_ = 0, misses_ = 0;
    float fall_ = 0.0f;
    std::uint64_t shotMs_ = 0, hitMs_ = 0, flinchMs_ = 0, blastMs_ = 0, blastSeenMs_ = 0, missMs_ = 0;
};

// People who guard a place. To the game P2 is nobody in particular, so they let him stand in front of them with a gun
// in his hands. This makes them mind him: they look first, and go for him when he stays or points it at them.
class Guards {
public:
    struct Natives {
        bool groups = false, armed = false, relation = false, sight = false, forward = false, combat = false, dead = false, fight = false, turn = false, scenario = false, drawable = false, mission = false, human = false;
        bool ready() const { return groups && sight && forward && combat && fight; }
    } natives;
    FirstSteps steps;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"guards_mind_p2"}); }
    struct Frame {
        const CloneSlot* p2;
        Ref player;
        Vec3 at;
        float fx, fy;
        bool gun, pointing, riding, trialActive;
        std::uint64_t now;
    };
    // What P2 should be told, if anything.
    template <typename Begin>
    const char* update(bool on, const Frame& f, const std::vector<CloneSlot>& clones, const Begin& begin) {
        if (!on || !natives.ready() || !f.p2 || f.riding || !finite(f.at)) {
            all_.clear();
            return nullptr;
        }
        if (f.now - lastMs_ < 150) return nullptr;
        const float dt = lastMs_ ? std::min(static_cast<float>(f.now - lastMs_) / 1000.0f, 0.4f) : 0.0f;
        lastMs_ = f.now;
        const Ref p2 = f.p2->actor;
        const char* words = nullptr;
        for (auto& g : all_) g.here = false;
        std::vector<Ref> alarmed;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (!is_combat_candidate(p, p2, f.player, clones, false, natives.human) || !A::DOES_ENTITY_EXIST(p)) continue;
            const Vec3 there = A::GET_ENTITY_COORDS(p, true);
            const float dx = f.at.x - there.x, dy = f.at.y - there.y, away = std::hypot(dx, dy);
            if (!finite(there) || away > 26.0f || away < 0.2f || std::fabs(there.z - f.at.z) > 5.0f || (natives.dead && A::IS_ENTITY_DEAD(p))) continue;
            // Some things about a person can only be asked while he is loaded for drawing.
            if (natives.drawable && !A::DOES_ENTITY_HAVE_DRAWABLE(p)) continue;
            auto it = std::find_if(all_.begin(), all_.end(), [&](const Guard& g) { return same(g.who, p); });
            if (it == all_.end()) {
                if (all_.size() >= 48) continue;
                all_.push_back({p, is_guard(p, f.player), {}, there});
                it = all_.end() - 1;
            }
            it->here = true;
            it->at = there;
            if (!it->guards || it->fights) continue;
            if (A::IS_PED_IN_COMBAT(p, p2) || A::IS_PED_IN_COMBAT(p, f.player)) {
                it->fights = true;
                continue;
            }
            const Vec3 looks = A::GET_ENTITY_FORWARD_VECTOR(p);
            const bool facing = finite(looks) && (dx * looks.x + dy * looks.y) > 0.15f * away;
            const bool sees = facing && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true);
            const bool pointed = f.pointing && (-dx * f.fx - dy * f.fy) > away * std::cos(std::min(0.45f, 0.9f / away + 0.03f));
            const auto act = it->patience.update(away, sees, f.gun, pointed, f.p2->crouch.on, dt);
            if (act == coop_feel::Patience::Act::None || !steps.ready("guards_mind_p2", f.trialActive, begin)) continue;
            if (act == coop_feel::Patience::Act::Watch) {
                if (natives.turn && !(natives.scenario && A::IS_PED_USING_ANY_SCENARIO(p, false))) A::TASK_TURN_PED_TO_FACE_ENTITY(p, p2, 2500, 0.0f, 0.0f, 0.0f);
                if (f.now - toldMs_ > 9000) toldMs_ = f.now, words = "They are watching you";
                if (lines_++ < 30) note("watches", away, f, sees, pointed);
            } else {
                it->fights = true;
                A::TASK_COMBAT_PED(p, p2, 0, 0, 0, 0);
                alarmed.push_back(p);
                words = "They have had enough of you";
                if (lines_++ < 30) note("goes for P2", away, f, sees, pointed);
            }
        }
        // The ones beside him do not look on.
        for (const Ref who : alarmed) {
            const auto from = std::find_if(all_.begin(), all_.end(), [&](const Guard& g) { return same(g.who, who); });
            if (from == all_.end()) continue;
            const Vec3 middle = from->at;
            for (auto& g : all_) {
                if (!g.here || !g.guards || g.fights || dist_sq(g.at, middle) > 14.0f * 14.0f) continue;
                g.fights = true;
                A::TASK_COMBAT_PED(g.who, p2, 0, 0, 0, 0);
            }
        }
        all_.erase(std::remove_if(all_.begin(), all_.end(), [](const Guard& g) { return !g.here; }), all_.end());
        return words;
    }

private:
    struct Guard {
        Ref who;
        bool guards;
        coop_feel::Patience patience;
        Vec3 at;
        bool here = false, fights = false;
    };
    bool is_guard(Ref p, Ref player) const {
        const auto group = A::GET_PED_RELATIONSHIP_GROUP_HASH(p);
        const bool gang = Contracts::gang(group), armed = natives.armed && A::IS_PED_ARMED(p, 4);
        const int relation = natives.relation && valid(player) ? static_cast<int>(A::GET_RELATIONSHIP_BETWEEN_PEDS(p, player)) : 3;
        const bool script = natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(p), friends = relation >= 0 && relation <= 2;
        const bool guards = !Contracts::police(group) && !friends && (gang || (armed && (relation == 4 || relation == 5)));
        if ((gang || armed || script) && said_ < 40) {
            ++said_;
            char line[160];
            std::snprintf(line, sizeof(line), "story_probe: near P2: group %08X, gang %d, armed %d, by a script %d, relation to P1 %d: %s", static_cast<unsigned>(group), gang, armed, script, relation,
                          guards ? "a guard" : "left alone");
            shvi::api()->log(line);
        }
        return guards;
    }
    static void note(const char* what, float away, const Frame& f, bool sees, bool pointed) {
        char line[160];
        std::snprintf(line, sizeof(line), "story_probe: a guard %s, %.1f m away (sees him %d, gun %d, pointed at %d, crouched %d)", what, away, sees, f.gun, pointed, f.p2->crouch.on);
        shvi::api()->log(line);
    }

    std::vector<Guard> all_;
    std::uint64_t lastMs_ = 0, toldMs_ = 0;
    mutable int said_ = 0;
    int lines_ = 0;
};
