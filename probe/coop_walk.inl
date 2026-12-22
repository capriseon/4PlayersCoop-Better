// P2 on foot, away from P1. Included by story_probe.cpp, inside its unnamed namespace, after coop_house.inl.

// The game's straight walk goes to a place next to something. That was always P1: when he turned around, P2's goal
// swung around him with it, further the further apart they were, and while P1 sat in a car P2 had to take the game's
// own path instead. Something that stands still does not have that.
class WalkAnchor {
public:
    struct Natives {
        bool attached = false, heading = false, drawable = false;
    } natives;
    static constexpr float kNear = 2.5f, kFar = 70.0f, kLeave = 110.0f;

    // Nothing when there is nothing suitable around. P2 is at `from`.
    Ref pick(Vec3 from, std::uint64_t now) {
        if (!finite(from)) return {};
        if (valid(thing_) && !still(from)) thing_ = {}, nextMs_ = 0;
        if (valid(next_) && now - seenMs_ >= 300) { // Still in the same place: it does not move.
            const Vec3 there = A::DOES_ENTITY_EXIST(next_) ? A::GET_ENTITY_COORDS(next_, true) : Vec3{NAN, NAN, NAN};
            if (finite(there) && dist_sq(there, nextAt_) < 0.0004f && std::fabs(heading(next_) - nextHeading_) < 0.2f) {
                thing_ = next_, at_ = nextAt_, heading_ = nextHeading_;
                if (lines_++ < 12) {
                    char line[128];
                    std::snprintf(line, sizeof(line), "story_probe: P2 walks by something that stands still, %.0f m away", std::sqrt(dist_sq(there, from)));
                    shvi::api()->log(line);
                }
            }
            next_ = {};
        }
        if (!valid(next_) && now >= nextMs_ && (!valid(thing_) || dist_sq(at_, from) > kFar * kFar)) look(from, now);
        return thing_;
    }
    void forget() { thing_ = next_ = {}, nextMs_ = 0; }

private:
    float heading(Ref thing) const { return natives.heading ? A::GET_ENTITY_HEADING(thing) : 0.0f; }
    bool still(Vec3 from) const {
        if (!A::DOES_ENTITY_EXIST(thing_)) return false;
        const Vec3 there = A::GET_ENTITY_COORDS(thing_, true);
        return finite(there) && dist_sq(there, at_) < 0.0025f && dist_sq(there, from) < kLeave * kLeave && std::fabs(heading(thing_) - heading_) < 0.5f;
    }
    void look(Vec3 from, std::uint64_t now) {
        nextMs_ = now + 1500;
        static std::array<Ref, 768> things;
        const int count = std::min(shvi::world_get_all(SHVI_ENTITY_OBJECT, things.data(), static_cast<int>(things.size())), static_cast<int>(things.size()));
        float best = kFar * kFar;
        for (int i = 0; i < count; ++i) {
            const Ref thing = things[static_cast<std::size_t>(i)];
            if (!valid(thing) || !A::DOES_ENTITY_EXIST(thing)) continue;
            const Vec3 there = A::GET_ENTITY_COORDS(thing, true);
            if (!finite(there)) continue;
            const float away = dist_sq(there, from);
            if (away < kNear * kNear || away >= best) continue; // What he could kick over is no good.
            if ((natives.attached && A::IS_ENTITY_ATTACHED(thing)) || (natives.drawable && !A::DOES_ENTITY_HAVE_DRAWABLE(thing))) continue;
            best = away;
            next_ = thing, nextAt_ = there;
        }
        if (valid(next_)) nextHeading_ = heading(next_), seenMs_ = now;
    }
    Ref thing_{}, next_{};
    Vec3 at_{}, nextAt_{};
    float heading_ = 0.0f, nextHeading_ = 0.0f;
    std::uint64_t nextMs_ = 0, seenMs_ = 0;
    int lines_ = 0;
};

// The game moves people only every few frames when they are far from the player or when his camera does not show them.
// With two cameras taking turns that is every other frame for P2 as soon as P1 looks away: his pose jumps back and
// forth in his own half, and his keys lag. Counts how often it happens, and when it does, has him moved in those
// frames too.
class EveryFrame {
public:
    bool canTell = false, canForce = false;
    static constexpr float kFar = 25.0f;

    template <typename MayForce>
    void update(Ref p2, float apart, bool seen, std::uint64_t now, const MayForce& mayForce) {
        if (!canTell || !std::isfinite(apart) || !A::DOES_ENTITY_EXIST(p2)) return;
        const bool moved = A::WAS_PED_SKELETON_UPDATED(p2) && dispatched();
        auto& c = counts_[(apart > kFar ? 2 : 0) + (seen ? 0 : 1)];
        ++c.frames, c.moved += moved;
        ++recent_, recentMoved_ += moved;
        if (recent_ >= 60) {
            const float part = static_cast<float>(recentMoved_) / static_cast<float>(recent_);
            // Never at all means that the answer means something else.
            const bool want = part < 0.95f && part > 0.02f && canForce;
            if (want && !on_ && lines_++ < 12) {
                char line[160];
                std::snprintf(line, sizeof(line), "story_probe: P2 was moved in only %.0f%% of the frames, %.0f m away and %s, now in all of them", part * 100.0f, apart, seen ? "in P1's view" : "out of P1's view");
                shvi::api()->log(line);
            }
            on_ = want;
            recent_ = recentMoved_ = 0;
        }
        if (on_ && !moved && mayForce()) {
            A::FORCE_PED_AI_AND_ANIMATION_UPDATE(p2, false, false);
            ++forced_;
        }
        if (now >= sayMs_) {
            if (sayMs_) {
                char line[200];
                const auto part = [](const Count& n) { return n.frames ? 100 * n.moved / n.frames : -1; };
                std::snprintf(line, sizeof(line), "story_probe: the game moved P2 in %d%% of the frames near P1, %d%% when P1 looked away, far off %d%% and %d%%, helped along in %d", part(counts_[0]), part(counts_[1]), part(counts_[2]), part(counts_[3]), forced_);
                shvi::api()->log(line);
            }
            sayMs_ = now + 30000;
            for (auto& n : counts_) n = {};
            forced_ = 0;
        }
    }

private:
    struct Count { int frames = 0, moved = 0; };
    Count counts_[4];
    int recent_ = 0, recentMoved_ = 0, forced_ = 0, lines_ = 0;
    bool on_ = false;
    std::uint64_t sayMs_ = 0;
};
