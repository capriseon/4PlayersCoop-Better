// The engine side of coop_breach.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_clean.inl.
class DoorBreach {
public:
    struct Natives {
        bool force = false, heading = false, forward = false, drawable = false;
        bool ready() const { return force && forward && drawable; }
    } natives;
    FirstSteps steps;
    std::string toast;
    bool toastBad = false;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"breach_door"}); }
    struct Frame {
        std::array<Ref, 2> who;
        std::array<Vec3, 2> at;
        std::array<bool, 2> riding;
        float dx, dy;       // Where P2 looks.
        bool running, go;   // The countdown.
        std::uint64_t now;
    };
    bool ready() const { return breach_.ready(); }

    // `door_ahead(ped, at, dx, dy, reach)` finds a door. True on the moment P2 goes through one.
    template <typename Door, typename Begin>
    bool update(bool on, const Frame& f, const Door& door_ahead, const Begin& begin) {
        watch(f.now);
        if (!on || !natives.ready()) return false;
        if (breach_.looks(f.running, f.now)) {
            std::array<bool, 2> has{};
            for (std::size_t i = 0; i < 2; ++i) {
                doors_[i] = {};
                if (!valid(f.who[i]) || f.riding[i] || !finite(f.at[i]) || !A::DOES_ENTITY_EXIST(f.who[i])) continue;
                Vec3 way = A::GET_ENTITY_FORWARD_VECTOR(f.who[i]);
                if (!finite(way)) continue;
                // P2 looks at the door with his camera, his body may stand sideways. Either will do.
                Ref door = door_ahead(f.who[i], f.at[i], way.x, way.y, coop_breach::Breach::kReach);
                if (!valid(door) && i == 1) way = {f.dx, f.dy, 0.0f}, door = door_ahead(f.who[i], f.at[i], f.dx, f.dy, coop_breach::Breach::kReach);
                if (!valid(door) || !A::DOES_ENTITY_HAVE_DRAWABLE(door)) continue;
                doors_[i] = {door, way.x, way.y};
                has[i] = true;
            }
            if (has[0] && has[1] && same(doors_[0].door, doors_[1].door)) has[1] = false; // One door needs one push.
            using Say = coop_breach::Breach::Say;
            const auto news = breach_.at(has);
            if (news != Say::Nothing) toast = news == Say::BothDoors ? "Both doors, on GO" : "Breach on GO", toastBad = false;
        }
        if (!f.go) return false;
        const auto whose = breach_.go();
        bool second = false;
        for (std::size_t i = 0; i < 2; ++i) {
            const auto& d = doors_[i];
            if (!whose[i] || !valid(d.door) || !A::DOES_ENTITY_EXIST(d.door)) continue;
            steps.ready("breach_door", false, begin); // They asked for it.
            if (steps.off("breach_door")) continue;
            const float before = natives.heading ? A::GET_ENTITY_HEADING(d.door) : 0.0f;
            A::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(d.door, 1, Vec3{d.dx * coop_breach::Breach::kPush, d.dy * coop_breach::Breach::kPush, 0.0f}, false, false, true, false);
            pushed_[i] = {d.door, before, f.now};
            second |= i == 1;
        }
        opened_ = whose[0] || whose[1];
        return second;
    }
    // Once after GO: a door flew open, so this is worth a slow moment.
    bool opened() { return std::exchange(opened_, false); }

private:
    void watch(std::uint64_t now) {
        for (std::size_t i = 0; i < 2; ++i) {
            auto& p = pushed_[i];
            if (!valid(p.door) || now - p.sinceMs < coop_breach::Breach::kTurnedMs) continue;
            const bool there = A::DOES_ENTITY_EXIST(p.door);
            const float turned = there && natives.heading ? std::remainder(A::GET_ENTITY_HEADING(p.door) - p.heading, 6.2831853f) * 57.29578f : 0.0f;
            if (lines_++ < 20) {
                char line[140];
                std::snprintf(line, sizeof(line), "story_probe: breach: P%zu's door %016llX %s, it turned %.0f degrees", i + 1, there ? static_cast<unsigned long long>(trainer::ModelOf(p.door)) : 0ull,
                              there ? "is there" : "is gone", turned);
                shvi::api()->log(line);
            }
            if (there && natives.heading && !coop_breach::gave_way(turned)) toast = "P" + std::to_string(i + 1) + "'s door does not give", toastBad = true;
            p = {};
        }
    }

    struct Door {
        Ref door{};
        float dx = 0.0f, dy = 0.0f;
    };
    struct Pushed {
        Ref door{};
        float heading = 0.0f;
        std::uint64_t sinceMs = 0;
    };
    coop_breach::Breach breach_;
    std::array<Door, 2> doors_{};
    std::array<Pushed, 2> pushed_{};
    bool opened_ = false;
    int lines_ = 0;
};
