// The engine side of coop_decoy.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_breach.inl.
// The names of the two alarm requests are a good guess of the native database, no more. So nobody is sent to look
// before the game itself says that an alarm is on.
class CarDecoy {
public:
    struct Natives {
        bool alarm = false, check = false, engine = false, keep = false, seats = false, sight = false, drawable = false, dead = false;
        bool alarms() const { return alarm && check; }
    } natives;
    FirstSteps steps;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"decoy_alarm", "decoy_engine"}); }
    struct Frame {
        CloneSlot* p2;
        Ref player;
        Vec3 at;
        coop_split::View eye; // What P2 sees.
        bool pressed, riding, live, wanted; // Wanted: worth a hint, because there are people to lure.
        std::string key;
        std::uint64_t now;
    };
    // Where the noise is, on the moment it starts. `used` is set when the key meant a car.
    template <typename Begin>
    std::optional<Vec3> update(bool on, const Frame& f, bool& used, const Begin& begin) {
        using Do = coop_decoy::Decoy::Do;
        if (valid(car_) && !A::DOES_ENTITY_EXIST(car_)) car_ = {}, decoy_.end(f.now);
        if (valid(car_)) {
            switch (decoy_.update(f.now)) {
                case Do::CheckAlarm: {
                    // Only a change means something: one that was "on" all along may be another question altogether.
                    const bool says = A::IS_VEHICLE_ALARM_ACTIVATED(car_) && dispatched(), rings = says && !before_;
                    char line[140];
                    std::snprintf(line, sizeof(line), "story_probe: decoy: the game says the car's alarm is %s (before: %s)", says ? "on" : "off", before_ ? "on" : "off");
                    if (lines_++ < 20) shvi::api()->log(line);
                    const auto next = decoy_.heard(rings, f.now);
                    if (next == Do::StartEngine) return start(f, begin);
                    if (next == Do::AlarmOff) {
                        A::SET_VEHICLE_ALARM(car_, false);
                        car_ = {};
                        if (f.p2) show_notice(*f.p2, "No alarm on that one. Go up to it and start it", f.now);
                        return {};
                    }
                    if (f.p2) show_notice(*f.p2, "Its alarm goes off", f.now);
                    return A::GET_ENTITY_COORDS(car_, true);
                }
                case Do::AlarmOff:
                    A::SET_VEHICLE_ALARM(car_, false);
                    car_ = {};
                    break;
                case Do::EngineOff:
                    if (!valid(driver())) quiet();
                    car_ = {};
                    break;
                default: break;
            }
            // Somebody drives off with it.
            if (valid(car_) && decoy_.noise() && valid(driver())) decoy_.end(f.now), car_ = {};
        }
        if (!on || !f.p2 || f.riding || !f.live || !finite(f.at) || !decoy_.ready(f.now)) return {};
        const bool alarms = natives.alarms() && !steps.off("decoy_alarm"), engines = natives.engine && !steps.off("decoy_engine");
        if (!alarms && !engines) return {};
        if (!f.pressed && (!f.wanted || f.now - lookedMs_ < 300)) {
            if (f.wanted && valid(offer_) && f.now - lookedMs_ < 300) hint(f);
            return {};
        }
        lookedMs_ = f.now;
        float away = 0.0f;
        const Ref car = find(f, alarms, engines, away);
        offer_ = car;
        if (!valid(car)) return {};
        if (!f.pressed) {
            hint(f);
            return {};
        }
        const auto what = decoy_.press(away, alarms, engines, f.now);
        if (what == Do::Nothing) return {};
        used = true;
        car_ = car;
        if (what == Do::StartEngine) return start(f, begin);
        steps.ready("decoy_alarm", false, begin); // P2 asked for it.
        before_ = A::IS_VEHICLE_ALARM_ACTIVATED(car);
        A::SET_VEHICLE_ALARM(car, true);
        return {};
    }

private:
    Ref driver() const { return natives.seats ? A::GET_PED_IN_VEHICLE_SEAT(car_, -1) : Ref{}; }
    void hint(const Frame& f) {
        if (f.now < f.p2->noticeUntilMs) return;
        show_notice(*f.p2, f.key + ": make this car go off", f.now);
        f.p2->noticeUntilMs = f.now + 400;
    }
    template <typename Begin>
    std::optional<Vec3> start(const Frame& f, const Begin& begin) {
        steps.ready("decoy_engine", false, begin);
        A::SET_VEHICLE_ENGINE_ON(car_, true, true, false);
        if (natives.keep) A::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(car_, true);
        if (f.p2) show_notice(*f.p2, "The engine runs. Get out of sight", f.now);
        if (lines_++ < 20) shvi::api()->log("story_probe: decoy: P2 started a parked car");
        return A::GET_ENTITY_COORDS(car_, true);
    }
    void quiet() {
        if (natives.keep) A::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(car_, false);
        A::SET_VEHICLE_ENGINE_ON(car_, false, true, false);
    }
    // The car beside him, or the one he looks at.
    Ref find(const Frame& f, bool alarms, bool engines, float& away) const {
        std::array<Ref, 128> cars{};
        const int n = std::clamp(shvi::world_get_all(SHVI_ENTITY_VEHICLE, cars.data(), static_cast<int>(cars.size())), 0, static_cast<int>(cars.size()));
        Ref best{};
        float rank = 1e9f;
        for (int i = 0; i < n; ++i) {
            const Ref car = cars[static_cast<std::size_t>(i)];
            if (!valid(car) || !A::DOES_ENTITY_EXIST(car)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(car, true);
            const float d = finite(at) ? std::sqrt(dist_sq(at, f.at)) : 1e9f;
            if (!decoy_.can(d, alarms, engines) || !natives.drawable || !A::DOES_ENTITY_HAVE_DRAWABLE(car) || (natives.dead && A::IS_ENTITY_DEAD(car))) continue;
            const bool beside = d < coop_decoy::Decoy::kBeside;
            const float off = coop_decoy::off_middle(at.x - f.eye.position.x, at.y - f.eye.position.y, at.z - f.eye.position.z, f.eye.forward.x, f.eye.forward.y, f.eye.forward.z);
            if (!beside && off > 1.6f) continue;
            const float mine = beside ? d * 0.1f : 1.0f + off;
            if (mine >= rank || (natives.seats && valid(A::GET_PED_IN_VEHICLE_SEAT(car, -1))) || A::GET_ENTITY_SPEED(car) > 0.5f ||
                (!beside && natives.sight && !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(f.p2->actor, car, true, true))) continue;
            rank = mine, best = car, away = d;
        }
        return best;
    }

    coop_decoy::Decoy decoy_;
    Ref car_{}, offer_{};
    bool before_ = false;
    std::uint64_t lookedMs_ = 0;
    int lines_ = 0;
};
