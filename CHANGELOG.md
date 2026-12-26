# Changelog

All notable changes to 4PlayersCoop are documented here, following [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

Keyboard and mouse controls for P2–P4, and controller aiming for P1. Controllers for P2–P4 are unchanged.

### Added

- Q takes cover. Aiming steps out to shoot and releasing it goes back.
- Space climbs or vaults when something is in the way.
- Number keys 1–9 select a kind of weapon and R reloads. The new weapon's name appears under the character.
- The mouse wheel changes weapons and X returns to the last one. Weapons picked up from the ground show their real names.
- Point at the head to aim at the head. The crosshair turns red on a target, marks hits and kills, and shows ammo. Targets in clear view are preferred.
- Hold Shift to jog while aiming, T to catch up with P1, and H to see the key list.
- Fists and melee weapons hit with the left mouse button. Tap Ctrl or Z to crouch.
- **Find teammates** menu: tags pointing to players out of view, and an optional x-ray outline through walls.
- Experimental split screen for P1 and one keyboard player, always or only when far apart. Off by default.
- Split screen: each player's picture has its own DLSS history, both halves show their own player's health, ammo and the wanted level, and P2 aims freely unless **P2 auto aim** is on. The mod keeps VODKA's Frame Warp off.
- Split screen slides open, has a clean display that fades away until health or ammo matter, round map corners and a soft seam. P2 sees when he is hurt, feels recoil, and running or driving fast widens his view.
- Split screen: reflections and bounced light no longer build on the other player's picture (test).
- Split screen: one picture while the pause menu or the map is open.
- Split screen: a field of view for both players, 90 degrees across.
- Keyboard players stop running before they get into a car. After a crash the log says what the mod did last.
- Magazines for teammates' guns, with the game's own sizes. R reloads, and an empty gun reloads by itself.
- Split screen: the frame each player misses while the other one is drawn is filled in, so both halves change with every frame. An optional quicker camera on top (test).
- F twice as the driver gets out fast and leaves the engine running. Sprinting into a door busts it open (test).
- People P2 points a gun at put their hands up and run once he looks away, and armed people fight back (test).
- Split screen: characters keep their detail when the two players are far apart (test).
- Split screen: the same detail for both (test). People, cars and things keep the level that suits whoever is closer, instead of changing with every picture.
- P2 parries with Space right before a hit, and shoots people right in front of him or looking out over cover.
- Split screen: sharper halves go by the lens each picture was built with, and Ray Reconstruction is told of it.
- Split screen: people only one of the two players sees keep their full animation, and how far the game says they moved is measured and put right for the sharper picture.
- Split screen: each half is drawn with the whole picture instead of the middle of it, for twice the detail (test). Uses the places [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) (MIT) found.
- Split screen: P1's HUD stays out of P2's half (test).
- Keyboard players push past things nobody can see, such as the rest of a broken window, and are told when Space would climb over.
- Notes for the log: pieces of the game's code, once, and a line about both players every 15 seconds.
- New look for the menu, messages, health and ammo and the key list. Long menu hints are no longer cut off.
- Crew page: a grade after a job, slow moments, P2's bag, dragging bodies, human shields, tying people up, races, roles for P2 and chaos (off by default).
- People with their hands up run when nobody watches them.
- Safe house (test): make a place your own. At home together you rest, ammo fills up, the car is fixed, the police give up after a while, and P2 gets his guns and his looks back. A board shows how your jobs went. It is remembered between sessions.
- The log notes whose crimes bring the stars and whom the police go after, for a wanted level of each player's own later. It only watches. `wanted_log = off` in `coop.ini` stops it.
- Season: jobs carried, races, tracks and cars brought home add up to one long head to head, first to 15.
- Race tracks: mark a way once, race it against each other or the clock, and keep the best time of each of you.
- Cars as a distraction (test): J at a parked car sets off its alarm, or starts its engine when P2 stands beside it, and somebody comes to look.
- Breach doors together (test): stand at a door and press Y. On GO your doors fly open and time slows for a moment. You are told when one does not give.
- Bodies count for the job score (test): found by a guard costs points, dragged out of sight earns some.
- Swap seats while driving (test): next to P1, P2 asks for the wheel with E and gets it when P1 lets go of the gas. E gives it back.
- Contracts (test): a place you know and a way to do it, for a small bonus on top of the haul: both take some out, unnoticed, nobody else hurt, P2 carries the goods home, bring a car from there home. Every one you finish makes the next one harder. The board at home shows what came in and who carried it.
- People notice P2 (test): they stumble or complain when he runs into them, walk off from the gun in his hands or somebody he brought down, and turn around when he follows them. Drivers brake for him, and police who see him bring somebody down go after him.
- Split screen messages also show while there is one picture.
- Split screen: waits count the whole session, the log says why there is one picture, and invisible bodies are not dragged.
- Split screen: each player has his own last frame for shadows, fog and the like (test).
- P2 feels a fight: his camera flinches from hits, near misses and explosions, guns kick by kind, aiming zooms in with a spring, the crosshair opens, and his half blurs, turns red on the side of a hit and loses its colour when he is badly hurt.
- P2 dodges with Space, and blocks with the right mouse button and Space in a fist fight.
- Guards mind P2 (test): they look at him when he hangs around with a gun, and go for him when he stays or points it at them.
- Split screen: more detail for both (test). Objects, cars, trees and textures keep their detail further out.
- F11 lets both players work P1 on one full picture, to take turns at pool and other games. P2 can work out next to P1 with Shift+U (test).
- Split screen shows P1's whole picture in his half while the game has buttons for him: talking, using things, activities. F3 does it by hand.
- Split screen stays on in a shared car, and P2 aims with the crosshair from any seat. Ray Reconstruction gets a history per player too.
- Keyboard players take a gun P1 dropped, or get a copy of the one in his hands, with E. V talks and B insults (test).
- Optional extra top speed for cars driven by teammates (test). Their aim, driving skill and time in water are no longer an NPC's.
- A downed keyboard player holds E to get up.
- Keyboard players hold people up (V or B while aiming), rob them, tackle while sprinting, eat snacks, share food with P1 and look around while sprinting (Left Alt).
- Keyboard players get into every seat with the game's own animation, break into locked cars, and jump out of moving ones.
- P1 with Dynamic Camera: hold A/Cross to jog while aiming, click L3 to switch between head and body, see hit and kill marks, and lock on to people in clear view first.
- P1 look aim: shots follow the camera and gently take whoever is near the crosshair. Click R3 while aiming to switch between it and lock-on.
- P1 aim assist (Light, Normal, Strong): the trigger grabs a nearby target, kills lead to the next one, and the crosshair slides instead of jumping. P1's controller vibrates for shots, hits and kills.
- Marks for planning together: P1 clicks R3 while aiming, keyboard players use the middle mouse button. Marks show through walls and turn red once that person has noticed the team. Holding R3 now switches P1's aim mode.
- Keyboard players take a downed enemy's gun with E. A gun picked up from the ground is drawn at once.
- Keyboard players: 3-2-1 countdown and firing together with P1 (Y), marking a place, whistling someone over (J), sitting down (U), the other shoulder (K), car lights (L), looking back in a car, and turning a car back over.
- Split screen: a compass, target health and distance and key hints for P2, messages when the team is noticed or everybody marked is down, a warning when the other player is hurt, and closer aiming with rifles and sniper rifles.
- Split screen: P2's half shows people P1 is not looking at and keeps full detail around P2 (test), both pictures can be sharpened, and their brightness is evened out.
- Teammates heal slowly up to half once nobody has hit them for a while.
- Optional frame rate cap of 90 or 120 (test).
- Every key can be changed with `key_...` lines in `coop.ini`.
- The mouse buttons aim at a crosshair that follows the cursor. C and G keep the automatic lock. Set `mouse_aim = off` in `coop.ini` to restore the old mouse behavior.

### Fixed

- Contracts, the safe house and **Minimap blips** no longer put anything on the game's map. The game's list of blips broke a moment later, and half a minute after that the game closed.
- Split screen: separate shadows find the game's record of the last camera on any thread, and are tried again when they had to stop.
- P2 shows his reload. The game took his magazine for a full one, so it saw nothing to reload.
- P2 steers gradually on the keyboard, less the faster he goes, and catches a slide instead of throwing the wheel from side to side.
- The game knows its models by a longer number than the mod gave it, so it never learned how big anything is. Doors P2 sprints into, the camera behind his vehicle and turning cars over go by the real size now.
- Direct walking on the keyboard gets another chance after a hiccup instead of staying on pathfinding for the whole session.
- Split screen: how bright it was a moment ago is kept per player, so that one in a dark room should no longer turn the other's half white.
- Split screen froze about 20 seconds in. Giving people around P2 more detail could trip over someone who was not loaded, and the game then waited forever for a lock nobody gave back. Only the two players get it now.
- When the game trips over something the mod asked for, the mod lets it finish and give its lock back, so it goes on instead of freezing.
- E near someone, or Space in a fight, wiped a keyboard player's tasks at once and shoved whoever was close. Only being grabbed or knocked over counts as an attack now.
- Turning the view while running costs a keyboard player less speed.
- Teammates more than about 90 m from P1 keep the ground and physics around them instead of freezing.
- A keyboard player getting into a teammate's car could pull that teammate out. Stopping it wiped his tasks halfway and froze the game. He now only gets in from the side of a free seat, and nobody's tasks are wiped at once any more.
- Catching up with P1 (T) and **Reunite team** could freeze the game while the character was stuck. The game's own walking task moves him now.
- In split screen P2's shots are his gun's alone. The mod used to add a second bullet to each one, which was in the air during several crashes.
- Split screen: the two pictures could start the wrong way round after a guess. It now looks again until it is sure, and puts them right by itself.
- Split screen: P2's hair and detail waited for P1's camera to move first.
- Split screen: P1's whole picture stays up longer, glides in and has soft sides instead of black bars.
- P2's camera backs off further behind trucks and other large vehicles.
- People held up while sitting, as on a train, are no longer pulled out of their seats, and they are let go one at a time.
- P2 aims straight on trains and other moving ground, and his camera no longer trails behind at speed, which looked like stutter while driving.
- Split screen: moving things smeared in P2's half whenever the two looked at different things, because an earlier hair fix changed the camera the game measures motion from.
- Split screen: hair in P2's half sits on the right heads (**P2 hair fix**).
- Split screen: P1's crash camera no longer takes P2's picture away.
- A keyboard player whose car door is blocked gets in anyway after three seconds.
- Split screen: every frame was taken for P2's when each player's DLSS history was picked, so P1's picture was lined up with P2's camera and smeared. The frames are told apart again.
- P2's voice tries every known way to ask for a line with one key press. A fight lets the last swing play out before the character moves on.
- Creating a teammate no longer asks the game about a weapon that does not exist, and the minimap blip waits until they have loaded. If the game closes while blips are starting, they are off the next time.
- P1 can pull an NPC out of a car again. The mod took any occupied car for a teammate's, asked for the passenger seat and cancelled the carjacking halfway.
- With Infinite Ammo, teammates fired bullets without a gun, so the gunshots were cut off. They now fire the real gun.
- Teammates' cars keep the gas down while the driving task is renewed, and with the handbrake.
- Jumps launch in the direction of the held keys, and movement no longer interrupts a jump or climb.
- Sprinting no longer aims for a spot so close that the character slows down to a jog. Either Shift key works.
- Sharp turns on the keyboard no longer stall.
- Keyboard movement goes straight where it is steered, without pathfinding, also far from P1 and while P1 sits in a car.
- Changing weapon checks what the character really holds, asks again if needed, and says so when a weapon is not available.
- Changing weapon no longer interrupts getting into a vehicle.
- Typing in another window no longer moves a keyboard player, and Alt+Tab no longer switches weapons.

## [2.1.0]

Stable release for VODKA v0.7.3. Includes the gameplay changes tested in v2.0.3-beta and v2.0.4.

### Added

- Drive-by shooting, weapon cycling and shared-vehicle rumble for P2–P4 drivers, plus assisted aiming for P1 passengers.
- Controller shortcut for Dynamic Camera and six menu shortcut presets. P2–P4 keep previous weapons when receiving new ones.

### Fixed

- Improved coasting, braking, reboarding, on-foot turns and targeting. Drivers retain camera control while P1 aims or uses the 2D phone.
- Reduced repeated aiming tasks and prevented stale cleanup after seat changes to lower crash risk.

## [2.0.4]

Beta for VODKA v0.7.3. The stable release at the time was v2.0.2.

### Fixed

- P2–P4 retain camera control while driving, including when P1 carries a throwable. P1 can still aim from a passenger seat.
- Releasing the accelerator keeps the car on course. Braking uses vehicle speed to avoid switching into reverse too early.
- Reduced a recurring crash risk during co-op combat by avoiding repeated aim tasks on foot and in vehicles. Changing seats now discards pending aim cleanup from the previous seat.

## [2.0.3-beta]

> **Pre-release testing build:** Community preview toward `v2.1.0`. `v2.0.2` was the stable release during testing.

### Added

- **Controller Dynamic Camera toggle (`LB/L1 + R3`)**: toggle Dynamic Camera directly from any controller without opening the Co-op Menu.
- **Configurable Menu shortcut (`Menu shortcut` in F8 menu / `menu_shortcut` in `coop.ini`)**: six presets (`LB/L1 + D-pad Left` [new default, avoids GTA VI focus meter `L3+R3` and VISE's `RB/R1 + D-pad Left`], `RB/R1 + D-pad Left`, `LB/L1 + D-pad Down`, `RB/R1 + R3`, `L3 + R3`, and `Keyboard (F8)`).
- **Driver drive-by shooting for P2–P4**: hold `LB/L1` (or `RMB` on keyboard) to aim with the auto-aim reticle, press `RB/R1` or `B/Circle` while aiming (or `LMB`/`G` on keyboard) to fire with real finite ammunition & reload tracking when Infinite Ammo is off, and press `X/Square` (`Tab` on keyboard) to cycle firearms.
- **Persistent multi-weapon clone arsenal**: granting additional weapons/loadouts to P2–P4 from the menu now accumulates them instead of erasing the previous weapon.
- **Assisted auto-aim for P1 passenger**: when a clone (P2–P4) drives a shared vehicle, P1 uses the same auto-aim + reticle system as P2–P4 (while keeping throwables like C4 native and preserving P1's weapon wheel when holding `LB/L1` or `Tab`), keeping camera control with the driver.
- **Shared-vehicle driver rumble (`vodka-v0.7.3-coop.patch`)**: mirrors native vehicle vibration (`motor_targets`) to the clone driver's controller (XInput or PlayStation HID) while driving a shared vehicle with P1.

### Fixed

- **Re-boarding shared vehicle bug (`v2.0.2`)**: fixed P2–P4 getting placed in the back seat (or conflicting with `exclusiveDriver`) when exiting the driver seat with P1 as passenger and re-boarding the empty driver seat.
- **Driver camera control when P1 opens the phone in a shared vehicle**: cuts native look routing so P2's right stick no longer moves P1's 3D phone, and adds right-stick/mouse orbit + Look Behind (`R3`) directly to the phone chase camera.
- **Auto-aim accuracy on prone, crouching, and seated targets**: resolves real torso bones for all human NPCs (and head bone `SKEL_Head` for targets seated inside vehicles), excludes occupants of the shooter's own vehicle, and prioritizes nearby on-foot pedestrians over passing traffic.
- **P2–P4 on-foot reversal responsiveness**: tightened walk-task refresh to `35 ms` with direct straight-walk heading on sharp reversals (`> 1.2 rad`).

### Known limitations (beta)

- While P1 sits as a passenger and a clone drives, GTA VI's native passenger camera may still zoom slightly at low speeds, and P1 does not play the lean-out arm animation while native drive-by controls are suppressed.

## [2.0.2]

### Added

- **2D Phone Overlay in Dynamic Camera (`coop_phone_bridge.inl`)**: captures GTA VI's live `512×1024` cellphone render target in D3D12 and renders it as a crisp 2D picture-in-picture overlay (with 2×2 RGSS supersampling, rounded bezel, and UNORM + HDR/scRGB support) in the bottom-right corner while Dynamic Camera stays active, plus automatic fallback to pausing Dynamic Camera if no capture arrives.
- **In-vehicle 2D phone chase view**: when P1 opens the phone inside a shared vehicle in `2D Overlay` mode, holds the vehicle's chase camera pose (with render-frame velocity extrapolation) and displays the 2D phone overlay so the driver can keep driving without GTA VI switching to first-person phone view.
- **Menu setting `Phone (Dynamic Cam)`**: persisted in `coop.ini` (`phone_camera_mode`) with `2D Overlay` (default), `Pause Camera`, and `Off` modes.

### Fixed

- **P2–P4 breaking into parked cars**: secondary players now unlock locked parked vehicles (`GET_VEHICLE_DOOR_LOCK_STATUS` / `SET_VEHICLE_DOORS_LOCKED`) and remove the driver-side window (`REMOVE_VEHICLE_WINDOW`) when entering unoccupied locked cars instead of failing to open them.
- **P2–P4 boarding P1's vehicle**: prioritizes an available passenger seat in the protagonist's vehicle within 10 m unless another car is right next to the clone (< 3 m).
- **Morality / crime penalties in PvP**: disables wanted-level escalation on the shared player relationship group (`SET_RELATIONSHIP_GROUP_AFFECTS_WANTED_LEVEL`), omits P1 as bullet owner on assisted shots targeting allied clones with Friendly Fire enabled, and suppresses crime triggers during close-range clone combat (`SUPPRESS_CRIME_THIS_FRAME`).

## [2.0.1]

### Fixed

- **DX12 overlay FPS drop (`shvi-idle-overlay.patch`)**: decoupled the ScriptHook VI overlay command-allocator ring from the swap-chain buffer count (using a 6-slot ring), eliminating multi-millisecond `WaitFence` GPU stalls on `Present()` when HUD bars and player tags are active (~7–9.5 ms/frame down to ~0.1–0.3 ms/frame).
- **Dynamic Camera smoothness**: synchronized camera `dt` with `GET_FRAME_TIME()` (with microsecond wall-clock fallback), tightened player tracking while keeping zoom smooth, reset stale camera poses after exiting shared vehicles or large teleports, and replaced the 6-second idle-cam poke with a balanced 20-second pulse that suppresses orbit jitter.
- **P2–P4 vehicle driving**: switched full-throttle driving to GTA VI's straight full-throttle temp action (`34`, matching P1 top speed without overwriting steering), switched foot braking to `24` (leaving handbrake `6` strictly for handbrake input), converted `SET_VEHICLE_STEER_BIAS` to speed-attenuated radians with rate-limited turn-in and fast centering for both keyboard and controllers, fixed reverse double-steering and 0 ms speed-measurement glitches, and kept stationary/coasting temp actions alive so ambient traffic AI cannot hijack the wheel.
- **P2–P4 on-foot movement**: added smooth analog walk-speed mapping (`0.25`–`2.0` + `3.0` sprint) with smoothed pace ramping and tighter navmesh lookahead (`4.5 m`) so clones move freely around walls and tight spaces.
- **Driver camera in Testing mode**: kept driver camera routing aligned with the active Testing device while preserving P1 free-aim camera control from passenger seats.

## [2.0.0]

> **Compatibility note:** `v2.0.0` migrates 4PlayersCoop from LarpCity 1.2.4 to **VODKA v0.7.3** (`x86-64-v3`). It is not compatible with LARP v1.2.4; LARP users should stay on [v1.1.0](https://github.com/vyksav/4PlayersCoop/releases/tag/v1.1.0).

### Added

- Full migration to **VODKA v0.7.3** (`skuza-oss/vodka` `bd9b7c28`) with an `x86-64-v3` fat-LTO co-op host (`vodka-coop.exe`) and updated `Play-Coop.cmd` / `scripts/launch-coop.ps1` supporting both portable and installed VODKA configurations (`launcher-config.json`).
- Simultaneous **XInput + native PlayStation HID** (DualShock 4 / DualSense) controller routing with stable slot retention across reconnects and isolated motor targets.
- **Idle overlay optimization** (`shvi-idle-overlay.patch`) for ScriptHook VI core, skipping unnecessary DX12 overlay passes when nothing is drawn.
- **Driver-owned vehicle camera control**: whichever player (P1–P4) drives the vehicle moves the vehicle camera (`Right Stick` / `R3` or `Mouse` / `C`), while P1 retains aim camera control when free-aiming from a passenger seat.
- **Pause isolation**: only P1 (on P1's assigned device) and Keyboard (`Esc` / `P`, even when assigned to another player) can open the pause menu; P2–P4 controllers cannot pause the game.
- **Passenger seat hold & voluntary wheel shuffle**: passengers remain in their seat when the driver exits and can move voluntarily to a vacant driver seat from the front passenger seat by pressing accelerate (`W` or `RT`/`R2`).
- **P2–P4 NPC carjacking**: boarding a vehicle driven by an NPC targets the driver seat and pulls the NPC out just like P1, while ally-driven or ally-reserved vehicles always place teammates in free passenger seats.
- **Story Characters skin swapping**: direct 64-bit ModelKey spawning for Jason and Lucia (with accurate protagonist default labels and in-place spawning) plus async PersChar + ModelKey fallback for unlocked story characters.
- `F6` shortcut for Dynamic Camera (`Shift+F6` preserves VODKA's cursor lock) and live movement while the Co-op Menu is open.
- Automated Rust unit tests (`gameinput::`, `first_person_fov::`) integrated into the release build alongside all CTest suites (`shvi_tests`, `trainer_logic`, `overlay_warp_*`, `coop_regression`).

### Changed

- Clones now spawn directly in formation during creation instead of teleporting after spawn, avoiding a game-thread stall on VODKA.
- VODKA's custom first-person FOV scene hook is reserved for ScriptHook VI in co-op mode so Dynamic Camera installs cleanly on startup.
- Paired Windows x64 and Corresponding Source packaging (`scripts/upstream.json`, `prepare.py`, `stage.py`, `build.py`, `bundles.py`, `package-release.py`) now targets VODKA v0.7.3 with consolidated patches, vendored Rust dependencies, and updated third-party notices (`VODKA`, `libdeflate`, `Opus`).

### Fixed

- Fixed a VODKA deadlock/crash when borrowing an NPC's appearance (`Change appearance (NPC) [Beta]`) by skipping the blocking task-teardown path in `SET_ENTITY_COORDS_NO_OFFSET` (`keepTasks=true`) and transforming the clone in-place at its own position.
- Fixed the NPC appearance picker (`Beta`) missing nearby NPCs past ped pool index 128, double-confirming on controller open, or dropping fast keyboard taps, and increased scan radius to 35 m.
- Fixed inverted Jason/Lucia model-key constants so Story Characters labels and spawns match the active protagonist.
- Fixed P1 displacing a clone driver or taking over the wheel automatically when a clone driver exits a shared vehicle.
- Fixed P2–P4 boarding NPC-driven vehicles as passengers instead of carjacking the NPC driver.

## [1.1.0]

### Added

- Configurable health bars for P1–P4 on the side HUD, overhead or both. Bars can be hidden independently of player tags.
- Ammo Display with total ammunition, reload, unarmed and empty states. Optional Infinite Ammo gives P2–P4 unlimited reserve while retaining reloads.
- Persistent Friendly Fire and manual or automatic P2–P4 revival settings. Manual revival is the default.
- Q/E target switching for keyboard and mouse players in P2–P4, on foot and as passengers.
- Solo Dynamic Camera and single-device Testing through the standard launcher.
- Paired Windows x64 and Corresponding Source packaging with pinned dependencies, automated regression checks, file inventories, checksums and shared build provenance.

### Changed

- Dynamic Camera starts with the first clone and restores the original camera after the last removal. Manual overrides apply during the current session.
- The Mod Menu has a new visual design with compact headings and separators that group player controls, display settings, gameplay options and secondary features. Player numbers stay consistent across creation, removal, revival, Testing, tags and targeting.
- Downed clones leave the active team. Their bodies remain available for revival or removal while present. After P1 respawns, team reunion, revival and camera recovery happen in stages.
- The launcher verifies the host, ScriptHook core and plugin as a matched set using co-op ABI 1.8 and package hashes.

### Fixed

- Restored keyboard access at startup and for P1 with a controller selected. Assigning keyboard and mouse to a clone now excludes P1 immediately, including after creation and shortcut changes.
- Device shortcuts respect reservations and save assignments. Disappeared actors release devices while pending spawns and revivable bodies keep theirs.
- Creation now guards against duplicate late spawns, allows retries after confirmed failures and isolates unresolved requests to their original slot.
- Removal immediately excludes departing clones from play and indicators, waits for a valid script context and supports retries and late confirmation. Cleanup diagnostics include timing and ownership information.
- Borrowed NPCs regain their original behavior and relationships. Story character removal checks identity. Appearance changes track the outgoing actor until cleanup completes.
- Player tags stay visible while the menu is open. Overlay fallback keeps the menu usable when possible and releases input if rendering stops.
- Auto-aim tracks crouching teammates, skips animals and ranks eligible teammates and NPCs consistently. Directional switching no longer skips NPCs or repeats while the stick is held. Friendly Fire targeting handles crowded areas and standard-camera interactions.
- P1 releases aim on equipment changes and retries unconfirmed aim poses. On-foot firing works independently of the pose and uses the weapon muzzle when available.
- Clone firing now checks native ammunition consumption before applying assisted damage, including the last round. It guards against duplicate hits and ammo deductions, blocks empty or unreadable stock with Infinite Ammo off and avoids refills on equip retries.

## [1.0.0]

See the [original release notes](https://github.com/vyksav/4PlayersCoop/releases/tag/v1.0.0).
