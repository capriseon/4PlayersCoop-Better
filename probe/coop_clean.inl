// The engine side of coop_clean.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_contract.inl.
// Only for the score, and a word to the players. What a guard does about a body is up to the game.
class CleanScene {
public:
    struct Natives {
        bool dead = false, source = false, sight = false, forward = false, combat = false, groups = false, armed = false, drawable = false, human = false;
        bool ready() const { return dead && source && sight && forward && drawable; }
    } natives;
    FirstSteps steps;
    std::string toast;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"clean_scene_look"}); }

    // While a job runs. Tells the crew's score how it looks.
    template <typename Begin>
    void update(bool on, bool job, const CrewFrame& f, const coop_marks::Board& marks, const std::vector<CloneSlot>& clones, Crew& crew, bool trialActive, const Begin& begin) {
        if (!on || !job || !natives.ready()) {
            if (!scene_.bodies.empty()) {
                char line[120];
                std::snprintf(line, sizeof(line), "story_probe: bodies of that job: %zu, found %d, hidden %d", scene_.bodies.size(), scene_.found(), scene_.hidden());
                if (lines_++ < 30) shvi::api()->log(line);
            }
            scene_ = {};
            old_.clear();
            started_ = false;
            return;
        }
        if (f.now - lastMs_ < 400) return;
        lastMs_ = f.now;
        const Ref p2 = f.p2 ? f.p2->actor : Ref{};
        std::array<Ref, 384> peds{};
        const int n = std::min<int>(shvi::world_get_all(SHVI_ENTITY_PED, peds.data(), static_cast<int>(peds.size())), static_cast<int>(peds.size()));
        struct Eye {
            Ref who;
            Vec3 at, looks;
        };
        std::vector<Eye> eyes;
        std::vector<std::pair<coop_clean::Body*, Vec3>> lying;
        scene_.bodies.reserve(16); // The pointers above have to stay good.
        for (int i = 0; i < n; ++i) {
            const Ref p = peds[static_cast<std::size_t>(i)];
            if (!is_combat_candidate(p, Ref{}, f.player, clones, false, natives.human)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at) || !((finite(f.p1At) && dist_sq(at, f.p1At) < 90.0f * 90.0f) || (finite(f.p2At) && dist_sq(at, f.p2At) < 90.0f * 90.0f)) || !A::DOES_ENTITY_HAVE_DRAWABLE(p)) continue;
            if (A::IS_ENTITY_DEAD(p)) {
                if (auto* b = scene_.find(p.lo, p.hi)) {
                    lying.push_back({b, at});
                    continue;
                }
                if (std::any_of(old_.begin(), old_.end(), [&](Ref o) { return same(o, p); })) continue;
                const Ref by = started_ ? A::GET_PED_SOURCE_OF_DEATH(p) : Ref{};
                if (!started_ || !valid(by) || !(same(by, f.player) || same(by, p2)) || scene_.bodies.size() >= 16) { // From before, or not theirs.
                    if (old_.size() < 200) old_.push_back(p);
                    continue;
                }
                scene_.bodies.push_back({p.lo, p.hi, f.now});
                lying.push_back({&scene_.bodies.back(), at});
                continue;
            }
            const bool marked = std::any_of(marks.marks().begin(), marks.marks().end(), [&](const auto& m) { return m.lo == p.lo && m.hi == p.hi; });
            const std::uint32_t group = natives.groups ? A::GET_PED_RELATIONSHIP_GROUP_HASH(p) : 0u;
            if (!marked && (Contracts::police(group) || !(Contracts::gang(group) || (natives.armed && A::IS_PED_ARMED(p, 4))))) continue;
            // Whoever fights already has other worries.
            if (natives.combat && (A::IS_PED_IN_COMBAT(p, f.player) || (valid(p2) && A::IS_PED_IN_COMBAT(p, p2)))) continue;
            if (const Vec3 looks = A::GET_ENTITY_FORWARD_VECTOR(p); finite(looks)) eyes.push_back({p, at, looks});
        }
        started_ = true;
        int asks = 40;
        for (auto& [body, at] : lying) {
            bool seen = false;
            for (const auto& e : eyes) {
                const float dx = at.x - e.at.x, dy = at.y - e.at.y, away = std::max(std::hypot(dx, dy), 0.1f), facing = (dx * e.looks.x + dy * e.looks.y) / away;
                if (!coop_clean::could_see(away, at.z - e.at.z, facing) || asks <= 0) continue;
                if (!steps.ready("clean_scene_look", trialActive, begin)) break;
                --asks;
                const bool sees = A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(e.who, Ref{body->lo, body->hi}, true, true);
                if (body->noted != sees && looks_++ < 24) {
                    body->noted = sees;
                    char line[140];
                    std::snprintf(line, sizeof(line), "story_probe: a guard looks towards a body: %.0f m, facing %.1f, clear view %d", away, facing, sees);
                    shvi::api()->log(line);
                }
                if (sees) {
                    seen = true;
                    break;
                }
            }
            if (body->update(at.x, at.y, at.z, seen, f.now) && (!toldMs_ || f.now - toldMs_ > 12000)) toldMs_ = f.now, toast = "A guard can see a body";
        }
        crew.scene(static_cast<int>(scene_.bodies.size()), scene_.found(), scene_.hidden());
    }

private:
    coop_clean::Scene scene_;
    std::vector<Ref> old_;
    bool started_ = false;
    std::uint64_t lastMs_ = 0, toldMs_ = 0;
    int lines_ = 0, looks_ = 0;
};
