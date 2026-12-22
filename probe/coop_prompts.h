#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

// The game draws its own buttons, meters and choices for P1 near the edges of the whole picture, which P1's half
// cuts away. While they matter, P1's half shows his whole picture, smaller. This decides when. No engine calls.
namespace coop_prompts {

enum class Mode { Automatic, Always, ByHand };
inline constexpr char setting[] = "split_p1_prompts";
inline constexpr std::array<const char*, 3> keys{"auto", "always", "hand"};
inline constexpr std::array<const char*, 3> labels{"Automatic", "Always", "Only by hand"};
inline Mode parse(std::string_view value) {
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (value == keys[i]) return static_cast<Mode>(i);
    return Mode::Automatic;
}
inline Mode next(Mode m) { return static_cast<Mode>((static_cast<std::size_t>(m) + 1) % keys.size()); }

enum class Reason { None, Focus, Person, Item, Activity, Controls };
inline constexpr std::array<const char*, 6> reasons{
    "nothing", "holding L2 without a gun", "someone to talk to", "using something", "an activity", "the game gave the sticks or triggers another job"};

// What P1 is doing right now.
struct Moment {
    bool onFoot = true, aiming = false, fighting = false;
    bool focusHeld = false;  // L2 without a gun in hand.
    bool person = false;     // The game has somebody picked for him to talk to, close by.
    float speed = 0.0f;
    bool item = false, activity = false, controls = false;
};
inline Reason why(const Moment& m) {
    if (!m.onFoot || m.aiming || m.fighting) return Reason::None;
    if (m.controls) return Reason::Controls;
    if (m.activity) return Reason::Activity;
    if (m.item) return Reason::Item;
    if (m.focusHeld) return Reason::Focus;
    // Walking past people is not talking to them.
    if (m.person && m.speed < 1.0f) return Reason::Person;
    return Reason::None;
}

// Comes up once a reason has lasted a moment and stays a little after it, so the picture does not flicker.
class Watch {
public:
    static constexpr std::uint64_t kStay = 3000;
    static constexpr std::uint64_t wait(Reason r) { return r == Reason::Focus ? 150 : r == Reason::Person ? 500 : 300; }

    bool update(Reason now, bool blocked, std::uint64_t ms) {
        if (blocked) { // Guns out: he needs his own view back at once.
            *this = {};
            return false;
        }
        if (now == Reason::None) {
            sinceMs_ = 0;
        } else {
            if (!sinceMs_) sinceMs_ = ms;
            if (ms - sinceMs_ >= wait(now)) {
                reason_ = now;
                untilMs_ = ms + kStay;
            }
        }
        if (ms >= untilMs_) reason_ = Reason::None;
        return reason_ != Reason::None;
    }
    Reason reason() const { return reason_; }

private:
    Reason reason_ = Reason::None;
    std::uint64_t sinceMs_ = 0, untilMs_ = 0;
};

constexpr std::uint32_t joaat(std::string_view name) {
    std::uint32_t h = 0;
    for (const char c : name) {
        h += static_cast<unsigned char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

// The game's table of which button does what right now. Same places and rules as VODKA's own minigame
// detection (native_actions.rs), read only. Lifting, lockpicking and the like take over the right stick or both triggers.
namespace inputs {
inline constexpr std::uint64_t kControls = 0x0ab77bd4, kSources = 0x0ab77e80;
inline constexpr std::size_t kControlSize = 0x160, kGroupSize = 0x790, kRecord = 0x78;
inline constexpr std::uint32_t kRightX = 0x3012, kRightY = 0x3013, kLeftTrigger = 0x3009, kRightTrigger = 0x300c;
inline constexpr std::uint32_t kRadio = 0x69cf4b1f;
inline constexpr std::array<std::uint32_t, 16> looking{
    joaat("INPUT_LOOK_LR"), joaat("INPUT_LOOK_UD"), joaat("INPUT_LOOK_UP_ONLY"), joaat("INPUT_LOOK_DOWN_ONLY"),
    joaat("INPUT_LOOK_LEFT_ONLY"), joaat("INPUT_LOOK_RIGHT_ONLY"), joaat("INPUT_VEH_LOOK_LR"), joaat("INPUT_VEH_LOOK_UD"),
    joaat("INPUT_VEH_GUN_LR"), joaat("INPUT_VEH_GUN_UD"), joaat("INPUT_VEH_TURRET_LR"), joaat("INPUT_VEH_TURRET_UD"),
    joaat("INPUT_VEH_SUB_TURN_LR"), joaat("INPUT_VEH_SUB_PITCH_UD"), joaat("INPUT_AIM_LOOK_LR"), joaat("INPUT_AIM_LOOK_UD")};

struct Found {
    bool stick = false, triggers = false;
    std::uint32_t control = 0; // Who has the stick.
    bool any() const { return stick || triggers; }
};

// `read(address, to, bytes)` copies memory and says whether it could.
template <class Read>
Found scan(std::uint64_t base, Read&& read, std::vector<std::uint8_t>& groups) {
    const auto fine = [](std::uint64_t at) { return at >= 0x10000 && (at >> 47) == 0 && (at & 3) == 0; };
    std::uint32_t controlCount = 0, groupCount = 0;
    std::uint64_t controls = 0, table = 0;
    if (!read(base + kControls, &controlCount, 4) || !read(base + kControls + 4, &controls, 8) ||
        !read(base + kSources, &groupCount, 4) || !read(base + kSources + 8, &table, 8)) return {};
    groupCount &= 0x0fffffff;
    if (!controlCount || controlCount >= 100000 || !fine(controls) || !groupCount || groupCount >= 4096 || !fine(table)) return {};
    groups.resize(groupCount * kGroupSize);
    if (!read(table, groups.data(), groups.size())) return {};
    bool look = false, left = false, right = false, radio = false;
    std::uint32_t other = 0;
    for (std::size_t g = 0; g < groupCount; ++g) {
        const auto* block = groups.data() + g * kGroupSize;
        for (std::size_t j = 0; j < 16; ++j) {
            if (block[j] >= 0x80) continue;
            const auto* record = block + 0x10 + j * kRecord;
            std::uint32_t key = 0;
            std::memcpy(&key, record, 4);
            if (key != kRightX && key != kRightY && key != kLeftTrigger && key != kRightTrigger) continue;
            for (const std::size_t list : {std::size_t{0x0c}, std::size_t{0x1c}}) {
                std::uint32_t count = 0;
                std::uint64_t at = 0;
                std::memcpy(&count, record + list, 4);
                std::memcpy(&at, record + list + 4, 8);
                std::array<std::uint64_t, 256> mappings;
                if (!count || count > mappings.size() || !fine(at) || !read(at, mappings.data(), count * 8)) continue;
                for (std::uint32_t q = 0; q < count; ++q) {
                    std::uint8_t mapping[0x42];
                    if (!fine(mappings[q]) || !read(mappings[q], mapping, sizeof(mapping)) || mapping[0x41] != 1) continue;
                    std::uint16_t control = 0;
                    std::memcpy(&control, mapping + 0x18, 2);
                    std::uint8_t about[0x31]; // From the name at +0x128 to the flags at +0x158.
                    if (control >= controlCount || !read(controls + control * kControlSize + 0x128, about, sizeof(about)) || !(about[0x30] & 2)) continue;
                    std::uint32_t name = 0;
                    std::memcpy(&name, about, 4);
                    if (key == kLeftTrigger) left |= name == joaat("INPUT_SCRIPT_LT");
                    else if (key == kRightTrigger) right |= name == joaat("INPUT_SCRIPT_RT");
                    else if (std::find(looking.begin(), looking.end(), name) != looking.end()) look = true;
                    else if (name == kRadio) radio = true;
                    else if (!other) other = name;
                }
            }
        }
    }
    const bool stick = !look && !radio && other;
    return {stick, left && right, stick ? other : 0};
}
} // namespace inputs

} // namespace coop_prompts
