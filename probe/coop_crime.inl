// The engine side of coop_crime.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_notice.inl.
class Crimes {
public:
    struct Natives {
        bool stars = false, level = false, flee = false, fleeing = false, combat = false, fight = false, sight = false, groups = false, drawable = false, dead = false, mission = false, armed = false, human = false,
             ignore = false, block = false, shooting = false, clear = false, go = false, turn = false, speed = false, hurtBy = false, aimWalk = false, bullet = false, everyone = false;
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
        bool down = false;     // P2 lies on the ground and waits for P1.
        bool silenced = false; // His gun is.
        std::size_t goods = 0; // In his bag.
    };
    std::string toast;
    bool toastBad = false;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"crime_flee", "crime_stars", "police_p2", "police_come", "crime_car", "crime_over"}); }
    // The car P2 is about to take has somebody at the wheel.
    void taking(Ref car, Ref driver, std::uint64_t now) { car_ = car, driver_ = driver, takingMs_ = now; }
    void crime(coop_crime::Kind kind, std::uint64_t now, bool loud = false) {
        if (kind == coop_crime::Kind::Officer) loud = true; // His colleagues miss him at once.
        reports_.crime(kind, loud, now);
        didMs_ = now;
        if (!toldKinds_[static_cast<std::size_t>(kind)]++) shvi::api()->log((std::string("story_probe: P2 did something people mind: ") + coop_crime::of(kind).happened).c_str());
    }
    bool is_caller(Ref who) const { return reports_.is(who.lo, who.hi); }
    Ref caller() const { return reports_.calling() ? Ref{reports_.lo(), reports_.hi()} : Ref{}; }

    // P2 is gone, or P1 is. Nothing of this may stay switched on.
    void alone(bool p2Died, std::uint64_t now) {
        if (!ignored_player() && sent_.empty() && !reports_.known() && !reports_.calling()) return;
        // Whoever they looked for is dead. P1 did nothing, so the stars that were asked for because of P2 go, too.
        if (p2Died && reports_.known() && !blame_.p1() && natives.clear && natives.level && valid(player_) && A::DOES_ENTITY_EXIST(player_) && A::GET_PLAYER_WANTED_LEVEL(player_) > 0 && steps.ready("crime_over", false, [](const char*) {})) {
            A::CLEAR_PLAYER_WANTED_LEVEL(player_);
            say("P2 is dead and P1 did nothing: that is the end of it");
        }
        stop();
        blame_ = {};
        (void)now;
    }

    template <typename Begin>
    void update(const Frame& f, const std::vector<CloneSlot>& clones, const Holdups& holdups, const Begin& begin) {
        if (valid(player_) && !same(player_, f.player)) leave_alone(false); // P1 is somebody else now.
        player_ = f.player;
        if (!f.on || !natives.ready() || !f.p2 || !finite(f.at)) {
            stop();
            if (f.p2) shotMs_ = f.p2->lastShotMs, struckMs_ = f.p2->struckMs;
            goods_ = f.goods;
            return;
        }
        const Ref p2 = f.p2->actor;
        using coop_crime::Kind;
        if (const auto at = f.p2->lastShotMs; at != std::exchange(shotMs_, at) && at) crime(Kind::Shots, f.now, !f.silenced);
        if (const auto at = f.p2->struckMs; at != std::exchange(struckMs_, at) && at) crime(Kind::Assault, f.now);
        if (f.goods > std::exchange(goods_, f.goods)) crime(Kind::Theft, f.now);
        if (valid(car_) && f.now - takingMs_ > 9000) car_ = {};
        if (valid(car_) && A::DOES_ENTITY_EXIST(car_) && same(A::GET_PED_IN_VEHICLE_SEAT(car_, -1), p2)) {
            crime(Kind::CarTheft, f.now);
            stolen_ = car_;
            if (loaded(driver_) && !A::IS_ENTITY_DEAD(driver_)) robbed_ = driver_, robbedMs_ = f.now + 1800; // First he gets up.
            car_ = {};
        }
        p1Shot_ = p1Shot_ || (natives.shooting && A::IS_PED_SHOOTING(f.player)); // For a frame or two, so in every one.
        if (f.wanted > 0) shoot_by_hand(f);
        if (f.now < nextMs_) return;
        nextMs_ = f.now + 250;
        run_over(f, clones, begin);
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
            if (what == coop_crime::Reports::Do::Told) report(f, reports_.caller(), "somebody told", begin);
        }
        if (askMs_ && f.now >= askMs_) {
            askMs_ = 0;
            char line[128];
            std::snprintf(line, sizeof(line), "stars three seconds after the call: %d, asked for %d", f.wanted, asked_);
            say(line);
            if (f.wanted < asked_ && f.wanted == 0) toast = "The police did not take it seriously", toastBad = false;
        }
        // The game gave P1 stars for what P2 did: then they know of P2, too.
        const bool before = level_ > 0;
        level_ = f.wanted;
        blame_.update(f.wanted, asked_, reportedMs_, std::exchange(p1Shot_, false), didMs_, f.now);
        if (f.wanted > 0 && !before && !blame_.p1() && !reports_.known()) report(f, reports_.since(f.now, coop_crime::Blame::kNearMs), "the game gave stars for it", begin);
        const bool active = reports_.known() && (f.wanted > 0 || f.now - seenMs_ < 10000 || f.now - reportedMs_ < 8000);
        if (!active && reports_.known()) {
            say("over: nobody looks for P2 any more");
            release();
            reports_.forget();
        }
        leave_alone(active && f.wanted > 0 && !blame_.p1());
        if (active && f.wanted > 0 && !blame_.p1() && f.now - std::max(seenMs_, reportedMs_) > 60000 && natives.clear && steps.ready("crime_over", f.trialActive, begin)) {
            // P1 is not looked for and P2 is gone, so there is nobody who could make the stars go away.
            A::CLEAR_PLAYER_WANTED_LEVEL(f.player);
            toast = "The police lost P2", toastBad = false;
            say("no officer saw P2 for a minute: the stars go");
            seenMs_ = reportedMs_ = 0;
        }
        if (!active || !natives.fight || !natives.sight || f.down) release(); // Nobody shoots at somebody who lies there.
        else if (f.now >= policeMs_) policeMs_ = f.now + 500, police(f, clones, begin);
    }

private:
    using Set = coop_crime::Set;
    bool loaded(Ref e) const { return valid(e) && A::DOES_ENTITY_EXIST(e) && A::DOES_ENTITY_HAVE_DRAWABLE(e); }
    static bool officer(Ref p) {
        static const std::uint32_t cop = joaat("cop"), copToo = joaat("rel_player_cop");
        const auto group = A::GET_PED_RELATIONSHIP_GROUP_HASH(p);
        return group == cop || group == copToo;
    }
    bool ignored_player() const { return valid(ignored_); }
    // The game may switch it off by itself, so it is said again now and then.
    void leave_alone(bool on) {
        if (!natives.ignore) return;
        if (on && (!ignored_player() || nextMs_ >= ignoreMs_)) {
            if (!ignored_player()) say("only P2 did it: the police leave P1 alone");
            ignored_ = player_, ignoreMs_ = nextMs_ + 2000;
            A::SET_POLICE_IGNORE_PLAYER(ignored_, true);
            // That alone did not keep them off him: three officers fought P1 for half a minute after it.
            if (natives.everyone) A::SET_EVERYONE_IGNORE_PLAYER(ignored_, true), everyone_ = true;
        } else if (!on && ignored_player()) {
            if (A::DOES_ENTITY_EXIST(ignored_)) {
                A::SET_POLICE_IGNORE_PLAYER(ignored_, false);
                if (everyone_) A::SET_EVERYONE_IGNORE_PLAYER(ignored_, false);
            }
            everyone_ = false;
            ignored_ = {};
            say("the police mind P1 again");
        }
    }
    void stop() {
        leave_alone(false);
        release();
        reports_ = {};
        near_.clear();
        car_ = robbed_ = {};
        askMs_ = reportedMs_ = seenMs_ = 0;
        level_ = 0;
    }
    bool can_act(Ref p, Ref p2, Ref player, const Holdups& holdups) const {
        return !A::IS_ENTITY_DEAD(p) && !holdups.holds(p) && !A::IS_PED_FLEEING(p) && !A::IS_PED_IN_COMBAT(p, p2) && !A::IS_PED_IN_COMBAT(p, player);
    }
    void run(Ref p, Ref p2, const Frame& f) {
        A::TASK_FLEE_PED(p, p2, 0, 0);
        ran_.push_back({p, f.now});
        ++fled_;
    }
    // People P2 drives into. Whoever the car hurt before counts only when it had not yet as it came near.
    template <typename Begin>
    void run_over(const Frame& f, const std::vector<CloneSlot>& clones, const Begin& begin) {
        const Ref p2 = f.p2->actor, car = A::GET_VEHICLE_PED_IS_USING(p2, false);
        if (!natives.hurtBy || !natives.speed || !valid(car) || !same(A::GET_PED_IN_VEHICLE_SEAT(car, -1), p2) || (near_.empty() && A::GET_ENTITY_SPEED(car) < 5.0f)) {
            near_.clear();
            return;
        }
        if (!steps.ready("crime_car", f.trialActive, begin)) return;
        for (auto it = near_.begin(); it != near_.end();) {
            const bool there = loaded(it->who);
            if (there && A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(it->who, car, true, true)) {
                const bool dead = A::IS_ENTITY_DEAD(it->who);
                crime(dead ? officer(it->who) ? coop_crime::Kind::Officer : coop_crime::Kind::Kill : coop_crime::Kind::RunOver, f.now);
                hitBefore_.push_back(it->who);
                if (hitBefore_.size() > 40) hitBefore_.erase(hitBefore_.begin());
                it = near_.erase(it);
            } else {
                it = !there || f.now - it->ms > 4000 ? near_.erase(it) : it + 1;
            }
        }
        if (A::GET_ENTITY_SPEED(car) < 5.0f) return;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (near_.size() >= 16) break;
            if (!is_combat_candidate(p, p2, f.player, clones, false, natives.human)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at) || dist_sq(at, f.at) > 14.0f * 14.0f || !loaded(p) || valid(A::GET_VEHICLE_PED_IS_USING(p, false))) continue;
            if (const auto known = std::find_if(near_.begin(), near_.end(), [&](const Ran& r) { return same(r.who, p); }); known != near_.end()) {
                known->ms = f.now;
                continue;
            }
            if (A::IS_ENTITY_DEAD(p) || std::any_of(hitBefore_.begin(), hitBefore_.end(), [&](Ref r) { return same(r, p); }) || A::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, car, true, true)) continue;
            near_.push_back({p, f.now});
        }
    }
    template <typename Begin>
    void look(const Frame& f, const std::vector<CloneSlot>& clones, const Holdups& holdups, const Begin& begin) {
        const Ref p2 = f.p2->actor;
        // Quiet things have to be seen. Shots are heard by everybody.
        const Set all = reports_.fresh(f.now), heard = reports_.fresh(f.now, true);
        const bool bad = all & ~coop_crime::bit(coop_crime::Kind::Threat);
        while (!ran_.empty() && f.now - ran_.front().ms > 15000) ran_.erase(ran_.begin());
        Ref best{};
        Set bestKnows = 0;
        float bestAway = 1e9f;
        int moved = 0, asked = 0, askedPolice = 0, seen = 0;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (!is_combat_candidate(p, p2, f.player, clones, false, natives.human)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            const float away = finite(at) ? std::sqrt(dist_sq(at, f.at)) : 1e9f;
            if (away > 45.0f || !loaded(p) || A::IS_ENTITY_DEAD(p) || holdups.holds(p)) continue;
            if (officer(p)) {
                Set knows = away < 45.0f ? heard : 0;
                if ((all & ~knows) && askedPolice++ < 4 && natives.sight && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true)) knows = all;
                if (reports_.open(knows, f.now)) reports_.hang_up(), report(f, knows, "an officer saw it", begin);
                continue;
            }
            if (away > 38.0f || (natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(p))) continue;
            if ((natives.armed && A::IS_PED_ARMED(p, 4)) || Contracts::gang(A::GET_PED_RELATIONSHIP_GROUP_HASH(p))) continue; // Guards and gangs settle it by themselves.
            ++seen;
            Set knows = heard;
            if ((all & ~heard) && (away < 6.0f || !natives.sight || (away < 25.0f && asked++ < 6 && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true)))) knows = all;
            if (!knows) continue;
            if (is_caller(p)) reports_.sees(knows);
            // Nobody phones with a gun in his face.
            if (!(f.pointing && away < 9.0f && same(f.p2->lastAimLock, p)) && away < bestAway) best = p, bestAway = away, bestKnows = knows;
            const bool already = std::any_of(ran_.begin(), ran_.end(), [&](const Ran& r) { return same(r.who, p); });
            // A few at a time: a whole street that turns on its heels in one moment looks like clockwork.
            if (already || moved >= 2 || f.moving || !can_act(p, p2, f.player, holdups) || valid(A::GET_VEHICLE_PED_IS_USING(p, false))) continue;
            if (!heard && !bad && (p.lo >> 4) % 3 == 0) continue; // Some only stare.
            if (!steps.ready("crime_flee", f.trialActive, begin)) continue;
            run(p, p2, f);
            ++moved;
        }
        if (valid(best) && reports_.open(bestKnows, f.now)) {
            reports_.call(best.lo, best.hi, bestKnows, f.now);
            toast = "Somebody is calling the police", toastBad = true;
            char line[240];
            std::snprintf(line, sizeof(line), "somebody %.0f m away calls the police about %s, %d around, %d ran so far", bestAway, coop_crime::words(bestKnows).c_str(), seen, fled_);
            say(line);
        }
    }
    // The one place where the police learn of something P2 did, once for each kind. A call of the game's own for it goes here.
    void reported(coop_crime::Kind kind, Vec3 where) {
        char line[160];
        std::snprintf(line, sizeof(line), "P2 is wanted for %s, at %.0f %.0f", coop_crime::of(kind).charge, where.x, where.y);
        say(line);
    }
    // "armed robbery, on foot"
    std::string description(const Frame& f, coop_crime::Kind kind) const {
        const Ref car = A::GET_VEHICLE_PED_IS_USING(f.p2->actor, false);
        const int times = reports_.count(kind);
        const bool more = times > 1 && (kind == coop_crime::Kind::Kill || kind == coop_crime::Kind::Officer);
        return std::string(coop_crime::of(kind).charge) + (more ? " (" + std::to_string(times) + ")" : "") + (!valid(car) ? ", on foot" : same(car, stolen_) ? ", in the stolen car" : ", in a car");
    }
    template <typename Begin>
    void report(const Frame& f, Set what, const char* how, const Begin& begin) {
        if (!what) return;
        const Set known = reports_.known(), news = reports_.seen(what, f.now);
        const int want = reports_.stars();
        for (std::size_t i = 0; i < coop_crime::kKinds; ++i)
            if (news & (1u << i)) reported(static_cast<coop_crime::Kind>(i), f.at);
        // Told again only when there is something worse to say.
        if (news && (!known || coop_crime::worst(news) > coop_crime::worst(known))) toast = "P2 wanted: " + description(f, coop_crime::worst(what)), toastBad = true;
        say((std::string(how) + ". The police know of: " + coop_crime::words(reports_.known())).c_str());
        reportedMs_ = seenMs_ = f.now;
        asked_ = std::max(want, f.wanted);
        if (f.wanted >= want || !natives.stars || !valid(f.player) || !steps.ready("crime_stars", f.trialActive, begin)) return;
        A::VI_RAISE_PLAYER_WANTED_LEVEL(f.player, want);
        askMs_ = f.now + 3000;
    }
    struct Ran {
        Ref who;
        std::uint64_t ms;
    };
    struct Sent {
        Ref who;
        std::uint64_t toldMs = 0, closeMs = 0; // When he got his order, and since when he is close.
        std::optional<coop_crime::Order> order;
        std::uint64_t fightMs = 0, aimMs = 0, fireMs = 0; // When he was told to shoot, and what is done by hand since.
        bool byHand = false;
    };
    // While P1 is wanted as well, the game turns every officer back to him, whatever he is told: on 23 December fifty stood
    // two to five metres from P2 for minutes and never touched him. Aiming and shooting at a place is no fight to the game,
    // and nobody takes that away from them.
    void shoot_by_hand(const Frame& f) {
        if (!natives.aimWalk || !natives.bullet || f.down) return;
        const Ref p2 = f.p2->actor;
        const Vec3 body = A::GET_ENTITY_COORDS(p2, true);
        if (!finite(body)) return;
        int busy = 0;
        for (auto& s : sent_) {
            if (s.order != coop_crime::Order::Shoot || !s.fightMs || !loaded(s.who) || A::IS_ENTITY_DEAD(s.who) || valid(A::GET_VEHICLE_PED_IS_USING(s.who, false))) continue;
            if (!s.byHand) {
                if (A::IS_PED_IN_COMBAT(s.who, p2)) { s.fightMs = f.now; continue; }
                if (f.now - s.fightMs < 1400) continue;
                s.byHand = true;
                if (handLines_++ < 8) say("the game keeps an officer on P1, so he is aimed at P2 by hand");
            }
            if (++busy > 6) break;
            const Vec3 at = A::GET_ENTITY_COORDS(s.who, true);
            if (!finite(at)) continue;
            const float away = std::sqrt(dist_sq(at, body));
            const Vec3 chest{body.x, body.y, body.z + 0.25f};
            const bool sees = away < 60.0f && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(s.who, p2, true, true);
            if (f.now - s.aimMs > 900) {
                s.aimMs = f.now;
                const bool closer = away > 16.0f || !sees;
                A::TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(s.who, closer ? body : at, chest, closer ? 2.0f : 0.0f, 0.5f, 0, 0, 0, Ref{});
                if (!s.fireMs) s.fireMs = f.now + 900; // The gun has to come up first.
            }
            if (!sees || !s.fireMs || f.now < s.fireMs) continue;
            s.fireMs = f.now + coop_crime::next_shot(std::rand());
            const auto held = real_weapon(s.who, true);
            const float wide = coop_crime::spread(away);
            const auto off = [&] { return wide * (static_cast<float>(std::rand() % 2001) / 1000.0f - 1.0f); };
            const float len = std::max(away, 0.6f), start = std::min(0.7f, len * 0.3f);
            const Vec3 from{at.x + (body.x - at.x) / len * start, at.y + (body.y - at.y) / len * start, at.z + 0.45f};
            const Vec3 to{chest.x + (body.x - at.x) / len + off(), chest.y + (body.y - at.y) / len + off(), chest.z + off() * 0.7f};
            A::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, coop_crime::kShotHurts, true, is_firearm_weapon(held) ? held : joaat("WEAPON_PISTOL"), s.who, false, 250.0f, false);
        }
    }
    void let_go(const Sent& s) const {
        if (natives.block && valid(s.who) && A::DOES_ENTITY_EXIST(s.who)) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(s.who, false);
    }
    void release() {
        if (sent_.empty()) return;
        for (const auto& s : sent_) let_go(s);
        say("the police are done with P2");
        sent_.clear();
    }
    // Officers near P2 go for him, and stay with it: left to themselves they turn to P1 again after a moment.
    template <typename Begin>
    void police(const Frame& f, const std::vector<CloneSlot>& clones, const Begin& begin) {
        using coop_crime::Order;
        const Ref p2 = f.p2->actor, car = A::GET_VEHICLE_PED_IS_USING(p2, false);
        const bool bad = coop_crime::of(coop_crime::worst(reports_.known())).shoot, armed = !f.p2->fists && is_firearm_weapon(f.p2->lastEquippedWeapon);
        const bool threatens = f.pointing || (f.p2->lastShotMs && f.now - f.p2->lastShotMs < 5000);
        const bool runs = natives.speed && A::GET_ENTITY_SPEED(valid(car) ? car : p2) > (valid(car) ? 6.0f : 4.5f);
        for (auto it = sent_.begin(); it != sent_.end();) {
            const bool there = loaded(it->who) && !A::IS_ENTITY_DEAD(it->who);
            const Vec3 at = there ? A::GET_ENTITY_COORDS(it->who, true) : Vec3{NAN, NAN, NAN};
            const float away = finite(at) ? std::sqrt(dist_sq(at, f.at)) : 1e9f;
            if (away > 130.0f) {
                if (there) let_go(*it);
                it = sent_.erase(it);
                continue;
            }
            const bool fights = A::IS_PED_IN_COMBAT(it->who, p2);
            if (away < 80.0f && (fights || away < 6.0f || A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(it->who, p2, true, true))) seenMs_ = f.now;
            if (away <= coop_crime::kHoldFrom) it->closeMs = it->closeMs ? it->closeMs : f.now;
            else if (away > coop_crime::kHoldFrom + 4.0f) it->closeMs = 0;
            // Who has started to shoot does not go back to talking.
            const Order now = it->order == Order::Shoot || !natives.go || !natives.turn ? Order::Shoot : coop_crime::order(bad, threatens, runs, armed, away, it->closeMs ? f.now - it->closeMs : 0);
            const bool again = f.now - it->toldMs > (now == Order::Come ? 5000u : now == Order::Hold ? 3500u : 2500u) && !(now == Order::Shoot && fights);
            if (it->order != now || again) tell(*it, now, p2, f, begin);
            ++it;
        }
        const bool told = f.now - reportedMs_ < 40000;
        const Vec3 other = A::GET_ENTITY_COORDS(f.player, true);
        int asked = 0, fresh = 0;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (fresh >= 2 || sent_.size() >= 10) return;
            if (!is_combat_candidate(p, p2, f.player, clones, false, natives.human) || !loaded(p) || A::IS_ENTITY_DEAD(p) || !officer(p)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            const float away = finite(at) ? std::sqrt(dist_sq(at, f.at)) : 1e9f;
            if (away > 70.0f || std::any_of(sent_.begin(), sent_.end(), [&](const Sent& s) { return same(s.who, p); })) continue;
            // When they want both, everybody takes the one who is closer.
            // P2 gets some of them in any case.
            if (blame_.p1() && finite(other) && sent_.size() >= 4 && dist_sq(at, other) < away * away) continue;
            if (valid(A::GET_VEHICLE_PED_IS_USING(p, false)) && (away > 30.0f || (!bad && !threatens && !runs))) continue; // He is still on his way.
            if (away > 12.0f && !told && (asked++ >= 4 || !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, p2, true, true))) continue;
            sent_.push_back({p});
            ++fresh;
        }
    }
    template <typename Begin>
    void tell(Sent& s, coop_crime::Order order, Ref p2, const Frame& f, const Begin& begin) {
        using coop_crime::Order;
        if (!steps.ready(order == Order::Shoot ? "police_p2" : "police_come", f.trialActive, begin)) return;
        if (!s.order && natives.block) A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(s.who, true);
        if (s.order != order && sentTold_++ < 24) say(order == Order::Shoot ? "an officer near P2 goes after him" : order == Order::Come ? "an officer comes to look for P2" : "an officer keeps P2 there");
        s.order = order, s.toldMs = f.now;
        if (order != Order::Shoot) s.fightMs = 0, s.byHand = false;
        else if (!s.fightMs) s.fightMs = f.now;
        if (s.byHand) return;
        if (order == Order::Shoot) A::TASK_COMBAT_PED(s.who, p2, 0, 0, 0, 0);
        else if (order == Order::Come) A::TASK_GO_TO_ENTITY(s.who, p2, -1, 2.0f, 8.0f);
        else A::TASK_TURN_PED_TO_FACE_ENTITY(s.who, p2, 4000, 0.0f, 0.0f, 0.0f);
    }
    void say(const char* words) {
        if (lines_++ < 80) shvi::api()->log((std::string("story_probe: crime: ") + words).c_str());
    }

    coop_crime::Reports reports_;
    coop_crime::Blame blame_;
    std::vector<Ran> ran_, near_;
    std::vector<Sent> sent_;
    std::vector<Ref> hitBefore_;
    Ref car_{}, driver_{}, robbed_{}, stolen_{}, player_{}, ignored_{};
    bool everyone_ = false;
    std::uint64_t takingMs_ = 0, robbedMs_ = 0, shotMs_ = 0, struckMs_ = 0, nextMs_ = 0, askMs_ = 0, policeMs_ = 0, reportedMs_ = 0, seenMs_ = 0, didMs_ = 0, ignoreMs_ = 0;
    std::size_t goods_ = 0;
    bool p1Shot_ = false;
    int asked_ = 0, level_ = 0, lines_ = 0, fled_ = 0, sentTold_ = 0, handLines_ = 0;
    std::array<int, coop_crime::kKinds> toldKinds_{};
};
