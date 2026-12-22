#pragma once

#include <cstdint>
#include <optional>

#include "coop_keyboard.h"

#include <cstdint>

// Player weapons in build 1794606036 (nativedb/db/1794606036/names/weapons.tsv),
// so a picked-up gun shows its real name and lands on the right number key.
namespace coop_weapons {

struct Weapon {
    std::uint32_t hash;
    const char* name;
    coop_keyboard::WeaponSlot slot;
};

using Slot = coop_keyboard::WeaponSlot;
inline constexpr Weapon catalog[]{
    {0x5875B5DCu, "Klose K17", Slot::Pistol}, {0x362C337Eu, "Girardi ES9", Slot::Pistol},
    {0x63701876u, "Duke 1922", Slot::Pistol}, {0x29EB8AE0u, "Fairview Kalinga .50", Slot::Pistol},
    {0xA0F6D6A7u, "Scorpio Nipper .38", Slot::Pistol}, {0x9FCAD864u, "Schlamm DRX", Slot::Pistol},
    {0x63900E61u, "Duke Mustang .357", Slot::Pistol}, {0xB0942FB7u, "Hawk & Little .38", Slot::Pistol},
    {0x40C2BFB8u, "Wortham WCR1", Slot::Pistol}, {0xA96D4140u, "Scorpio Akulus", Slot::Pistol},
    {0x796A1F2Au, "Hawk & Little Morgan", Slot::Pistol},
    {0x9B877501u, "Vom Feuer VF5", Slot::Smg}, {0x78F78BADu, "AdB PD-90", Slot::Smg},
    {0x241C85A2u, "Wortham W-10", Slot::Smg}, {0x42A2194Au, "Schlamm DW-9", Slot::Smg},
    {0x5EA6E528u, "BZI Vatra", Slot::Smg}, {0x817F229Bu, "Zhang Wu Type 9", Slot::Smg},
    {0x3B209582u, "Deever Tech DSG", Slot::Smg},
    {0xF238661Cu, "Moreland 850", Slot::Shotgun}, {0xA4C51AAEu, "Girardi Super400", Slot::Shotgun},
    {0x62315124u, "Kozlov KVGA-12", Slot::Shotgun}, {0x8A47693Cu, "Goodwin Comshot 12", Slot::Shotgun},
    {0x6EE185ACu, "Mason & Keen Longshot", Slot::Shotgun}, {0x3A7F4DE1u, "Shrewsbury Drifter", Slot::Shotgun},
    {0x2E40179Cu, "Girardi AZ1200", Slot::Shotgun},
    {0x298D4E30u, "Duke 556", Slot::Rifle}, {0x5DD5E66Du, "Kozlov KZ-59", Slot::Rifle},
    {0xD20C3144u, "AdB FRA", Slot::Rifle}, {0x1CDD313Eu, "Hillinger Heathen", Slot::Rifle},
    {0xB371B958u, "Vom Feuer VF-G1", Slot::Rifle}, {0xE685E32Fu, "Hawk & Little Mediator", Slot::Rifle},
    {0x5694B416u, "Wortham W-22", Slot::Rifle},
    {0x13A8DC79u, "Laird 350", Slot::Sniper}, {0xF6F083A9u, "Fairview FF-50", Slot::Sniper},
    {0x3DB03763u, "Shrewsbury SM-69", Slot::Sniper}, {0x2F824957u, "Fairview FF-SR", Slot::Sniper},
    {0x77080F3Eu, "Wortham W-14", Slot::Sniper}, {0xACBF3E81u, "Hillinger M306", Slot::Sniper},
    {0xD1882243u, "AdB M350", Slot::Heavy}, {0xF2FB85F4u, "Goodwin LMG 6", Slot::Heavy},
    {0x9A605B86u, "Hillinger Boomer", Slot::Heavy}, {0x7115D13Au, "Deever Tech GLR40", Slot::Heavy},
    {0x1FEF3CBDu, "Hauners H-AT", Slot::Heavy},
    {0xED6E6008u, "Machete", Slot::Melee}, {0x29E48687u, "Baseball Bat", Slot::Melee},
    {0x6B992EEEu, "Hunting Knife", Slot::Melee}, {0xE9578D10u, "Brass Knuckles", Slot::Melee},
    {0x25DCBACCu, "Pool Cue", Slot::Melee}, {0xF575FF13u, "Switchblade", Slot::Melee},
    {0xDFD9E0BAu, "Hammer", Slot::Melee}, {0xE107D85Au, "Pipe Wrench", Slot::Melee},
    {0x673FE88Au, "Golf Club", Slot::Melee},
    {0x25EAE03Cu, "Sticky Bomb", Slot::Thrown}, {0x82ACE2D4u, "Flash Grenade", Slot::Thrown},
    {0xC24E18BFu, "Frag Grenade", Slot::Thrown}, {0x517AB3F0u, "Molotov", Slot::Thrown},
};

inline const Weapon* find(std::uint32_t hash) {
    for (const auto& weapon : catalog) {
        if (weapon.hash == hash) return &weapon;
    }
    return nullptr;
}

// Notices when P1 lets go of a gun, so that a teammate can take it.
struct DropWatch {
    struct Drop {
        std::uint32_t weapon = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        std::uint64_t untilMs = 0;
    };
    static constexpr std::uint64_t kSettleMs = 300, kLastsMs = 180000;
    std::optional<Drop> drop;

    // `held` is the gun in P1's hands, 0 for none. `owns(weapon)` asks whether P1 still has it at all:
    // putting a gun away is not dropping it.
    template <typename Owns>
    void update(std::uint32_t held, float x, float y, float z, std::uint64_t now, const Owns& owns) {
        if (drop && (now >= drop->untilMs || held == drop->weapon)) drop.reset();
        if (last_ && held != last_) {
            letGo_ = {last_, x, y, z, 0};
            checkMs_ = now + kSettleMs;
        }
        last_ = held;
        if (!checkMs_ || now < checkMs_) return;
        checkMs_ = 0;
        if (letGo_.weapon == held || owns(letGo_.weapon)) return;
        drop = letGo_;
        drop->untilMs = now + kLastsMs;
    }

    bool in_reach(float x, float y, float z) const {
        const auto square = [](float v) { return v * v; };
        return drop && square(x - drop->x) + square(y - drop->y) < 2.6f * 2.6f && square(z - drop->z) < 1.8f * 1.8f;
    }

    std::uint32_t take() {
        const auto weapon = drop ? drop->weapon : 0;
        drop.reset();
        return weapon;
    }

private:
    std::uint32_t last_ = 0;
    Drop letGo_{};
    std::uint64_t checkMs_ = 0;
};

} // namespace coop_weapons
