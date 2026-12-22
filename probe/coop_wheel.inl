// The engine side of coop_wheel.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_feel.inl.
class WheelSwap {
public:
    struct Natives {
        bool seats = false, put = false, slide = false, speed = false, count = false, drawable = false;
        bool ready() const { return seats && put && speed && count; }
    } natives;
    FirstSteps steps;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"swap_seats_first"}); }
    struct Frame {
        CloneSlot* p2;
        Ref player, car; // The car both of them sit in, or nothing.
        bool pressed, gas, hints, trialActive;
        std::string key;
        std::uint64_t now;
    };
    std::string toast;
    bool toastBad = false;
    // Pressed keys that meant this are not meant for anything else.
    bool busy() const { return swap_.busy(); }

    template <typename Begin>
    bool update(bool on, const Frame& f, ExclusiveDriverGuard& guard, const std::vector<CloneSlot>& clones, const Begin& begin) {
        if (!on || !natives.ready() || !f.p2 || !valid(f.car) || !A::DOES_ENTITY_EXIST(f.car)) {
            if (swap_.busy()) log("both of them are out of the car, changing seats is off", {});
            swap_.stop();
            car_ = {};
            return false;
        }
        if (!same(f.car, car_)) car_ = f.car, hintMs_ = f.now, swap_.stop();
        const auto s = look(f, clones);
        using Do = coop_wheel::Swap::Do;
        using Answer = coop_wheel::Swap::Answer;
        const bool could = !swap_.asked() && !swap_.busy() && s.back >= 1 && s.p1 == coop_wheel::kDriver && s.p2 == coop_wheel::kFront;
        if (could && f.hints && f.now - hintMs_ < 7000 && f.now >= f.p2->noticeUntilMs) show_notice(*f.p2, f.key + ": take the wheel", f.now), f.p2->noticeUntilMs = f.now + 400;
        bool used = false;
        if (f.pressed) {
            const auto answer = swap_.press(s, f.now);
            used = answer != Answer::No;
            if (answer == Answer::Asks) tell("P2 wants the wheel. P1, let go of the gas");
            else if (answer == Answer::Gives) tell("P2 gives P1 the wheel");
            else if (answer == Answer::Again) tell("Never mind the wheel");
            else if (answer == Answer::NoRoom) show_notice(*f.p2, "Changing seats needs a free back seat", f.now);
        }
        const auto what = swap_.update(s, f.now);
        CloneSlot& c = *f.p2;
        if (swap_.busy()) reserve(c, f);
        switch (what) {
            case Do::P2Back:
                steps.ready("swap_seats_first", false, begin); // Asked for by a player.
                if (steps.off("swap_seats_first")) {
                    swap_.stop();
                    show_notice(c, "Changing seats is off, the game closed with it last time", f.now);
                    break;
                }
                fromMs_ = f.now;
                fromSpeed_ = s.speed;
                if (!swap_.takes()) guard.release_for_vehicle(f.car);
                seat_clone(c, f.car, swap_.back(), f.now);
                c.passengerAimTask = {};
                reserve(c, f);
                break;
            case Do::SlideP1:
                guard.release_for_vehicle(f.car);
                if (natives.slide) A::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT(f.player, f.car, coop_wheel::kDriver);
                else A::SET_PED_INTO_VEHICLE(f.player, f.car, swap_.p1Goal());
                break;
            case Do::PutP1:
                log("P1 did not slide over by himself, so he is put there", s);
                A::SET_PED_INTO_VEHICLE(f.player, f.car, swap_.p1Goal());
                break;
            case Do::SeatP2:
                if (swap_.takes()) guard.claim_driver(f.car, c.actor);
                seat_clone(c, f.car, swap_.p2Goal(), f.now);
                break;
            case Do::Done:
                clear_clone_veh_target(c);
                if (swap_.takes()) c.recentDriverVeh = f.car, c.recentDriverUntilMs = f.now + 1200;
                else c.recentDriverVeh = {}, c.recentDriverUntilMs = 0;
                tell(swap_.takes() ? "P2 drives" : "P1 drives");
                char line[160];
                std::snprintf(line, sizeof(line), "story_probe: seats changed in %.1f s, %s drives now, %.0f km/h before and %.0f after", static_cast<double>(f.now - fromMs_) / 1000.0, swap_.takes() ? "P2" : "P1",
                              fromSpeed_ * 3.6f, s.speed * 3.6f);
                shvi::api()->log(line);
                break;
            case Do::NoAnswer:
                if (s.p1 != coop_wheel::kNowhere && s.p2 != coop_wheel::kNowhere) tell("P1 keeps the wheel");
                break;
            case Do::Stuck:
                log("changing seats got stuck", s);
                clear_clone_veh_target(c);
                toast = "That did not work. Get out and in again", toastBad = true;
                break;
            default: break;
        }
        return used;
    }

private:
    // Nobody else takes the empty wheel in the meantime, P1's own gas pedal included.
    void reserve(CloneSlot& c, const Frame& f) {
        if (!swap_.takes()) return;
        c.targetVeh = f.car;
        c.targetSeat = coop_wheel::kDriver;
        c.targetVehUntilMs = f.now + 600;
    }
    void tell(const char* words) { toast = words, toastBad = false; }
    coop_wheel::Seats look(const Frame& f, const std::vector<CloneSlot>& clones) const {
        coop_wheel::Seats s;
        const int count = std::clamp(A::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(f.car), 0, 8);
        for (int seat = coop_wheel::kDriver; seat < count; ++seat) {
            const Ref who = A::GET_PED_IN_VEHICLE_SEAT(f.car, seat);
            if (valid(who) && same(who, f.player)) s.p1 = seat;
            else if (valid(who) && same(who, f.p2->actor)) s.p2 = seat;
            else if (seat >= 1 && s.back < 1 && !valid(who) && !seat_reserved(f.car, seat, {}, clones, f.p2->actor, f.now)) s.back = seat;
        }
        s.gas = f.gas;
        s.speed = std::fabs(A::GET_ENTITY_SPEED(f.car));
        return s;
    }
    void log(const char* words, const coop_wheel::Seats& s) {
        if (lines_++ >= 20) return;
        char line[180];
        std::snprintf(line, sizeof(line), "story_probe: %s (P1 in seat %d, P2 in seat %d, %.0f km/h)", words, s.p1, s.p2, s.speed * 3.6f);
        shvi::api()->log(line);
    }

    coop_wheel::Swap swap_;
    Ref car_{};
    std::uint64_t hintMs_ = 0, fromMs_ = 0;
    float fromSpeed_ = 0.0f;
    int lines_ = 0;
};
