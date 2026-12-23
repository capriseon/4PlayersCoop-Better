// The engine side of coop_down.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_crime.inl.
class Downed {
public:
    struct Natives {
        bool health = false, most = false, set = false, invincible = false, knockOut = false, ragdoll = false, clear = false, dead = false, ignore = false, setMost = false, leave = false, controls = false;
        bool ready() const { return health && set && invincible && knockOut && dead; }
    } natives;
    FirstSteps steps;
    std::array<coop_down::Fall, 2> falls;
    std::string toast;
    bool toastBad = false;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"get_up_p2", "get_up_p1", "get_up_floor"}); }
    struct Frame {
        std::array<Ref, 2> who;
        std::array<Vec3, 2> at;
        std::array<bool, 2> riding;
        // On: the switch. Live: both have their picture and play. Scene: the game itself does something with P1.
        bool on, live, scene, trialActive;
        std::uint64_t now;
    };
    bool down(std::size_t who) const { return falls[who].down(); }
    bool any() const { return valid(g_floor.who) || down(0) || down(1) || valid(guarded_[0]) || valid(guarded_[1]); }

    template <typename Begin>
    void update(const Frame& f, const Begin& begin) {
        const std::uint64_t step = f.live && lastMs_ ? std::min<std::uint64_t>(f.now - lastMs_, 100) : 0; // No time passes in a menu.
        lastMs_ = f.now;
        if (!natives.ready() || !f.on || f.scene) return stop();
        for (std::size_t i = 0; i < 2; ++i) {
            const Ref me = f.who[i];
            auto& fall = falls[i];
            if (valid(guarded_[i]) && !same(guarded_[i], me)) guard(i, {}, false), fall.stop(); // The game went on with somebody else.
            if (!valid(me) || !A::DOES_ENTITY_EXIST(me) || A::IS_ENTITY_DEAD(me)) {
                guard(i, {}, false), fall.stop();
                last_[i] = 0;
                continue;
            }
            const int most = most_of(me), health = A::GET_ENTITY_HEALTH(me), loss = same(seen_[i], me) && last_[i] ? last_[i] - health : 0;
            seen_[i] = me, last_[i] = health;
            const float away = distance(f, i);
            const char* part = i ? "get_up_p2" : "get_up_p1"; // Whatever else is new right now: he would be dead before it is his turn.
            const bool near = fall.nearly_dead(share(health, most), share(loss, most), f.now);
            if (near && !floored(me) && f.live && !f.riding[i] && away >= 0.0f && away < coop_down::kFar && steps.ready(part, false, begin)) {
                fall.fall();
                goes_down(i, me, f.now, away);
            }
            using Do = coop_down::Fall::Do;
            switch (fall.update(away, step, f.now)) {
                case Do::Lies:
                    if (f.now >= againMs_[i]) lies(i, me, f.riding[i], f.now);
                    if (!i && natives.controls) hands_off();
                    break;
                case Do::GetsUp:
                    rises(i, me, most);
                    toast = i ? "P2 is up again" : "P1 is up again", toastBad = false;
                    say(i, "gets up", health, away);
                    break;
                case Do::Dies:
                    say(i, "had nobody to help him", health, away);
                    dies(i, me, f.now);
                    break;
                default: break;
            }
            if (valid(guarded_[i]) && !fall.down() && !fall.safe(f.now)) guard(i, {}, false);
        }
    }

    // P2 has a floor under his health that nobody sees: most blows that would kill him end in it, however big, and he goes
    // down instead of dying. Bringing back somebody who is dead froze the game on 23 December, so nobody is brought back.
    // To be asked at the start of a tick, before anybody looks whether he is dead.
    template <typename Begin>
    void floor(Ref p2, Ref player, bool p1Up, bool riding, bool on, bool trialActive, std::uint64_t now, const Begin& begin) {
        if (!natives.ready() || !natives.setMost || !on) return no_floor();
        if (A::IS_ENTITY_DEAD(p2)) return;
        if (!floored(p2)) {
            no_floor();
            if (!p1Up || failed_ >= 3 || now < floorMs_ || !steps.ready("get_up_floor", trialActive, begin)) return;
            floorMs_ = now + 1000;
            const int most = most_of(p2), health = A::GET_ENTITY_HEALTH(p2);
            if (health <= 0) return;
            A::SET_ENTITY_MAX_HEALTH(p2, most + g_floor.kDeep);
            A::SET_ENTITY_HEALTH(p2, health + g_floor.kDeep, Ref{}, false, false);
            const int got = A::GET_ENTITY_HEALTH(p2), roof = A::GET_ENTITY_MAX_HEALTH(p2, false);
            if (failed_ == 0 && got != health + g_floor.kDeep) {
                char line[160];
                std::snprintf(line, sizeof(line), "story_probe: down: asked for %d of %d, and the game says %d of %d", health + g_floor.kDeep, most + g_floor.kDeep, got, roof);
                shvi::api()->log(line);
            }
            if (got == health + g_floor.kDeep) {
                g_floor.who = p2;
                say(1, "has a floor under his health", health, 0.0f);
            } else {
                A::SET_ENTITY_MAX_HEALTH(p2, most);
                A::SET_ENTITY_HEALTH(p2, health, Ref{}, false, false);
                if (++failed_ == 3) say(1, "gets no floor under his health, the game does not take it", A::GET_ENTITY_HEALTH(p2), 0.0f);
            }
            return;
        }
        if (A::GET_ENTITY_HEALTH(p2) > 0) return;
        const Vec3 a = A::GET_ENTITY_COORDS(p2, true), b = A::GET_ENTITY_COORDS(player, true);
        const float away = finite(a) && finite(b) ? std::sqrt(dist_sq(a, b)) : 1e9f;
        if (down(1)) { // Something else than a blow, as he cannot be hurt.
            A::SET_ENTITY_HEALTH(p2, 1, Ref{}, false, false);
        } else if (p1Up && !down(0) && away < coop_down::kFar && falls[1].ready(now)) {
            falls[1].fall();
            goes_down(1, p2, now, away);
            if (riding) againMs_[1] = now; // Out of there first.
        } else {
            say(1, !p1Up || down(0) ? "dies: nobody is up to help" : away >= coop_down::kFar ? "dies: P1 is too far away" : "dies: he was down a moment ago", 0, away);
            dies(1, p2, now);
        }
    }

    // P2 is gone. When he died, P1 on the ground has nobody left; otherwise everything is as before.
    void alone(bool p2Died, std::uint64_t now) {
        if (p2Died && down(0) && valid(guarded_[0]) && A::DOES_ENTITY_EXIST(guarded_[0])) {
            say(0, "is on his own now", 0, -1.0f);
            falls[0].stop();
            dies(0, guarded_[0], now);
        }
        if (any()) stop();
    }
    void stop() {
        no_floor();
        for (std::size_t i = 0; i < 2; ++i) {
            const Ref me = guarded_[i];
            if (falls[i].down() && valid(me) && A::DOES_ENTITY_EXIST(me) && !A::IS_ENTITY_DEAD(me)) {
                rises(i, me, most_of(me)); // Nobody is left lying there.
                say(i, "gets up, as this was switched off or the game took over", 0, -1.0f);
            }
            falls[i].stop();
            guard(i, {}, false);
            last_[i] = 0;
        }
    }

    // On the half of the one who lies there how long he has, on the other's what to do about it.
    void draw(shvi::ui::DrawList& out, const coop_split::Rect& place, std::size_t eye) const {
        const std::size_t who = down(0) ? 0 : 1;
        if (!down(who)) return;
        const auto& fall = falls[who];
        const std::string me = who ? "P2" : "P1", other = who ? "P1" : "P2", left = std::to_string(fall.left()) + " s";
        const bool helped = fall.helped() > 0.0f;
        const std::string words = eye == who ? (helped ? other + " helps you up" : "You are down. " + other + " has " + left) : (helped ? "Getting " + me + " up" : me + " is down, " + left + ". Stand by him");
        const float x = place.x + place.w * 0.5f, y = place.y + place.h * 0.60f, wide = 0.150f;
        const coop_style::Painter paint{out};
        paint.pill(words, x, y, 0.36f, helped ? coop_style::good : coop_style::bad);
        paint.rect(x - wide * 0.5f, y + 0.030f, wide, 0.0060f, {0, 0, 0, 150});
        const float full = helped ? fall.helped() : 1.0f - fall.waited();
        paint.rect(x - wide * 0.5f, y + 0.030f, wide * full, 0.0060f, helped ? coop_style::good : coop_style::bad);
    }

private:
    static float share(int part, int most) { return static_cast<float>(part) / static_cast<float>(most); }
    int most_of(Ref e) const {
        const int limit = natives.most ? A::GET_ENTITY_MAX_HEALTH(e, false) : 200;
        return limit < 50 || limit > 5000 ? 200 : limit;
    }
    // How far away the other one is. Below zero: dead, gone or on the ground himself. In a car he has to get out first.
    float distance(const Frame& f, std::size_t i) const {
        const std::size_t other = 1 - i;
        const Ref mate = f.who[other];
        if (!valid(mate) || !A::DOES_ENTITY_EXIST(mate) || A::IS_ENTITY_DEAD(mate) || falls[other].down()) return -1.0f;
        const float away = finite(f.at[i]) && finite(f.at[other]) ? std::sqrt(dist_sq(f.at[i], f.at[other])) : coop_down::kFar;
        return f.riding[other] ? std::max(away, coop_down::kReach + 1.0f) : away;
    }
    static bool floored(Ref e) { return valid(g_floor.who) && same(g_floor.who, e); }
    static void no_floor() {
        const Ref who = std::exchange(g_floor.who, Ref{});
        if (!valid(who) || !A::DOES_ENTITY_EXIST(who) || A::IS_ENTITY_DEAD(who)) return;
        const int most = A::GET_ENTITY_MAX_HEALTH(who, false) - g_floor.kDeep, health = A::GET_ENTITY_HEALTH(who) - g_floor.kDeep;
        A::SET_ENTITY_HEALTH(who, std::max(1, health), Ref{}, false, false);
        A::SET_ENTITY_MAX_HEALTH(who, std::max(50, most));
    }
    void goes_down(std::size_t i, Ref me, std::uint64_t now, float away) {
        guard(i, me, true);
        const int most = most_of(me), health = A::GET_ENTITY_HEALTH(me), least = std::max(1, most / 6);
        if (health < least) A::SET_ENTITY_HEALTH(me, least, Ref{}, false, false);
        if (natives.ragdoll) A::SET_PED_CAN_RAGDOLL(me, true);
        lies(i, me, false, now);
        say(i, "goes down", health, away);
    }
    void rises(std::size_t i, Ref me, int most) {
        const int back = static_cast<int>(static_cast<float>(most) * coop_down::kHigh);
        if (A::GET_ENTITY_HEALTH(me) < back) A::SET_ENTITY_HEALTH(me, back, Ref{}, false, false);
        if (natives.clear) A::CLEAR_PED_TASKS(me, false, false);
        last_[i] = 0;
    }
    void dies(std::size_t i, Ref me, std::uint64_t now) {
        (void)now;
        guard(i, {}, false);
        A::SET_ENTITY_HEALTH(me, 0, Ref{}, false, false);
        last_[i] = 0;
    }
    void lies(std::size_t i, Ref me, bool riding, std::uint64_t now) {
        if (riding && natives.leave) { // Nobody lies in a car: out at once.
            if (const Ref car = A::GET_VEHICLE_PED_IS_USING(me, false); valid(car)) A::TASK_LEAVE_VEHICLE(me, car, 16, Ref{}, 0, 0);
            againMs_[i] = now + 400;
            return;
        }
        A::TASK_KNOCKED_OUT(me, 5000, false);
        againMs_[i] = now + 4500;
    }
    // Only for this frame, so nothing can stay switched off.
    static void hands_off() {
        static const std::array<std::uint32_t, 13> all{joaat("INPUT_MOVE_LR"), joaat("INPUT_MOVE_UD"), joaat("INPUT_SPRINT"), joaat("INPUT_JUMP"), joaat("INPUT_ENTER"), joaat("INPUT_COVER"), joaat("INPUT_DUCK"),
            joaat("INPUT_AIM"), joaat("INPUT_ATTACK"), joaat("INPUT_ACCURATE_AIM"), joaat("INPUT_MELEE_ATTACK"), joaat("INPUT_RELOAD"), joaat("INPUT_INTERACT_LOCKON")};
        for (const auto control : all) A::DISABLE_CONTROL_ACTION(0, control, true);
    }
    // Whom nobody can hurt for now. It is kept who that was: the game may go on with another character meanwhile.
    void guard(std::size_t i, Ref me, bool on) {
        const Ref who = on ? me : guarded_[i];
        guarded_[i] = on ? me : Ref{};
        if (!valid(who) || !A::DOES_ENTITY_EXIST(who)) return;
        A::SET_ENTITY_INVINCIBLE(who, on);
        if (!i && natives.ignore) A::SET_EVERYONE_IGNORE_PLAYER(who, on);
    }
    void say(std::size_t i, const char* what, int health, float away) {
        if (lines_++ >= 60) return;
        char line[160];
        std::snprintf(line, sizeof(line), "story_probe: down: P%d %s, health %d, the other one %.0f m away", static_cast<int>(i) + 1, what, health, away);
        shvi::api()->log(line);
    }

    std::array<int, 2> last_{};
    std::array<Ref, 2> guarded_{}, seen_{};
    std::array<std::uint64_t, 2> againMs_{};
    std::uint64_t lastMs_ = 0, floorMs_ = 0;
    int lines_ = 0, failed_ = 0;
};
