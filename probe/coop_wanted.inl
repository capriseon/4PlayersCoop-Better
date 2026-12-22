// The engine side of coop_wanted.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_clean.inl.
// It asks and writes down, and changes nothing. What P2's own wanted level is, is not asked: the game keeps it with the
// player a person belongs to, and nothing says what it does with somebody who belongs to none.
class WantedWatch {
public:
    struct Natives {
        bool level = false, score = false, isPlayer = false, dead = false, source = false, sight = false, combat = false, groups = false, drawable = false, human = false, shooting = false, cars = false;
        bool ready() const { return level && groups && drawable && combat && dead; }
    } natives;
    FirstSteps steps;
    bool on = true;

    void load(const std::filesystem::path& ini) {
        on = !coop_setting_is(ini, "wanted_log", "off");
        steps.load(ini, {"wanted_score", "wanted_player", "wanted_sight"});
    }

    template <typename Begin>
    void update(const CrewFrame& f, bool live, int level, bool held, int sent, const std::vector<CloneSlot>& clones, bool trialActive, const Begin& begin) {
        held_ = held_ || held;
        if (!on || !live || !natives.ready() || !f.p2 || !valid(f.player) || f.p1Down) return;
        if (natives.shooting && A::IS_PED_SHOOTING(f.player)) watch_.shot(0, f.now);
        if (const auto at = f.p2->lastShotMs; at != std::exchange(p2ShotMs_, at) && at) watch_.shot(1, f.now);
        if (f.now - lastMs_ < 1000 || !finite(f.p1At) || !finite(f.p2At)) return;
        lastMs_ = f.now;
        const Ref p2 = f.p2->actor;
        if (natives.isPlayer && !asked_ && steps.ready("wanted_player", trialActive, begin)) {
            asked_ = true;
            const bool one = A::IS_PED_A_PLAYER(f.player), two = A::IS_PED_A_PLAYER(p2);
            say("to the game, P1 is " + std::string(one ? "a player" : "nobody's") + " and P2 is " + (two ? "a player" : "nobody's"));
        }
        int score = -1;
        if (natives.score && steps.ready("wanted_score", trialActive, begin)) {
            score = A::GET_WANTED_SCORE(f.player);
            if (!dispatched()) score = -1;
        }
        auto view = look(f, p2, level, clones, trialActive, begin);
        view.sent = sent, view.held = std::exchange(held_, false);
        const auto line = watch_.update(level, score, view, std::sqrt(dist_sq(f.p1At, f.p2At)), f.now);
        if (!line.empty()) say(line);
    }

private:
    struct Officer {
        Ref who;
        float d1, d2;
    };
    template <typename Begin>
    coop_wanted::View look(const CrewFrame& f, Ref p2, int level, const std::vector<CloneSlot>& clones, bool trialActive, const Begin& begin) {
        coop_wanted::View v;
        std::array<Ref, 160> peds{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size())), static_cast<int>(peds.size()));
        std::vector<Officer> officers;
        for (int i = 0; i < n; ++i) {
            const Ref p = peds[static_cast<std::size_t>(i)];
            if (!is_combat_candidate(p, Ref{}, f.player, clones, false, natives.human)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at)) continue;
            const float d1 = std::sqrt(dist_sq(at, f.p1At)), d2 = std::sqrt(dist_sq(at, f.p2At));
            if (std::min(d1, d2) > 150.0f || !A::DOES_ENTITY_HAVE_DRAWABLE(p)) continue;
            if (A::IS_ENTITY_DEAD(p)) {
                body(p, f, p2);
                continue;
            }
            const std::uint32_t group = A::GET_PED_RELATIONSHIP_GROUP_HASH(p);
            const bool police = Contracts::police(group);
            if (!police && !level) continue;
            const bool one = A::IS_PED_IN_COMBAT(p, f.player), two = A::IS_PED_IN_COMBAT(p, p2);
            if (!police) { // Do they come as something the mod does not know as police?
                if ((one || two) && groups_.size() < 10 && std::find(groups_.begin(), groups_.end(), group) == groups_.end()) {
                    groups_.push_back(group);
                    char text[96];
                    std::snprintf(text, sizeof(text), "with stars, somebody of group %08X fights P%d too", group, one ? 1 : 2);
                    say(text);
                }
                continue;
            }
            ++v.police;
            if (one || two) ++(one && two ? v.onBoth : one ? v.onP1 : v.onP2);
            officers.push_back({p, d1, d2});
        }
        started_ = true;
        const auto nearest = [&](float Officer::*d) {
            std::sort(officers.begin(), officers.end(), [d](const Officer& a, const Officer& b) { return a.*d < b.*d; });
            return officers.empty() ? -1.0f : officers.front().*d;
        };
        // The nearest few are enough, and it only matters while they look for somebody.
        const auto sees = [&](float Officer::*d, Ref who) {
            for (std::size_t i = 0; i < std::min<std::size_t>(officers.size(), 4); ++i)
                if (officers[i].*d < 90.0f && A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(officers[i].who, who, true, true)) return true;
            return false;
        };
        const bool asks = level && natives.sight && !officers.empty() && steps.ready("wanted_sight", trialActive, begin);
        v.looked = asks || officers.empty();
        v.nearP1 = nearest(&Officer::d1);
        v.seesP1 = asks && sees(&Officer::d1, f.player);
        v.nearP2 = nearest(&Officer::d2);
        v.seesP2 = asks && sees(&Officer::d2, p2);
        return v;
    }
    // Each body counts once. Those that lay there at the first look do not.
    void body(Ref p, const CrewFrame& f, Ref p2) {
        if (std::any_of(bodies_.begin(), bodies_.end(), [&](Ref b) { return same(b, p); })) return;
        if (bodies_.size() >= 200) bodies_.erase(bodies_.begin());
        bodies_.push_back(p);
        if (!started_ || !natives.source) return;
        const Ref by = A::GET_PED_SOURCE_OF_DEATH(p);
        if (!valid(by)) return;
        // Whoever was run over has the car to blame, so that is its driver.
        const auto did = [&](Ref who, bool riding) {
            return same(by, who) || (riding && natives.cars && same(A::GET_VEHICLE_PED_IS_USING(who, false), by) && same(A::GET_PED_IN_VEHICLE_SEAT(by, -1), who));
        };
        const bool one = did(f.player, f.p1Riding), two = !one && did(p2, f.p2Riding);
        if (!one && !two) return;
        watch_.killed(two ? 1 : 0, Contracts::police(A::GET_PED_RELATIONSHIP_GROUP_HASH(p)), f.now);
    }
    void say(const std::string& words) {
        if (lines_++ < 120) shvi::api()->log(("story_probe: wanted: " + words).c_str());
    }

    coop_wanted::Watch watch_;
    std::vector<Ref> bodies_;
    std::vector<std::uint32_t> groups_;
    std::uint64_t lastMs_ = 0, p2ShotMs_ = 0;
    bool asked_ = false, started_ = false, held_ = false;
    int lines_ = 0;
};
