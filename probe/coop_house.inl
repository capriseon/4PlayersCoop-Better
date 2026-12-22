// The engine side of coop_house.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_crew.inl.

// Things that are new to the game, one by one. The first use of each waits until nothing else is on trial, so
// that a crash names the right one. Only that one is off afterwards, not the whole feature.
class FirstSteps {
public:
    void load(const std::filesystem::path& ini, std::initializer_list<const char*> names) {
        ini_ = ini;
        for (const auto* name : names) parts_.push_back({name, coop_setting_is(ini, name, "off"), false});
    }
    // The game closed during the first use of this. True when it is one of these.
    bool crashed(const std::string& name) {
        auto* p = find(name);
        if (!p) return false;
        p->off = true;
        save_coop_setting(ini_, name, "off");
        shvi::api()->log(("story_probe: the game closed while this was tried for the first time, so it is now off: " + name).c_str());
        return true;
    }
    void forgive() {
        for (auto& p : parts_)
            if (std::exchange(p.off, false)) save_coop_setting(ini_, p.name, "on");
    }
    bool off(const char* name) { return find(name) && find(name)->off; }
    bool waits(const char* name, bool trialActive) { return find(name) && !find(name)->off && !find(name)->tried && trialActive; }
    template <typename Begin>
    bool ready(const char* name, bool trialActive, const Begin& begin) {
        auto* p = find(name);
        if (!p || p->off || (!p->tried && trialActive)) return false;
        if (!std::exchange(p->tried, true)) {
            begin(p->name);
            shvi::api()->log((std::string("story_probe: first use of ") + p->name).c_str());
        }
        return true;
    }

private:
    struct Part {
        const char* name;
        bool off, tried;
    };
    Part* find(const std::string& name) {
        const auto it = std::find_if(parts_.begin(), parts_.end(), [&](const Part& p) { return name == p.name; });
        return it == parts_.end() ? nullptr : &*it;
    }
    std::vector<Part> parts_;
    std::filesystem::path ini_;
};

// A blip for a place. Tries the next look when the game does not know one.
struct PlaceBlip {
    std::vector<const char*> looks;
    std::int32_t handle = 0;
    std::size_t look = 0;
    std::uint64_t nextMs = 0;
    Vec3 at{};

    void remove() {
        if (!std::exchange(nextMs, 0) || !handle) return;
        std::int32_t cell[2]{handle, 0};
        if (A::DOES_BLIP_EXIST(handle)) A::REMOVE_BLIP(shvi_p2u(&cell));
        handle = 0;
    }
    void keep(Vec3 place, std::uint64_t now) {
        if (now < nextMs || look >= looks.size()) return;
        nextMs = now + 2000; // Loading a save clears the map, so look now and then.
        if (handle && A::DOES_BLIP_EXIST(handle)) {
            if (dist_sq(at, place) > 0.5f) A::SET_BLIP_COORDS(handle, place), at = place;
            return;
        }
        const auto made = A::BLIP_ADD_FOR_COORDS(joaat(looks[look]), place);
        const bool there = dispatched() && made && A::DOES_BLIP_EXIST(made);
        char line[120];
        std::snprintf(line, sizeof(line), "story_probe: blip %s: %s", looks[look], there ? "on the map" : "the map refused it");
        if (lines++ < 12) shvi::api()->log(line);
        handle = there ? made : 0;
        at = place;
        if (!there) ++look;
    }
    int lines = 0;
};

struct HouseNatives {
    bool blips = false, heal = false, most = false, wanted = false, clear = false, clock = false, hours = false, fix = false, dirt = false, carHealth = false, combat = false,
         using_ = false, dead = false, groups = false, armed = false, human = false, riding = false, waypoint = false;
    bool ammoByType = false, bestAmmo = false, refill = false, readAmmo = false; // Ammo.
    bool hasWeapon = false, current = false, best = false, held = false, group = false;
};

struct HouseFrame {
    const CrewFrame& crew;
    bool house = false, contracts = false; // Switched on.
    bool menuOpen = false, trialActive = false;
    int wanted = 0;
    const coop_marks::Board& marks;
    const coop_tactics::Raid& raid;
    const coop_tactics::Ping& ping;
};

class House {
public:
    HouseNatives natives{};
    coop_house::Book book;
    FirstSteps steps;
    std::string toast;
    bool toastBad = false;
    std::optional<coop_menu::Command> command; // P2 puts on what he wore last time.

    void load(const std::filesystem::path& ini, Crew& crew) {
        file_ = ini.parent_path() / "coop_house.txt";
        std::ifstream in(file_);
        book = coop_house::Book::read(in);
        crew.jobsWon = book.carried;
        crew.race.wins = book.races;
        steps.load(ini, {"house_blip", "house_ammo", "house_police", "house_clock", "house_car", "house_look", "house_waypoint", "house_people"});
        char line[200];
        std::snprintf(line, sizeof(line), "story_probe: the book: safe house %s, %d jobs, %zu guns, $%d waiting, contract level %d, %zu places", book.home ? "yes" : "no", book.jobs,
                      book.guns.size(), book.waiting, book.level, book.places.all().size());
        shvi::api()->log(line);
    }
    // From the menu. Done with the next step of the game.
    void order(coop_house::Order o) {
        order_ = o;
        static constexpr const char* names[]{"nothing", "make it ours", "give it up", "show the board", "wait for the dark", "wait for the morning", "a contract", "drop the contract"};
        char line[80];
        std::snprintf(line, sizeof(line), "story_probe: safe house menu: %s", names[std::min<std::size_t>(static_cast<std::size_t>(o), 7)]);
        if (orderLines_++ < 40) shvi::api()->log(line);
    }
    bool home() const { return visit_.home; }

    template <typename Begin>
    void update(const HouseFrame& f, std::vector<CloneSlot>& clones, Crew& crew, Holdups& holdups, const Begin& begin) {
        const auto now = f.crew.now;
        if ((f.house && !wasHouse_ && started_) || (f.contracts && !wasContracts_ && started_)) steps.forgive(); // Switched on by hand: try it all again.
        wasHouse_ = f.house, wasContracts_ = f.contracts;
        if (!std::exchange(started_, true)) startedMs_ = now;
        const auto first = [&](const char* name) { return steps.ready(name, f.trialActive, begin); };
        follow_job(f, crew);
        if (f.house) live(f, clones, holdups, first);
        else homeBlip_.remove(), visit_ = {}, low_ = {}, nap_ = {};
        const auto o = order_;
        // What a player asks for does not wait for its turn.
        if (o != coop_house::Order::None) obey(f, [&](const char* name) { return steps.ready(name, false, begin); });
        watch_pickup(holdups, now);
        if (dirty_ && now - savedMs_ > 1500) save(now);
        if (!f.menuOpen) next_words(now); // Behind the menu nobody would see it.
    }

    coop_house::Shown shown(const HouseFrame* = nullptr) const {
        coop_house::Shown s;
        s.house = wasHouse_;
        s.contracts = false;
        s.settled = book.home.has_value();
        s.home = visit_.home;
        if (book.waiting) s.waiting = coop_house::money(book.waiting);
        s.places = static_cast<int>(book.places.all().size());
        return s;
    }

    // --- Drawing --------------------------------------------------------------------------------------------------
    // Where home is, in the picture of the one who stands at `from`. Inside screen_coord's current view.
    void draw_world(shvi::ui::DrawList& out, Vec3 from, bool aiming) const {
        if (!wasHouse_ || !book.home || visit_.home || !finite(from)) return;
        const Vec3 at{book.home->x, book.home->y, book.home->z};
        const float d = std::sqrt(dist_sq(at, from));
        if (d > coop_house::Visit::kRoom && d < 150.0f) sign(out, at, "Home", d, coop_style::pink, aiming);
    }
    template <typename Add>
    void compass(const Add& add) const {
        if (wasHouse_ && book.home && !visit_.home) add(Vec3{book.home->x, book.home->y, book.home->z}, coop_style::pink, std::string("Home"));
    }
    // On top of one half, or of the whole screen when there is one picture.
    void draw(shvi::ui::DrawList& out, const coop_split::Rect& place, std::uint64_t now, bool cardShown) const {
        namespace look = coop_style;
        const float dark = nap_.dark(now);
        if (now < boardUntilMs_ && !cardShown && dark < 0.5f) board(out, place, static_cast<float>(boardUntilMs_ - now) / 400.0f);
        if (const int left = low_.left(now); left && now - low_.sinceMs > 800) {
            char words[48];
            std::snprintf(words, sizeof(words), "Lie low: %d s", left);
            look::Painter{out}.pill(words, place.x + place.w * 0.5f, place.y + place.h * 0.115f, 0.30f, look::blue);
        }
        if (dark > 0.0f) {
            const look::Painter paint{out, dark};
            paint.rect(place.x, place.y, place.w, place.h, {4, 3, 8, 255});
            paint.words(nap_.hour == coop_house::kDarkHour ? "Waiting for the dark" : "Good morning", place.x + place.w * 0.5f, place.y + place.h * 0.5f, 0.46f, look::white, look::font::Bold,
                        look::Align::Center);
        }
    }

private:
    using Order = coop_house::Order;

    // Several things happen on coming home, and each message gets its time.
    void say(std::string words, bool bad = false) {
        if (said_.size() < 6) said_.push_back({std::move(words), bad});
    }
    // What a player asked for in the menu gets its answer at once.
    void answer(std::string words, bool bad = false) {
        said_.clear();
        saidMs_ = 0;
        say(std::move(words), bad);
    }
    void next_words(std::uint64_t now) {
        if (said_.empty() || !toast.empty() || (saidMs_ && now - saidMs_ < 2300)) return;
        toast = said_.front().first;
        toastBad = said_.front().second;
        said_.erase(said_.begin());
        saidMs_ = now;
    }
    void changed() { dirty_ = true; }
    void save(std::uint64_t now) {
        dirty_ = false;
        savedMs_ = now;
        if (!coop_input::SavePreferences(file_, book.write()) && saveLines_++ < 3) shvi::api()->log("story_probe: could not save coop_house.txt");
    }

    // How jobs went goes into the book, with where they were.
    void follow_job(const HouseFrame& f, const Crew& crew) {
        const auto now = f.crew.now;
        if (!f.marks.marks().empty() && now - markedMs_ > 250) {
            markedMs_ = now;
            Vec3 sum{};
            int n = 0;
            for (const auto& m : f.marks.marks()) {
                const Vec3 at = A::GET_ENTITY_COORDS(Ref{m.lo, m.hi}, true);
                if (finite(at)) sum.x += at.x, sum.y += at.y, sum.z += at.z, ++n;
            }
            if (n) jobAt_ = {sum.x / n, sum.y / n, sum.z / n};
        }
        if (crew.card && crew.cardUntilMs != cardMs_) {
            cardMs_ = crew.cardUntilMs;
            const auto& r = *crew.card;
            book.job(r);
            if (finite(jobAt_)) book.places.did(jobAt_.x, jobAt_.y, jobAt_.z, r.sides[0].kills + r.sides[1].kills + r.tied, r.grade);
            changed();
        }
        if (book.carried != crew.jobsWon || book.races != crew.race.wins) book.carried = crew.jobsWon, book.races = crew.race.wins, changed();
    }

    // Is anybody near them after them?
    bool chased(const HouseFrame& f) {
        const auto now = f.crew.now;
        if (now - chasedMs_ < 700) return chased_;
        chasedMs_ = now;
        chased_ = false;
        if (!natives.combat) return false;
        std::array<Ref, 128> peds{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size())), static_cast<int>(peds.size()));
        for (int i = 0; i < n && !chased_; ++i) {
            const Ref p = peds[static_cast<std::size_t>(i)];
            if (!valid(p) || same(p, f.crew.player) || (f.crew.p2 && same(p, f.crew.p2->actor)) || !A::DOES_ENTITY_EXIST(p) || (natives.dead && A::IS_ENTITY_DEAD(p))) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at) || !finite(f.crew.p1At) || dist_sq(at, f.crew.p1At) > 60.0f * 60.0f) continue;
            chased_ = A::IS_PED_IN_COMBAT(p, f.crew.player) || (f.crew.p2 && A::IS_PED_IN_COMBAT(p, f.crew.p2->actor));
        }
        return chased_;
    }
    bool together(const HouseFrame& f, float reach) const {
        return f.crew.p2 && finite(f.crew.p1At) && finite(f.crew.p2At) && !f.crew.p1Riding && !f.crew.p2Riding && !f.crew.p1Down && dist_sq(f.crew.p1At, f.crew.p2At) < reach * reach;
    }

    template <typename First>
    void live(const HouseFrame& f, std::vector<CloneSlot>& clones, Holdups& holdups, const First& first) {
        const auto now = f.crew.now;
        const auto& c = f.crew;
        // The car they came in.
        if (natives.using_ && now - carMs_ > 500) {
            carMs_ = now;
            Ref car{};
            if (c.p1Riding && valid(c.player)) car = A::GET_VEHICLE_PED_IS_USING(c.player, false);
            else if (c.p2 && c.p2Riding) car = A::GET_VEHICLE_PED_IS_USING(c.p2->actor, false);
            if (valid(car)) car_ = car;
        }
        if (!book.home) {
            homeBlip_.remove();
            return;
        }
        const auto& s = *book.home;
        const Vec3 at{s.x, s.y, s.z};
        if (natives.blips && c.p1Player && now - startedMs_ > 15000 && first("house_blip")) homeBlip_.keep(at, now);
        using Visit = coop_house::Visit;
        const auto in = [&](Vec3 p, float reach) { return Visit::within(s, p.x, p.y, p.z, reach); };
        const bool inside = c.p2 && !c.p1Riding && !c.p2Riding && !c.p1Down && in(c.p1At, Visit::kRoom) && in(c.p2At, Visit::kRoom);
        const bool about = c.p2 && !c.p1Down && in(c.p1At, Visit::kYard) && in(c.p2At, Visit::kYard);
        const auto news = visit_.update(inside, about, now);
        if (news == Visit::News::Arrived) arrive(f);
        else if (news == Visit::News::Left) leave(f);

        const bool trouble = (visit_.home || f.wanted > 0) && chased(f);
        if (natives.wanted && natives.clear) lie_low(f, trouble, first);
        if (nap_.running(now)) nap(f);
        if (!visit_.home) return;
        if (!trouble) {
            if (now - restMs_ > 500) {
                restMs_ = now;
                rest(c.player, 0);
                if (c.p2) rest(c.p2->actor, 1);
            }
            if (!stocked_ && now - visit_.sinceMs > 900 && natives.ammoByType && natives.bestAmmo && first("house_ammo")) stock(f, clones);
            if (!mended_ && now - visit_.sinceMs > 1500) mend(f, at, first);
        }
        if (c.p2) dress(*c.p2, now, first);
        if (book.waiting > 0 && c.p1Calm && !c.p1Riding && now - visit_.sinceMs > 1800 && now - paidMs_ > 5000) {
            paidMs_ = now;
            if (pay(holdups, c.p1At, book.waiting, now)) book.waiting = 0, save(now);
        }
    }

    void arrive(const HouseFrame& f) {
        const auto now = f.crew.now;
        ++visits_;
        stocked_ = leftMs_ && now - leftMs_ < 180000;
        mended_ = false;
        restedFrom_ = {-1, -1};
        boardUntilMs_ = now + 9000;
        // P2's guns: what he has goes in the book, and what the book has goes to him.
        int back = 0;
        if (auto* p2 = f.crew.p2) {
            const auto had = p2->arsenal;
            for (const auto gun : book.guns) {
                if (std::any_of(had.begin(), had.end(), [&](const auto& item) { return item.weaponHash == gun; })) continue;
                remember_arsenal_weapon(*p2, gun, loadout_for_weapon_group(gun, natives.group));
                back += p2->arsenal.size() > had.size() + static_cast<std::size_t>(back);
            }
            for (const auto& item : p2->arsenal)
                if (book.keep_gun(item.weaponHash)) changed();
        }
        if (back) say("Home. P2 has " + std::to_string(back) + (back == 1 ? " gun back" : " guns back"));
        else say(f.wanted > 0 ? "Home. Stay inside until they give up" : "Home");
        const auto mine = hunger_of(f.crew.player, natives.most), his = hunger_of(f.crew.p2->actor, natives.most);
        char line[200];
        std::snprintf(line, sizeof(line), "story_probe: home, visit %d: health P1 %d of %d, P2 %d of %d, wanted %d, %d guns given back", visits_, mine.health, mine.most, his.health, his.most,
                      f.wanted, back);
        shvi::api()->log(line);
    }
    void leave(const HouseFrame& f) {
        leftMs_ = f.crew.now;
        for (std::size_t who = 0; who < 2; ++who) {
            const Ref ped = who ? (f.crew.p2 ? f.crew.p2->actor : Ref{}) : f.crew.player;
            if (restedFrom_[who] < 0 || !valid(ped)) continue;
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: rested at home: P%zu went from %d to %d health", who + 1, restedFrom_[who], A::GET_ENTITY_HEALTH(ped));
            shvi::api()->log(line);
        }
        if (f.crew.p2)
            for (const auto& item : f.crew.p2->arsenal)
                if (book.keep_gun(item.weaponHash)) changed();
    }
    void rest(Ref ped, std::size_t who) {
        if (!natives.heal || !valid(ped)) return;
        const auto body = hunger_of(ped, natives.most);
        const auto better = coop_house::rested(body.health, body.most);
        if (!better) return;
        if (restedFrom_[who] < 0) restedFrom_[who] = body.health;
        A::SET_ENTITY_HEALTH(ped, *better, Ref{}, false, false);
    }
    // Full pockets for both, once per visit.
    void stock(const HouseFrame& f, std::vector<CloneSlot>& clones) {
        stocked_ = true;
        const auto fill = [&](Ref ped, const std::vector<std::uint32_t>& guns, const char* who) {
            int full = 0;
            for (const auto gun : guns) {
                const auto type = natives.readAmmo ? A::GET_PED_AMMO_TYPE_FROM_WEAPON(ped, gun) : 0;
                const int before = type ? A::GET_PED_AMMO_BY_TYPE(ped, type) : -1;
                grant_ammo_to_ped(ped, gun, natives.ammoByType, natives.bestAmmo, false);
                const int after = type ? A::GET_PED_AMMO_BY_TYPE(ped, type) : -1;
                full += after > before;
                if (ammoLines_++ >= 24) continue;
                char line[140];
                std::snprintf(line, sizeof(line), "story_probe: ammo at home: %s %s %d -> %d", who, weapon_display_name(gun), before, after);
                shvi::api()->log(line);
            }
            return full;
        };
        int full = 0;
        if (valid(f.crew.player)) full += fill(f.crew.player, collect_ped_weapons(f.crew.player, natives.hasWeapon, natives.current, natives.best, natives.held), "P1");
        for (auto& c : clones) {
            if (!f.crew.p2 || !same(c.actor, f.crew.p2->actor)) continue;
            std::vector<std::uint32_t> guns;
            for (const auto& item : c.arsenal) guns.push_back(item.weaponHash);
            full += fill(c.actor, guns, "P2");
        }
        if (full) say("Ammo is full again");
    }
    template <typename First>
    void mend(const HouseFrame& f, Vec3 at, const First& first) {
        if (!natives.fix || !natives.carHealth || !valid(car_) || !A::DOES_ENTITY_EXIST(car_)) {
            mended_ = true;
            return;
        }
        const Vec3 there = A::GET_ENTITY_COORDS(car_, true);
        const float engine = A::GET_VEHICLE_ENGINE_HEALTH(car_), body = A::GET_VEHICLE_BODY_HEALTH(car_);
        if (!finite(there) || dist_sq(there, at) > 35.0f * 35.0f || (natives.dead && A::IS_ENTITY_DEAD(car_)) || !(engine > 0.0f) || (engine > 985.0f && body > 985.0f)) {
            mended_ = true;
            return;
        }
        if (!first("house_car")) return;
        mended_ = true;
        A::SET_VEHICLE_FIXED(car_);
        if (natives.dirt) A::SET_VEHICLE_DIRT_LEVEL(car_, 0.0f);
        char line[140];
        std::snprintf(line, sizeof(line), "story_probe: the car at home: engine %.0f -> %.0f, body %.0f -> %.0f", engine, A::GET_VEHICLE_ENGINE_HEALTH(car_), body, A::GET_VEHICLE_BODY_HEALTH(car_));
        shvi::api()->log(line);
        say("Your car is fixed");
        (void)f;
    }
    // P2 looks as he did last time. After that the book follows him.
    template <typename First>
    void dress(const CloneSlot& c, std::uint64_t now, const First& first) {
        const auto known = [](const std::string& name) {
            const auto it = std::find_if(std::begin(kStorySkins), std::end(kStorySkins), [&](const auto& def) { return name == def.name; });
            return it == std::end(kStorySkins) ? std::uint32_t{0} : it->hash;
        };
        if (!dressed_) {
            if (book.look.empty() || c.usesNpcAppearance || c.characterName == book.look || !known(book.look)) {
                dressed_ = true;
            } else if (!steps.off("house_look") && first("house_look")) {
                dressed_ = true;
                dressMs_ = now;
                command = coop_menu::Command{coop_menu::Operation::SetCloneCharacter, c.slotId, -1, known(book.look)};
                shvi::api()->log(("story_probe: P2 becomes " + book.look + " again").c_str());
            } else if (steps.off("house_look")) {
                dressed_ = true;
            }
            return;
        }
        if (dressMs_ && now - dressMs_ < 20000) return; // Changing takes a moment.
        if (c.usesNpcAppearance) return;                 // Borrowed from somebody in the street. That cannot be found again.
        const bool chosen = c.customModelKey != 0 || valid(c.persChar); // The usual one goes by who P1 is.
        const std::string look = chosen && known(c.characterName) ? c.characterName : std::string();
        if (look != book.look) book.look = look, changed();
    }
    template <typename First>
    void lie_low(const HouseFrame& f, bool trouble, const First& first) {
        const auto now = f.crew.now;
        if (cleared_.atMs && now - cleared_.atMs > 2500) {
            cleared_.atMs = 0;
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: lying low: the wanted level went from %d to %d", cleared_.from, f.wanted);
            shvi::api()->log(line);
            if (f.wanted >= cleared_.from) ++refusals_;
        }
        if (refusals_ >= 3 || steps.off("house_police")) {
            low_ = {};
            return;
        }
        if (visit_.home && f.wanted > 0 && steps.waits("house_police", f.trialActive)) return;
        if (!low_.update(visit_.home, f.wanted, trouble, now) || !first("house_police")) return;
        cleared_ = {now, f.wanted};
        A::CLEAR_PLAYER_WANTED_LEVEL(f.crew.player);
        say("They gave up looking for you");
    }
    void nap(const HouseFrame& f) {
        if (!nap_.due(f.crew.now)) return;
        const int hour = A::GET_CLOCK_HOURS(), minute = A::GET_CLOCK_MINUTES();
        A::SET_CLOCK_TIME(nap_.hour, 0, 0, false);
        for (const Ref ped : {f.crew.player, f.crew.p2 ? f.crew.p2->actor : Ref{}}) {
            if (!natives.heal || !valid(ped)) continue;
            const auto body = hunger_of(ped, natives.most);
            if (body.health > 0 && body.health < body.most) A::SET_ENTITY_HEALTH(ped, body.most, Ref{}, false, false);
        }
        char line[120];
        std::snprintf(line, sizeof(line), "story_probe: the clock went from %d:%02d to %d:%02d", hour, minute, A::GET_CLOCK_HOURS(), A::GET_CLOCK_MINUTES());
        shvi::api()->log(line);
        clockMs_ = f.crew.now + 15000;
    }

    template <typename First>
    void obey(const HouseFrame& f, const First& asked) {
        const auto now = f.crew.now;
        const auto done = [&] { order_ = Order::None; };
        switch (order_) {
            case Order::Settle: {
                done();
                if (!together(f, 8.0f)) return answer("Stand together on foot first", true);
                if (f.wanted > 0 || chased(f)) return answer("Not while they are after you", true);
                const bool moved = book.home.has_value();
                const Vec3 at = f.crew.p1At;
                homeBlip_.remove();
                homeBlip_.look = 0;
                book.home = coop_house::Spot{at.x, at.y, at.z};
                visit_ = {};
                save(now);
                answer(moved ? "This is your safe house now" : "Your safe house. Come back here together");
                char line[120];
                std::snprintf(line, sizeof(line), "story_probe: safe house at %.1f %.1f %.1f, the two are %.1f m apart", at.x, at.y, at.z, std::sqrt(dist_sq(at, f.crew.p2At)));
                shvi::api()->log(line);
                return;
            }
            case Order::Forget:
                done();
                book.home.reset();
                visit_ = {};
                homeBlip_.remove();
                save(now);
                return answer("The safe house is given up");
            case Order::Board:
                done();
                boardUntilMs_ = now + 12000;
                return;
            case Order::Dark:
            case Order::Morning: {
                if (!f.house || !book.home || !visit_.home) return done(), answer("Both of you have to be at home", true);
                if (f.wanted > 0 || chased(f)) return done(), answer("Not while they are after you", true);
                if (!natives.clock || !natives.hours || steps.off("house_clock")) return done(), answer("The clock cannot be changed in this game", true);
                asked("house_clock");
                nap_.start(order_ == Order::Dark ? coop_house::kDarkHour : coop_house::kMorningHour, now);
                boardUntilMs_ = 0;
                return done();
            }
            default: return done();
        }
    }

    bool pay(Holdups& holdups, Vec3 at, int dollars, std::uint64_t now) {
        const bool made = holdups.pay(at, dollars);
        if (payLines_++ < 20) {
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: paying $%d at P1's feet: %s", dollars, made ? "made" : "no way to pay, it stays in the book");
            shvi::api()->log(line);
        }
        if (!made) return false;
        book.earned += dollars;
        paid_ = {holdups.lastPaid, now, dollars};
        say("Your money, P1: " + coop_house::money(dollars));
        return true;
    }
    void watch_pickup(const Holdups&, std::uint64_t now) {
        if (now >= clockMs_ && std::exchange(clockMs_, UINT64_MAX) != UINT64_MAX) {
            char line[100];
            std::snprintf(line, sizeof(line), "story_probe: 15 seconds later the clock says %d:%02d", A::GET_CLOCK_HOURS(), A::GET_CLOCK_MINUTES());
            shvi::api()->log(line);
        }
        if (!valid(paid_.pickup) || now - paid_.atMs < 500) return;
        const bool there = A::DOES_PICKUP_EXIST(paid_.pickup);
        if (there && now - paid_.atMs < 15000) return;
        char line[120];
        std::snprintf(line, sizeof(line), there ? "story_probe: the $%d still lie there after 15 seconds" : "story_probe: the $%d were taken after %.1f s", paid_.dollars,
                      static_cast<double>(now - paid_.atMs) / 1000.0);
        shvi::api()->log(line);
        paid_ = {};
    }

    static void sign(shvi::ui::DrawList& out, Vec3 at, const std::string& name, float d, shvi::ui::Color ink, bool aiming) {
        float sx = 0.0f, sy = 0.0f;
        if (!screen_coord(Vec3{at.x, at.y, at.z + 1.6f}, shvi_p2u(&sx), shvi_p2u(&sy)) || !(sx > 0.0f && sx < 1.0f && sy > 0.0f && sy < 1.0f)) return;
        if (aiming && std::hypot((sx - 0.5f) * 1.78f, sy - 0.5f) < 0.08f) return; // Never over the crosshair.
        const coop_style::Painter paint{out};
        for (int row = -2; row <= 2; ++row) {
            const float wide = 0.0034f * static_cast<float>(5 - 2 * std::abs(row)) / coop_style::kAspect;
            paint.rect(sx - wide * 0.5f, sy + 0.0034f * static_cast<float>(row), wide, 0.0034f, ink);
        }
        paint.shadowed(name + "  " + coop_house::distance(d), sx, sy + 0.021f, 0.25f, coop_style::white);
    }

    void board(shvi::ui::DrawList& out, const coop_split::Rect& place, float strength) const {
        namespace look = coop_style;
        const look::Painter paint{out, std::min(1.0f, strength)};
        struct Row {
            std::string name, value;
            shvi::ui::Color ink = look::white;
        };
        std::vector<Row> rows;
        char words[96];
        if (book.jobs) {
            std::snprintf(words, sizeof(words), "%d, %d of them unseen%s%c", book.jobs, book.unseen, book.best ? ", best " : "", book.best ? book.best : ' ');
            rows.push_back({"Jobs", words});
            const auto& l = book.last;
            std::snprintf(words, sizeof(words), "%c, %d down in %d:%02d%s", l.grade ? l.grade : '-', l.people, l.seconds / 60, l.seconds % 60, l.noticed ? "" : ", unseen");
            rows.push_back({"The last one", words, l.grade == 'S' ? look::orange : l.grade == 'A' ? look::good : look::white});
        } else {
            rows.push_back({"Jobs", "None yet. Mark two or more people"});
        }
        std::snprintf(words, sizeof(words), "P1  %d : %d  P2", book.carried[0], book.carried[1]);
        rows.push_back({"Who carried", words});
        std::snprintf(words, sizeof(words), "P1  %d : %d  P2", book.races[0], book.races[1]);
        rows.push_back({"Races", words});
        rows.push_back({"P2's guns", std::to_string(book.guns.size())});
        if (book.earned || book.waiting) rows.push_back({"Made together", coop_house::money(book.earned) + (book.waiting ? "  +  " + coop_house::money(book.waiting) + " waiting" : ""), look::good});
        constexpr float width = 0.300f, line = 0.0225f;
        const float height = 0.062f + line * static_cast<float>(rows.size());
        const float left = place.x + (place.w - width) * 0.5f, top = place.y + std::max(0.04f, place.h * 0.27f);
        paint.round(left - 0.0008f, top - 0.0014f, width + 0.0016f, height + 0.0028f, 0.0180f, {255, 255, 255, 40}, {255, 255, 255, 12}, 6);
        paint.round(left, top, width, height, 0.0166f, {40, 22, 50, 238}, {13, 10, 21, 238}, 6);
        paint.sunset(left + 0.010f, top + 0.040f, width - 0.020f, 0.0022f, look::pink, look::orange, 20);
        paint.words("SAFE HOUSE", left + 0.014f, top + 0.021f, 0.36f, look::white, look::font::Bold);
        if (natives.hours) {
            std::snprintf(words, sizeof(words), "%d:%02d", A::GET_CLOCK_HOURS(), A::GET_CLOCK_MINUTES());
            paint.words(words, left + width - 0.014f, top + 0.021f, 0.30f, look::soft, look::font::Bold, look::Align::Right);
        }
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const float y = top + 0.058f + line * static_cast<float>(i);
            paint.words(rows[i].name, left + 0.014f, y, 0.27f, look::soft);
            paint.words(rows[i].value, left + width - 0.014f, y, 0.28f, rows[i].ink, look::font::Bold, look::Align::Right);
        }
    }

    std::filesystem::path file_;
    Order order_ = Order::None;
    std::vector<std::pair<std::string, bool>> said_;
    std::uint64_t saidMs_ = 0;
    coop_house::Visit visit_;
    coop_house::LieLow low_;
    coop_house::Nap nap_;
    PlaceBlip homeBlip_{{"blip_style_friendly", "blip_style_companion", "blip_style_neutral"}};
    bool started_ = false, wasHouse_ = false, wasContracts_ = false, dirty_ = false, chased_ = false, stocked_ = false, mended_ = false, dressed_ = false;
    std::uint64_t startedMs_ = 0, savedMs_ = 0, markedMs_ = 0, cardMs_ = 0, chasedMs_ = 0, carMs_ = 0, restMs_ = 0, leftMs_ = 0, paidMs_ = 0, dressMs_ = 0, boardUntilMs_ = 0,
                  clockMs_ = UINT64_MAX;
    Vec3 jobAt_{NAN, NAN, NAN};
    Ref car_{};
    std::array<int, 2> restedFrom_{-1, -1};
    int visits_ = 0, refusals_ = 0, saveLines_ = 0, ammoLines_ = 0, payLines_ = 0, orderLines_ = 0;
    struct {
        std::uint64_t atMs = 0;
        int from = 0;
    } cleared_;
    struct {
        Ref pickup{};
        std::uint64_t atMs = 0;
        int dollars = 0;
    } paid_;
};
