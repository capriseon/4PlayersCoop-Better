// The engine side of coop_notice.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_house.inl.
// Class Presence is about P2's gun pointed at people. This is about everything else he does.

struct NoticeFrame {
    CloneSlot* p2 = nullptr;
    Ref player{};
    Vec3 at{NAN, NAN, NAN};
    bool on = false, riding = false, moving = false, pointing = false, trialActive = false; // Moving: he stands on a train or the like.
    int wanted = 0;
    std::uint64_t now = 0;
};

class Bystanders {
public:
    struct Natives {
        bool speed = false, forward = false, touching = false, mission = false, scenario = false, armed = false, fleeing = false, combat = false, sight = false, groups = false,
             source = false, ragdoll = false, knockOut = false, force = false, walkAway = false, turn = false, voice = false, seats = false, brake = false, fight = false, dead = false, drawable = false;
    } natives;
    FirstSteps steps;

    int sent = 0; // Officers sent after P2.
    bool killed = false, killedPolice = false; // By P2, since the last look.
    void load(const std::filesystem::path& ini) { steps.load(ini, {"notice_bump", "notice_walk", "notice_turn", "notice_voice", "notice_brake", "notice_police"}); }

    template <typename Begin>
    void update(const NoticeFrame& f, const std::vector<CloneSlot>& clones, const Holdups& holdups, const coop_marks::Board& marks, const Begin& begin) {
        if (f.on && !std::exchange(on_, f.on) && started_) steps.forgive();
        on_ = f.on;
        started_ = true;
        listen(f.now);
        check(f);
        if (!f.on || !f.p2 || f.now < nextMs_ || !finite(f.at) || !loaded(f.p2->actor) || !natives.speed || !natives.forward) return;
        nextMs_ = f.now + 150;
        const auto first = [&](const char* name) { return steps.ready(name, f.trialActive, begin); };
        const Ref p2 = f.p2->actor;
        // In a car or on a train everybody around him is a passenger, and speeds mean nothing.
        if (f.riding || f.moving) return;
        const float speed = A::GET_ENTITY_SPEED(p2);
        const Vec3 way = A::GET_ENTITY_FORWARD_VECTOR(p2);
        if (!std::isfinite(speed) || !finite(way)) return;
        const bool gun = !f.p2->fists && is_firearm_weapon(f.p2->lastEquippedWeapon);
        people(f, clones, holdups, marks, speed, way, gun, first);
        if (f.now >= carsMs_) carsMs_ = f.now + 200, cars(f, clones, first);
        for (auto it = known_.begin(); it != known_.end();) it = f.now - it->lastMs > 20000 ? known_.erase(it) : it + 1;
        for (auto it = drivers_.begin(); it != drivers_.end();) it = f.now - it->lastMs > 12000 ? drivers_.erase(it) : it + 1;
    }

private:
    using Act = coop_notice::Act;

    // Somebody who is there but not loaded for drawing has parts missing that the game takes for granted. Asking it to do
    // something with him froze build 8. So he is left alone.
    bool loaded(Ref e) const { return valid(e) && A::DOES_ENTITY_EXIST(e) && natives.drawable && A::DOES_ENTITY_HAVE_DRAWABLE(e); }

    template <typename First>
    void people(const NoticeFrame& f, const std::vector<CloneSlot>& clones, const Holdups& holdups, const coop_marks::Board& marks, float speed, Vec3 way, bool gun, const First& first) {
        const Ref p2 = f.p2->actor;
        std::array<Ref, 384> peds{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size())), static_cast<int>(peds.size()));
        Count seen;
        for (int i = 0; i < n; ++i) {
            const Ref p = peds[static_cast<std::size_t>(i)];
            if (!is_combat_candidate(p, p2, f.player, clones, false, true)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            const float dx = at.x - f.at.x, dy = at.y - f.at.y, away = std::hypot(dx, dy);
            if (!finite(at) || away > 35.0f || std::fabs(at.z - f.at.z) > 3.0f || !loaded(p)) continue;
            if (natives.dead && A::IS_ENTITY_DEAD(p)) {
                body(p, at, p2, f);
                continue;
            }
            const auto group = natives.groups ? A::GET_PED_RELATIONSHIP_GROUP_HASH(p) : 0;
            static const std::uint32_t cop = joaat("cop"), copToo = joaat("rel_player_cop");
            if (group == cop || group == copToo) {
                ++seen.police;
                if (crime_.due(f.now)) police(p, f, first);
                continue;
            }
            if (away > 12.0f) continue;
            ++seen.people;
            // Whoever a script of the game's looks after behaves by that script, and guards are left to the game.
            const bool script = natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(p), armed = natives.armed && A::IS_PED_ARMED(p, 4);
            seen.scripts += script, seen.armed += armed && !script;
            if (script || armed || holdups.holds(p) || std::any_of(marks.marks().begin(), marks.marks().end(), [&](const auto& m) { return m.lo == p.lo && m.hi == p.hi; })) continue;
            if ((natives.fleeing && A::IS_PED_FLEEING(p)) || valid(A::GET_VEHICLE_PED_IS_USING(p, false)) || (natives.combat && (A::IS_PED_IN_COMBAT(p, p2) || A::IS_PED_IN_COMBAT(p, f.player)))) continue;
            const Vec3 looks = A::GET_ENTITY_FORWARD_VECTOR(p);
            if (!finite(looks) || away < 0.05f) continue;
            coop_notice::Around a;
            a.away = away;
            a.toward = (way.x * dx + way.y * dy) / away;
            a.speed = speed;
            a.own = A::GET_ENTITY_SPEED(p);
            a.facing = -(looks.x * dx + looks.y * dy) / away;
            a.touching = away < 1.4f && natives.touching && A::IS_ENTITY_TOUCHING_ENTITY(p, p2);
            a.gun = gun && !f.pointing; // Pointed at somebody it is Presence's business.
            a.body = !f.pointing && bodyMs_ && f.now - bodyMs_ < 15000 && dist_sq(at, bodyAt_) < 10.0f * 10.0f && (bodyAt_.x - at.x) * looks.x + (bodyAt_.y - at.y) * looks.y > 0.0f;
            a.busy = natives.scenario && A::IS_PED_USING_ANY_SCENARIO(p, false);
            seen.busy += a.busy;
            auto it = std::find_if(known_.begin(), known_.end(), [&](const auto& k) { return k.lo == p.lo && k.hi == p.hi; });
            if (it == known_.end()) {
                if (known_.size() >= 40) continue;
                known_.push_back({p.lo, p.hi});
                it = known_.end() - 1;
            }
            const auto act = it->next(a, f.now);
            if (act != Act::None) perform(p, act, a, way, f, first);
        }
        if (f.now >= countMs_ && seen.people && countLines_ < 12) {
            countMs_ = f.now + 45000;
            ++countLines_;
            char line[160];
            std::snprintf(line, sizeof(line), "story_probe: people within 12 m of P2: %d, looked after by a script %d, armed %d, sitting or busy %d, police further off %d", seen.people, seen.scripts,
                          seen.armed, seen.busy, seen.police);
            shvi::api()->log(line);
        }
    }

    template <typename First>
    void perform(Ref p, Act act, const coop_notice::Around& a, Vec3 way, const NoticeFrame& f, const First& first) {
        const Ref p2 = f.p2->actor;
        if (act == Act::Stumble && (!natives.knockOut || !first("notice_bump"))) act = Act::Complain;
        bool did = false;
        switch (act) {
            case Act::Stumble:
                if (natives.ragdoll) A::SET_PED_CAN_RAGDOLL(p, true);
                A::TASK_KNOCKED_OUT(p, 900, false);
                if (natives.force) A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(p, 1, Vec3{way.x * 2.5f, way.y * 2.5f, 0.2f}, false, false, true, false);
                did = true;
                break;
            case Act::WalkOff:
                if (natives.walkAway && first("notice_walk")) A::TASK_WALK_AWAY(p, p2), did = true;
                break;
            case Act::Complain:
            case Act::LookBack:
            case Act::Look:
                if (!a.busy && natives.turn && first("notice_turn")) A::TASK_TURN_PED_TO_FACE_ENTITY(p, p2, act == Act::Look ? 2500 : 1600, 0.0f, 0.0f, 0.0f), did = true;
                break;
            default: break;
        }
        if (act == Act::Stumble || act == Act::Complain) speak(p, 0, f.now, first);
        else if (act == Act::LookBack || act == Act::WalkOff) speak(p, 1, f.now, first);
        if (did && watched_.size() < 8 && lines_[static_cast<std::size_t>(act)] < 5) watched_.push_back({p, act, a, f.now + 1800});
    }

    void body(Ref p, Vec3 at, Ref p2, const NoticeFrame& f) {
        if (!natives.source || std::any_of(bodies_.begin(), bodies_.end(), [&](Ref b) { return same(b, p); })) return;
        if (bodies_.size() >= 60) bodies_.erase(bodies_.begin(), bodies_.begin() + 30);
        bodies_.push_back(p);
        if (!same(A::GET_PED_SOURCE_OF_DEATH(p), p2)) return;
        bodyAt_ = at;
        bodyMs_ = f.now;
        static const std::uint32_t cop = joaat("cop"), copToo = joaat("rel_player_cop");
        const auto group = natives.groups ? A::GET_PED_RELATIONSHIP_GROUP_HASH(p) : 0;
        (group == cop || group == copToo ? killedPolice : killed) = true;
        crime_.done(f.now);
        crimeWanted_ = f.wanted;
    }

    // P2 brought somebody down and an officer can see him: when nothing comes of it by itself, the officer goes after
    // him as he would after P1. Shots alone never count: how quiet a gun is and who hears it is up to the game.
    template <typename First>
    void police(Ref p, const NoticeFrame& f, const First& first) {
        const Ref p2 = f.p2->actor;
        if (!natives.fight || !natives.combat || !natives.sight || std::any_of(officers_.begin(), officers_.end(), [&](const Officer& o) { return same(o.who, p) && f.now - o.atMs < 30000; })) return;
        const bool already = A::IS_PED_IN_COMBAT(p, p2), withP1 = A::IS_PED_IN_COMBAT(p, f.player);
        if (!already && !withP1 && !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true)) return;
        if (!already && !withP1 && !first("notice_police")) return;
        if (officers_.size() >= 12) officers_.erase(officers_.begin());
        officers_.push_back({p, f.now});
        if (!already && !withP1) A::TASK_COMBAT_PED(p, p2, 0, 0, 0, 0), ++sent;
        if (policeLines_++ >= 12) return;
        char line[160];
        std::snprintf(line, sizeof(line), "story_probe: an officer near what P2 did: %s. Wanted level %d before, %d now", already ? "already after P2" : withP1 ? "already after P1" : "sent after P2",
                      crimeWanted_, f.wanted);
        shvi::api()->log(line);
    }

    template <typename First>
    void cars(const NoticeFrame& f, const std::vector<CloneSlot>& clones, const First& first) {
        if (!natives.seats || !natives.brake) return;
        std::array<Ref, 256> all{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_VEHICLE, all.data(), static_cast<int>(all.size())), static_cast<int>(all.size()));
        for (int i = 0; i < n; ++i) {
            const Ref car = all[static_cast<std::size_t>(i)];
            if (!valid(car) || !A::DOES_ENTITY_EXIST(car)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(car, true);
            const float dx = f.at.x - at.x, dy = f.at.y - at.y;
            if (!finite(at) || std::hypot(dx, dy) > 28.0f || std::fabs(at.z - f.at.z) > 2.5f || !loaded(car)) continue;
            const Vec3 way = A::GET_ENTITY_FORWARD_VECTOR(car);
            const float ahead = dx * way.x + dy * way.y - 2.3f, side = dx * way.y - dy * way.x; // From the front bumper.
            if (!finite(way) || ahead < 0.0f || std::fabs(side) > 2.0f) continue;
            const Ref driver = A::GET_PED_IN_VEHICLE_SEAT(car, -1);
            if (!is_combat_candidate(driver, f.p2->actor, f.player, clones, false, true) || !loaded(driver) || (natives.dead && A::IS_ENTITY_DEAD(driver)) || (natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(driver)) ||
                (natives.fleeing && A::IS_PED_FLEEING(driver)) || (natives.combat && (A::IS_PED_IN_COMBAT(driver, f.p2->actor) || A::IS_PED_IN_COMBAT(driver, f.player)))) continue;
            auto it = std::find_if(drivers_.begin(), drivers_.end(), [&](const auto& d) { return d.lo == car.lo && d.hi == car.hi; });
            if (it == drivers_.end()) {
                if (drivers_.size() >= 16) continue;
                drivers_.push_back({car.lo, car.hi});
                it = drivers_.end() - 1;
            }
            const float speed = A::GET_ENTITY_SPEED(car);
            const auto act = it->next(ahead, side, speed, f.now);
            if (act == coop_notice::Driver::Act::Curse) speak(driver, 0, f.now, first);
            if (act != coop_notice::Driver::Act::Brake || !first("notice_brake")) continue;
            A::TASK_VEHICLE_TEMP_ACTION(driver, car, 24, 1300); // The foot brake, as P2's own driving uses it.
            if (!braked_.checkMs && brakeLines_ < 10) braked_ = {car, speed, ahead, f.now + 900};
        }
    }

    // --- Words ----------------------------------------------------------------------------------------------------
    template <typename First>
    void speak(Ref p, int mood, std::uint64_t now, const First& first) {
        static constexpr std::array<std::array<const char*, 5>, 2> kLines{{{"BUMP", "GENERIC_INSULT_MED", "GENERIC_CURSE_MED", "GENERIC_FUCK_OFF", "PROVOKE_GENERIC"},
                                                                           {"GENERIC_WHATEVER", "GENERIC_SHOCKED_MED", "GENERIC_FRIGHTENED_MED", "GENERIC_CURSE_MED", "GENERIC_NO"}}};
        if (!natives.voice || form_ >= 3 || listenMs_ || (spokeMs_ && now - spokeMs_ < 1500) || !first("notice_voice")) return;
        said_ = nullptr;
        for (const char* line : kLines[static_cast<std::size_t>(mood)])
            if (A::DOES_CONTEXT_EXIST_FOR_THIS_PED(p, joaat(line), false) && dispatched()) {
                said_ = line;
                if (std::rand() % 2) break;
            }
        spokeMs_ = now;
        if (!said_) {
            if (voiceLines_++ < 6) shvi::api()->log("story_probe: somebody P2 bothers has none of the words");
            return;
        }
        // The same request as P2's own voice makes: line, voice, variation, manner, listener, three switches.
        alignas(16) static std::uint64_t request[32];
        std::fill(std::begin(request), std::end(request), 0);
        request[0] = reinterpret_cast<std::uintptr_t>(said_);
        if (form_ != 2) request[2] = 1;
        request[3] = form_ == 1 ? joaat("SPEECH_PARAMS_FORCE_SHOUTED") : joaat("SPEECH_PARAMS_FORCE");
        request[5] = request[6] = request[7] = 1;
        accepted_ = A::PLAY_PED_AMBIENT_SPEECH_NATIVE(p, shvi_p2u(&request)) && dispatched();
        speaker_ = p;
        listenMs_ = now + 500;
    }
    void listen(std::uint64_t now) {
        if (!listenMs_) return;
        const bool heard = A::DOES_ENTITY_EXIST(speaker_) && A::IS_ANY_SPEECH_PLAYING(speaker_) && dispatched();
        if (!heard && now < listenMs_) return;
        listenMs_ = 0;
        if (voiceLines_++ < 10) {
            char line[140];
            std::snprintf(line, sizeof(line), "story_probe: somebody P2 bothers says %s (form %d): %s, %s", said_, form_, accepted_ ? "accepted" : "turned down", heard ? "heard" : "silent");
            shvi::api()->log(line);
        }
        if (heard) heard_ = true;
        else if (!heard_) ++form_; // The next one gets it in another way. After three it is quiet for good.
    }

    // --- What came of it, for the log -----------------------------------------------------------------------------
    void check(const NoticeFrame& f) {
        char line[200];
        for (auto it = watched_.begin(); it != watched_.end();) {
            if (f.now < it->checkMs) {
                ++it;
                continue;
            }
            const Vec3 at = loaded(it->who) ? A::GET_ENTITY_COORDS(it->who, true) : Vec3{NAN, NAN, NAN};
            const Vec3 looks = finite(at) ? A::GET_ENTITY_FORWARD_VECTOR(it->who) : Vec3{NAN, NAN, NAN};
            if (finite(at) && finite(looks) && finite(f.at) && lines_[static_cast<std::size_t>(it->act)]++ < 5) {
                const float dx = f.at.x - at.x, dy = f.at.y - at.y, away = std::max(std::hypot(dx, dy), 0.01f);
                std::snprintf(line, sizeof(line), "story_probe: P2 is noticed, someone %s: %.1f -> %.1f m away, %.1f -> %.1f m/s, facing P2 %.1f -> %.1f, fleeing %d", coop_notice::act_names[static_cast<std::size_t>(it->act)],
                              it->was.away, away, it->was.own, A::GET_ENTITY_SPEED(it->who), it->was.facing, (looks.x * dx + looks.y * dy) / away, natives.fleeing ? A::IS_PED_FLEEING(it->who) : -1);
                shvi::api()->log(line);
            }
            it = watched_.erase(it);
        }
        if (braked_.checkMs && f.now >= braked_.checkMs) {
            if (A::DOES_ENTITY_EXIST(braked_.car)) {
                ++brakeLines_;
                std::snprintf(line, sizeof(line), "story_probe: a driver brakes for P2, %.0f m away: %.0f -> %.0f km/h", braked_.ahead, braked_.speed * 3.6f, A::GET_ENTITY_SPEED(braked_.car) * 3.6f);
                shvi::api()->log(line);
            }
            braked_ = {};
        }
    }

    struct Count {
        int people = 0, scripts = 0, armed = 0, busy = 0, police = 0;
    };
    struct Watched {
        Ref who{};
        Act act{};
        coop_notice::Around was{};
        std::uint64_t checkMs = 0;
    };
    struct Officer {
        Ref who{};
        std::uint64_t atMs = 0;
    };
    struct {
        Ref car{};
        float speed = 0.0f, ahead = 0.0f;
        std::uint64_t checkMs = 0;
    } braked_;
    std::vector<coop_notice::Person> known_;
    std::vector<coop_notice::Driver> drivers_;
    std::vector<Watched> watched_;
    std::vector<Officer> officers_;
    std::vector<Ref> bodies_;
    coop_notice::Crime crime_;
    Vec3 bodyAt_{};
    Ref speaker_{};
    const char* said_ = nullptr;
    bool on_ = false, started_ = false, accepted_ = false, heard_ = false;
    int form_ = 0, crimeWanted_ = 0, voiceLines_ = 0, policeLines_ = 0, brakeLines_ = 0, countLines_ = 0;
    std::array<int, 6> lines_{};
    std::uint64_t nextMs_ = 0, carsMs_ = 0, countMs_ = 0, bodyMs_ = 0, spokeMs_ = 0, listenMs_ = 0;
};
