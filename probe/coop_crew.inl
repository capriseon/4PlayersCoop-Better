// The engine side of coop_crew.h. Included by story_probe.cpp, inside its unnamed namespace.

struct CrewNatives {
    bool attach = false, bodies = false, velocity = false, visible = false, carriable = false, looting = false, interaction = false, item = false,
         mission = false, ground = false, isObject = false, cuff = false, cower = false, stand = false, timeScale = false, limp = false, gravity = false,
         panic = false, storm = false, force = false, rate = false, stealth = false, takedown = false, head = false, source = false, most = false;
};

struct CrewFrame {
    CloneSlot* p2 = nullptr; // The keyboard player.
    Ref player{};
    Vec3 p2At{NAN, NAN, NAN}, p1At{NAN, NAN, NAN};
    float dx = 0.0f, dy = 1.0f; // Where P2 looks.
    bool p2Riding = false, p1Riding = false, p1Calm = false, p1Down = false, quiet = false; // Quiet: P2 neither aims nor fights.
    bool p1Player = false; // P1 is under his player's control.
    bool hints = true;
    std::uint64_t now = 0;
};

class Crew {
public:
    using Switch = coop_tactics::Extra;
    CrewNatives natives{};
    coop_crew::Role role = coop_crew::Role::None;
    coop_crew::Bag bag;
    coop_crew::Learned learned;
    coop_crew::Race race;
    coop_crew::Chaos chaos;
    coop_crew::SlowMoment slow;
    std::optional<coop_crew::Job::Result> card; // The last job, on screen for a while.
    std::uint64_t cardUntilMs = 0;
    std::array<int, 2> jobsWon{};
    std::filesystem::path lootFile;
    std::string toast; // For both. Taken by the caller.
    bool toastBad = false;

    void load(const std::filesystem::path& file) {
        lootFile = file;
        std::ifstream in(file);
        for (std::string line; std::getline(in, line);) learned.learn(static_cast<std::uint32_t>(std::strtoul(line.c_str(), nullptr, 16)));
    }

    // --- People ---------------------------------------------------------------------------------------------------
    bool shielded() const { return valid(shield_); }
    bool dragging() const { return valid(body_); }
    // With his hands full P2 only walks.
    bool burdened() const { return dragging() || shielded(); }

    // One key: a tap takes hold of somebody or lets go, a hold ties him up.
    template <typename Begin>
    void grab(const CrewFrame& f, bool down, Holdups& holdups, bool bodies, bool hostages, const std::vector<CloneSlot>& clones, const Begin& begin) {
        const auto press = key_.update(down, f.now, 450);
        using Press = coop_marks::TapOrHold::Result;
        if (!f.p2 || !finite(f.p2At) || f.p2Riding) {
            let_go(holdups, f, false);
            return;
        }
        auto& c = *f.p2;
        if (valid(shield_)) {
            const bool there = A::DOES_ENTITY_EXIST(shield_), dead = there && A::IS_ENTITY_DEAD(shield_);
            if (!there || dead) {
                if (there) A::DETACH_ENTITY(shield_, true, true);
                shield_ = {};
                show_notice(c, "Lost your shield", f.now);
                return;
            }
            holdups.keep(shield_, f.now);
            if (press == Press::Tap) {
                let_go(holdups, f, true);
                show_notice(c, "Let go", f.now);
            } else if (press == Press::Hold && natives.cuff) {
                const Ref person = shield_;
                A::DETACH_ENTITY(shield_, true, true);
                shield_ = {};
                tie(person, c, holdups, f.now, begin);
            }
            return;
        }
        if (valid(body_)) {
            if (press != Press::None || !A::DOES_ENTITY_EXIST(body_)) {
                if (finite(bodyFrom_)) {
                    const Vec3 at = A::GET_ENTITY_COORDS(body_, true);
                    char line[100];
                    std::snprintf(line, sizeof(line), "story_probe: the body moved %.1f m%s", finite(at) ? std::sqrt(dist_sq(at, bodyFrom_)) : -1.0f, stiff_ ? " (attached)" : "");
                    shvi::api()->log(line);
                }
                let_go(holdups, f, false);
                show_notice(c, "Put down", f.now);
                return;
            }
            drag(f);
            return;
        }
        if (!f.quiet && press == Press::None) return;
        if (press == Press::None && f.now - lookedMs_ < 300) return;
        lookedMs_ = f.now;
        const Ref person = hostages && natives.attach ? holdups.nearest(f.p2At, 2.3f) : Ref{};
        const Ref corpse = !valid(person) && bodies && natives.bodies ? nearest_body(f, clones) : Ref{};
        if (valid(person)) {
            if (press == Press::Hold && natives.cuff) tie(person, c, holdups, f.now, begin);
            else if (press == Press::Tap) hold(person, c, f.now, begin);
            else if (press == Press::None) hint(f, ": take as a shield, hold: tie up");
        } else if (valid(corpse)) {
            if (press == Press::Tap) {
                begin("p2_bodies");
                body_ = corpse;
                stiff_ = false;
                bodyFrom_ = A::GET_ENTITY_COORDS(body_, true);
                bodySinceMs_ = f.now;
                farMs_ = 0;
                show_notice(c, "Dragging. " + key + ": put down", f.now);
                const Vec3 at = A::GET_ENTITY_COORDS(body_, true);
                char line[140];
                std::snprintf(line, sizeof(line), "story_probe: P2 drags a body, kind %08X, %.1f m away, %.1f m lower", natives.visible ? static_cast<unsigned>(A::GET_ENTITY_MODEL(body_)) : 0u,
                              std::sqrt(dist_sq(at, f.p2At)), f.p2At.z - at.z);
                shvi::api()->log(line);
            } else if (press == Press::None) {
                hint(f, ": drag the body");
            }
        } else if (press == Press::Tap) {
            show_notice(c, "Only bodies and people with their hands up", f.now);
        }
    }
    std::string key; // The name of the key for it.

    void let_go(Holdups& holdups, const CrewFrame& f, bool runs) {
        if (valid(shield_)) {
            if (A::DOES_ENTITY_EXIST(shield_)) {
                A::DETACH_ENTITY(shield_, true, true);
                if (runs) holdups.release(shield_);
            }
            shield_ = {};
        }
        if (valid(body_)) {
            if (stiff_ && A::DOES_ENTITY_EXIST(body_)) A::DETACH_ENTITY(body_, true, true);
            body_ = {};
            stiff_ = false;
        }
        (void)f;
    }

    // --- The job --------------------------------------------------------------------------------------------------
    // A marked person is down. Called before the mark goes away.
    void down(Ref person, Ref player, const std::vector<CloneSlot>& clones, bool alert) {
        const Ref by = natives.source ? A::GET_PED_SOURCE_OF_DEATH(person) : Ref{};
        int who = same(by, player) ? 0 : -1;
        for (const auto& c : clones)
            if (who < 0 && (same(by, c.actor) || (!valid(by) && same(c.lastAimLock, person)))) who = 1;
        if (who < 0) who = 0; // His car, or a fire he started.
        const bool quiet = !alert || (natives.stealth && A::WAS_PED_KILLED_BY_STEALTH(person)) || (natives.takedown && A::WAS_PED_KILLED_BY_TAKEDOWN(person));
        job_.down(who, quiet, natives.head && A::_PED_WAS_KILLED_BY_HEADSHOT(person));
    }
    void tied_up() { ++job_.tied; }
    void scene(int bodies, int found, int hidden) { job_.bodies = bodies, job_.found = found, job_.hidden = hidden; }
    void begin_job() { job_ = {}; }
    void hurt(int who, int health) {
        auto& last = health_[static_cast<std::size_t>(who)];
        if (last > 0 && health < last) job_.lost(who, last - health);
        last = health;
    }
    void finish_job(bool noticed, std::uint64_t tookMs, std::uint64_t now) {
        card = job_.finish(noticed, tookMs);
        cardUntilMs = now + 10000;
        if (card->carried >= 0) ++jobsWon[static_cast<std::size_t>(card->carried)];
        char line[200];
        std::snprintf(line, sizeof(line), "story_probe: job done: %c, %d points, %d s, %s, P1 %d down (%d quiet, %d heads, %d hurt), P2 %d down (%d quiet, %d heads, %d hurt), %d tied up",
                      card->grade, card->score, card->seconds, noticed ? "noticed" : "unnoticed", card->sides[0].kills, card->sides[0].quiet, card->sides[0].heads,
                      card->sides[0].hurt, card->sides[1].kills, card->sides[1].quiet, card->sides[1].heads, card->sides[1].hurt, card->tied);
        shvi::api()->log(line);
        job_ = {};
    }

    // --- Loot -----------------------------------------------------------------------------------------------------
    bool stash(Ref object, bool pickup, std::uint64_t now) {
        if (!natives.attach || !natives.visible || !holder_valid() || bag.full() || bag.has(object.lo, object.hi)) return false;
        coop_crew::Bag::Item item{object.lo, object.hi, A::GET_ENTITY_MODEL(object)};
        item.pickup = pickup;
        if (natives.mission && !A::IS_ENTITY_A_MISSION_ENTITY(object)) {
            A::SET_ENTITY_AS_MISSION_ENTITY(object, true, true);
            item.ours = true;
        }
        carry(object);
        bag.add(item, now);
        char line[120];
        std::snprintf(line, sizeof(line), "story_probe: into P2's bag: %08X%s, %zu in it", static_cast<unsigned>(item.model), pickup ? " (pickup)" : "", bag.carried());
        shvi::api()->log(line);
        return true;
    }

    template <typename Begin>
    void loot(const CrewFrame& f, bool on, bool take, const Begin& begin) {
        holder_ = f.p2 && valid(f.p2->actor) ? f.p2->actor : Ref{};
        if (on && watches) learn(f);
        settle(f);
        if (!on || !f.p2 || f.p2Riding || !finite(f.p2At) || !f.quiet) {
            offer_ = {};
            return;
        }
        if (!take && f.now - scannedMs_ < 300) {
            if (valid(offer_)) hint_loot(f);
            return;
        }
        scannedMs_ = f.now;
        offer_ = {};
        std::array<Ref, 128> objects{};
        const int n = objects_near(f.p2At, 0.0f, 2.6f, objects.data(), 48);
        float best = 1.9f * 1.9f;
        for (int i = 0; i < n; ++i) {
            const Ref o = objects[static_cast<std::size_t>(i)];
            if (!valid(o) || !A::DOES_ENTITY_EXIST(o)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(o, true);
            if (!finite(at) || std::fabs(at.z - f.p2At.z) > 1.4f || dist_sq(at, f.p2At) > best || bag.has(o.lo, o.hi) || A::IS_ENTITY_ATTACHED(o) ||
                !A::IS_ENTITY_VISIBLE(o)) continue;
            const auto model = A::GET_ENTITY_MODEL(o);
            const bool pickup = A::DOES_PICKUP_OBJECT_EXIST(o), carriable = natives.carriable && A::GET_IS_CARRIABLE_ENTITY(o);
            if (take && seen_.size() < 60 && std::find(seen_.begin(), seen_.end(), model) == seen_.end()) {
                // What lies around where he wanted something, for the next build.
                seen_.push_back(model);
                char line[140];
                std::snprintf(line, sizeof(line), "story_probe: loot: near P2 lies %08X, pickup %d, carriable %d, learned %d, %.1f m", static_cast<unsigned>(model), pickup,
                              carriable, learned.knows(model), std::sqrt(dist_sq(at, f.p2At)));
                shvi::api()->log(line);
            }
            if (pickup || (!carriable && !learned.knows(model)) || std::find(fixed_.begin(), fixed_.end(), model) != fixed_.end()) continue;
            best = dist_sq(at, f.p2At);
            offer_ = o;
        }
        if (!valid(offer_)) return;
        if (!take) {
            hint_loot(f);
        } else if (bag.full()) {
            show_notice(*f.p2, "The bag is full. Go to P1", f.now);
        } else {
            begin("p2_bag");
            if (stash(offer_, false, f.now)) show_notice(*f.p2, "In the bag (" + std::to_string(bag.carried()) + ")", f.now);
            offer_ = {};
        }
    }
    bool offering() const { return valid(offer_); }
    // Another body for P2 after he died: what he had in the bag comes along.
    void hand_over(Ref to, std::uint64_t now) {
        holder_ = to;
        if (!natives.attach || !natives.visible || !holder_valid()) return;
        for (auto& item : bag.items()) {
            const Ref o{item.lo, item.hi};
            if (item.state == coop_crew::Bag::State::Offered || !A::DOES_ENTITY_EXIST(o)) continue;
            A::DETACH_ENTITY(o, true, true);
            carry(o);
            item.state = coop_crew::Bag::State::Taken, item.sinceMs = now;
        }
    }

    // --- The rest -------------------------------------------------------------------------------------------------
    template <typename Begin>
    void world(const CrewFrame& f, bool slowOn, bool limps, bool chaosOn, const Begin& begin) {
        worldMs_ = f.now;
        using Event = coop_crew::Chaos::Event;
        const auto was = chaos.event;
        const auto step = chaos.update(chaosOn && f.p1Player, static_cast<unsigned>(std::rand()), f.now);
        if (step == coop_crew::Chaos::Step::Begin) {
            begin("chaos");
            toast = coop_crew::Chaos::names[static_cast<std::size_t>(chaos.event)];
            toastBad = false;
            if (chaos.event == Event::LowGravity && natives.gravity) A::SET_GRAVITY_LEVEL(1);
            shvi::api()->log(("story_probe: chaos: " + toast).c_str());
        } else if (step == coop_crew::Chaos::Step::End) {
            if (was == Event::LowGravity && natives.gravity) A::SET_GRAVITY_LEVEL(0);
            if (was == Event::Fast && natives.rate && valid(f.player)) A::SET_PED_MOVE_RATE_OVERRIDE(f.player, 1.0f);
        }
        if (chaos.event == Event::Panic && natives.panic) A::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(f.player);
        if (chaos.event == Event::Storm && natives.storm && chaos.pulse(1400 + static_cast<std::uint64_t>(std::rand() % 1800), f.now)) A::FORCE_LIGHTNING_FLASH();
        if (chaos.event == Event::Fast && natives.rate && valid(f.player) && !f.p1Riding) A::SET_PED_MOVE_RATE_OVERRIDE(f.player, 1.45f);
        if (chaos.event == Event::JumpingCars && natives.force && chaos.pulse(2600, f.now)) {
            std::array<Ref, 256> cars{};
            const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_VEHICLE, cars.data(), static_cast<int>(cars.size())), static_cast<int>(cars.size()));
            int left = 14;
            for (int i = 0; i < n && left; ++i) {
                if (!A::DOES_ENTITY_EXIST(cars[static_cast<std::size_t>(i)])) continue;
                const Vec3 at = A::GET_ENTITY_COORDS(cars[static_cast<std::size_t>(i)], true);
                if (!finite(at) || !finite(f.p1At) || dist_sq(at, f.p1At) > 60.0f * 60.0f) continue;
                A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(cars[static_cast<std::size_t>(i)], 1, Vec3{0.0f, 0.0f, 5.0f}, false, false, true, false);
                --left;
            }
        }
        if (natives.timeScale) {
            const float usual = chaos.event == Event::SlowTime ? 0.55f : 1.0f;
            if (const auto speed = slow.update(f.now, slowOn || usual < 1.0f ? usual : 1.0f)) A::SET_TIME_SCALE(*speed);
        }
        if (natives.limp && f.p2 && valid(f.p2->actor)) {
            if (!same(f.p2->actor, limper_)) limp_ = {}, limper_ = f.p2->actor;
            const auto body = hunger_of(f.p2->actor, natives.most);
            if (limp_.update(limps ? body.health : body.most, body.most)) {
                begin("limp");
                A::_FAKE_SET_PED_LOCO_INJURED(f.p2->actor, limp_.on, limp_.on ? 1.0f : 0.0f);
            }
        }
    }
    // A cutscene or a loading screen in the middle of a slow moment must not stay slow.
    void check_time(std::uint64_t now) {
        if (!worldMs_ || now - worldMs_ < 400) return;
        worldMs_ = 0;
        if (natives.timeScale && slow.now_ != 1.0f) A::SET_TIME_SCALE(1.0f);
        slow = {};
        if (natives.gravity && chaos.event == coop_crew::Chaos::Event::LowGravity) A::SET_GRAVITY_LEVEL(0);
        chaos = {};
    }
    bool rushes() const { return chaos.event == coop_crew::Chaos::Event::Fast; }
    void slow_down(float speed, std::uint64_t ms, bool on, std::uint64_t now) {
        if (on && natives.timeScale && slow.start(speed, ms, now)) log_first_use("a slow moment");
    }

    // P2's health for his role. Asked every frame, does something when it changes.
    void apply_role(Ref actor) {
        if (!valid(actor) || (same(actor, roleFor_) && role == roleSet_)) return;
        const bool before = same(actor, roleFor_) && roleSet_ != coop_crew::Role::None;
        roleFor_ = actor;
        roleSet_ = role;
        if (role == coop_crew::Role::None && !before) return;
        const int most = coop_crew::most_health(role, 200);
        A::SET_ENTITY_MAX_HEALTH(actor, most);
        A::SET_ENTITY_HEALTH(actor, most, Ref{}, false, false);
    }

private:
    bool holder_valid() const { return valid(holder_) && A::DOES_ENTITY_EXIST(holder_); }
    void hint(const CrewFrame& f, const char* words) {
        if (f.hints && f.p2) keep_saying(*f.p2, key + words, f.now);
    }
    // Stays up for as long as it is asked for, and never replaces something else.
    static void keep_saying(CloneSlot& c, std::string words, std::uint64_t now) {
        if (now < c.noticeUntilMs && c.notice != words) return;
        c.notice = std::move(words);
        c.noticeUntilMs = std::max(c.noticeUntilMs, now + 450);
    }
    void hint_loot(const CrewFrame& f) {
        keep_saying(*f.p2, takeKey + ": put it in the bag", f.now);
    }

    template <typename Begin>
    void hold(Ref person, CloneSlot& c, std::uint64_t now, const Begin& begin) {
        begin("p2_hostages");
        // Left of the gun and close in front, looking the same way.
        A::ATTACH_ENTITY_TO_ENTITY(person, c.actor, 0, Vec3{-0.20f, 0.42f, 0.0f}, Vec3{0.0f, 0.0f, 0.0f}, false, false, false, true, 2);
        shield_ = person;
        show_notice(c, "Got him. " + key + ": let go", now);
        shvi::api()->log("story_probe: P2 holds someone in front of him");
    }
    template <typename Begin>
    void tie(Ref person, CloneSlot& c, Holdups& holdups, std::uint64_t now, const Begin& begin) {
        begin("p2_hostages");
        A::CUFF_PED(person);
        if (natives.cower) A::TASK_COWER(person, 900000, c.actor, 0);
        else if (natives.stand) A::TASK_STAND_STILL(person, 900000);
        holdups.tie(person);
        show_notice(c, "Tied up", now);
        shvi::api()->log("story_probe: P2 tied someone up");
    }

    Ref nearest_body(const CrewFrame& f, const std::vector<CloneSlot>& clones) const {
        std::array<Ref, 384> peds{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size())), static_cast<int>(peds.size()));
        Ref nearest{};
        float best = 2.0f * 2.0f;
        for (int i = 0; i < n; ++i) {
            const Ref p = peds[static_cast<std::size_t>(i)];
            if (!valid(p) || same(p, f.player) || !A::DOES_ENTITY_EXIST(p) || !A::IS_ENTITY_DEAD(p)) continue;
            if (std::any_of(clones.begin(), clones.end(), [&](const CloneSlot& c) { return same(c.actor, p); })) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at) || std::fabs(at.z - f.p2At.z) > 1.6f || dist_sq(at, f.p2At) >= best || A::IS_ENTITY_ATTACHED(p) ||
                (natives.visible && !A::IS_ENTITY_VISIBLE(p)) || A::IS_PED_IN_ANY_VEHICLE(p, false, false, false)) continue;
            best = dist_sq(at, f.p2At);
            nearest = p;
        }
        return nearest;
    }
    // Pulls the body along behind him. A body that does not follow is tied to him instead.
    void drag(const CrewFrame& f) {
        if (stiff_) return;
        const Vec3 at = A::GET_ENTITY_COORDS(body_, true);
        const Vec3 ahead = A::GET_ENTITY_FORWARD_VECTOR(f.p2->actor);
        if (!finite(at) || !finite(ahead)) return;
        const Vec3 want{f.p2At.x - ahead.x * 0.75f, f.p2At.y - ahead.y * 0.75f, f.p2At.z - 0.65f};
        const float dx = want.x - at.x, dy = want.y - at.y, dz = want.z - at.z, d = std::sqrt(dx * dx + dy * dy);
        if (d > 1.5f && f.now - bodySinceMs_ > 900) {
            if (!farMs_) farMs_ = f.now;
        } else {
            farMs_ = 0;
        }
        if (!natives.velocity || (farMs_ && f.now - farMs_ > 500)) {
            if (natives.attach) {
                A::ATTACH_ENTITY_TO_ENTITY(body_, f.p2->actor, 0, Vec3{0.0f, -0.80f, -0.75f}, Vec3{-90.0f, 0.0f, 0.0f}, false, false, false, true, 2);
                stiff_ = true;
                shvi::api()->log("story_probe: the body did not follow, so it is attached now");
            }
            return;
        }
        if (d < 0.12f) return;
        const float pull = std::min(d * 7.0f, 4.5f) / d;
        A::SET_ENTITY_VELOCITY(body_, Vec3{dx * pull, dy * pull, clampf(dz * 3.0f, -2.0f, 1.2f)});
    }

    void carry(Ref object) {
        A::SET_ENTITY_VISIBLE(object, false);
        A::ATTACH_ENTITY_TO_ENTITY(object, holder_, 0, Vec3{0.0f, -0.25f, 0.2f}, Vec3{0.0f, 0.0f, 0.0f}, false, false, false, false, 2);
    }
    // Watches what P1 takes, so that P2 knows what is worth taking.
    void learn(const CrewFrame& f) {
        if (f.now - learnedMs_ < 120 || !valid(f.player) || f.p1Riding || f.p1Down || !finite(f.p1At)) return;
        learnedMs_ = f.now;
        const auto object = [&](Ref o) { return valid(o) && A::DOES_ENTITY_EXIST(o) && (!natives.isObject || A::IS_ENTITY_AN_OBJECT(o)); };
        Ref target{};
        if (natives.looting) target = A::GET_LOOTING_PICKUP_TARGET_ENTITY(f.player);
        if (!object(target) && natives.interaction) {
            std::array<Ref, 2> picked{};
            target = A::GET_PLAYER_INTERACTION_TARGET_ENTITY(A::GET_PLAYER_INDEX(), shvi_p2u(picked.data()), true, true) && dispatched() ? picked[0] : Ref{};
        }
        if (object(target) && !same(target, wanted_.object) && !bag.has(target.lo, target.hi)) {
            const Vec3 at = A::GET_ENTITY_COORDS(target, true);
            if (finite(at) && dist_sq(at, f.p1At) < 2.8f * 2.8f) wanted_ = {target, A::GET_ENTITY_MODEL(target), f.now, A::DOES_PICKUP_OBJECT_EXIST(target)};
        }
        if (!valid(wanted_.object)) return;
        const bool there = A::DOES_ENTITY_EXIST(wanted_.object);
        const bool taken = !there || (A::IS_ENTITY_ATTACHED(wanted_.object) && natives.item && A::IS_PED_RUNNING_TASK_ITEM_INTERACTION(f.player, false));
        if (taken) {
            if (!wanted_.pickup && learned.learn(wanted_.model)) {
                std::ofstream out(lootFile, std::ios::app);
                char line[120];
                std::snprintf(line, sizeof(line), "%08X\n", static_cast<unsigned>(wanted_.model));
                out << line;
                std::snprintf(line, sizeof(line), "story_probe: loot: P1 took %08X, P2 can take that now too", static_cast<unsigned>(wanted_.model));
                shvi::api()->log(line);
            }
            wanted_ = {};
        } else if (f.now - wanted_.sinceMs > 6000) {
            wanted_ = {};
        }
    }
    // Checks that things come along, and hands them over.
    void settle(const CrewFrame& f) {
        auto& items = bag.items();
        if (items.empty()) return;
        const bool holder = holder_valid();
        const bool together = (!bag.holdBack || !holder) && f.p1Calm && !f.p1Riding && !f.p1Down && finite(f.p1At) && (!holder || (finite(f.p2At) && !f.p2Riding && dist_sq(f.p1At, f.p2At) < 5.0f * 5.0f));
        using State = coop_crew::Bag::State;
        for (auto it = items.begin(); it != items.end();) {
            const Ref o{it->lo, it->hi};
            if (!A::DOES_ENTITY_EXIST(o)) {
                if (it->state == State::Offered) {
                    ++bag.delivered;
                    shvi::api()->log("story_probe: P1 got something out of P2's bag");
                } else {
                    shvi::api()->log("story_probe: something in P2's bag is gone");
                }
                it = items.erase(it);
                continue;
            }
            const auto age = f.now - it->sinceMs;
            if (it->state == State::Taken && age > coop_crew::Bag::kCheckMs) {
                const Vec3 at = A::GET_ENTITY_COORDS(o, true);
                if (holder && finite(at) && finite(f.p2At) && dist_sq(at, f.p2At) > 6.0f * 6.0f) {
                    A::DETACH_ENTITY(o, false, true);
                    A::SET_ENTITY_VISIBLE(o, true);
                    fixed_.push_back(it->model);
                    if (f.p2) show_notice(*f.p2, "That will not come loose. P1 has to take it", f.now);
                    shvi::api()->log("story_probe: something did not come along into P2's bag");
                    it = items.erase(it);
                    continue;
                }
                it->state = State::Carried;
            } else if (it->state == State::Offered && age > 1500 && A::IS_ENTITY_ATTACHED(o)) {
                ++bag.delivered; // In P1's hands.
                shvi::api()->log("story_probe: P1 took something from P2's bag");
                it = items.erase(it);
                continue;
            } else if (it->state == State::Offered && age > coop_crew::Bag::kWaitMs) {
                if (it->offers >= 3 || !holder) {
                    it = items.erase(it); // Then it stays where it is.
                    continue;
                }
                carry(o);
                it->state = State::Carried;
            }
            ++it;
        }
        if (auto* item = bag.next(together, f.now)) {
            const Ref o{item->lo, item->hi};
            A::DETACH_ENTITY(o, true, true);
            // Things to walk over go right to his feet, everything else within reach around him.
            const float turn = static_cast<float>(item->lo % 6) * 1.047f, away = item->pickup ? 0.0f : 0.65f;
            A::SET_ENTITY_COORDS(o, Vec3{f.p1At.x + std::cos(turn) * away, f.p1At.y + std::sin(turn) * away, f.p1At.z}, false, false, false, false, -1.0f);
            A::SET_ENTITY_VISIBLE(o, true);
            if (natives.ground && !item->pickup) A::PLACE_OBJECT_ON_GROUND_PROPERLY(o, false, false);
            if (item->offers == 1 && f.now - saidMs_ > 6000) {
                saidMs_ = f.now;
                toast = "P2's bag: take it, P1";
                toastBad = false;
            }
        }
    }

public:
    std::string takeKey;
    bool watches = false; // Looks at what P1 takes.

private:
    coop_marks::TapOrHold key_;
    coop_crew::Job job_;
    std::array<int, 2> health_{};
    Ref shield_{}, body_{}, holder_{}, offer_{}, limper_{}, roleFor_{};
    coop_crew::Role roleSet_ = coop_crew::Role::None;
    coop_crew::Limp limp_;
    bool stiff_ = false;
    Vec3 bodyFrom_{NAN, NAN, NAN};
    std::uint64_t bodySinceMs_ = 0, farMs_ = 0, lookedMs_ = 0, scannedMs_ = 0, learnedMs_ = 0, worldMs_ = 0, saidMs_ = 0;
    struct Wanted {
        Ref object{};
        std::uint32_t model = 0;
        std::uint64_t sinceMs = 0;
        bool pickup = false;
    } wanted_;
    std::vector<std::uint32_t> seen_, fixed_;
};
