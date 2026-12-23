// The engine side of coop_focus.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_down.inl.
class Focus {
public:
    struct Natives {
        bool head = false, turn = false, away = false, flee = false, fight = false, combat = false, fleeing = false, mission = false, dead = false, human = false, wander = false, sight = false;
    } natives;
    FirstSteps steps;
    std::string toast; // For P2's half.

    void load(const std::filesystem::path& ini) { steps.load(ini, {"focus_head"}); }
    void hold(std::uint64_t now) { heldMs_ = now; }
    bool on() const { return valid(who_); }
    Ref who() const { return who_; }
    bool angry() const { return on() && mood_of(who_) && mood_of(who_)->angry(); }

    struct Frame {
        Ref p2, player;
        Vec3 at, eye;
        bool enabled, trialActive;
        float mouseX, mouseY, dt;
        std::uint64_t now;
    };
    // Turns `yaw` and `pitch` to whoever is held. How close the camera comes, 0 to 1, is the answer.
    template <typename Begin>
    float update(const Frame& f, float& yaw, float& pitch, const std::vector<CloneSlot>& clones, const Begin& begin) {
        for (auto& m : moods_) m.mood.update(f.now);
        const bool wants = f.enabled && f.now - heldMs_ < 150 && finite(f.at);
        if (!wants) {
            who_ = {};
            return 0.0f;
        }
        if (f.now >= lookMs_ || !on()) {
            lookMs_ = f.now + 120;
            look(f, yaw, clones);
        }
        if (on() && !there(who_, f)) who_ = {};
        const int flick = flick_.update(f.mouseX, f.dt);
        std::optional<int> next;
        if (!on()) next = coop_focus::pick(seen_);
        else if (flick) next = coop_focus::beside(seen_, index(who_), flick > 0);
        if (next && *next > 0 && static_cast<std::size_t>(*next) <= found_.size()) {
            const bool first = !on();
            who_ = found_[static_cast<std::size_t>(*next) - 1];
            if (first) steer_.start();
            if (lines_++ < 12) shvi::api()->log(first ? "story_probe: P2 locks on to somebody" : "story_probe: P2 goes on to the next one");
        }
        if (!on()) return 0.0f;
        const Vec3 to = A::GET_ENTITY_COORDS(who_, true);
        const float dx = to.x - f.at.x, dy = to.y - f.at.y, flat = std::max(std::hypot(dx, dy), 0.5f);
        steer_.update(yaw, pitch, std::atan2(-dx, dy), std::clamp(std::atan2(to.z - f.at.z, flat) - 0.10f, -0.7f, 0.5f), std::fabs(f.mouseX) + std::fabs(f.mouseY) > 3.0f, f.dt);
        if (natives.head && steps.ready("focus_head", f.trialActive, begin)) A::SET_IK_TARGET(f.p2, 1, who_, -1, Vec3{0.0f, 0.0f, 0.62f}, 0, 260, 380);
        return 1.0f;
    }
    // V and B: friendly or not. False when nobody is held.
    bool say(const Frame& f, bool rude) {
        if (!on() || !A::DOES_ENTITY_EXIST(who_)) return false;
        using coop_focus::Act;
        using coop_focus::Word;
        auto& mood = mood_for(who_);
        if (natives.combat && (A::IS_PED_IN_COMBAT(who_, f.p2) || A::IS_PED_IN_COMBAT(who_, f.player))) mood.anger();
        const Word word = mood.angry() ? (rude ? Word::Provoke : Word::Calm) : rude ? Word::Insult : Word::Greet;
        const bool leave = officer(who_) || (natives.mission && A::IS_ENTITY_A_MISSION_ENTITY(who_));
        const Act act = mood.hear(word, f.now);
        static constexpr std::array<const char*, 4> words{"greets", "insults", "calms down", "provokes"};
        static constexpr std::array<const char*, 8> acts{"nothing", "nods", "shrugs", "curses", "leaves", "runs", "fights", "settles down"};
        if (talks_++ < 20) {
            char line[140];
            std::snprintf(line, sizeof(line), "story_probe: P2 %s somebody, who %s%s", words[static_cast<std::size_t>(word)], acts[static_cast<std::size_t>(act)], leave ? " (left to the game)" : "");
            shvi::api()->log(line);
        }
        static constexpr std::array<const char*, 8> told{"", "They nod back", "They shrug it off", "They don't take that well", "They walk off", "They run", "They've had enough!", "They calm down"};
        toast = told[static_cast<std::size_t>(act)];
        if (leave) return true; // What follows is known to work: others here have used all of it.
        const bool fighting = natives.combat && A::IS_PED_IN_COMBAT(who_, f.p2);
        switch (act) {
            case Act::Nods: case Act::Shrugs: case Act::Curses:
                if (!fighting && natives.turn) A::TASK_TURN_PED_TO_FACE_ENTITY(who_, f.p2, act == Act::Nods ? 1800 : 2600, 0.0f, 0.0f, 0.0f);
                break;
            case Act::Leaves:
                if (fighting) A::CLEAR_PED_TASKS(who_, false, false);
                if (natives.away) A::TASK_WALK_AWAY(who_, f.p2);
                break;
            case Act::Runs:
                if (natives.flee) A::TASK_FLEE_PED(who_, f.p2, 0, 0);
                break;
            case Act::Fights:
                if (!fighting && natives.fight) A::TASK_COMBAT_PED(who_, f.p2, 0, 0, 0, 0);
                break;
            case Act::Settles:
                if (fighting || natives.wander) A::CLEAR_PED_TASKS(who_, false, false);
                if (natives.wander) A::TASK_WANDER_STANDARD(who_, 10.0f, 10);
                break;
            default: break;
        }
        return true;
    }

private:
    struct Known { Ref who{}; coop_focus::Mood mood; };

    bool there(Ref p, const Frame& f) {
        if (!A::DOES_ENTITY_EXIST(p) || (natives.dead && A::IS_ENTITY_DEAD(p))) return false;
        const Vec3 at = A::GET_ENTITY_COORDS(p, true);
        return finite(at) && dist_sq(at, f.at) < coop_focus::kKeep * coop_focus::kKeep;
    }
    static bool officer(Ref p) {
        static const std::uint32_t cop = joaat("cop"), copToo = joaat("rel_player_cop");
        const auto group = A::GET_PED_RELATIONSHIP_GROUP_HASH(p);
        return group == cop || group == copToo;
    }
    int index(Ref p) const {
        for (std::size_t i = 0; i < found_.size(); ++i)
            if (same(found_[i], p)) return static_cast<int>(i) + 1;
        return 0;
    }
    void look(const Frame& f, float yaw, const std::vector<CloneSlot>& clones) {
        seen_.clear(), found_.clear();
        int asked = 0;
        for (const Ref p : combat_candidates(f.player, clones, false)) {
            if (!is_combat_candidate(p, f.p2, f.player, clones, false, natives.human) || !A::DOES_ENTITY_EXIST(p) || (natives.dead && A::IS_ENTITY_DEAD(p))) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at) || std::fabs(at.z - f.at.z) > 3.5f) continue;
            const float away = std::sqrt(dist_sq(at, f.at));
            if (away > coop_focus::kKeep) continue;
            const float side = -coop_focus::wrap(std::atan2(-(at.x - f.at.x), at.y - f.at.y) - yaw);
            if (std::fabs(side) > 1.6f && !same(p, who_)) continue;
            if (natives.sight && !same(p, who_) && away > 3.0f && (asked++ >= 8 || !A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(f.p2, p, true, true))) continue;
            found_.push_back(p);
            seen_.push_back({static_cast<int>(found_.size()), side, away, natives.combat && A::IS_PED_IN_COMBAT(p, f.p2)});
        }
    }
    const coop_focus::Mood* mood_of(Ref p) const {
        const auto it = std::find_if(moods_.begin(), moods_.end(), [&](const Known& k) { return same(k.who, p); });
        return it == moods_.end() ? nullptr : &it->mood;
    }
    coop_focus::Mood& mood_for(Ref p) {
        const auto it = std::find_if(moods_.begin(), moods_.end(), [&](const Known& k) { return same(k.who, p); });
        if (it != moods_.end()) return it->mood;
        if (moods_.size() >= 24) moods_.erase(moods_.begin());
        moods_.push_back({p, coop_focus::Mood(static_cast<unsigned>((p.lo >> 4) ^ (p.lo >> 13)))});
        return moods_.back().mood;
    }

    std::vector<Known> moods_;
    std::vector<coop_focus::Seen> seen_;
    std::vector<Ref> found_;
    coop_focus::Flick flick_;
    coop_focus::Steer steer_;
    Ref who_{};
    std::uint64_t heldMs_ = 0, lookMs_ = 0;
    int lines_ = 0, talks_ = 0;
};
