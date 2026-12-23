// The engine side of coop_crime.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_notice.inl.
class Crimes {
public:
    struct Natives {
        bool stars = false, level = false, flee = false, fleeing = false, combat = false, fight = false, sight = false, groups = false, drawable = false, dead = false, mission = false, armed = false, human = false,
             ignore = false, block = false, shooting = false;
        bool ready() const { return flee && fleeing && combat && groups && drawable && dead; }
    } natives;
    FirstSteps steps;
    struct Frame {
        CloneSlot* p2;
        Ref player;
        Vec3 at;
        bool on, moving, pointing, trialActive; // Moving: on a train or the like, where nobody can run anywhere.
        int wanted;
        std::uint64_t now;
    };
    std::string toast;
    bool toastBad = false;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"crime_flee", "crime_stars", "police_p2"}); }
    // The car P2 is about to take has somebody at the wheel.
    void taking(Ref car, Ref driver, std::uint64_t now) { car_ = car, driver_ = driver, takingMs_ = now; }
    void crime(coop_crime::Kind kind, std::uint64_t now) {
        reports_.crime(kind, now);
        if (!toldKinds_[static_cast<std::size_t>(kind)]++) shvi::api()->log((std::string("story_probe: P2 did something people mind: ") + coop_crime::names[static_cast<std::size_t>(kind)]).c_str());
    }
    bool is_caller(Ref who) const { return reports_.is(who.lo, who.hi); }
    Ref caller() const { return reports_.calling() ? Ref{reports_.lo(), reports_.hi()} : Ref{}; }

    template <typename Begin>
    void update(const Frame& f, const std::vector<CloneSlot>& clones, const Holdups& holdups, const Begin& begin) {
        if (!f.on || !natives.ready() || !f.p2 || !finite(f.at)) {
            if (ignored_ && natives.ignore && valid(f.player)) A::SET_POLICE_IGNORE_PLAYER(f.player, false);
            ignored_ = false;
            release();
            reports_ = {};
            f.p2 ? void(shotMs_ = f.p2->lastShotMs) : void();
            return;
        }
        const Ref p2 = f.p2->actor;
        if (const auto at = f.p2->lastShotMs; at != std::exchange(shotMs_, at) && at) crime(coop_crime::Kind::Shots, f.now);
        if (valid(car_) && f.now - takingMs_ > 9000) car_ = {};
        if (valid(car_) && A::DOES_ENTITY_EXIST(car_) && same(A::GET_PED_IN_VEHICLE_SEAT(car_, -1), p2)) {
            crime(coop_crime::Kind::Theft, f.now);
            if (loaded(driver_) && !A::IS_ENTITY_DEAD(driver_)) robbed_ = driver_, robbedMs_ = f.now + 1800; // First he gets up.
            car_ = {};
        }
        if (f.now < nextMs_) return;
        nextMs_ = f.now + 250;
        if (valid(robbed_) && f.now >= robbedMs_) {
            if (loaded(robbed_) && can_act(robbed_, p2, f.player, holdups) && !valid(A::GET_VEHICLE_PED_IS_USING(robbed_, false)) && steps.ready("crime_flee", f.trialActive, begin)) run(robbed_, p2, f);
            robbed_ = {};
        }
        if (f.pointing && valid(f.p2->lastAimLock)) reports_.keep(f.now); // As long as he stands there with it.
        if (reports_.fresh(f.now)) look(f, clones, holdups, begin);
        if (reports_.calling()) {
            const Ref who = caller();
            const bool there = loaded(who) && !A::IS_ENTITY_DEAD(who) && !holdups.holds(who);
            const Vec3 at = there ? A::GET_ENTITY_COORDS(who, true) : Vec3{NAN, NAN, NAN};
            // A gun in his face ends the call, too.
            const bool stopped = finite(at) && f.pointing && dist_sq(at, f.at) < 9.0f * 9.0f && same(f.p2->lastAimLock, who);
            const auto what = reports_.update(there && finite(at) && !stopped, f.now);
            if (what == coop_crime::Reports::Do::HungUp) toast = "Nobody called the police", toastBad = false, say("the call was stopped");
            if (what == coop_crime::Reports::Do::Told) report(f, begin);
        }
        if (askMs_ && f.now >= askMs_) {
            askMs_ = 0;
            char line[128];
            std::snprintf(line, sizeof(line), "stars three seconds after the call: %d, asked for %d", f.wanted, asked_);
            say(line);
            if (f.wanted < asked_ && f.wanted == 0) toast = "The police did not take it seriously", toastBad = false;
        }
        blame(f);
        if (f.wanted > 0 && reports_.known() && natives.fight && natives.sight) {
            if (f.now >= policeMs_) policeMs_ = f.now + 500, police(f, clones, begin);
        } else {
            release();
            if (f.wanted <= 0 && f.now - sinceMs_ > 8000) reports_.forget(); // Over and done with.
        }
    }

private:
    bool loaded(Ref e) const { return valid(e) && A::DOES_ENTITY_EXIST(e) && A::DOES_ENTITY_HAVE_DRAWABLE(e); }
    static bool officer(Ref p) {
        static const std::uint32_t cop = joaat("cop"), copToo = joaat("rel_player_cop");
        const auto group = A::GET_PED_RELATIONSHIP_GROUP_HASH(p);
        return group == cop || group == copToo;
    }
    bool can_act(Ref p, Ref p2, Ref player, const Holdups& holdups) const {
        return !A::IS_ENTITY_DEAD(p) && !holdups.holds(p) && !A::IS_PED_FLEEING(p) && !A::IS_PED_IN_COMBAT(p, p2) && !A::IS_PED_IN_COMBAT(p, player);
    }
    void run(Ref p, Ref p2, const Frame& f) {
        A::TASK_FLEE_PED(p, p2, 0, 0);
        ran_.push_back({p, f.now});
        ++fled_;
    }
    template <typename Begin>
    void look(const Frame& f, const std::vector<CloneSlot>& clones, const Holdups& holdups, const Begin& begin) {
        const Ref p2 = f.p2->actor;
        const bool loud = reports_.last() == coop_crime::Kind::Shots || reports_.last() == coop_crime::Kind::Kill;
        const float reach = loud ? 38.0f : 20.0f;
        while (!ran_.empty() && f.now - ran_.front().ms > 15000) ran_.erase(ran_.begin());
        Ref best{};
        float bestAway = 1e9f;
        int moved = 0, asked = 0, seen = 0;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (!is_combat_candidate(p, p2, f.player, clones, false, natives.human)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            const float away = finite(at) ? std::sqrt(dist_sq(at, f.at)) : 1e9f;
            if (away > reach || !loaded(p) || A::IS_ENTITY_DEAD(p) || holdups.holds(p)) continue;
            if (natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(p)) continue;
            if (officer(p)) {
                if (reports_.open(f.now) && natives.sight && asked++ < 4 && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true)) report(f, begin);
                continue;
            }
            if ((natives.armed && A::IS_PED_ARMED(p, 4)) || Contracts::gang(A::GET_PED_RELATIONSHIP_GROUP_HASH(p))) continue; // Guards and gangs settle it by themselves.
            ++seen;
            // Quiet things have to be seen. Shots are heard by everybody.
            const bool knows = loud || !natives.sight || away < 6.0f || (asked++ < 6 && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true));
            if (!knows) continue;
            // Nobody phones with a gun in his face.
            if (!(f.pointing && away < 9.0f && same(f.p2->lastAimLock, p)) && away < bestAway) best = p, bestAway = away;
            const bool already = std::any_of(ran_.begin(), ran_.end(), [&](const Ran& r) { return same(r.who, p); });
            // A few at a time: a whole street that turns on its heels in one moment looks like clockwork.
            if (already || moved >= 2 || f.moving || !can_act(p, p2, f.player, holdups) || valid(A::GET_VEHICLE_PED_IS_USING(p, false))) continue;
            if (!loud && (p.lo >> 4) % 3 == 0) continue; // Some only stare.
            if (!steps.ready("crime_flee", f.trialActive, begin)) continue;
            run(p, p2, f);
            ++moved;
        }
        if (valid(best) && reports_.open(f.now) && f.wanted < reports_.stars()) {
            reports_.call(best.lo, best.hi, f.now);
            toast = "Somebody is calling the police", toastBad = true;
            char line[128];
            std::snprintf(line, sizeof(line), "somebody %.0f m away calls the police, %d around saw or heard it, %d ran so far", bestAway, seen, fled_);
            say(line);
        }
    }
    template <typename Begin>
    void report(const Frame& f, const Begin& begin) {
        const int want = reports_.stars();
        reports_.seen(f.now);
        reportedMs_ = f.now;
        toast = f.p2 && valid(A::GET_VEHICLE_PED_IS_USING(f.p2->actor, false)) ? "The police look for P2, in a car" : "The police look for P2, on foot", toastBad = true;
        if (f.wanted >= want) return;
        if (!natives.stars || !valid(f.player) || !steps.ready("crime_stars", f.trialActive, begin)) return;
        A::VI_RAISE_PLAYER_WANTED_LEVEL(f.player, want);
        asked_ = want, askMs_ = f.now + 3000;
        say("reported to the police");
    }
    // Whose stars they are. The game only knows P1's, and its police go for him whatever P2 did.
    void blame(const Frame& f) {
        const bool before = level_ > 0;
        if (f.wanted > 0 && !before) p1Did_ = !(reportedMs_ && f.now - reportedMs_ < 6000), sinceMs_ = f.now;
        level_ = f.wanted;
        if (f.wanted > 0 && !p1Did_ && natives.shooting && A::IS_PED_SHOOTING(f.player)) {
            p1Did_ = true;
            say("P1 shoots, too: now they want both");
        }
        const bool leave = f.wanted > 0 && !p1Did_ && reports_.known();
        if (leave != ignored_ && natives.ignore && valid(f.player)) {
            ignored_ = leave;
            A::SET_POLICE_IGNORE_PLAYER(f.player, leave);
            say(leave ? "only P2 did it: the police leave P1 alone" : "the police mind P1 again");
        }
    }
    void release() {
        for (const auto& o : sent_)
            if (valid(o.who) && A::DOES_ENTITY_EXIST(o.who) && natives.block) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(o.who, false);
        if (!sent_.empty()) say("the police are done with P2");
        sent_.clear();
    }
    // Officers near P2 go for him, and stay with it: left to themselves they turn to P1 again after a moment.
    template <typename Begin>
    void police(const Frame& f, const std::vector<CloneSlot>& clones, const Begin& begin) {
        const Ref p2 = f.p2->actor;
        const Vec3 other = A::GET_ENTITY_COORDS(f.player, true);
        for (auto it = sent_.begin(); it != sent_.end();) {
            const bool there = loaded(it->who) && !A::IS_ENTITY_DEAD(it->who);
            const Vec3 at = there ? A::GET_ENTITY_COORDS(it->who, true) : Vec3{NAN, NAN, NAN};
            if (!there || !finite(at) || dist_sq(at, f.at) > 130.0f * 130.0f) {
                if (there && natives.block) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(it->who, false);
                it = sent_.erase(it);
                continue;
            }
            if (f.now - it->ms > 2500 && !A::IS_PED_IN_COMBAT(it->who, p2)) {
                A::TASK_COMBAT_PED(it->who, p2, 0, 0, 0, 0);
                it->ms = f.now;
            }
            ++it;
        }
        const bool told = reportedMs_ && f.now - reportedMs_ < 40000;
        int asked = 0, now = 0;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (now >= 2 || sent_.size() >= 10) return;
            if (!is_combat_candidate(p, p2, f.player, clones, false, natives.human) || !loaded(p) || A::IS_ENTITY_DEAD(p) || !officer(p)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            const float away = finite(at) ? dist_sq(at, f.at) : 1e9f;
            if (away > 70.0f * 70.0f || std::any_of(sent_.begin(), sent_.end(), [&](const Ran& r) { return same(r.who, p); })) continue;
            // When they want both, everybody takes the one who is closer.
            if (p1Did_ && finite(other) && dist_sq(at, other) < away) continue;
            if (valid(A::GET_VEHICLE_PED_IS_USING(p, false)) && away > 30.0f * 30.0f) continue; // He is still on his way.
            if (away > 12.0f * 12.0f && !told && (asked++ >= 4 || !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true))) continue;
            if (!steps.ready("police_p2", f.trialActive, begin)) return;
            if (natives.block) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, true);
            A::TASK_COMBAT_PED(p, p2, 0, 0, 0, 0);
            sent_.push_back({p, f.now});
            ++now;
            if (sentTold_++ < 12) say("an officer near P2 goes after him");
        }
    }
    void say(const char* words) {
        if (lines_++ < 60) shvi::api()->log((std::string("story_probe: crime: ") + words).c_str());
    }

    struct Ran {
        Ref who;
        std::uint64_t ms;
    };
    coop_crime::Reports reports_;
    std::vector<Ran> ran_, sent_;
    Ref car_{}, driver_{}, robbed_{};
    std::uint64_t takingMs_ = 0, robbedMs_ = 0, shotMs_ = 0, nextMs_ = 0, askMs_ = 0, policeMs_ = 0, reportedMs_ = 0, sinceMs_ = 0;
    bool p1Did_ = false, ignored_ = false;
    int level_ = 0;
    int asked_ = 0, lines_ = 0, fled_ = 0, sentTold_ = 0;
    std::array<int, 4> toldKinds_{};
};
