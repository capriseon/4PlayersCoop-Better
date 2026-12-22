// The engine side of coop_contract.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_house.inl.
// What the guards see and hear, and whether what a place had comes back, is the game's own business. This only watches.

struct ContractNatives {
    bool groups = false, armed = false, source = false, combat = false, dead = false, drawable = false, human = false, forward = false, sight = false, relation = false, waypoint = false,
         shooting = false, carriable = false, pickups = false, attached = false, carHealth = false, using_ = false, seats = false, blips = false, hours = false;
};

struct ContractFrame {
    const CrewFrame& crew;
    bool on = false, menuOpen = false, trialActive = false;
    int wanted = 0;
    const coop_marks::Board& marks;
    const coop_tactics::Raid& raid;
    const coop_tactics::Ping& ping;
};

class Contracts {
    friend class Guards; // Both ask who belongs to a gang.
    friend class CleanScene;
    friend class WantedWatch;
public:
    ContractNatives natives{};
    FirstSteps steps;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"contract_blip", "contract_waypoint", "contract_people", "contract_goods"}); }
    void order(coop_contract::Order o) { order_ = o; }
    bool needs_score() const { return on_ && c_ && c_->aim == Aim::TakeOut; }

    template <typename Begin>
    void update(const ContractFrame& f, const std::vector<CloneSlot>& clones, Crew& crew, House& house, Holdups& holdups, const Begin& begin) {
        const auto now = f.crew.now;
        if (f.on && !std::exchange(on_, f.on) && startedMs_) steps.forgive();
        on_ = f.on;
        if (!startedMs_) startedMs_ = now;
        hasHome_ = house.settled();
        crew.bag.holdBack = false;
        if (!on_) {
            blip_.remove();
            c_.reset();
            return;
        }
        const auto first = [&](const char* name) { return steps.ready(name, f.trialActive, begin); };
        if (f.ping.shown(now) && !crew.race.running) marked_ = Vec3{f.ping.x, f.ping.y, f.ping.z}, markedMs_ = now;
        if (natives.shooting && valid(f.crew.player) && A::IS_PED_SHOOTING(f.crew.player)) p1ShotMs_ = now;
        if (order_ != coop_contract::Order::None) obey(f, house, [&](const char* name) { return steps.ready(name, false, begin); });
        follow_marks(f);
        if (now >= peopleMs_ && f.crew.p1Player && first("contract_people")) peopleMs_ = now + 500, people(f, clones, house);
        if (now >= thingsMs_ && f.crew.p1Player && placeNear_ && first("contract_goods")) thingsMs_ = now + 3000, things(f, crew, house);
        rides(f);
        bag(f, crew);
        if (c_) contract(f, crew, house);
        homecoming(f, house);
        pay(f, house, holdups);
        if (c_ && natives.blips && first("contract_blip")) blip_.keep({c_->at.x, c_->at.y, c_->at.z}, now);
        else if (!c_) blip_.remove();
        crew.bag.holdBack = c_ && c_->aim == Aim::Goods && !house.home() && (carried_ > 0) && (hasHome_ || !c_->out);
    }

    coop_contract::Shown shown(const House& house) const {
        coop_contract::Shown s;
        const auto& l = house.book.ledger;
        s.on = on_, s.home = house.settled(), s.level = l.level, s.places = static_cast<int>(l.places.all().size());
        if (c_) {
            s.goal = c_->goal(hasHome_);
            const float steps = away_ < 1000.0f ? 50.0f : 100.0f;
            s.pay = "$" + std::to_string(c_->bonus) + " on top of the haul   |   " + (std::isfinite(away_) ? coop_house::distance(std::round(away_ / steps) * steps) : "") + " away";
        }
        return s;
    }

    // --- Drawing --------------------------------------------------------------------------------------------------
    void draw_world(shvi::ui::DrawList& out, Vec3 from, bool aiming) const {
        if (!c_ || !finite(from) || c_->out) return;
        const Vec3 at{c_->at.x, c_->at.y, c_->at.flat ? from.z : c_->at.z};
        const float d = std::hypot(at.x - from.x, at.y - from.y);
        if (d > 25.0f && d < 700.0f) House::sign(out, at, "Contract", d, coop_style::orange, aiming);
    }
    // The compass has room for one: where the contract is, or home once they have what they came for.
    bool leads() const { return c_ && !c_->out && !(c_->aim == Aim::Goods ? c_->one + carried_ >= c_->need : c_->aim == Aim::Car && valid(taken_.car)); }
    template <typename Add>
    void compass(const Add& add) const {
        if (leads()) add(Vec3{c_->at.x, c_->at.y, c_->at.z}, coop_style::orange, std::string("Job"));
    }
    // What to do and how far along they are, at the top left of a half.
    void draw(shvi::ui::DrawList& out, const coop_split::Rect& place, std::uint64_t now) const {
        namespace look = coop_style;
        if (!c_ || (away_ > 350.0f && now > showUntilMs_ && !carried_ && !valid(taken_.car))) return;
        const look::Painter paint{out};
        const std::string goal = c_->goal(hasHome_), so = progress();
        const float wide = std::max(look::width_of(goal, 0.25f, look::font::Bold), look::width_of(so, 0.23f, look::font::Regular)) + 0.016f;
        const float x = place.x + 0.014f, y = place.y + 0.062f;
        paint.round(x, y, wide, 0.043f, 0.007f, look::glassTop, look::glass, 3);
        paint.rect(x + 0.0030f, y + 0.009f, 0.0014f, 0.025f, c_->state == Contract::State::Spoiled ? look::bad : look::orange);
        paint.words(goal, x + 0.0085f, y + 0.0130f, 0.25f, look::white, look::font::Bold);
        paint.words(so, x + 0.0085f, y + 0.0300f, 0.23f, c_->state == Contract::State::Spoiled ? look::bad : look::soft);
    }

private:
    using Contract = coop_contract::Contract;
    using Aim = coop_contract::Aim;
    using Place = coop_contract::Place;

    std::string progress() const {
        if (c_->state == Contract::State::Spoiled) return "Not this time. Get away from there to try again";
        const std::string of = " of " + std::to_string(c_->need);
        if (c_->aim == Aim::TakeOut) return std::to_string(c_->down()) + of + " down" + (c_->arrived ? "" : ". Mark them first");
        if (c_->aim == Aim::Goods) {
            const int there = c_->one + carried_;
            return std::to_string(there) + of + (there >= c_->need ? hasHome_ ? " in the bag. Now home, together" : " in the bag. Now get away" : " in P2's bag");
        }
        return valid(taken_.car) ? hasHome_ ? "You have one. Now home, together" : "You have one. Now get away" : "Any parked car from there will do";
    }

    // --- Who is who -----------------------------------------------------------------------------------------------
    bool loaded(Ref e) const { return valid(e) && A::DOES_ENTITY_EXIST(e) && natives.drawable && A::DOES_ENTITY_HAVE_DRAWABLE(e); }
    static bool police(std::uint32_t group) {
        static const std::uint32_t cop = joaat("cop"), too = joaat("rel_player_cop");
        return group == cop || group == too;
    }
    // The groups the game's own scripts put guards and gangs in.
    static bool gang(std::uint32_t group) {
        static const std::array<std::uint32_t, 19> groups{joaat("rel_gang"), joaat("rel_guard"), joaat("rel_player_enemy"), joaat("rel_re_enemy"), joaat("rel_gang_3am_club"), joaat("rel_gang_kingfishers"),
            joaat("rel_gang_guardia"), joaat("rel_gang_gravellis"), joaat("rel_gang_san_4_san"), joaat("rel_gang_cashcity"), joaat("rel_gang_m7"), joaat("rel_gang_russianmafia"),
            joaat("rel_gang_la_polilla_negra"), joaat("rel_gang_ptt"), joaat("rel_gang_fap"), joaat("rel_gang_final_chapter"), joaat("rel_gang_kolt_and_associates"), joaat("rel_bill_mafia"), joaat("rel_hate_all_peds")};
        return std::find(groups.begin(), groups.end(), group) != groups.end();
    }
    static bool in(const std::vector<Ref>& list, Ref e) {
        return std::any_of(list.begin(), list.end(), [&](Ref r) { return same(r, e); });
    }
    static void keep(std::vector<Ref>& list, Ref e, std::size_t most) {
        if (in(list, e)) return;
        if (list.size() >= most) list.erase(list.begin());
        list.push_back(e);
    }
    bool at_place(Vec3 p, float reach) const { return c_ && finite(p) && coop_contract::apart(p.x, p.y, c_->at.x, c_->at.y) < reach; }

    void follow_marks(const ContractFrame& f) {
        if (f.marks.marks().empty() || f.crew.now - marksMs_ < 200) return;
        marksMs_ = f.crew.now;
        Vec3 sum{};
        int n = 0;
        for (const auto& m : f.marks.marks()) {
            const Ref who{m.lo, m.hi};
            keep(everMarked_, who, 60);
            const Vec3 at = A::GET_ENTITY_COORDS(who, true);
            if (finite(at)) sum.x += at.x, sum.y += at.y, sum.z += at.z, ++n;
        }
        if (n) jobAt_ = {sum.x / static_cast<float>(n), sum.y / static_cast<float>(n), sum.z / static_cast<float>(n)};
    }

    void people(const ContractFrame& f, const std::vector<CloneSlot>& clones, House& house) {
        const auto& c = f.crew;
        const Ref p2 = c.p2 ? c.p2->actor : Ref{};
        std::array<Ref, 160> peds{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size())), static_cast<int>(peds.size()));
        std::vector<coop_contract::Spot> guards;
        int looks = 0, guns = 0;
        bool fights = false;
        const bool counts = c_ && c_->arrived;
        for (int i = 0; i < n; ++i) {
            const Ref p = peds[static_cast<std::size_t>(i)];
            if (!is_combat_candidate(p, Ref{}, c.player, clones, false, natives.human)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at) || !((finite(c.p1At) && dist_sq(at, c.p1At) < 120.0f * 120.0f) || (finite(c.p2At) && dist_sq(at, c.p2At) < 120.0f * 120.0f)) || !loaded(p)) continue;
            if (natives.dead && A::IS_ENTITY_DEAD(p)) {
                if (in(fallen_, p)) continue;
                keep(fallen_, p, 200);
                if (!counts || !deadKnown_ || !natives.source || in(everMarked_, p) || !at_place(at, Contract::kThere)) continue;
                const Ref by = A::GET_PED_SOURCE_OF_DEATH(p);
                if (valid(by) && (same(by, c.player) || same(by, p2))) ++others_;
                continue;
            }
            const std::uint32_t group = natives.groups ? A::GET_PED_RELATIONSHIP_GROUP_HASH(p) : 0u;
            if (police(group)) continue;
            const bool gun = natives.armed && A::IS_PED_ARMED(p, 4), known = gang(group);
            if (!gun && !known) continue;
            if (gun && !known && group && groupLines_ < 20 && std::find(groups_.begin(), groups_.end(), group) == groups_.end()) {
                groups_.push_back(group);
                ++groupLines_;
                char line[96];
                std::snprintf(line, sizeof(line), "story_probe: somebody with a gun, of a group the mod does not know: %08X", static_cast<unsigned>(group));
                shvi::api()->log(line);
            }
            if (natives.using_ && valid(A::GET_VEHICLE_PED_IS_USING(p, false))) continue;
            guards.push_back({at.x, at.y, at.z, 1});
            guns += gun;
            const std::array<bool, 2> fighting{natives.combat && A::IS_PED_IN_COMBAT(p, c.player), natives.combat && valid(p2) && A::IS_PED_IN_COMBAT(p, p2)};
            if (fighting[0] || fighting[1]) {
                fights = true;
                if (counts && at_place(at, Contract::kThere)) noticed_ = true;
            }
            if (looks < 10 && guard(p, at, fighting, group, f)) ++looks;
        }
        if (counts) deadKnown_ = true;
        guards_ = guards;
        // Known places, and new ones.
        auto& places = house.book.ledger.places;
        Place* here = finite(c.p1At) ? places.near(c.p1At.x, c.p1At.y, 70.0f) : nullptr;
        if (!here && finite(c.p2At)) here = places.near(c.p2At.x, c.p2At.y, 70.0f);
        if (const auto spot = coop_contract::gathering(guards); spot && !fights && !f.wanted && c.now - sawMs_ > 4000) {
            sawMs_ = c.now;
            const auto home = house.at();
            if (!home || coop_contract::apart(home->x, home->y, spot->x, spot->y) > 80.0f) {
                const auto [place, fresh] = places.saw(spot->x, spot->y, spot->z, spot->people);
                if (place && fresh) {
                    house.changed();
                    here = places.near(place->x, place->y);
                    if (!toldMs_ || c.now - toldMs_ > 180000) toldMs_ = c.now, house.say("Guards. This place is in the book now");
                    if (placeLines_++ < 30) {
                        char line[140];
                        std::snprintf(line, sizeof(line), "story_probe: a new place in the book: %.0f %.0f %.0f, %d guards, %d of those around with a gun, hour %d", spot->x, spot->y, spot->z, spot->people, guns,
                                      natives.hours ? A::GET_CLOCK_HOURS() : -1);
                        shvi::api()->log(line);
                    }
                }
            }
        }
        if (!here) {
            if (placeNear_ && c.now - nearMs_ > 5000) placeNear_.reset(), house.changed(); // Its last look stays in the book.
            return;
        }
        if (!placeNear_ || coop_contract::apart(placeNear_->x, placeNear_->y, here->x, here->y) > 5.0f) {
            placeNear_ = *here; // As it was when they were last there.
            sinceMs_ = c.now;
            thingsMs_ = c.now + 6000; // Everything has to load first.
            backSaid_ = false;
        }
        nearMs_ = c.now;
        peopleHere_ = static_cast<int>(std::count_if(guards.begin(), guards.end(), [&](const auto& g) { return coop_contract::apart(g.x, g.y, here->x, here->y) < 80.0f; }));
        here->people = std::max(here->people, peopleHere_);
    }

    // Do guards mind P2 the way they mind P1? True when it took a look at whether he can see somebody.
    bool guard(Ref p, Vec3 at, const std::array<bool, 2>& fighting, std::uint32_t group, const ContractFrame& f) {
        const auto& c = f.crew;
        if (lookLines_ >= 40) return false;
        auto it = std::find_if(watched_.begin(), watched_.end(), [&](const Watched& w) { return same(w.who, p); });
        std::array<float, 2> away{NAN, NAN};
        std::array<bool, 2> sees{};
        const Vec3 looks = natives.forward ? A::GET_ENTITY_FORWARD_VECTOR(p) : Vec3{NAN, NAN, NAN};
        bool asked = false;
        for (std::size_t who = 0; who < 2; ++who) {
            const Vec3 there = who ? c.p2At : c.p1At;
            const Ref ped = who ? (c.p2 ? c.p2->actor : Ref{}) : c.player;
            if (!valid(ped) || !finite(there)) continue;
            away[who] = std::sqrt(dist_sq(at, there));
            if (away[who] > 30.0f || !finite(looks) || (there.x - at.x) * looks.x + (there.y - at.y) * looks.y < 0.4f * away[who] || !natives.sight) continue;
            asked = true;
            sees[who] = A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, ped, true, true);
        }
        if (it == watched_.end()) {
            if (!asked && !fighting[0] && !fighting[1]) return false;
            if (watched_.size() >= 40) watched_.erase(watched_.begin());
            watched_.push_back({p, {}});
            it = watched_.end() - 1;
        }
        for (std::size_t who = 0; who < 2; ++who) {
            const auto news = it->looks[who].update(sees[who], fighting[who], c.now);
            if (news == coop_contract::Look::News::None) continue;
            const auto ago = [&](std::uint64_t ms) { return ms ? static_cast<double>(c.now - ms) / 1000.0 : -1.0; };
            char line[320];
            std::snprintf(line, sizeof(line),
                          "story_probe: a guard %s P%zu: %.0f m away, had him in view for %.1f s. The other one: %.0f m, %.1f s, fights him %d. Last shot P1 %.1f s ago, P2 %.1f s ago with %s. "
                          "Relation to P1 %d, to P2 %d, group %08X, crew noticed %d, hour %d",
                          news == coop_contract::Look::News::Attacks ? "goes for" : "sees and leaves alone", who + 1, away[who], static_cast<double>(it->looks[who].seenMs) / 1000.0, away[1 - who],
                          static_cast<double>(it->looks[1 - who].seenMs) / 1000.0, fighting[1 - who], ago(p1ShotMs_), c.p2 ? ago(c.p2->lastShotMs) : -1.0, c.p2 ? weapon_display_name(c.p2->lastEquippedWeapon) : "nothing",
                          natives.relation ? static_cast<int>(A::GET_RELATIONSHIP_BETWEEN_PEDS(p, c.player)) : -1, natives.relation && c.p2 ? static_cast<int>(A::GET_RELATIONSHIP_BETWEEN_PEDS(p, c.p2->actor)) : -1,
                          static_cast<unsigned>(group), f.raid.noticed, natives.hours ? A::GET_CLOCK_HOURS() : -1);
            shvi::api()->log(line);
            ++lookLines_;
        }
        return asked;
    }

    // --- What there is to take ------------------------------------------------------------------------------------
    void things(const ContractFrame& f, Crew& crew, House& house) {
        auto* here = house.book.ledger.places.near(placeNear_->x, placeNear_->y, 5.0f);
        if (!here) return;
        const Vec3 middle{here->x, here->y, here->z};
        const auto about = [&](Vec3 at, float reach) { return finite(at) && coop_contract::apart(at.x, at.y, middle.x, middle.y) < reach && std::fabs(at.z - middle.z) < 25.0f; };
        static std::vector<Ref> all(2048);
        int goods = 0, cars = 0, pickups = 0;
        int n = std::clamp(shvi::world_get_all(SHVI_ENTITY_OBJECT, all.data(), static_cast<int>(all.size())), 0, static_cast<int>(all.size()));
        for (int i = 0; i < n; ++i) {
            const Ref o = all[static_cast<std::size_t>(i)];
            if (!valid(o) || !A::DOES_ENTITY_EXIST(o) || !about(A::GET_ENTITY_COORDS(o, true), 60.0f) || !loaded(o) || crew.bag.has(o.lo, o.hi) || (natives.attached && A::IS_ENTITY_ATTACHED(o))) continue;
            const bool pickup = natives.pickups && A::DOES_PICKUP_OBJECT_EXIST(o);
            const auto model = trainer::ModelOf(o);
            const bool carriable = natives.carriable && A::GET_IS_CARRIABLE_ENTITY(o), learned = crew.learned.knows(static_cast<std::uint32_t>(model));
            if (!pickup && !carriable && !learned) continue;
            pickups += pickup;
            goods += !pickup;
            if (modelLines_ < 60 && std::find(models_.begin(), models_.end(), model) == models_.end()) {
                models_.push_back(model);
                ++modelLines_;
                char line[140];
                std::snprintf(line, sizeof(line), "story_probe: lies around at a guarded place: model %016llX, pickup %d, carriable %d, P1 took such a thing before %d", static_cast<unsigned long long>(model), pickup, carriable,
                              learned);
                shvi::api()->log(line);
            }
        }
        n = std::clamp(shvi::world_get_all(SHVI_ENTITY_VEHICLE, all.data(), 256), 0, 256);
        for (int i = 0; i < n; ++i) {
            const Ref car = all[static_cast<std::size_t>(i)];
            if (!valid(car) || !A::DOES_ENTITY_EXIST(car) || !about(A::GET_ENTITY_COORDS(car, true), 60.0f) || in(ours_, car) || !loaded(car) || (natives.dead && A::IS_ENTITY_DEAD(car)) ||
                (natives.seats && valid(A::GET_PED_IN_VEHICLE_SEAT(car, -1)))) continue;
            ++cars;
            keep(lot_, car, 40);
        }
        if (!std::exchange(backSaid_, true) && placeLines_++ < 30) {
            // Does it fill up again while they are away?
            const auto t = static_cast<std::int64_t>(std::time(nullptr));
            char line[260];
            std::snprintf(line, sizeof(line), "story_probe: at a place from the book: %.0f minutes since the last time, %d jobs there. Guards %d now, %d then, %d at most. Things %d now, %d then, %d at most. Pickups %d, parked cars %d",
                          here->left ? static_cast<double>(t - here->left) / 60.0 : -1.0, here->jobs, peopleHere_, here->leftPeople, here->people, goods, here->leftGoods, here->goods, pickups, cars);
            shvi::api()->log(line);
        }
        here->goods = std::max(here->goods, goods);
        here->cars = std::max(here->cars, cars);
        here->left = static_cast<std::int64_t>(std::time(nullptr));
        here->leftPeople = peopleHere_;
        here->leftGoods = goods;
        if (c_ && at_place(middle, 5.0f + coop_contract::Places::kSame) && c_->aim == Aim::TakeOut && !c_->down() && peopleHere_ >= 2 && f.crew.now - sinceMs_ > 8000 && c_->fits(peopleHere_))
            house.say("Fewer of them than last time: " + std::to_string(c_->need) + " will do"), showUntilMs_ = f.crew.now + 12000;
    }

    // Cars they came with, and cars they took from a guarded place.
    void rides(const ContractFrame& f) {
        const auto& c = f.crew;
        if (!natives.using_ || c.now - rideMs_ < 400) return;
        rideMs_ = c.now;
        for (std::size_t who = 0; who < 2; ++who) {
            const Ref ped = who ? (c.p2 ? c.p2->actor : Ref{}) : c.player;
            if (!valid(ped) || !(who ? c.p2Riding : c.p1Riding)) continue;
            const Ref car = A::GET_VEHICLE_PED_IS_USING(ped, false);
            if (!valid(car) || !A::DOES_ENTITY_EXIST(car)) continue;
            if (same(car, taken_.car)) {
                if (natives.seats && same(A::GET_PED_IN_VEHICLE_SEAT(car, -1), ped)) taken_.driver = who;
                continue;
            }
            if (!in(lot_, car)) {
                keep(ours_, car, 12);
                continue;
            }
            taken_ = {car, who, health(car), 1.0f, trainer::ModelOf(car)};
            showUntilMs_ = c.now + 12000;
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: P%zu takes a car from a guarded place: model %016llX, condition %.0f", who + 1, static_cast<unsigned long long>(taken_.model), taken_.health);
            shvi::api()->log(line);
        }
        if (!valid(taken_.car)) return;
        if (!A::DOES_ENTITY_EXIST(taken_.car) || (natives.dead && A::IS_ENTITY_DEAD(taken_.car))) {
            keep(ours_, taken_.car, 12);
            taken_ = {};
            return;
        }
        if (taken_.health > 1.0f) taken_.kept = std::min(taken_.kept, health(taken_.car) / taken_.health);
    }
    float health(Ref car) const { return natives.carHealth ? (A::GET_VEHICLE_BODY_HEALTH(car) + A::GET_VEHICLE_ENGINE_HEALTH(car)) * 0.5f : 0.0f; }

    // What P2 put in his bag at such a place, as long as it is in there.
    void bag(const ContractFrame& f, Crew& crew) {
        carried_ = 0;
        for (const auto& item : crew.bag.items()) {
            const Ref o{item.lo, item.hi};
            if (!in(bagged_, o)) {
                keep(bagged_, o, 80);
                if (placeNear_ || at_place(f.crew.p2At, Contract::kThere)) keep(haul_, o, 40), showUntilMs_ = f.crew.now + 12000;
            }
            carried_ += item.state != coop_crew::Bag::State::Offered && in(haul_, o);
        }
    }

    // --- The contract ---------------------------------------------------------------------------------------------
    void contract(const ContractFrame& f, Crew& crew, House& house) {
        const auto& c = f.crew;
        const auto far_of = [&](Vec3 at) { return finite(at) ? coop_contract::apart(at.x, at.y, c_->at.x, c_->at.y) : INFINITY; };
        const float one = far_of(c.p1At), two = c.p2 ? far_of(c.p2At) : one;
        away_ = std::min(one, two);
        const bool loot = c_->aim == Aim::Goods ? c_->one + carried_ >= c_->need : c_->aim == Aim::Car && valid(taken_.car);
        if (away_ > Contract::kGone) {
            if (c_->state == Contract::State::Spoiled) {
                c_->again();
                fresh();
                house.say("The contract is on again");
                showUntilMs_ = c.now + 8000;
            } else if (c_->arrived && !loot && !c_->out) {
                const int brought = c_->aim == Aim::Goods ? c_->one : 0;
                if (c_->down() && c_->aim == Aim::TakeOut) house.say("You left. The contract starts over");
                c_->again();
                c_->one = brought;
                fresh();
            }
        } else if (away_ < Contract::kThere && !c_->arrived && c_->state == Contract::State::On && !c_->out) {
            c_->arrived = true;
            fresh();
            if (crew.card) cardMs_ = crew.cardUntilMs; // An earlier job does not count.
        }
        // With what they came for, and away from there: nobody can notice them any more.
        if (loot && c_->arrived && !c_->out && std::min(one, two) > Contract::kThere + 20.0f) c_->out = true;
        if (const bool card = crew.card && crew.cardUntilMs != cardMs_; card) {
            cardMs_ = crew.cardUntilMs;
            const auto& r = *crew.card;
            if (at_place(jobAt_, Contract::kThere) && c_->arrived && c_->aim == Aim::TakeOut) {
                noticed_ |= r.noticed;
                c_->job(r);
            }
        }
        if (const auto why = c_->broken(noticed_ || (f.raid.noticed && f.raid.startedMs && at_place(jobAt_, Contract::kThere)), others_); why != Contract::Why::None) return lose(why, house, c.now);
        if (c_->aim == Aim::TakeOut) {
            if (c_->taken_out()) {
                if (crew.card) coop_contract::reward(*crew.card);
                win(house, c.now);
            } else if (c_->down() != saidDown_) {
                saidDown_ = c_->down();
                showUntilMs_ = c.now + 12000;
                if (c_->down() >= c_->need) house.say(std::string(c_->one < c_->each() ? "P1" : "P2") + " has to take some out too");
                else if (c_->down()) house.say(std::to_string(c_->down()) + " of " + std::to_string(c_->need) + ". Mark some more");
            }
        } else if (loot && c_->out && !hasHome_) { // Nowhere to bring it: away from there is enough.
            if (c_->intact && taken_.kept < Contract::kIntact) lose(Contract::Why::Wrecked, house, c.now);
            else win(house, c.now);
        }
    }
    // A new try sees everybody who is down already, and nobody who has noticed anything.
    void fresh() { noticed_ = false, deadKnown_ = false, others_ = 0, saidDown_ = 0; }

    void lose(Contract::Why why, House& house, std::uint64_t now) {
        char line[140];
        std::snprintf(line, sizeof(line), "story_probe: contract missed: %s, try %d", Contract::words(why), c_->misses + 1);
        shvi::api()->log(line);
        c_->spoil();
        fresh();
        showUntilMs_ = now + 12000;
        house.say(std::string(Contract::words(why)) + ". No bonus this time, the haul is still yours", true);
    }
    void win(House& house, std::uint64_t now) {
        auto& l = house.book.ledger;
        ++l.done;
        l.level = std::max(l.level, c_->level + 1);
        l.waiting += c_->bonus;
        char line[160];
        std::snprintf(line, sizeof(line), "story_probe: contract done: level %d, %s, $%d, %d tries before", c_->level, c_->goal(hasHome_).c_str(), c_->bonus, c_->misses);
        shvi::api()->log(line);
        house.say("Contract done! $" + std::to_string(c_->bonus) + (hasHome_ && !house.home() ? " on top waits at home" : " on top"));
        house.changed();
        last_ = c_->at;
        c_.reset();
        fresh();
        (void)now;
    }

    // Both of them home, with whatever they took.
    void homecoming(const ContractFrame& f, House& house) {
        const auto now = f.crew.now;
        if (!house.home()) {
            wasHome_ = false;
            return;
        }
        if (std::exchange(wasHome_, true)) return;
        auto& l = house.book.ledger;
        const int goods = carried_;
        bool car = false;
        const auto home = house.at();
        if (valid(taken_.car) && home && A::DOES_ENTITY_EXIST(taken_.car)) {
            const Vec3 at = A::GET_ENTITY_COORDS(taken_.car, true);
            car = finite(at) && dist_sq(at, *home) < 35.0f * 35.0f;
        }
        if (goods) {
            l.goods += goods;
            haul_.clear();
            house.say("P2 brought " + std::to_string(goods) + (goods == 1 ? " thing home" : " things home"));
        }
        const float kept = taken_.kept;
        if (car) {
            ++l.cars[taken_.driver];
            house.say("A car for the two of you. P" + std::to_string(taken_.driver + 1) + " drove");
        }
        if (goods || car) {
            house.changed();
            char line[180];
            std::snprintf(line, sizeof(line), "story_probe: brought home: %d things in P2's bag, a car %d (model %016llX, %.0f%% of its condition left)", goods, car,
                          static_cast<unsigned long long>(car ? taken_.model : 0), car ? kept * 100.0f : 0.0f);
            shvi::api()->log(line);
        }
        if (car) keep(ours_, taken_.car, 12), taken_ = {};
        if (!c_ || c_->state != Contract::State::On) return;
        if (c_->aim == Aim::Goods && goods) {
            c_->one += goods;
            c_->arrived = c_->out = false;
            if (c_->one >= c_->need) win(house, now);
            else house.say(std::to_string(c_->one) + " of " + std::to_string(c_->need) + ". Go back for the rest"), showUntilMs_ = now + 12000;
        } else if (c_->aim == Aim::Car && car) {
            if (c_->intact && kept < Contract::kIntact) lose(Contract::Why::Wrecked, house, now);
            else win(house, now);
        }
    }

    void pay(const ContractFrame& f, House& house, Holdups& holdups) {
        const auto now = f.crew.now;
        auto& l = house.book.ledger;
        if (valid(paid_.pickup) && now - paid_.atMs > 500) {
            const bool there = A::DOES_PICKUP_EXIST(paid_.pickup);
            if (!there || now - paid_.atMs > 15000) {
                char line[120];
                std::snprintf(line, sizeof(line), there ? "story_probe: the bonus of $%d still lies there after %.0f s" : "story_probe: the bonus of $%d was taken after %.1f s", paid_.dollars,
                              static_cast<double>(now - paid_.atMs) / 1000.0);
                shvi::api()->log(line);
                paid_ = {};
            }
        }
        if (!l.waiting || (hasHome_ && !house.home()) || !f.crew.p1Calm || f.crew.p1Riding || f.crew.p1Down || (payMs_ && now - payMs_ < 5000)) return;
        payMs_ = now;
        const bool made = holdups.pay(f.crew.p1At, l.waiting);
        if (payLines_++ < 10) {
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: a bonus of $%d for P1: %s", l.waiting, made ? "at his feet" : "no way to pay it, it stays in the book");
            shvi::api()->log(line);
        }
        if (!made) return;
        paid_ = {holdups.lastPaid, now, l.waiting};
        house.say("Your bonus, P1: $" + std::to_string(l.waiting));
        l.earned += std::exchange(l.waiting, 0);
        house.changed();
    }

    // --- From the menu --------------------------------------------------------------------------------------------
    template <typename Asked>
    void obey(const ContractFrame& f, House& house, const Asked& asked) {
        const auto now = f.crew.now;
        const auto o = std::exchange(order_, coop_contract::Order::None);
        if (o == coop_contract::Order::Drop) {
            if (c_) last_ = c_->at;
            c_.reset();
            return house.answer("The contract is dropped");
        }
        auto& l = house.book.ledger;
        const Vec3 me = f.crew.p1At;
        if (!finite(me)) return;
        std::optional<Place> place;
        const char* from = "a place from the book";
        if (natives.waypoint && asked("contract_waypoint") && A::IS_WAYPOINT_ACTIVE()) {
            const Vec3 w = A::_GET_WAYPOINT_COORDS();
            char line[100];
            std::snprintf(line, sizeof(line), "story_probe: P1's waypoint: %.1f %.1f %.1f", w.x, w.y, w.z);
            shvi::api()->log(line);
            if (finite(w) && std::hypot(w.x, w.y) > 1.0f && std::hypot(w.x, w.y) < 50000.0f) {
                place = known(l, w, true);
                from = "P1's waypoint";
            }
        }
        // The menu hides a mark, so one from a moment ago still counts. Once: the next contract is somewhere else.
        if (!place && markedMs_ && now - markedMs_ < 90000) place = known(l, marked_, false), from = "P2's mark", markedMs_ = 0;
        if (!place) place = l.places.pick(me.x, me.y, c_ ? std::optional<Place>(c_->at) : last_, static_cast<unsigned>(std::rand()));
        if (!place) return house.answer("Set a waypoint on the map first, or mark a place. Places with guards get in the book when you pass them", true);
        const std::string before = c_ ? c_->goal(hasHome_) : std::string();
        for (int tries = 0; tries < 12; ++tries) { // Another one is really another one, where the place has more to offer.
            c_ = coop_contract::make(*place, l.level, static_cast<unsigned>(std::rand()));
            if (c_->goal(hasHome_) != before) break;
        }
        fresh();
        blip_.remove();
        away_ = coop_contract::apart(me.x, me.y, place->x, place->y);
        showUntilMs_ = now + 15000;
        house.answer(c_->goal(hasHome_));
        char line[240];
        std::snprintf(line, sizeof(line), "story_probe: contract, level %d, at %s, %.0f m away: %s. Known there: %d guards, %d things, %d cars", c_->level, from, away_, c_->goal(hasHome_).c_str(), place->people, place->goods,
                      place->cars);
        shvi::api()->log(line);
    }
    static Place known(coop_contract::Ledger& l, Vec3 at, bool flat) {
        if (const auto* p = l.places.near(at.x, at.y)) return *p;
        Place p;
        p.x = at.x, p.y = at.y, p.z = at.z, p.flat = flat;
        return p;
    }

    struct Watched {
        Ref who{};
        std::array<coop_contract::Look, 2> looks{};
    };
    struct {
        Ref car{};
        std::size_t driver = 0;
        float health = 0.0f, kept = 1.0f;
        std::uint64_t model = 0;
    } taken_;
    struct {
        Ref pickup{};
        std::uint64_t atMs = 0;
        int dollars = 0;
    } paid_;
    std::optional<Contract> c_;
    std::optional<Place> last_, placeNear_;
    coop_contract::Order order_ = coop_contract::Order::None;
    PlaceBlip blip_{{"blip_style_objective", "blip_style_companion"}};
    std::vector<coop_contract::Spot> guards_;
    std::vector<Watched> watched_;
    std::vector<Ref> everMarked_, fallen_, lot_, ours_, haul_, bagged_;
    std::vector<std::uint32_t> groups_;
    std::vector<std::uint64_t> models_;
    Vec3 jobAt_{NAN, NAN, NAN}, marked_{};
    float away_ = INFINITY;
    bool on_ = false, hasHome_ = false, noticed_ = false, deadKnown_ = false, wasHome_ = false, backSaid_ = false;
    int others_ = 0, saidDown_ = 0, carried_ = 0, peopleHere_ = 0, lookLines_ = 0, groupLines_ = 0, modelLines_ = 0, placeLines_ = 0, payLines_ = 0;
    std::uint64_t startedMs_ = 0, markedMs_ = 0, marksMs_ = 0, peopleMs_ = 0, thingsMs_ = 0, sawMs_ = 0, toldMs_ = 0, nearMs_ = 0, sinceMs_ = 0, rideMs_ = 0, cardMs_ = 0, p1ShotMs_ = 0, showUntilMs_ = 0, payMs_ = 0;
};
