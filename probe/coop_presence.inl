// P2 is a character like any other to the game, so people do not mind his gun the way they mind P1's.
// This gives them the reaction: whoever has nothing to fight with puts his hands up and runs once P2 looks away,
// whoever is armed defends himself. Only people who can notice it, and only while he really points a gun at them.
class Presence {
public:
    static constexpr float kReach = 28.0f;
    static constexpr std::uint64_t kStareMs = 300, kLateMs = 650, kLetGoMs = 900, kForgetMs = 20000;
    struct Natives {
        bool handsUp = false, flee = false, fight = false, fleeing = false, combat = false, sight = false, forward = false, human = false, mission = false, scenario = false, clear = false, leave = false, seat = false;
        bool any() const { return handsUp || flee || fight; }
    } natives;
    FirstSteps steps;
    void load(const std::filesystem::path& ini) { steps.load(ini, {"aim_driver"}); }

    // P2 points at `at` from `from`. `aimed` is who is right under the crosshair, if anybody.
    template <typename Begin>
    void aim(bool pointing, Ref p2, Vec3 from, float fx, float fy, Ref aimed, Ref player, const std::vector<CloneSlot>& clones,
             const Holdups& holdups, bool hasIsDead, bool riding, std::uint64_t now, const Begin& begin) {
        riding_ = riding;
        if (now < nextMs_ || !natives.any() || !finite(from)) return;
        nextMs_ = now + 150;
        for (auto& p : people_) p.seen = false;
        if (pointing) {
            for (const Ref person : combat_candidates(player, clones, false)) {
                if (!is_combat_candidate(person, p2, player, clones, false, natives.human) || !A::DOES_ENTITY_EXIST(person)) continue;
                const Vec3 at = A::GET_ENTITY_COORDS(person, true);
                const float dx = at.x - from.x, dy = at.y - from.y, away = std::hypot(dx, dy);
                if (!finite(at) || away > kReach || away < 0.3f || std::fabs(at.z - from.z) > 4.0f) continue;
                // Right at him, or a narrow beam around the line of fire.
                if (!same(person, aimed) && (dx * fx + dy * fy) < away * std::cos(std::min(0.45f, 0.9f / away + 0.03f))) continue;
                // Shopkeepers, friends and everybody else a script of the game's looks after react by that script.
                if (natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(person)) {
                    if (same(person, aimed) && scriptLines_++ < 6) shvi::api()->log("story_probe: P2 aims at someone a script of the game looks after, so he is left to it");
                    continue;
                }
                note(person, from, at, same(person, aimed) && !faces(person, from, at), now);
            }
        }
        for (auto& p : people_) {
            if (p.done == Done::Nothing && p.seen && now >= p.sinceMs + kStareMs) react(p, p2, from, player, holdups, hasIsDead, now, begin);
            else if (p.outMs && now >= p.outMs) run(p, p2, holdups, now);
            else if (p.done == Done::HandsUp && !p.seen && now - p.lastMs >= kLetGoMs) run(p, p2, holdups, now);
        }
        people_.erase(std::remove_if(people_.begin(), people_.end(), [&](const Person& p) {
            return now - p.lastMs > (p.done == Done::Nothing ? kLetGoMs : kForgetMs) || !A::DOES_ENTITY_EXIST(p.who);
        }), people_.end());
        check(p2, now);
    }

    // How the people around take his shots, for the log.
    void shot(Ref p2, Vec3 from, Ref player, const std::vector<CloneSlot>& clones, std::uint64_t now) {
        if (shotLines_ >= 6 || heardMs_ || !natives.fleeing) return;
        witnesses_.clear();
        for (const Ref person : combat_candidates(player, clones, false)) {
            if (witnesses_.size() >= 24) break;
            if (!is_combat_candidate(person, p2, player, clones, false, natives.human) || A::IS_PED_FLEEING(person)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(person, true);
            if (finite(at) && dist_sq(at, from) < 30.0f * 30.0f) witnesses_.push_back(person);
        }
        if (!witnesses_.empty()) heardMs_ = now + 2000;
    }

    bool threatened = false; // Since the last look: somebody had P2's gun in his face.

private:
    enum class Done { Nothing, HandsUp, Runs, Fights };
    struct Person {
        Ref who{};
        std::uint64_t sinceMs = 0, lastMs = 0;
        bool seen = false;
        Done done = Done::Nothing;
        std::uint64_t checkMs = 0, outMs = 0;
    };

    void note(Ref who, Vec3 from, Vec3 at, bool aimed, std::uint64_t now) {
        for (auto& p : people_)
            if (same(p.who, who)) {
                p.seen = true, p.lastMs = now;
                return;
            }
        if (people_.size() >= 8) return;
        // Somebody further off with his back to P2 has not noticed. Whoever P2 follows with it up feels it after a while:
        // two people walked ahead of his gun for twelve seconds on 23 December and never minded.
        if (aimed) {
            people_.push_back({who, now + kLateMs, now, true});
            return;
        }
        const float away = std::sqrt(dist_sq(from, at));
        if (away > 3.5f && !faces(who, from, at)) return;
        people_.push_back({who, now, now, true});
    }
    template <typename Begin>
    void react(Person& p, Ref p2, Vec3 from, Ref player, const Holdups& holdups, bool hasIsDead, std::uint64_t now, const Begin& begin) {
        if (const Ref car = A::GET_VEHICLE_PED_IS_USING(p.who, false); valid(car) && !(hasIsDead && A::IS_ENTITY_DEAD(p.who))) {
            in_car(p, car, p2, from, holdups, player, now, begin);
            return;
        }
        if (holdups.holds(p.who) || (hasIsDead && A::IS_ENTITY_DEAD(p.who)) ||
            (natives.fleeing && A::IS_PED_FLEEING(p.who) && A::GET_ENTITY_SPEED(p.who) > 2.6f) || (natives.combat && (A::IS_PED_IN_COMBAT(p.who, p2) || A::IS_PED_IN_COMBAT(p.who, player)))) {
            p.done = Done::Runs; // Busy with something of his own.
            if (busyLines_++ < 10) {
                char line[160];
                std::snprintf(line, sizeof(line), "story_probe: P2 aims at someone who has something else to do: held up %d, dead %d, runs already %d", holdups.holds(p.who), hasIsDead && A::IS_ENTITY_DEAD(p.who),
                              natives.fleeing ? A::IS_PED_FLEEING(p.who) : -1);
                shvi::api()->log(line);
            }
            return;
        }
        if (natives.sight && !riding_ && !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p.who, p2, true, true)) {
            p.sinceMs = now;
            return;
        }
        threatened = true;
        begin();
        if (!holdups.scared(p.who, p2, player)) {
            p.done = Done::Fights;
            if (natives.fight) A::TASK_COMBAT_PED(p.who, p2, 0, 0, 0, 0);
        } else if (natives.handsUp && std::rand() % 5) {
            p.done = Done::HandsUp;
            // Sitting people stay where they are: pulling a whole train car out of the seats went wrong in the game.
            if (!natives.scenario || !A::IS_PED_USING_ANY_SCENARIO(p.who, false)) A::TASK_HANDS_UP(p.who, 12000, p2, -1, 0);
        } else {
            run(p, p2, holdups, now);
        }
        p.checkMs = now + 1200;
    }
    // Whoever sits at the wheel drives off, or jumps out when the car stands and P2 is close. The others in it hold still.
    template <typename Begin>
    void in_car(Person& p, Ref car, Ref p2, Vec3 from, const Holdups& holdups, Ref player, std::uint64_t now, const Begin& begin) {
        p.done = Done::Runs;
        if (riding_ || same(car, A::GET_VEHICLE_PED_IS_USING(p2, false)) || same(car, A::GET_VEHICLE_PED_IS_USING(player, false))) return; // The same train, or his own car.
        threatened = true;
        if (!natives.seat || !same(A::GET_PED_IN_VEHICLE_SEAT(car, -1), p.who) || !natives.flee || !holdups.scared(p.who, p2, player) || !steps.ready("aim_driver", false, [&](const char*) { begin(); })) return;
        const Vec3 at = A::GET_ENTITY_COORDS(car, true);
        const bool out = natives.leave && finite(at) && dist_sq(at, from) < 8.0f * 8.0f && A::GET_ENTITY_SPEED(car) < 1.5f && std::rand() % 2;
        if (out) {
            A::TASK_LEAVE_VEHICLE(p.who, car, 256, Ref{}, 0, 0); // The door stays open.
            p.outMs = now + 2200;                                // Once he is out, he runs.
        } else {
            A::TASK_FLEE_PED(p.who, p2, 0, 0);
        }
        p.lastMs = now, p.checkMs = now + 1200;
        if (carLines_++ < 8) shvi::api()->log(out ? "story_probe: P2 aimed at a driver: he gets out" : "story_probe: P2 aimed at a driver: he drives off");
    }
    void run(Person& p, Ref p2, const Holdups& holdups, std::uint64_t now) {
        p.done = Done::Runs, p.outMs = 0;
        if (holdups.holds(p.who)) return; // V came in between: he belongs to the hold-up now.
        if (natives.flee) A::TASK_FLEE_PED(p.who, p2, 0, 0);
        else if (natives.clear) A::CLEAR_PED_TASKS(p.who, false, false);
        p.lastMs = now;
        p.checkMs = now + 1200;
    }
    void check(Ref p2, std::uint64_t now) {
        char line[160];
        for (auto& p : people_) {
            if (!p.checkMs || now < p.checkMs) continue;
            p.checkMs = 0;
            if (lines_++ >= 24 || !A::DOES_ENTITY_EXIST(p.who)) continue;
            std::snprintf(line, sizeof(line), "story_probe: P2 aimed at someone: %s, now fleeing %d, fighting P2 %d",
                          p.done == Done::HandsUp ? "hands up" : p.done == Done::Fights ? "fights back" : "runs",
                          natives.fleeing ? A::IS_PED_FLEEING(p.who) : -1, natives.combat ? A::IS_PED_IN_COMBAT(p.who, p2) : -1);
            shvi::api()->log(line);
        }
        if (heardMs_ && now >= heardMs_) {
            int flee = 0, fight = 0, there = 0;
            for (const Ref w : witnesses_) {
                if (!A::DOES_ENTITY_EXIST(w)) continue;
                ++there;
                flee += A::IS_PED_FLEEING(w);
                fight += natives.combat && A::IS_PED_IN_COMBAT(w, p2);
            }
            heardMs_ = 0;
            ++shotLines_;
            std::snprintf(line, sizeof(line), "story_probe: two seconds after P2 fired: of %d people nearby %d flee and %d fight him", there, flee, fight);
            shvi::api()->log(line);
        }
    }

    // Whether P2 is not behind his back.
    bool faces(Ref who, Vec3 from, Vec3 at) const {
        if (!natives.forward) return true;
        const Vec3 looks = A::GET_ENTITY_FORWARD_VECTOR(who);
        return !finite(looks) || (from.x - at.x) * looks.x + (from.y - at.y) * looks.y >= -0.2f * std::sqrt(dist_sq(from, at));
    }

    std::vector<Person> people_;
    std::vector<Ref> witnesses_;
    std::uint64_t nextMs_ = 0, heardMs_ = 0;
    int lines_ = 0, shotLines_ = 0, busyLines_ = 0, scriptLines_ = 0, carLines_ = 0;
    bool riding_ = false; // His own car stands between the two.
};
