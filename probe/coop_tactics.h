#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

// Planning and pulling things off together. No engine calls in here: those are in story_probe.cpp.
namespace coop_tactics {

inline constexpr float kPi = 3.14159265f;

// Extras that are only on or off. The menu, coop.ini and the script all go by this list.
enum class Extra { SeeEveryone, KeepDetail, EvenLight, Compass, Hints, TargetInfo, Toasts, Whistle, Heal, OwnLight, OwnShadows,
                   Faces, Magazines, Doors, Noticed, JobScore, SlowMoments, Loot, Bodies, Hostages, Limp, Races, Chaos, SafeHouse, Bystanders, Contracts, GunFeel, Guards, MoreDetail, Smooth,
                   SwapSeats, CleanScene, Breach, Decoy, Tracks, Season, HitParts, SteadyLight, GunPunch, QuickFeet, Fsr, Crimes, FarWorld, GetUp, OwnStore, LivePoses, StepSway, LockOn, HeadLooks, BothEars, Third, OwnNeural, OwnLens, OwnHud, SameDetail, Count };
inline constexpr std::size_t kExtras = static_cast<std::size_t>(Extra::Count);
enum class Place { Teamwork, Split, Crew }; // The menu page it is on.
struct Switch {
    const char* setting;
    const char* label;
    const char* hint;
    Place page;
    bool startsOff = false;
};
inline constexpr std::array<Switch, kExtras> switches{{
    {"p2_see_everyone", "P2 sees everyone (test)", "Also draws the people P1 is not looking at. Off while P1 aims. Turn it off if P1's camera or steering acts up", Place::Split},
    {"p2_keep_detail", "Full detail around P2 (test)", "People, cars and textures near P2 keep their detail when P1 is somewhere else", Place::Split},
    {"split_even_light", "Even out brightness", "Helps when one of you is indoors and the other is in the sun", Place::Split},
    {"p2_compass", "P2 compass", "A strip at the top of P2's half with P1, marked people and the marked place", Place::Teamwork},
    {"p2_hints", "P2 key hints", "Shows a key when it would do something right now", Place::Teamwork},
    {"p2_target_info", "P2 target info", "Health and distance of whoever is under P2's crosshair", Place::Teamwork},
    {"team_messages", "Team messages", "Says when you are noticed and when everybody you marked is down", Place::Teamwork},
    {"p2_whistle", "P2 whistle (test)", "J brings the nearest person who has not noticed you over to P2", Place::Teamwork},
    {"p2_heal", "P2-P4 heal slowly", "Out of trouble, health comes back up to half", Place::Teamwork},
    {"split_own_light", "Separate lighting (test)", "Reflections and bounced light no longer build on the other player's picture. Needs Ray Reconstruction to stay smooth", Place::Split},
    {"split_own_shadows", "Separate shadows (test)", "Shadows, fog and whatever else builds up over time get a last frame per player. Costs some video memory", Place::Split},
    {"split_full_faces", "Characters keep detail (test)", "You and your friend no longer turn plain when the two of you are far apart", Place::Split},
    {"p2_magazines", "Magazines and reloading", "Teammates' guns hold as much as the game says. R reloads, and an empty gun reloads by itself", Place::Teamwork},
    {"p2_doors", "P2 busts doors open (test)", "Sprint into a door and it flies open. Locked ones stay shut", Place::Teamwork},
    {"p2_noticed", "People fear P2's gun (test)", "Point a gun at someone: hands go up, and he runs once you look away. Armed people fight back", Place::Teamwork},
    {"job_score", "Job score", "Mark everybody first. When the last one is down you get a grade, and who carried", Place::Crew},
    {"slow_moments", "Slow moments", "Time slows down when you are first noticed and when the last marked one falls", Place::Crew},
    {"p2_bag", "P2's bag (test)", "P2 takes money and loot too. Stand together and it goes to P1, so it can be sold as usual", Place::Crew},
    {"p2_bodies", "Drag bodies (test)", "Caps Lock next to a body. Again puts it down", Place::Crew},
    {"p2_hostages", "Hostages (test)", "Caps Lock next to someone with his hands up: a shield. Hold it to tie him up. Unwatched people run", Place::Crew},
    {"limp", "P2 limps when hurt (test)", "Below a third of his health, until he is better", Place::Crew},
    {"races", "Races", "P2 marks a place far away and presses Y: 3-2-1-go, and whoever gets there first wins", Place::Crew},
    {"chaos", "Chaos (test)", "Every minute or so something happens to the whole world for 20 seconds", Place::Crew, true},
    {"safe_house", "Safe house (test)", "A place of your own. Get home together to rest, fill up on ammo, fix the car and lose the police. F8, Crew, Safe house", Place::Crew},
    {"p2_bystanders", "People notice P2 (test)", "They stumble when he runs into them, walk off from his gun, turn around when he follows them. Drivers brake, police step in", Place::Teamwork},
    {"contracts", "Contracts (test)", "A place you know and a way to do it, for a bonus on top of the haul. F8, Crew, Contracts", Place::Crew},
    {"p2_gun_feel", "P2 feels the fight", "Hits, blasts and near misses shake P2's camera and picture, guns kick by kind, and colour drains when he is badly hurt", Place::Teamwork},
    {"guards_mind_p2", "Guards mind P2 (test)", "People who guard a place lose patience when P2 hangs around with a gun, and go for him when he points it at them", Place::Teamwork},
    {"more_detail", "More detail for both (test)", "Objects, cars, trees and textures keep their detail further out while the screen is split. Costs some speed and video memory", Place::Split},
    {"smooth_halves", "Smoother halves (test)", "Fills in the frame each of you misses while the other one is drawn, so both halves move twice as smoothly. Needs DLSS", Place::Split},
    {"swap_seats", "Swap seats while driving (test)", "E next to P1 asks for the wheel. It is P2's when P1 lets go of the gas. E again gives it back. Needs a free back seat", Place::Teamwork},
    {"clean_scene", "Bodies count (test)", "The job score minds bodies that a guard gets to see. Drag them out of sight for a few points more", Place::Crew},
    {"breach", "Breach doors together (test)", "Stand at a door, one each if you like, and press Y. On GO the doors fly open", Place::Teamwork},
    {"car_decoy", "Cars as a distraction (test)", "J at a parked car: its alarm goes off, or P2 starts the engine when he stands beside it. Somebody comes to look", Place::Teamwork},
    {"race_tracks", "Race tracks", "Drive a way once and mark its gates, then race it against each other or the clock. F8, Crew, Race tracks", Place::Crew},
    {"season", "Season", "Jobs carried, races, tracks and cars brought home add up. First to 15 points wins, and the loser drives", Place::Crew},
    {"hit_parts", "Hits count where they land (test)", "P2 shoots a leg: he goes down and limps. An arm: he loses his gun. The head: that was it", Place::Teamwork},
    {"steady_light", "Steady light (test)", "Shadows in corners and bounced light go on from the same player's last frame instead of starting over, so they no longer flicker", Place::Split},
    {"p2_gun_sound", "P2's gun has punch", "Adds the low end and the tail that the game leaves out of anybody's shots but P1's", Place::Teamwork},
    {"p2_quick_feet", "P2 starts and stops like P1 (test)", "He is on his way sooner and stands sooner after you let go of the keys", Place::Teamwork},
    {"fsr_halves", "FSR frame generation (test)", "AMD's frame generation for each half, instead of Smoother halves. Cleaner edges, but you both see everything one frame later", Place::Split},
    {"p2_crimes", "People report P2 (test)", "Whoever sees P2 rob, steal, shoot or threaten runs, and one of them calls the police. Stop him before he is done and nobody comes. The police go for whoever did it", Place::Teamwork},
    {"far_world", "World for both when far apart (test)", "Beyond 120 m the game keeps the ground loaded between the two of you, not only around P1. P2 gets further before he runs out of road", Place::Split},
    {"get_up", "Get each other up (test)", "Whoever is nearly dead goes down instead and waits for half a minute. Stand by him for a moment and he gets up", Place::Teamwork},
    {"own_store", "Bounced light for each (test)", "The light that comes back from walls and ground is remembered for each of you. Off unless you see that it helps: it can put light in the wrong place", Place::Split, true},
    {"live_poses", "Smooth people for P2 (test)", "The game moves people only now and then while P1 looks away from them. Whoever is near P2 is moved in every frame", Place::Split},
    {"step_sway", "P2's camera moves with his steps", "As P1's does. How much is measured from P1's own while you play", Place::Split},
    {"lock_on", "P2 picks people out (test)", "Right mouse with empty hands: the camera comes round to somebody, P2 looks at him and hits go his way. V greets or calms down, B insults or provokes. A flick of the mouse takes the next one", Place::Teamwork},
    {"p2_looks", "P2 turns his head (test)", "He looks where the mouse looks, as far as his neck goes", Place::Teamwork},
    {"sound_both", "Sound for both (test)", "The game listens from P1 instead of jumping between you, and shots around P2 are heard however far he is. Measures for a minute the first time you are apart", Place::Split},
    {"fsr_3x", "FSR 3x instead of 2x (test)", "Two more pictures between two of the game's. It compares for a while first, and goes back to 2x where it is not smoother", Place::Split},
    {"own_dlss5", "DLSS 5 for each (test)", "DLSS 5 remembers its last picture, and that one was always the other player's. With this each of you has his own, which takes more video memory", Place::Split},
    {"sharp_halves", "Sharper halves (test)", "Each half is drawn with the whole picture instead of the middle of it: twice the detail for the same work. Needs DLSS and one half above the other", Place::Split},
    {"p2_no_hud", "No HUD of P1's for P2 (test)", "P1's map, crosshair and numbers stay out of P2's half. Turn it off if P1's map blinks or is gone", Place::Split},
    {"same_detail", "Same detail for both (test)", "People, cars and things keep the level that suits whoever of you is closer, instead of changing with every picture. The first few seconds apart are only measured", Place::Split},
}};
using Switches = std::array<bool, kExtras>;
constexpr std::size_t at(Extra e) { return static_cast<std::size_t>(e); }

// Where something is on a compass strip that shows `span` radians, from -1 to 1. Headings grow to the left,
// as the game counts them. Things outside stop at the ends when `clamp` is set.
inline std::optional<float> on_compass(float heading, float facing, float span, bool clamp) {
    const float off = std::remainder(facing - heading, 2.0f * kPi) / (span * 0.5f);
    if (!std::isfinite(off)) return {};
    if (off < -1.0f || off > 1.0f) return clamp ? std::optional<float>(off < 0.0f ? -1.0f : 1.0f) : std::nullopt;
    return off;
}
inline float heading_to(float dx, float dy) { return std::atan2(-dx, dy); }

// 3, 2, 1, go, for both of you.
struct Countdown {
    static constexpr std::uint64_t kStep = 800, kGo = 900;
    std::uint64_t startedMs = 0;

    void toggle(std::uint64_t now) { startedMs = running(now) ? 0 : now; }
    bool running(std::uint64_t now) const { return startedMs && now - startedMs < 3 * kStep + kGo; }
    // How far into the current step, 0 to 1, for the size of the number.
    float phase(std::uint64_t now) const {
        const auto t = now - startedMs;
        return t < 3 * kStep ? static_cast<float>(t % kStep) / kStep : static_cast<float>(t - 3 * kStep) / kGo;
    }
    const char* words(std::uint64_t now) const {
        if (!running(now)) return "";
        constexpr const char* steps[]{"3", "2", "1", "GO"};
        return steps[std::min<std::uint64_t>((now - startedMs) / kStep, 3)];
    }
};

// P2 keeps his gun on someone and fires together with P1.
struct SyncShot {
    static constexpr std::uint64_t kFireMs = 140, kPatienceMs = 45000;
    std::uint64_t armedMs = 0, firedMs = 0, lostMs = 0;

    bool armed() const { return armedMs != 0; }
    void toggle(std::uint64_t now) {
        armedMs = armedMs ? 0 : now;
        lostMs = 0;
    }
    // True while P2's trigger has to be down.
    bool update(bool aiming, bool p1Shot, std::uint64_t now) {
        if (firedMs && now - firedMs < kFireMs) return true;
        firedMs = 0;
        if (!armedMs) return false;
        if (aiming) lostMs = 0;
        else if (!lostMs) lostMs = now;
        if ((lostMs && now - lostMs > 600) || now - armedMs > kPatienceMs) {
            armedMs = lostMs = 0;
            return false;
        }
        if (!p1Shot || !aiming) return false;
        armedMs = 0;
        firedMs = now;
        return true;
    }
};

// A place someone pointed at.
struct Ping {
    static constexpr std::uint64_t kStayMs = 20000, kFadeMs = 1500;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    std::uint64_t setMs = 0;

    bool shown(std::uint64_t now) const { return setMs && now - setMs < kStayMs; }
    float strength(std::uint64_t now) const {
        return shown(now) ? std::min(1.0f, static_cast<float>(kStayMs - (now - setMs)) / kFadeMs) : 0.0f;
    }
};

// Follows the people the team marked, from the first mark until the last one is down.
struct Raid {
    int down = 0;
    bool noticed = false;
    std::uint64_t startedMs = 0;

    enum class News { None, Noticed, Done };
    // `standing` and `alerted` are what the board says now, `fallen` how many marks went away because the person died.
    News update(int standing, int alerted, int fallen, std::uint64_t now) {
        if (standing && !startedMs) *this = {0, false, now};
        if (!startedMs) return News::None;
        down += fallen;
        if (alerted && !std::exchange(noticed, true)) return standing > 0 ? News::Noticed : News::None;
        if (standing) return News::None;
        if (down >= 2) return News::Done;
        *this = {};
        return News::None;
    }
    std::string summary(std::uint64_t now) const {
        const auto seconds = static_cast<unsigned>((now - startedMs) / 1000);
        char words[96];
        std::snprintf(words, sizeof(words), "All %d down in %u:%02u.%s", down, seconds / 60, seconds % 60,
                      noticed ? "" : " Nobody noticed a thing");
        return words;
    }
};

// Health comes back by itself once nothing has hit for a while, as it does for P1, up to half.
struct Heal {
    static constexpr std::uint64_t kQuietMs = 7000, kStepMs = 500;
    int last = -1;
    std::uint64_t hurtMs = 0, stepMs = 0;

    // The health to set, if any.
    std::optional<int> update(int health, int most, std::uint64_t now) {
        if (last < 0 || health < last) hurtMs = now;
        last = health;
        if (health <= 0 || most <= 0 || health >= most / 2 || now - hurtMs < kQuietMs || now - stepMs < kStepMs) return {};
        stepMs = now;
        last = std::min(most / 2, health + std::max(1, most / 50));
        return last;
    }
};

// Somebody on the way to a sound.
struct Lure {
    static constexpr std::uint64_t kAgainMs = 4000, kWalkMs = 16000, kLookMs = 4500;
    enum class State { None, Walking, Looking } state = State::None;
    std::uint64_t sinceMs = 0, whistledMs = 0, walkMs = kWalkMs;
    float x = 0.0f, y = 0.0f, z = 0.0f;

    bool ready(std::uint64_t now) const { return !whistledMs || now - whistledMs >= kAgainMs; }
    // Whoever has further to go gets more time.
    void start(float px, float py, float pz, std::uint64_t now, float away = 0.0f) {
        walkMs = std::max(kWalkMs, static_cast<std::uint64_t>(std::clamp(away, 0.0f, 100.0f) * 1100.0f));
        state = State::Walking;
        sinceMs = whistledMs = now;
        x = px, y = py, z = pz;
    }
    enum class Step { Nothing, Look, Release };
    Step update(float distance, std::uint64_t now) {
        if (state == State::Walking) {
            if (distance > 1.8f && now - sinceMs < walkMs) return Step::Nothing;
            state = State::Looking;
            sinceMs = now;
            return Step::Look;
        }
        if (state == State::Looking && now - sinceMs >= kLookMs) {
            state = State::None;
            return Step::Release;
        }
        return Step::Nothing;
    }
};

// How close aiming looks, by the kind of gun, in degrees up and down.
enum class Gun { Other, Rifle, Sniper };
inline float aim_fov(Gun gun, float normal) { return gun == Gun::Sniper ? 20.0f : gun == Gun::Rifle ? 38.0f : normal; }
inline float aim_distance(Gun gun) { return gun == Gun::Sniper ? 1.35f : 1.97f; }

// How far detail has to reach for something near P2 when the game measures from P1.
inline int detail_reach(float toP1, float toP2, int now) {
    if (!std::isfinite(toP1) || !std::isfinite(toP2) || toP1 <= toP2 + 8.0f) return now;
    return std::max(now, std::min(static_cast<int>(toP1 - toP2) + std::max(now, 120), 1500));
}

// What a change costs: frames per second in the ten seconds before it and in ten afterwards, said once.
struct BeforeAfter {
    static constexpr float kSpan = 10.0f, kSettle = 4.0f;
    float rate = 0.0f, time = 0.0f, frames = 0.0f, waited = 0.0f;
    bool done = false;

    template <typename Say>
    void update(bool on, float dt, const Say& say) {
        if (done || !(dt > 0.0f) || dt > 0.5f) return;
        if (!on) { // The latest stretch counts.
            time += dt, frames += 1.0f;
            if (time >= kSpan) rate = frames / time, time = frames = 0.0f;
            return;
        }
        if (waited == 0.0f) {
            if (rate <= 0.0f && time > 2.0f) rate = frames / time;
            time = frames = 0.0f;
        }
        if ((waited += dt) < kSettle) return;
        time += dt, frames += 1.0f;
        if (time < kSpan) return;
        done = true;
        if (rate > 0.0f) say(rate, frames / time);
    }
};

inline constexpr char cap_setting[] = "frame_cap";
inline int next_cap(int cap) { return cap == 90 ? 120 : cap == 120 ? 60 : 90; }

} // namespace coop_tactics
