// The engine side of coop_down.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_crime.inl.
class Downed {
public:
    struct Natives {
        bool health = false, most = false, set = false, invincible = false, knockOut = false, ragdoll = false, clear = false, dead = false, ignore = false;
        bool ready() const { return health && set && invincible && knockOut && dead; }
    } natives;
    FirstSteps steps;
    std::array<coop_down::Fall, 2> falls;
    std::string toast;
    bool toastBad = false;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"get_up_p2", "get_up_p1"}); }
    struct Frame {
        std::array<Ref, 2> who;
        std::array<Vec3, 2> at;
        std::array<bool, 2> riding;
        bool on, trialActive; // On: split screen is up and nothing else is going on.
        std::uint64_t now;
    };
    bool down(std::size_t who) const { return falls[who].down(); }

    template <typename Begin>
    void update(const Frame& f, const Begin& begin) {
        for (std::size_t i = 0; i < 2; ++i) {
            const Ref me = f.who[i];
            auto& fall = falls[i];
            const bool here = valid(me) && A::DOES_ENTITY_EXIST(me) && !A::IS_ENTITY_DEAD(me);
            if (!natives.ready() || !f.on || !here) {
                if (fall.down()) let_go(i, me, here), fall.stop();
                if (guarded_[i]) guard(i, me, false);
                last_[i] = 0;
                continue;
            }
            const int health = A::GET_ENTITY_HEALTH(me), limit = natives.most ? A::GET_ENTITY_MAX_HEALTH(me, false) : 200, most = limit < 50 || limit > 5000 ? 200 : limit;
            const bool hurt = last_[i] && health < last_[i];
            last_[i] = health;
            const std::size_t other = 1 - i;
            const Ref mate = f.who[other];
            const bool helps = valid(mate) && A::DOES_ENTITY_EXIST(mate) && !A::IS_ENTITY_DEAD(mate) && !falls[other].down();
            const float away = !helps ? -1.0f : f.riding[other] ? 1e6f : finite(f.at[i]) && finite(f.at[other]) ? std::sqrt(dist_sq(f.at[i], f.at[other])) : 1e6f;
            const bool able = !f.riding[i] && (fall.down() || steps.ready(i ? "get_up_p2" : "get_up_p1", f.trialActive || health > most * coop_down::kLow || !hurt, begin));
            using Do = coop_down::Fall::Do;
            switch (fall.update(static_cast<float>(health) / static_cast<float>(most), hurt, able, away, f.now)) {
                case Do::Falls:
                    guard(i, me, true);
                    if (natives.ragdoll) A::SET_PED_CAN_RAGDOLL(me, true);
                    lies(i, me, f.now);
                    toast = i ? "P2 is down. Stand by him and he gets up" : "P1 is down. Stand by him and he gets up", toastBad = true;
                    say(i, "goes down", health, most, away);
                    break;
                case Do::Lies:
                    if (f.now >= againMs_[i]) lies(i, me, f.now);
                    break;
                case Do::GetsUp:
                    A::SET_ENTITY_HEALTH(me, static_cast<int>(static_cast<float>(most) * coop_down::kHigh), Ref{}, false, false);
                    if (natives.clear) A::CLEAR_PED_TASKS(me, false, false);
                    last_[i] = 0;
                    toast = i ? "P2 is up again" : "P1 is up again", toastBad = false;
                    say(i, "gets up", health, most, away);
                    break;
                case Do::Dies:
                    guard(i, me, false);
                    A::SET_ENTITY_HEALTH(me, 0, Ref{}, false, false);
                    say(i, "had nobody to help him", health, most, away);
                    break;
                default: break;
            }
            if (guarded_[i] && !fall.down() && !fall.safe(f.now)) guard(i, me, false);
        }
    }

private:
    void lies(std::size_t i, Ref me, std::uint64_t now) {
        A::TASK_KNOCKED_OUT(me, 2200, false);
        againMs_[i] = now + 1700;
    }
    void guard(std::size_t i, Ref me, bool on) {
        guarded_[i] = on;
        if (!valid(me) || !A::DOES_ENTITY_EXIST(me)) return;
        A::SET_ENTITY_INVINCIBLE(me, on);
        if (!i && natives.ignore) A::SET_EVERYONE_IGNORE_PLAYER(me, on);
    }
    void let_go(std::size_t i, Ref me, bool here) {
        guard(i, me, false);
        if (here && natives.clear) A::CLEAR_PED_TASKS(me, false, false);
    }
    void say(std::size_t i, const char* what, int health, int most, float away) {
        if (lines_++ >= 40) return;
        char line[140];
        std::snprintf(line, sizeof(line), "story_probe: P%d %s: health %d of %d, the other one %.0f m away", static_cast<int>(i) + 1, what, health, most, away);
        shvi::api()->log(line);
    }

    std::array<int, 2> last_{};
    std::array<bool, 2> guarded_{};
    std::array<std::uint64_t, 2> againMs_{};
    int lines_ = 0;
};
