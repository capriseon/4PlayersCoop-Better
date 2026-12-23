#pragma once

#include <shvi/vi_ui.hpp>
#include "coop_far.h"
#include "coop_tactics.h"
#include "coop_crew.h"
#include "coop_house.h"
#include "coop_style.h"
#include "coop_prompts.h"
#include "coop_health.h"
#include "coop_aim.h"
#include "coop_locate.h"
#include "coop_marks.h"
#include "coop_split.h"
#include "coop_phone.h"
#include "coop_shortcuts.h"

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace coop_menu {

// Testing target 0 is P1. Clone targets follow their permanent slots.
inline constexpr std::array<const char*, 4> kPlayerTags{"P1", "P2", "P3", "P4"};

inline const char* slot_tag(std::size_t slot) {
    return kPlayerTags.at(slot + 1);
}

enum class Operation {
    Create, Remove, RetryCleanup, Revive, Assign, AssignProtagonist, Reunite, Camera, Transfer, SetTestingTarget,
    ToggleAppearance, BorrowNearby, BorrowAimed, BorrowQuickNearest, SetCloneCharacter,
    CopyWeaponsToClone, CopyWeaponsToAll, CycleCloneWeapon, SetCloneWeapon,
    ToggleClonePickups, ToggleSharePickups, ToggleFriendlyFire, ToggleCloneRevive, CycleHealthBars, ToggleAmmoDisplay,
    ToggleInfiniteAmmo, CyclePhoneCamera, CycleMenuShortcut, ToggleMouseAim, ToggleLookAim, CycleAimAssist, ToggleVibration,
    CycleTeammateTags, ToggleTeammateBlips, ToggleTeammateXray,
    CycleSplitMode, CycleSplitLayout, ToggleSplitMap, CycleSplitMouse, SwapSplitPictures,
    ToggleSplitAim, ToggleSplitSharp, ToggleStopWarp, ToggleSplitCar, ToggleRealGunfire, ToggleVoice, CycleCarPower, ToggleSplitHud, CycleSplitWorld, CycleFarDetail, CyclePrompts, CycleSplitFov, WatchReaders, ToggleHoldups, ToggleTackles,
    ToggleExtra, HouseOrder, ContractOrder, TrackOrder, CycleRole, CycleSharpness, CycleFrameCap
};
enum class SlotState { Empty, Creating, Waiting, Untracked, Active, Dead, Removing, Failed };

struct Command {
    Operation operation;
    std::size_t slot = 0;
    int device = -1;
    std::uint32_t hash = 0;
};

struct WeaponChoice {
    std::uint32_t hash;
    std::string name;
    bool operator==(const WeaponChoice& other) const {
        return hash == other.hash && name == other.name;
    }
};

struct CharacterChoice {
    std::uint32_t hash;
    std::string name;
    bool operator==(const CharacterChoice& other) const {
        return hash == other.hash && name == other.name;
    }
};

struct Device {
    int id;
    std::string name;
    bool available;
    bool operator==(const Device& other) const {
        return id == other.id && name == other.name && available == other.available;
    }
};

struct Slot {
    SlotState state = SlotState::Empty;
    bool removalFailed = false;
    bool retiringAppearance = false;
    std::string assignment = "Automatic";
    std::string weapon = "Unarmed";
    std::string character = "Jason";
    std::vector<Device> devices;
    std::vector<WeaponChoice> weapons;
    std::vector<CharacterChoice> characters;
    bool operator==(const Slot& other) const {
        return state == other.state && removalFailed == other.removalFailed &&
            retiringAppearance == other.retiringAppearance && assignment == other.assignment && weapon == other.weapon &&
            character == other.character && devices == other.devices &&
            weapons == other.weapons && characters == other.characters;
    }
};

struct View {
    std::string protagonist;
    std::vector<Device> protagonistDevices;
    std::array<Slot, 3> clones;
    bool hasClones = false;
    bool cameraAvailable = false;
    bool cameraSelected = false;
    coop_shortcuts::Menu menuShortcut = coop_shortcuts::Menu::LbLeft;
    coop_phone::Mode phoneCameraMode = coop_phone::Mode::Overlay;
    bool borrowingEnabled = true;
    bool aimAvailable = false;
    bool clonePickupsEnabled = true;
    bool sharePickupsEnabled = true;
    coop_health::Mode healthBars = coop_health::kDefaultMode;
    bool ammoDisplay = true;
    bool infiniteAmmo = false;
    bool mouseAim = true;
    bool lookAim = false;
    coop_aim::Assist aimAssist = coop_aim::Assist::Normal;
    bool vibration = true;
    coop_locate::Tags teammateTags = coop_locate::Tags::OffScreen;
    bool teammateBlips = true;
    bool teammateXray = false;
    coop_split::Mode splitMode = coop_split::Mode::Off;
    coop_split::Layout splitLayout = coop_split::Layout::Sides;
    bool splitMap = true;
    int splitMouse = 100;
    coop_scene::Mode splitWorld = coop_scene::Mode::Deep;
    coop_far::Way farDetail = coop_far::Way::First;
    coop_tactics::Switches extras{};
    coop_crew::Role role = coop_crew::Role::None;
    coop_house::Shown house;
    coop_contract::Shown contracts;
    coop_track::Shown tracks;
    int sharpness = 1, frameCap = 60, splitFov = 1;
    coop_prompts::Mode prompts = coop_prompts::Mode::Automatic;
    bool holdups = true, tackles = true;
    bool splitAim = false, splitSharp = true, stopWarp = true, splitCar = true, splitHud = true, realGunfire = true, voice = true;
    int carPower = 0;
    std::string splitProblem;
    bool friendlyFireEnabled = false;
    bool autoReviveClones = false;
    bool testingEnabled = false;
    bool testingAvailable = false;
    std::size_t testingTargetIndex = 0;
    std::string testingTarget;
    bool operator==(const View& other) const {
        return protagonist == other.protagonist && protagonistDevices == other.protagonistDevices &&
            clones == other.clones && hasClones == other.hasClones &&
            cameraAvailable == other.cameraAvailable && cameraSelected == other.cameraSelected &&
            phoneCameraMode == other.phoneCameraMode && menuShortcut == other.menuShortcut &&
            borrowingEnabled == other.borrowingEnabled && aimAvailable == other.aimAvailable &&
            clonePickupsEnabled == other.clonePickupsEnabled &&
            sharePickupsEnabled == other.sharePickupsEnabled &&
            healthBars == other.healthBars && ammoDisplay == other.ammoDisplay &&
            infiniteAmmo == other.infiniteAmmo && mouseAim == other.mouseAim && lookAim == other.lookAim &&
            aimAssist == other.aimAssist && vibration == other.vibration &&
            teammateTags == other.teammateTags && teammateBlips == other.teammateBlips &&
            teammateXray == other.teammateXray &&
            splitMode == other.splitMode && splitLayout == other.splitLayout && splitMap == other.splitMap &&
            splitMouse == other.splitMouse && splitAim == other.splitAim &&
            splitWorld == other.splitWorld && farDetail == other.farDetail && extras == other.extras && role == other.role && house == other.house && contracts == other.contracts && tracks == other.tracks && sharpness == other.sharpness && prompts == other.prompts && splitFov == other.splitFov && frameCap == other.frameCap && holdups == other.holdups && tackles == other.tackles && splitSharp == other.splitSharp && splitCar == other.splitCar && splitHud == other.splitHud && realGunfire == other.realGunfire && voice == other.voice && carPower == other.carPower && stopWarp == other.stopWarp && splitProblem == other.splitProblem &&
            friendlyFireEnabled == other.friendlyFireEnabled &&
            autoReviveClones == other.autoReviveClones &&
            testingEnabled == other.testingEnabled && testingAvailable == other.testingAvailable &&
            testingTargetIndex == other.testingTargetIndex &&
            testingTarget == other.testingTarget;
    }
};

class Menu {
public:
    bool IsOpen() const { return menu_ && menu_->IsOpen(); }
    void SetOpen(bool open) { if (menu_) menu_->SetOpen(open); }
    bool IsOnTestingPage() const {
        if (!IsOpen() || testingRootIndex_ < 0) return false;
        const auto path = menu_->Path();
        return path.size() >= 2 && path[0] == testingRootIndex_;
    }

    void Update(const View& view) {
        if (view_ && *view_ == view) return;
        const bool open = IsOpen();
        const auto path = menu_ ? menu_->Path() : std::vector<int>{};
        view_ = view;
        menu_ = std::make_unique<shvi::ui::Menu>("4 PLAYERS CO-OP");
        auto& root = menu_->Root();
        auto& protagonist = menu_->AddPage(kPlayerTags[0]);
        if (view.protagonistDevices.empty()) {
            protagonist.Section("Device assignment requires the co-op input bridge");
        } else {
            auto& devices = menu_->AddPage("Device");
            protagonist.Submenu("Device", devices).Tag(view.protagonist, kStatus);
            if (view.protagonist.find("disconnected") != std::string::npos) {
                protagonist.Section("Reconnect the controller or choose another device");
            }
            for (const auto& device : view.protagonistDevices) {
                if (device.available) Button(devices, device.name, {Operation::AssignProtagonist, 0, device.id});
                else devices.Section(device.name);
            }
        }
        root.Submenu(kPlayerTags[0], protagonist).Tag(view.protagonist, kStatus);

        for (std::size_t index = 0; index < view.clones.size(); ++index) {
            const auto& slot = view.clones[index];
            const std::string name = slot_tag(index);
            auto& page = menu_->AddPage(name);
            const char* state = slot.retiringAppearance ? (slot.removalFailed ? "Cleanup failed" : "Cleaning up...") :
                slot.removalFailed ? "Removal failed" :
                slot.state == SlotState::Removing ? "Removing..." :
                slot.state == SlotState::Active ? "Active" :
                slot.state == SlotState::Dead ? "Dead" :
                slot.state == SlotState::Creating ? "Creating..." :
                slot.state == SlotState::Waiting ? "Waiting for task" :
                slot.state == SlotState::Untracked ? "Restart required" :
                slot.state == SlotState::Failed ? "Creation failed" : "Not created";
            const shvi::ui::Color stateColor =
                slot.state == SlotState::Creating || slot.state == SlotState::Waiting ||
                (slot.state == SlotState::Removing && !slot.removalFailed) ? kTagCreating :
                slot.state == SlotState::Failed || slot.state == SlotState::Untracked || slot.removalFailed ? kTagFailed :
                slot.state == SlotState::Active ? kTagActive :
                slot.state == SlotState::Dead ? kTagDowned : kTagMuted;
            root.Submenu(name, page).Tag(state, stateColor);
            if (slot.removalFailed) {
                Button(page, slot.retiringAppearance ? "Retry previous actor cleanup" : "Retry removal",
                       {Operation::RetryCleanup, index});
                continue;
            }
            switch (slot.state) {
                case SlotState::Empty:
                    Button(page, "Create " + name, {Operation::Create, index});
                    break;
                case SlotState::Failed:
                    Button(page, "Retry creation", {Operation::Create, index});
                    page.Section("The game did not create this player");
                    break;
                case SlotState::Dead:
                    Button(page, "Revive " + name, {Operation::Revive, index})
                        .Hint("Revive this player next to P1");
                    Button(page, "Remove body", {Operation::Remove, index});
                    continue;
                case SlotState::Active: {
                    Button(page, "Remove " + name, {Operation::Remove, index});
                    auto& weaponPage = menu_->AddPage("Weapon");
                    page.Submenu("Weapon", weaponPage).Tag(slot.weapon, kStatus);
                    Button(weaponPage, "Copy P1 weapons", {Operation::CopyWeaponsToClone, index})
                        .Hint("Copy P1's current weapons to this player");
                    Button(weaponPage, "Cycle weapon", {Operation::CycleCloneWeapon, index})
                        .Hint("Switch to next weapon (in-game: Tab, LB, or L1)");
                    for (const auto& w : slot.weapons) {
                        Button(weaponPage, w.name, {Operation::SetCloneWeapon, index, -1, w.hash});
                    }
                    auto& skinPage = menu_->AddPage("Story Characters [Beta]");
                    page.Submenu("Story Characters", skinPage)
                        .Tag(slot.character, kStatus)
                        .Hint("Available characters depend on your current story progress (Beta)");
                    skinPage.Section("Available characters depend on your story progress");
                    skinPage.Section("Some characters may lack textures in early chapters");
                    for (const auto& ch : slot.characters) {
                        Button(skinPage, ch.name, {Operation::SetCloneCharacter, index, -1, ch.hash})
                            .Hint("Swap this player to a story character loaded at this story point");
                    }
                    auto& appearance = menu_->AddPage("Appearance (NPC) [Beta]");
                    page.Submenu("Change appearance (NPC)", appearance)
                        .Tag("Beta", kTagDowned)
                        .Hint("Experimental: NPC skins can cause vehicle/AI issues. Default Jason recommended.");
                    appearance.Section("WARNING: Experimental - may cause vehicle & AI bugs");
                    appearance.Section("Recommended: keep default Jason model for stability");
                    Button(appearance, "Pick nearby NPC (highlighted)", {Operation::BorrowNearby, index})
                        .Hint("Highlights NPCs on screen: Left/Right cycles, Enter/A confirms");
                    Button(appearance, "Take nearest NPC now", {Operation::BorrowQuickNearest, index})
                        .Hint("Immediately swap this player to the closest eligible NPC");
                    if (view.aimAvailable) {
                        Button(appearance, "Aim at NPC", {Operation::BorrowAimed, index})
                            .Hint("Aim with P1 and confirm with Enter or A");
                    }
                    break;
                }
                case SlotState::Waiting:
                    page.Section("Still checking the original request");
                    break;
                case SlotState::Untracked:
                    page.Section("Restart the game before retrying");
                    break;
                case SlotState::Creating:
                    page.Section("Creating...");
                    break;
                case SlotState::Removing:
                    page.Section(slot.retiringAppearance ? "Cleaning up previous actor..." : "Removing...");
                    continue;
            }
            auto& devices = menu_->AddPage("Device");
            page.Submenu("Device", devices).Tag(slot.assignment, kStatus);
            for (const auto& device : slot.devices) {
                if (device.available) Button(devices, device.name, {Operation::Assign, index, device.id});
                else devices.Section(device.name);
            }
        }

        if (view.hasClones) Button(root, "Reunite team", {Operation::Reunite});
        else root.Section("Reunite team requires another player");

        if (view.cameraAvailable) {
            Button(root, "Dynamic camera", {Operation::Camera})
                .Tag(view.cameraSelected ? "On" : "Off", view.cameraSelected ? kTagOn : kTagMuted)
                .Hint("F6 / Ctrl+6 or LB/L1 + R3 toggles the dynamic camera");
        } else {
            root.Section("Dynamic camera unavailable");
        }

        Button(root, "Health Bars", {Operation::CycleHealthBars})
            .Tag(coop_health::labels[static_cast<unsigned>(view.healthBars)],
                 view.healthBars == coop_health::Mode::Off ? kTagMuted : kTagOn)
            .Hint("Cycle OFF / HUD / Overhead / Both");

        Button(root, "Ammo Display", {Operation::ToggleAmmoDisplay})
            .Tag(view.ammoDisplay ? "ON" : "OFF", view.ammoDisplay ? kTagOn : kTagMuted)
            .Hint("Show ammunition on the side HUD");

        Button(root, "Phone (Dynamic Cam)", {Operation::CyclePhoneCamera})
            .Tag(coop_phone::labels[static_cast<unsigned>(view.phoneCameraMode)],
                 view.phoneCameraMode == coop_phone::Mode::Off ? kTagMuted : kTagOn)
            .Hint("Cycle 2D Overlay / Pause Camera / Off");

        auto& locate = menu_->AddPage("Find teammates");
        root.Submenu("Find teammates", locate)
            .Tag(coop_locate::labels[static_cast<unsigned>(view.teammateTags)],
                 view.teammateTags == coop_locate::Tags::Off ? kTagMuted : kTagOn);
        Button(locate, "Screen tags", {Operation::CycleTeammateTags})
            .Tag(coop_locate::labels[static_cast<unsigned>(view.teammateTags)],
                 view.teammateTags == coop_locate::Tags::Off ? kTagMuted : kTagOn)
            .Hint("Show the direction and distance to teammates: off screen only, always, or never");
// No "Minimap blips": see coop_locate::kBlips.
        Button(locate, "X-ray", {Operation::ToggleTeammateXray})
            .Tag(view.teammateXray ? "On" : "Off", view.teammateXray ? kTagOn : kTagMuted)
            .Hint("Draw teammates through walls. Brighter when something is in the way");

        auto& split = menu_->AddPage("Split screen (test)");
        const auto splitTag = coop_split::mode_labels[static_cast<unsigned>(view.splitMode)];
        const auto splitColor = view.splitMode == coop_split::Mode::Off ? kTagMuted : kTagOn;
        root.Submenu("Split screen (test)", split).Tag(view.splitProblem.empty() ? splitTag : "Stopped", view.splitProblem.empty() ? splitColor : kTagMuted);
        if (!view.splitProblem.empty()) split.Section(view.splitProblem);
        Button(split, "Split screen", {Operation::CycleSplitMode})
            .Tag(splitTag, splitColor)
            .Hint("Off, only when you are far apart, or always. P2 must use the keyboard and mouse");
        Button(split, "Layout", {Operation::CycleSplitLayout})
            .Tag(coop_split::layout_labels[static_cast<unsigned>(view.splitLayout)], kTagOn)
            .Hint("Whole picture cuts nothing off, but is smaller");
        Button(split, "Minimap", {Operation::ToggleSplitMap})
            .Tag(view.splitMap ? "On" : "Off", view.splitMap ? kTagOn : kTagMuted)
            .Hint("Keep the minimap on P1's side");
        Button(split, "Field of view", {Operation::CycleSplitFov})
            .Tag(coop_split::fov_labels[static_cast<std::size_t>(view.splitFov)], view.splitFov ? kTagOn : kTagMuted)
            .Hint("How much both of you see from left to right. Wider makes up for the smaller picture. Aiming stays close");
        Button(split, "P2 mouse speed", {Operation::CycleSplitMouse})
            .Tag(std::to_string(view.splitMouse) + "%", kTagOn)
            .Hint("How fast P2's camera turns");
        Button(split, "P2 auto aim", {Operation::ToggleSplitAim})
            .Tag(view.splitAim ? "On" : "Off", view.splitAim ? kTagOn : kTagMuted)
            .Hint("Off: shots go exactly where the crosshair is. For P1, use Targeting in the game's own settings");
        Button(split, "Clean display", {Operation::ToggleSplitHud})
            .Tag(view.splitHud ? "On" : "Off", view.splitHud ? kTagOn : kTagMuted)
            .Hint("Health and ammo fade away until they matter. Off: boxes that always show");
        Button(split, "Split in the same car", {Operation::ToggleSplitCar})
            .Tag(view.splitCar ? "On" : "Off", view.splitCar ? kTagOn : kTagMuted)
            .Hint("Two pictures while you ride together. Off: one shared camera behind the car");
        Button(split, "P2 hair fix (test)", {Operation::CycleSplitWorld})
            .Tag(coop_scene::labels[static_cast<unsigned>(view.splitWorld)], view.splitWorld == coop_scene::Mode::Off ? kTagMuted : kTagOn)
            .Hint("Way 4 is known to work, but bends the sound. Ways 1 to 3 give P1's place back just before that: try 3 first, then 2 and 1");
        Button(split, "Detail far apart (test)", {Operation::CycleFarDetail})
            .Tag(coop_far::labels[static_cast<unsigned>(view.farDetail)], view.farDetail == coop_far::Way::Off ? kTagMuted : kTagOn)
            .Hint("Faces and detail when the two of you are far apart. Stand 60 m or more away from each other and try the ways: which one keeps your faces?");
        Button(split, "Sound check (test)", {Operation::WatchReaders})
            .Hint("With Way 4 on, writes down for two seconds which part of the game makes the sound wander. Send the log afterwards");
        Button(split, "P1's prompts", {Operation::CyclePrompts})
            .Tag(coop_prompts::labels[static_cast<std::size_t>(view.prompts)], view.prompts == coop_prompts::Mode::ByHand ? kTagMuted : kTagOn)
            .Hint("P1's half shows the whole picture, smaller, when the game has buttons for him: talking, sitting, the gym. F3 or holding LB/L1 does it by hand");
        const auto extras = [&](auto& page, coop_tactics::Place place) {
            for (std::size_t i = 0; i < coop_tactics::kExtras; ++i) {
                const auto& item = coop_tactics::switches[i];
                if (item.page == place)
                    Button(page, item.label, {Operation::ToggleExtra, i}).Tag(view.extras[i] ? "On" : "Off", view.extras[i] ? kTagOn : kTagMuted).Hint(item.hint);
            }
        };
        extras(split, coop_tactics::Place::Split);
        auto& teamwork = menu_->AddPage("Teamwork");
        split.Submenu("Teamwork", teamwork).Hint("Compass, key hints, team messages and more");
        extras(teamwork, coop_tactics::Place::Teamwork);
        auto& crew = menu_->AddPage("Crew");
        root.Submenu("Crew", crew).Hint("Job score, P2's bag, bodies, hostages, races and P2's role");
        Button(crew, "P2's role", {Operation::CycleRole})
            .Tag(coop_crew::role_labels[static_cast<std::size_t>(view.role)], view.role == coop_crew::Role::None ? kTagMuted : kTagOn)
            .Hint("Ghost: faster. Heavy: a lot more health, slower. Sniper: closer zoom. Driver: faster cars");
        auto& house = menu_->AddPage("Safe house");
        crew.Submenu("Safe house", house).Tag(view.house.home ? "Home" : view.house.settled ? "Yours" : "", kStatus).Hint("Make a place your own, rest, see the board");
        coop_house::fill_page(house, view.house, [&](auto& page, const char* label, coop_house::Order order) -> auto& {
            return Button(page, label, {Operation::HouseOrder, static_cast<std::size_t>(order)});
        });
        auto& contracts = menu_->AddPage("Contracts");
        crew.Submenu("Contracts", contracts).Tag(view.contracts.goal.empty() ? "" : "On", kTagOn).Hint("Somewhere to go, and a way to do it. What the place guards is yours anyway");
        coop_contract::fill_page(contracts, view.contracts, [&](auto& page, const char* label, coop_contract::Order order) -> auto& {
            return Button(page, label, {Operation::ContractOrder, static_cast<std::size_t>(order)});
        });
        auto& tracks = menu_->AddPage("Race tracks");
        crew.Submenu("Race tracks", tracks).Tag(view.tracks.recording ? "Recording" : view.tracks.racing ? "On" : "", kTagOn).Hint("Mark a way once, then race it. The best time of each of you is kept");
        {
            using coop_track::Order;
            const auto row = [&](shvi::ui::Page& page, const char* label, Order order, std::size_t track = 0) -> shvi::ui::Page& {
                return Button(page, label, {Operation::TrackOrder, static_cast<std::size_t>(order) + coop_track::kPerTrack * track});
            };
            const auto& t = view.tracks;
            if (!t.on) {
                tracks.Section("Switched off on the Crew page");
            } else if (t.recording) {
                row(tracks, "Save the track", Order::Save).Hint("Three gates or more. P2 can also press Y");
                row(tracks, "Throw it away", Order::Discard);
            } else {
                if (t.racing) row(tracks, "Call the race off", Order::Stop);
                row(tracks, "New track", Order::New).Hint("Drive the way, whoever is at the wheel. P2 puts a gate wherever you are with the middle mouse button, and Y saves it");
                for (std::size_t i = 0; i < t.tracks.size(); ++i) {
                    auto& one = menu_->AddPage(t.tracks[i].first);
                    tracks.Submenu(t.tracks[i].first, one).Hint("Best times: " + t.tracks[i].second);
                    one.Section("Best times: " + t.tracks[i].second);
                    row(one, "Race it", Order::Race, i + 1).Hint("Go to the start. Then P2 presses Y, and 3-2-1-go. Alone at the start it is a race against the clock");
                    row(one, "Delete it", Order::Delete, i + 1);
                }
            }
        }
        extras(crew, coop_tactics::Place::Crew);
        Button(split, "Sharpness", {Operation::CycleSharpness})
            .Tag(coop_split::sharp_labels[static_cast<std::size_t>(view.sharpness)], view.sharpness ? kTagOn : kTagMuted)
            .Hint("Brings back fine detail that upscaling softens. Costs next to nothing");
        Button(split, "Frame rate cap (test)", {Operation::CycleFrameCap})
            .Tag(std::to_string(view.frameCap), view.frameCap > 60 ? kTagOn : kTagMuted)
            .Hint("Each half gets half of it. Above 60 is up to the game. Used from the next start with Play-Coop");
        Button(split, "Separate DLSS (test)", {Operation::ToggleSplitSharp})
            .Tag(view.splitSharp ? "On" : "Off", view.splitSharp ? kTagOn : kTagMuted)
            .Hint("Gives each player's picture its own DLSS and Ray Reconstruction history. Compare with it off if something smears");
        Button(split, "Keep Frame Warp off", {Operation::ToggleStopWarp})
            .Tag(view.stopWarp ? "On" : "Off", view.stopWarp ? kTagOn : kTagMuted)
            .Hint("Frame Warp bends both pictures with P1's camera. Turning this off needs a restart");
        Button(split, "Swap pictures", {Operation::SwapSplitPictures})
            .Hint("Use this if P1 and P2 see each other's picture");

        auto& weapons = menu_->AddPage("Weapons & pickups");
        root.Submenu("Weapons & pickups", weapons)
            .Tag(view.clonePickupsEnabled ? (view.sharePickupsEnabled ? "Team" : "Individual") : "Off",
                 view.clonePickupsEnabled ? kTagOn : kTagMuted);
        if (view.hasClones) {
            Button(weapons, "Copy P1 weapons to team", {Operation::CopyWeaponsToAll})
                .Hint("Copy P1's weapons to every active player");
        } else {
            weapons.Section("Create a player to copy weapons");
        }
        Button(weapons, "P2-P4 ground pickups", {Operation::ToggleClonePickups})
            .Tag(view.clonePickupsEnabled ? "On" : "Off", view.clonePickupsEnabled ? kTagOn : kTagMuted)
            .Hint("Allow P2-P4 to pick up items and weapons from the ground");
        Button(weapons, "Share P2-P4 pickups", {Operation::ToggleSharePickups})
            .Tag(view.sharePickupsEnabled ? "Team" : "Individual", view.sharePickupsEnabled ? kTagOn : kTagMuted)
            .Hint("Pass items picked up by another player to P1 and other players");
        Button(weapons, "P1 look aim", {Operation::ToggleLookAim})
            .Tag(view.lookAim ? "On" : "Off", view.lookAim ? kTagOn : kTagMuted)
            .Hint("Aim where you look instead of locking on. Holding R3 while aiming also switches");
        Button(weapons, "P1 aim assist", {Operation::CycleAimAssist})
            .Tag(coop_aim::labels[static_cast<unsigned>(view.aimAssist)], kTagOn)
            .Hint("How strongly P1's look aim grabs and holds a target");
        Button(weapons, "P1 vibration", {Operation::ToggleVibration})
            .Tag(view.vibration ? "On" : "Off", view.vibration ? kTagOn : kTagMuted)
            .Hint("Feel P1's shots, hits and kills with Dynamic Camera");
        Button(weapons, "P2-P4 real gunfire", {Operation::ToggleRealGunfire})
            .Tag(view.realGunfire ? "On" : "Off", view.realGunfire ? kTagOn : kTagMuted)
            .Hint("With Infinite Ammo, fire the real gun and give the round back. Fixes cut-off gun sounds");
        Button(weapons, "P2-P4 car power (test)", {Operation::CycleCarPower})
            .Tag(view.carPower ? "+" + std::to_string(view.carPower) + "%" : "Normal", view.carPower ? kTagOn : kTagMuted)
            .Hint("Extra top speed for the car a teammate drives. It goes back to normal when they get out");
        Button(weapons, "P2 hold-ups (test)", {Operation::ToggleHoldups})
            .Tag(view.holdups ? "On" : "Off", view.holdups ? kTagOn : kTagMuted)
            .Hint("Aim at someone and press V or B: everyone near them puts their hands up. Then E robs them, for P1's wallet");
        Button(weapons, "P2 tackles (test)", {Operation::ToggleTackles})
            .Tag(view.tackles ? "On" : "Off", view.tackles ? kTagOn : kTagMuted)
            .Hint("While sprinting after someone: E, or the left mouse button with empty hands");
        Button(weapons, "P2 voice (test)", {Operation::ToggleVoice})
            .Tag(view.voice ? "On" : "Off", view.voice ? kTagOn : kTagMuted)
            .Hint("The keyboard player says something with V and insults with B");
        Button(weapons, "Keyboard mouse aim", {Operation::ToggleMouseAim})
            .Tag(view.mouseAim ? "On" : "Off", view.mouseAim ? kTagOn : kTagMuted)
            .Hint("P2-P4 on keyboard aim at the mouse. Off: automatic lock on every button");
        weapons.Section("P1 auto-aim is active with Dynamic camera");
        weapons.Section("P2-P4 always use auto-aim (Tab / LB / L1 cycles weapons)");

        Button(root, "Friendly Fire", {Operation::ToggleFriendlyFire})
            .Tag(view.friendlyFireEnabled ? "ON" : "OFF", view.friendlyFireEnabled ? kTagOn : kTagMuted)
            .Hint("Allow damage between co-op players");

        Button(root, "Infinite Ammo", {Operation::ToggleInfiniteAmmo})
            .Tag(view.infiniteAmmo ? "ON" : "OFF", view.infiniteAmmo ? kTagOn : kTagMuted)
            .Hint("Unlimited reserve for P2-P4 with normal reloads");

        Button(root, "P2-P4 Revive", {Operation::ToggleCloneRevive})
            .Tag(view.autoReviveClones ? "Auto" : "Manual", view.autoReviveClones ? kTagOn : kTagMuted)
            .Hint("Auto revives fallen players after 5 seconds");

        auto& appearance = menu_->AddPage("Appearance borrowing [Beta]");
        root.Submenu("Appearance borrowing", appearance)
            .Tag(view.borrowingEnabled ? "Beta" : "Off", view.borrowingEnabled ? kTagDowned : kTagMuted)
            .Hint("Experimental: NPC skins may cause vehicle/AI bugs. Default Jason recommended.");
        appearance.Section("WARNING: Experimental - NPC skins may cause vehicle/AI bugs");
        appearance.Section("Recommended: keep default Jason models for best stability");
        Button(appearance, view.borrowingEnabled ? "Disable borrowing" : "Enable borrowing",
            {Operation::ToggleAppearance});
        appearance.Section("To test: open P2, P3 or P4 -> Change appearance (NPC)");
        appearance.Section("Enter / A confirms. Backspace / B cancels.");

        auto& testing = menu_->AddPage("Testing");
        testingRootIndex_ = static_cast<int>(root.Items().size());
        root.Submenu("Testing", testing).Tag(view.testingAvailable ? view.testingTarget : "", kStatus);
        testing.Section("Live control: move characters while this page stays open (D-Pad navigates)");
        if (view.testingAvailable) {
            Button(testing, "Control " + std::string(kPlayerTags[0]), {Operation::SetTestingTarget, 0})
                .Tag(view.testingTargetIndex == 0 ? "Active" : "", view.testingTargetIndex == 0 ? kTagActive : kTagMuted);
            for (std::size_t idx = 0; idx < view.clones.size(); ++idx) {
                if (view.clones[idx].state != SlotState::Active) continue;
                Button(testing, "Control " + std::string(slot_tag(idx)), {Operation::SetTestingTarget, idx + 1})
                    .Tag(view.testingTargetIndex == idx + 1 ? "Active" : "", view.testingTargetIndex == idx + 1 ? kTagActive : kTagMuted);
            }
            Button(testing, "Cycle next character", {Operation::Transfer})
                .Tag(view.testingTarget, kStatus)
                .Hint("Stays in menu so you can pick the character you want");
        } else if (view.testingEnabled) {
            testing.Section(view.hasClones ? "Assign a device to P1 first" : "Create a player first");
        } else {
            testing.Section("Requires the co-op input host");
        }

        const auto& shortcut = coop_shortcuts::preset(view.menuShortcut);
        Button(root, "Menu shortcut", {Operation::CycleMenuShortcut})
            .Tag(shortcut.label, kStatus)
            .Hint(std::string("Cycle shortcut. Current: ") + shortcut.label + " | F8 always works.");

        menu_->RestorePath(path);
        menu_->SetOpen(open);
    }

    std::optional<Command> Handle(shvi::ui::Action action) {
        command_.reset();
        if (menu_) menu_->Handle(action);
        return command_;
    }

    shvi::ui::DrawList Layout() const {
        using namespace shvi::ui;
        namespace look = coop_style;
        if (!IsOpen()) return {};

        const auto& page = menu_->Current();
        const auto& items = page.Items();
        const bool isRoot = &page == &menu_->Root();
        Style style;
        style.x = 0.030f;
        style.y = 0.050f;
        style.width = 0.350f;
        style.maxVisible = isRoot ? 19 : 13;
        const float rowHeight = isRoot ? 0.0315f : 0.0430f;
        const int top = menu_->ScrollTop(style), count = static_cast<int>(items.size()), shown = std::min(style.maxVisible, count - top);
        struct Group { int first; const char* caption; };
        constexpr Group groups[] = {{0, "PLAYERS"}, {5, "DISPLAY"}, {11, "GAMEPLAY"}, {16, "ADVANCED"}};
        const auto group_at = [&](int index) -> const char* {
            for (const auto& group : groups)
                if (isRoot && group.first == index) return group.caption;
            return nullptr;
        };
        constexpr float groupHeight = 0.0215f, header = 0.080f, sub = 0.036f, itemScale = 0.35f, hintScale = 0.27f, hintLine = 0.0205f;
        float listHeight = static_cast<float>(shown) * rowHeight;
        for (int i = top; i < top + shown; ++i) listHeight += group_at(i) ? groupHeight : 0.0f;

        const float left = style.x + 0.016f, right = style.x + style.width - 0.016f, inner = right - left;
        const int cursor = menu_->Cursor();
        const Item* active = cursor >= 0 && cursor < count && items[static_cast<std::size_t>(cursor)].Selectable() ? &items[static_cast<std::size_t>(cursor)] : nullptr;
        const auto hint = active ? look::wrap(active->hint, inner, hintScale, font::Regular, 3) : std::vector<std::string>{};
        const float listTop = style.y + header + sub, footerTop = listTop + listHeight + 0.008f;
        const float hintHeight = 0.018f + hintLine * static_cast<float>(std::max<std::size_t>(hint.size(), 1));
        const float height = footerTop + hintHeight + 0.034f - style.y;

        DrawList draw;
        draw.reserve(420);
        const look::Painter paint{draw};
        paint.round(style.x - 0.0008f, style.y - 0.0014f, style.width + 0.0016f, height + 0.0028f, 0.020f, {255, 255, 255, 34}, {255, 255, 255, 12}, 8);
        paint.round(style.x, style.y, style.width, height, 0.0186f, {36, 20, 46, 236}, {13, 10, 21, 236}, 8);

        // The sun going down behind the name.
        const float middle = style.y + header * 0.5f;
        paint.sunset(style.x + 0.0105f, style.y + header - 0.0030f, style.width - 0.021f, 0.0030f, look::pink, look::orange, 32);
        for (int stripe = 0; stripe < 7; ++stripe) {
            const float y = (static_cast<float>(stripe) + 0.5f) / 7.0f * 2.0f - 1.0f, half = 0.0175f * std::sqrt(1.0f - y * y) / look::kAspect;
            const float thick = 0.0050f - 0.0004f * static_cast<float>(stripe);
            paint.rect(left + 0.0105f - half, middle + y * 0.0175f - thick * 0.5f, half * 2.0f, thick, look::mix(look::orange, look::pink, (y + 1.0f) * 0.5f));
        }
        paint.words(menu_->Root().Title(), left + 0.030f, middle, 0.62f, look::white, font::Display);
        paint.words("@vyksav", right, middle, 0.27f, look::soft, font::Regular, Align::Right);

        std::string where = "Main menu";
        if (!isRoot) {
            where = menu_->Breadcrumb("  >  ");
            where = where.substr(std::min(where.size(), menu_->Root().Title().size() + 5)); // The name is above already.
        }
        const auto [position, total] = menu_->Position();
        const std::string number = std::to_string(position) + " / " + std::to_string(total);
        const float subMiddle = style.y + header + sub * 0.5f, numberWide = look::width_of(number, 0.26f, font::Regular);
        paint.words(FitText(where, inner - numberWide - 0.014f, 0.27f, font::Bold, style), left, subMiddle, 0.27f, look::soft, font::Bold);
        paint.words(number, right, subMiddle, 0.26f, look::soft, font::Regular, Align::Right);

        float y = listTop;
        for (int index = top; index < top + shown; ++index) {
            const Item& item = items[static_cast<std::size_t>(index)];
            if (const char* caption = group_at(index)) {
                const float at = y + groupHeight * 0.58f, after = left + look::width_of(caption, 0.21f, font::Bold) + 0.008f;
                paint.words(caption, left, at, 0.21f, look::mix(look::pink, look::orange, 0.45f), font::Bold);
                paint.rect(after, at - 0.0006f, right - after, 0.0012f, look::line);
                y += groupHeight;
            }
            const bool selected = active == &item, section = item.kind == Item::Section;
            const float mid = y + rowHeight * 0.5f;
            if (selected) {
                const float x = left - 0.007f, w = right - x + 0.007f, h = rowHeight - 0.003f;
                paint.round(x, mid - h * 0.5f, w, h, 0.007f, {255, 255, 255, 20}, 3);
                paint.sunset(x + 0.0024f, mid - h * 0.5f, w * 0.72f, h, {255, 84, 140, 150}, {255, 158, 84, 0}, 40);
                paint.round(x, mid - h * 0.5f, 0.0030f, h, 0.0025f, look::pink, look::orange, 2);
            }
            const Color ink = section || (item.dim && !selected) ? look::soft : look::white;
            const float labelX = left + (isRoot ? 0.024f : 0.0f);
            if (isRoot) DrawRootIcon(draw, index, left + 0.001f, mid, selected ? look::white : look::soft, look::kAspect);

            float labelRight = right;
            if (item.kind == Item::Submenu) {
                for (int i = 0; i < 5; ++i) { // An arrow.
                    const float away = 0.0016f * static_cast<float>(i < 3 ? i : 4 - i);
                    paint.rect(right - 0.0062f + away, mid - 0.0065f + 0.0026f * static_cast<float>(i), 0.0018f, 0.0030f, selected ? look::white : look::soft);
                }
                labelRight = right - 0.013f;
            }
            if (item.kind != Item::Submenu && on_off(item)) {
                paint.toggle(right, mid, item.tag == "On" || item.tag == "ON");
                labelRight = right - 0.032f;
            } else if (!item.tag.empty()) {
                const bool warm = item.tagColor == kTagActive || item.tagColor == kTagOn, danger = item.tagColor == kTagDowned;
                const std::string tag = FitText(item.tag, inner * 0.46f, 0.28f, font::Bold, style);
                const float w = look::width_of(tag, 0.28f, font::Bold) + 0.013f, h = 0.0235f;
                paint.round(labelRight - w, mid - h * 0.5f, w, h, 0.007f, warm ? Color{255, 120, 112, 58} : danger ? Color{255, 70, 70, 60} : Color{255, 255, 255, 24}, 3);
                paint.words(tag, labelRight - w * 0.5f, mid, 0.28f, warm ? Color{255, 196, 160, 255} : danger ? Color{255, 158, 154, 255} : look::soft, font::Bold, Align::Center);
                labelRight -= w + 0.008f;
            }
            const float scale = section ? 0.27f : itemScale;
            const int face = selected ? font::Bold : font::Regular;
            paint.words(FitText(item.label, labelRight - labelX, scale, face, style), labelX, mid, scale, ink, face);
            y += rowHeight;
        }
        if (count > shown) {
            const float part = static_cast<float>(shown) / static_cast<float>(count), from = static_cast<float>(top) / static_cast<float>(count);
            paint.rect(style.x + style.width - 0.0060f, listTop, 0.0016f, listHeight, look::line);
            paint.round(style.x + style.width - 0.0060f, listTop + listHeight * from, 0.0016f, listHeight * part, 0.002f, look::pink, look::orange, 2);
        }

        paint.rect(left, footerTop, inner, 0.0012f, look::line);
        float hintY = footerTop + 0.010f + hintLine * 0.5f;
        if (hint.empty()) paint.words(isRoot ? "F8 opens and closes this menu" : " ", left, hintY, hintScale, look::soft);
        for (const auto& words : hint) {
            paint.words(words, left, hintY, hintScale, {222, 216, 234, 255});
            hintY += hintLine;
        }
        const float keys = style.y + height - 0.020f;
        float x = left;
        const auto key = [&](const char* name, const char* does) {
            x += paint.key(name, x, keys, 0.21f) + 0.005f;
            paint.words(does, x, keys, 0.25f, look::soft);
            x += look::width_of(does, 0.25f, font::Regular) + 0.012f;
        };
        if (active) key("Enter", active->kind == Item::Submenu ? "Open" : on_off(*active) ? "Switch" : "Select");
        key("Backspace", isRoot ? "Close" : "Back");
        return draw;
    }

    static shvi::ui::DrawList AppearancePrompt(std::size_t slot, const std::string& instruction) {
        namespace look = coop_style;
        shvi::ui::DrawList out;
        const look::Painter paint{out};
        paint.round(0.032f, 0.055f, 0.41f, 0.112f, 0.014f, look::glassTop, look::glass);
        paint.sunset(0.044f, 0.0640f, 0.050f, 0.0030f, look::pink, look::orange, 12);
        paint.words(std::string("Borrow appearance for ") + slot_tag(slot), 0.044f, 0.084f, 0.36f, look::white, look::font::Bold);
        paint.words(instruction, 0.044f, 0.112f, 0.32f, look::mix(look::orange, look::white, 0.4f));
        paint.words("Left/Right or LB/RB: switch NPC | Enter/A: confirm | Backspace/B: cancel", 0.044f, 0.142f, 0.28f, look::soft);
        return out;
    }

    // Three thin white marks with a dark edge, the way the game draws P1's. `open` from 0 to 1: how far they are apart.
    // `shown` fades it in.
    static void AppendReticle(shvi::ui::DrawList& out, float sx, float sy, shvi::ui::Color color, const char* label, float open = 0.0f, float aspect = 16.0f / 9.0f, float shown = 1.0f) {
        using Cmd = shvi::ui::DrawCmd;
        // In screen heights.
        constexpr float kLong = 0.0100f, kThick = 0.0020f, kEdge = 0.0009f;
        const float gap = 0.0078f + 0.0215f * open;
        const auto mark = [&](float x, float y, float w, float h, float grow, shvi::ui::Color c) {
            out.push_back({Cmd::Rect, sx + (x - grow) / aspect, sy + y - grow, (w + 2.0f * grow) / aspect, h + 2.0f * grow, c, {}});
        };
        const auto faded = [&](int a) { return static_cast<std::uint8_t>(static_cast<float>(a) * std::clamp(shown, 0.0f, 1.0f)); };
        color.a = faded(color.a);
        const shvi::ui::Color dark{0, 0, 0, faded(150)};
        for (const bool edge : {true, false}) {
            const auto c = edge ? dark : color;
            const float grow = edge ? kEdge : 0.0f;
            mark(-gap - kLong, -kThick * 0.5f, kLong, kThick, grow, c);
            mark(gap, -kThick * 0.5f, kLong, kThick, grow, c);
            mark(-kThick * 0.5f, gap - 0.0020f, kThick, kLong * 1.18f, grow, c);
        }
        if (label && *label) {
            color.a = faded(230);
            out.push_back({Cmd::Text, sx + (gap + kLong) / aspect + 0.003f, sy - 0.011f, 0, 0, color, label});
        }
    }
    // Where he looks while he does not aim.
    static void AppendDot(shvi::ui::DrawList& out, float sx, float sy, float aspect, float shown = 1.0f) {
        using Cmd = shvi::ui::DrawCmd;
        constexpr float dot = 0.0030f, edge = 0.0008f;
        const auto faded = [&](int a) { return static_cast<std::uint8_t>(static_cast<float>(a) * std::clamp(shown, 0.0f, 1.0f)); };
        out.push_back({Cmd::Rect, sx - (dot * 0.5f + edge) / aspect, sy - dot * 0.5f - edge, (dot + 2 * edge) / aspect, dot + 2 * edge, {0, 0, 0, faded(90)}, {}});
        out.push_back({Cmd::Rect, sx - dot * 0.5f / aspect, sy - dot * 0.5f, dot / aspect, dot, {245, 246, 250, faded(165)}, {}});
    }

private:
    static void DrawRootIcon(shvi::ui::DrawList& draw, int index, float x, float centerY,
                             shvi::ui::Color color, float aspect) {
        // Monochrome icons, drawn as horizontal runs to use the existing backend.
        static constexpr const char* icons[][10] = {
            { "..........", "..######..", ".#......#.", ".#.#..#.#.", "#.###....#", "#..#...#.#", "#........#", "##.####.##", ".##....##.", ".........." }, // Controller
            { "..##..##..", ".#..##..#.", ".#..##..#.", "..##..##..", "..........", ".####.###.", "#....#...#", "#....#...#", "#....#...#", ".........." }, // Clones
            { ".......##.", "......#..#", ".....#...#", "....#...#.", "...#.#.#..", "..#.#.#...", ".#...#....", "#...#.....", "#..#......", ".##......." }, // Link
            { "....##....", "..##..##..", "##......##", "#.##..##.#", "#...##...#", "#...##...#", "#...##...#", ".##.##.##.", "...####...", ".........." }, // Pickups
            { "..##..##..", ".#..##..#.", "#........#", "#.#....#.#", ".##....##.", "..#....#..", "..#....#..", "..#....#..", "..######..", ".........." }, // Shirt
            { "..........", "...####...", "###....###", "#........#", "#...##...#", "#..#..#..#", "#..#..#..#", "#...##...#", "##########", ".........." }, // Camera
            { "...####...", "....##....", "....##....", "....##....", "...#..#...", "..#....#..", ".#......#.", "#..####..#", "#........#", ".########." }, // Testing
            { "....##....", "..#....#..", ".#......#.", "..........", "#...##...#", "#...##...#", "..........", ".#......#.", "..#....#..", "....##...." }, // Friendly Fire
            { "..........", ".###..###.", "##########", "##########", ".########.", "..######..", "...####...", "....##....", "..........", ".........." }, // Health Bars
            { "..#...#...", ".###.###..", ".###.###..", ".###.###..", ".###.###..", ".###.###..", ".###.###..", "..........", ".###.###..", ".........." }, // Ammo
            { "..######..", "..#....#..", "..#....#..", "..#....#..", "..#....#..", "..#....#..", "..######..", "..##..##..", "..######..", ".........." }, // Phone
            { "...####...", "..#....#..", ".#..##..#.", ".#..##..#.", ".#......#.", "..#....#..", "...#..#...", "....##....", "....##....", ".........." }, // Find
            { "..........", "##########", "#........#", "#........#", "##########", "#........#", "#........#", "##########", "..........", ".........." }, // Split
            { "...####...", "..#....#..", ".########.", "#........#", "#...##...#", "#..####..#", "#...##...#", "#........#", ".########.", ".........." }, // Crew
            { "..........", "....##....", "....##....", "....##....", ".########.", ".########.", "....##....", "....##....", "....##....", ".........." }, // Revive
            { "..........", "##########", "#.#.#.#..#", "#........#", "#..#.#.#.#", "#........#", "#.######.#", "##########", "..........", ".........." }, // Keys
        };
        constexpr std::array iconForRow{0, 1, 1, 1, 2, 5, 8, 9, 10, 11, 12, 13, 3, 7, 9, 14, 4, 6, 15};
        if (static_cast<std::size_t>(index) >= iconForRow.size()) return;
        constexpr float pixelY = 0.0019f;
        const float pixelX = pixelY / aspect;
        const auto& icon = icons[iconForRow[index]];
        for (int row = 0; row < 10; ++row) {
            int column = 0;
            while (column < 10) {
                if (icon[row][column] != '#') {
                    ++column;
                    continue;
                }
                const int start = column;
                while (column < 10 && icon[row][column] == '#') ++column;
                draw.push_back({shvi::ui::DrawCmd::Rect, x + start * pixelX,
                                centerY + (row - 5) * pixelY, (column - start) * pixelX, pixelY, color, {}});
            }
        }
    }

    static constexpr int kWords = 2;
    static constexpr bool cycles(Operation o) {
        switch (o) {
            case Operation::CycleHealthBars:
            case Operation::CyclePhoneCamera:
            case Operation::CycleAimAssist:
            case Operation::CycleTeammateTags:
            case Operation::CycleSplitMode:
            case Operation::CycleSplitLayout:
            case Operation::CycleSplitMouse:
            case Operation::CycleCarPower:
            case Operation::CycleSplitWorld:
            case Operation::CycleFarDetail:
            case Operation::CyclePrompts:
            case Operation::CycleSplitFov:
            case Operation::CycleRole:
            case Operation::CycleSharpness:
            case Operation::CycleFrameCap:
                return true;
            default: return false;
        }
    }
    static bool on_off(const shvi::ui::Item& item) { return item.istep != kWords && (item.tag == "On" || item.tag == "ON" || item.tag == "Off" || item.tag == "OFF"); }

    shvi::ui::Page& Button(shvi::ui::Page& page, const std::string& name, Command command) {
        auto& added = page.Button(name, [this, command] { command_ = command; });
        // More than on and off: always shown as words.
        if (cycles(command.operation)) const_cast<shvi::ui::Item&>(page.Items().back()).istep = kWords;
        return added;
    }

    static constexpr shvi::ui::Color kStatus{38, 40, 48, 240};
    static constexpr shvi::ui::Color kTagActive{84, 54, 18, 242};
    static constexpr shvi::ui::Color kTagDowned{84, 26, 30, 242};
    static constexpr shvi::ui::Color kTagCreating{84, 54, 18, 242};
    static constexpr shvi::ui::Color kTagFailed{84, 26, 30, 242};
    static constexpr shvi::ui::Color kTagOn{58, 40, 16, 240};
    static constexpr shvi::ui::Color kTagMuted{36, 38, 46, 238};
    int testingRootIndex_ = -1;
    std::optional<View> view_;
    std::unique_ptr<shvi::ui::Menu> menu_;
    std::optional<Command> command_;
};

} // namespace coop_menu
