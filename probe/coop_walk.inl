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
        std::array<Ref, 128> things{};
        const int count = objects_near(from, kNear, kFar, things.data(), 24);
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

// The game leaves people in their pose for a frame or more when the camera of the moment does not show them, and with two
// cameras taking turns that is every other frame for everybody only one of the two sees. They then walk at half the rate,
// and everything that builds on how they move (the sharper picture, the frames in between) guesses wrong. Both players and
// whoever is near one of them are watched, and where a frame would leave somebody out he is moved along. P1 himself is only
// watched. They are also who the picture is asked about (coop_movers.h).
class LivePoses {
public:
    bool canForce = false, canBones = false, canSpeed = false, canSeat = false;
    static constexpr std::size_t kMost = 6; // Near each of them.
    struct Frame {
        Ref p2, p1;
        Vec3 at, p1At;                              // Where the two of them are,
        std::array<Vec3, 2> eye, forward;           // and P1's and P2's cameras.
        bool on;
        int next;              // Whose frame comes now.
        float dt;
        std::uint64_t now;
    };
    std::vector<coop_movers::Mover> movers; // Of this frame.

    template <typename MayForce>
    void update(const Frame& f, const std::vector<CloneSlot>& clones, const MayForce& mayForce) {
        const int drawn = std::exchange(last_, f.next);
        movers.clear();
        if (!canBones || !finite(f.at) || !finite(f.p1At)) return;
        if (f.now >= pickMs_) pickMs_ = f.now + 700, pick(f, clones);
        // Now and then without help, to see whether it is still needed.
        const bool rests = f.now % 8000 < 900;
        std::vector<Ref> cars;
        for (auto& one : near_) {
            if (!valid(one.who) || !loaded(one.who) || (one.kind != 0 && one.kind != 2 && A::IS_ENTITY_DEAD(one.who))) continue;
            const Vec3 body = A::GET_ENTITY_COORDS(one.who, true);
            if (!finite(body)) continue;
            if (canSeat && A::IS_PED_IN_ANY_VEHICLE(one.who, false, false, true)) {
                const Ref car = A::GET_VEHICLE_PED_IS_USING(one.who, false);
                if (valid(car) && std::none_of(cars.begin(), cars.end(), [&](Ref c) { return same(c, car); })) cars.push_back(car);
                continue; // Whoever sits does not swing his feet.
            }
            const Vec3 foot = A::GET_WORLD_POSITION_OF_ENTITY_BONE(one.who, one.bone);
            if (!finite(foot)) continue;
            // In the picture of the frame that comes now, and in the other player's.
            const auto in = [&](int whose) {
                const auto& e = f.eye[static_cast<std::size_t>(whose)];
                const auto& ahead = f.forward[static_cast<std::size_t>(whose)];
                const Vec3 to{body.x - e.x, body.y - e.y, body.z - e.z};
                const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
                return away < 1.0f || (to.x * ahead.x + to.y * ahead.y + to.z * ahead.z) / away > 0.62f;
            };
            const bool now = in(f.next & 1), shown = in(drawn & 1);
            const float speed = A::GET_ENTITY_SPEED(one.who);
            const int before = one.watch.frames, stood = one.watch.stood;
            one.watch.sample(foot.x - body.x, foot.y - body.y, foot.z - body.z, speed, drawn, one.helped, f.dt);
            auto& count = counts_[static_cast<std::size_t>(one.kind * 2 + (shown ? 0 : 1))];
            count.frames += one.watch.frames - before, count.stood += one.watch.stood - stood;
            // What counts is the frame that shows him. Whether he moved on in the one that does not, nobody sees; 5.3 helped
            // only there, and so never.
            const bool may = f.on && canForce && !off_ && !rests && one.kind != 2;
            const bool wants = may && now && one.watch.stands(f.next);
            one.helped = wants && mayForce();
            one.watch.helping(may && (one.watch.stands(0) || one.watch.stands(1)));
            if (one.helped) A::FORCE_PED_AI_AND_ANIMATION_UPDATE(one.who, false, false), ++forced_;
            if (one.watch.too_fast() && !std::exchange(off_, true)) {
                char line[160];
                std::snprintf(line, sizeof(line), "story_probe: moving people along makes them move too fast (%.2f instead of %.2f), so it stops", one.watch.pace(true), one.watch.pace(false));
                shvi::api()->log(line);
            }
            if (speed > 1.2f) mover(one.who, body, true);
        }
        for (const Ref car : cars)
            if (A::DOES_ENTITY_EXIST(car) && A::GET_ENTITY_SPEED(car) > 2.0f) mover(car, A::GET_ENTITY_COORDS(car, true), false);
        if (f.now >= sayMs_) {
            if (sayMs_) {
                char line[320];
                const auto part = [&](std::size_t i) { return counts_[i].frames >= 20 ? 100 * counts_[i].stood / counts_[i].frames : -1; };
                std::snprintf(line, sizeof(line), "story_probe: poses that stood still for a frame while walking, in frames that show them and in the others: P2 %d%% %d%%, near P2 %d%% %d%%, P1 %d%% %d%%, near P1 %d%% %d%%; helped along %d times%s",
                              part(0), part(1), part(2), part(3), part(4), part(5), part(6), part(7), forced_, off_ ? ", off" : "");
                shvi::api()->log(line);
            }
            sayMs_ = f.now + 30000, counts_ = {}, forced_ = 0;
        }
    }

private:
    struct One { Ref who{}; std::int32_t bone = -1; int kind = 0; bool helped = false; coop_strides::Watch watch; }; // P2, near him, P1, near him.
    struct Count { int frames = 0, stood = 0; };

    void mover(Ref who, Vec3 at, bool person) {
        if (!canSpeed || movers.size() >= coop_movers::kMost || !finite(at)) return;
        const Vec3 v = shvi::invoke<Vec3>(kGetEntityVelocity, who.lo, who.hi);
        if (finite(v)) movers.push_back({{at.x, at.y, at.z}, {v.x, v.y, v.z}, person});
    }
    void pick(const Frame& f, const std::vector<CloneSlot>& clones) {
        struct Found { float away; Ref who; int kind; };
        std::array<std::vector<Found>, 2> found;
        for (const Ref p : combat_candidates(f.p1, clones, false)) {
            if (same(p, f.p1) || same(p, f.p2) || !loaded(p)) continue;
            const Vec3 at = A::GET_ENTITY_COORDS(p, true);
            if (!finite(at)) continue;
            const float two = dist_sq(at, f.at), one = dist_sq(at, f.p1At);
            if (std::min(one, two) < 35.0f * 35.0f) found[one < two].push_back({std::min(one, two), p, one < two ? 3 : 1});
        }
        std::vector<Found> all{{0.0f, f.p2, 0}, {0.0f, f.p1, 2}};
        for (auto& side : found) {
            std::sort(side.begin(), side.end(), [](const Found& a, const Found& b) { return a.away < b.away; });
            if (side.size() > kMost) side.resize(kMost);
            all.insert(all.end(), side.begin(), side.end());
        }
        std::vector<One> next;
        for (const auto& [away, who, kind] : all) {
            const auto known = std::find_if(near_.begin(), near_.end(), [&](const One& o) { return same(o.who, who); });
            if (known != near_.end()) { next.push_back(*known), next.back().kind = kind; continue; }
            One one;
            one.who = who, one.kind = kind;
            one.bone = A::GET_ENTITY_BONE_INDEX_BY_NAME(who, static_cast<std::int32_t>(joaat("skel_l_foot")));
            if (dispatched() && one.bone >= 0) next.push_back(one);
        }
        near_ = std::move(next);
    }
    static bool loaded(Ref who) { return A::DOES_ENTITY_EXIST(who) && A::DOES_ENTITY_HAVE_DRAWABLE(who); }

    std::vector<One> near_;
    std::array<Count, 8> counts_{};
    std::uint64_t pickMs_ = 0, sayMs_ = 0;
    int last_ = 0, forced_ = 0;
    bool off_ = false;
};
