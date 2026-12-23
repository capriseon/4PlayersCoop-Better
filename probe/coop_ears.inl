// The engine side of coop_ears.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_feel.inl.

// Shots and blasts around P2, once P1 is so far away that the game no longer plays them.
class Ears {
public:
    struct Natives {
        bool shooting = false, group = false;
    } natives;
    struct Frame {
        const CloneSlot* p2;
        Ref player;
        Vec3 at, p1At;            // P2 and P1.
        float rx, ry;             // The right of P2's camera.
        float loud;               // As set for P2's gun.
        std::uint64_t now;
    };

    // Seconds of this in the log would say little, so it is added up.
    void update(bool on, const Frame& f, const std::vector<CloneSlot>& clones) {
        if (!on || !f.p2 || !valid(f.p2->actor) || !finite(f.at) || !finite(f.p1At) || !natives.shooting) return;
        const float apart = std::sqrt(dist_sq(f.at, f.p1At));
        if (coop_ears::left_out(apart) <= 0.02f) return;
        for (auto it = lately_.begin(); it != lately_.end();) it = f.now - it->ms > 400 ? lately_.erase(it) : it + 1;
        int played = 0;
        for (const Ref who : combat_candidates(f.player, clones, false)) {
            if (same(who, f.p2->actor) || !A::IS_PED_SHOOTING(who)) continue;
            const Vec3 there = A::GET_ENTITY_COORDS(who, true);
            if (!finite(there)) continue;
            const auto h = coop_ears::heard(there.x - f.at.x, there.y - f.at.y, f.rx, f.ry, apart);
            if (h.loud < 0.03f) continue;
            const auto kind = gun(who);
            // For as long as one shot takes the game says so in every frame.
            const std::uint64_t gap = kind == coop_feel::Gun::Smg || kind == coop_feel::Gun::Rifle || kind == coop_feel::Gun::Heavy ? 95 : 320;
            const auto before = std::find_if(lately_.begin(), lately_.end(), [&](const Shot& s) { return same(s.who, who); });
            if (before != lately_.end()) {
                if (f.now - before->ms < gap) continue;
                before->ms = f.now;
            } else {
                lately_.push_back({who, f.now});
            }
            if (coop_split::ShotBesideP2(kind, h.loud * f.loud, h.pan, h.close)) ++shots_;
            if (++played >= 3) break;
        }
        if (f.now - toldMs_ > 60000 && shots_ + own_ + blasts_ > 0) {
            toldMs_ = f.now;
            char line[160];
            std::snprintf(line, sizeof(line), "story_probe: far apart (%.0f m) the mod has played %d shots around P2, %d of his own and %d blasts", apart, shots_, own_, blasts_);
            shvi::api()->log(line);
        }
    }
    // His own shot. Close to P1 the game's is there, and only gets its low end from coop_boom.h.
    void own(coop_feel::Gun kind, float loud, float apart) {
        const float part = coop_ears::left_out(apart);
        if (part > 0.02f && coop_split::ShotBesideP2(kind, loud * part * 0.9f, 0.0f, true)) ++own_;
    }
    void blast(float away, float loud, float apart) {
        const float part = coop_ears::left_out(apart);
        if (part > 0.02f && coop_split::ShotBesideP2(coop_feel::Gun::Sniper, loud * part * std::clamp(1.6f - away / 30.0f, 0.4f, 1.5f), 0.0f, away < 12.0f)) ++blasts_;
    }

private:
    coop_feel::Gun gun(Ref who) const {
        if (!natives.group) return coop_feel::Gun::Rifle;
        const auto weapon = clone_current_weapon(who, true);
        return weapon ? GunFeel::kind(A::GET_WEAPONTYPE_GROUP(weapon)) : coop_feel::Gun::Pistol;
    }
    struct Shot {
        Ref who;
        std::uint64_t ms;
    };
    std::vector<Shot> lately_;
    std::uint64_t toldMs_ = 0;
    int shots_ = 0, own_ = 0, blasts_ = 0;
};
