# 4PlayersCoop v2.1.0 controls

[Back to the setup guide](README.md) · [Device assignments](#device-assignments) · [Vehicles](#vehicles) · [Testing](#testing) · [Fallback shortcuts](#fallback-shortcuts)

P1 is the native Story Mode protagonist. P2, P3 and P4 are co-op characters with their own controls. PlayStation labels assume the standard button layout exposed via VODKA's native DualShock 4 / DualSense HID reader or XInput.

## Host & camera shortcuts (VODKA v0.7.3)

- **F8**: open or close the 4PlayersCoop menu.
- **F6**, **Ctrl+6**, or **LB/L1 + R3** toggle Dynamic Camera. It starts automatically when the first clone spawns.
- **Shift+F6**: toggle VODKA's cursor lock.
- **F11**: take turns at a game P1 plays, such as pool. The whole screen is one picture, and the controller, the mouse and the keyboard all control P1. Press it again to split up.
- **F3**: in split screen, show P1's whole picture in his half, or go back.
- **F10**: open VODKA's in-game settings (graphics, controls, vehicle auto-centering).
- **Pause (`Esc` / `P` / `Start` / `Options`)**: only **P1** (on P1's assigned device) and **Keyboard** (`Esc` or `P`, regardless of which player owns the keyboard) can pause the game. P2–P4 controllers cannot trigger pause.
- VODKA's custom first-person FOV override is automatically inactive while 4PlayersCoop is loaded.

## Mod Menu

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Open or close | F8 | LB + D-pad Left (default) | L1 + D-pad Left (default) |
| Move up or down | Up / Down arrows | D-pad | D-pad |
| Select or change a setting | Enter | A | Cross |
| Back or close at root | Backspace | B | Circle |
| Browse highlighted NPCs (Beta picker) | Left / Right arrows | D-pad Left / Right | D-pad Left / Right |

**Menu shortcut** saves your selection in `coop.ini`. It offers LB/L1 + D-pad Left, RB/R1 + D-pad Left, LB/L1 + D-pad Down, RB/R1 + R3, L3 + R3, and Keyboard (F8). F8 works with every preset.

Movement stays live while the Co-op menu is open. Use the arrow keys or D-pad for navigation and WASD or the left stick for movement. Close the menu to restore buttons shared with navigation. **Testing** can temporarily transfer P1's controls.

## Device assignments

1. Connect controllers (Xbox / XInput and/or native USB/Bluetooth DualShock 4 / DualSense) and launch with `Play-Coop.cmd`. Avoid exposing a virtual Xbox copy of the same PlayStation controller alongside native HID.
2. In Story Mode, open **F8 → P1 → Device** to pick P1's device (for example, `Controller 1` or `Keyboard`). **Automatic** picks an available controller or falls back to the keyboard.
3. Open **P2 → Create P2**, then **P2 → Device**. Repeat for P3 and P4 as needed. Choose explicit devices for predictable seating (for example, with one DualShock 4 and a keyboard, assign `Keyboard` to P1 and `Controller 1` to P2, or vice versa).
4. To free a clone's device, select **Unassigned** or choose another device. **Automatic** lets the mod pick an unassigned device. Live controllers keep their logical slot even if another controller disconnects.

Assignments are saved to `coop-input.cfg` inside your VODKA `data` directory. A pending creation or revivable body can reserve a device. Wait for removal to finish or select **Retry removal** when offered. If a slot says **Waiting for task**, let the original request finish. **Restart required** means that slot cannot safely retry in this session.

## Finding teammates

Open **F8 → Find teammates**:

- **Screen tags**: a tag at the edge of the screen points to a teammate and shows the distance. Choose **Off screen** (default), **Always** or **Off**.
- **X-ray**: draws teammates through walls, faint in plain sight and bright when something is in the way. Off by default.

The choices are saved as `teammate_tags` and `teammate_xray` in `coop.ini`.

## Split Screen (experimental)

**F8 → Split screen (test)**. Off by default. It works with P1 on a controller and exactly one other player, on keyboard and mouse.

- **Split screen**: Off, **When apart** (the shared camera while together, split from about 24 m, joined again at about 15 m) or **Always**.
- **Layout**: left and right, top and bottom, or the whole picture of each player, which is smaller but cuts nothing off.
- **Minimap**: keeps the corner with the minimap on P1's side.
- **P2 mouse speed**: how fast P2's camera turns.
- **Swap pictures**: use it if the players see each other's picture.

P1 plays with the game's normal camera and aim. P2 gets a camera behind the shoulder: the mouse turns it, the crosshair stays in the middle of his half, and WASD follows the view.

The game still draws one view per frame, so the two take turns. Each half updates at half the game's frame rate, so set VODKA's frame rate cap to 60. **Turn off Motion blur in VODKA**: it takes the switch between the two cameras for movement and smears both pictures. **Turn off Frame generation too.** It shows frames that belong to neither player, and split screen stops itself when it notices them. The mod keeps Frame Warp off by itself (**Keep Frame Warp off**).

- **P2 auto aim**: off by default, so P2's shots go exactly where the crosshair is. P1 aims with the game's own controls: choose **Free Aim** under **Settings → Gameplay → Targeting** in the game to turn off its help.
- **Separate DLSS (test)**: gives each player's picture its own DLSS history, which removes most of the smearing. Fast people and cars can still leave a faint trail. It covers Ray Reconstruction as well, which may clean up grainy shadows and reflections now that each player has their own.
- **Separate lighting (test)**: the game builds reflections and bounced light up over several frames, and the frame before is the other player's. With this on, every frame starts afresh, and Ray Reconstruction smooths it with a history per player. Without Ray Reconstruction it can look grainy.
- **Separate shadows (test)**: shadows, fog and some more are built up from the frame before as well. The mod finds the pictures the game keeps for that and gives each player his own. It checks itself, and the log says what it found and why it stopped if it did.
- **P2 hair fix (test)**: detailed hair floats beside people in P2's half, because the game places it by P1's camera. **Way 4** hands it P2's place until the next update. That is known to work, but the sound wanders between the players. **Way 3**, **Way 2** and **Way 1** give the place back after 94, 84 and 72 percent of the time to the next update. Keep the first one with good hair and clean sound. **Sound check (test)** writes down for two seconds, with Way 4 on, which part of the game makes the sound wander. It also runs by itself, once, when both are on foot and apart. The result is in the log. It starts about ten seconds after the first split of a session.
- **P2 sees everyone (test)**: also draws the people P1 is not looking at. P1's own direction is kept while he aims or shoots. Turn it off if P1's camera or steering acts up.
- **Full detail around P2 (test)**: people, cars and textures near P2 keep their detail while P1 is somewhere else.
- **More detail for both (test)**: objects, cars, trees and textures keep their detail further out while the screen is split, and your two cars never turn plain. Costs some speed and video memory. The log says how much. VODKA's **Draw distance scale** in F10 works on top of it.
- **Even out brightness**: brings the two halves closer together when one player is indoors and the other in the sun.
- **Sharpness**: Off, Soft (default), Medium or Strong.
- **Frame rate cap (test)**: 60, 90 or 120, used from the next start with `Play-Coop.cmd`. VODKA's own menu stops at 60. The game may not go above 60, and it is not tested there.
- **People notice P2 (test)**, under Teamwork: people he runs into stumble or complain, people who see the gun in his hands or somebody he brought down walk off, and people he follows turn around and then leave. Drivers brake for him and grumble when he blocks the road. An officer who sees him right after he brought somebody down goes after him. Armed people, people you marked, shopkeepers and everybody else in a script of the game's are left alone, and so are people who sit or work. How quiet a gun is stays up to the game. Parts that were new when the game closed are off afterwards (`notice_bump`, `notice_walk`, `notice_turn`, `notice_voice`, `notice_brake`, `notice_police`).
- **P2 feels the fight**, under Teamwork: P2's camera flinches away from a hit, his picture blurs for a moment and turns red on the side it came from. Each kind of gun kicks in its own way, aiming zooms in with a spring, explosions and near misses shake him, and colour drains and his heart pounds when he is badly hurt. Only his half changes.
- **Guards mind P2 (test)**, under Teamwork: people who guard a place look at P2 when he hangs around with a gun, and go for him when he stays too long or points it at them. Crouching, distance and staying out of their sight give him more time, and so does putting the gun away (1). P2 is told when he is being watched.
- **P2 picks people out (test)**, under Teamwork: right mouse with empty hands. The camera comes round to somebody, P2 looks at him and hits go his way; a flick of the mouse takes the next one. **V** greets and **B** insults. Once he is angry, **V** calms him down and **B** provokes him.
- **P2's camera moves with his steps**, **Smooth people for P2 (test)** and **Bounced light for each (test)**, under Split screen, each with its own switch.
- **Teamwork**: P2's compass, key hints and target info, team messages, whistling and slow healing, each with its own switch.
- Known problem, because the game keeps one set of data for both cameras: shadows can look grainy, and brightness is shared, so one player indoors makes the other's half too bright. In F10, lower ray-traced shadow settings help.
- **Clean display**: on by default. Health and ammo show when they change, while aiming, and when health is low. P2's crosshair is a dot until he aims, and red edges show where a hit came from.
- **Split in the same car**: on by default. Both keep their own picture while riding together, P1 with the game's own camera and aim. P2 aims with the crosshair in any seat.
- Each half shows its own player's health and ammo, and the wanted level. While P1 holds LB/L1 for the weapon wheel, P1's half shows the whole picture, smaller. The game's own messages at the edges are cut off in the first two layouts. **Whole picture** keeps them.
- The pause menu and the map take the whole screen, and the split comes back when you close them. In shops P1's half shows his whole picture.
- **Field of view**: how much both players see from left to right, 90 degrees unless you change it. The game zooms in to aim as before.
- **P1's prompts**: when you hold L2/LT without a gun, stand by someone you can talk to, sit down, use something or do an activity such as the gym, P1's half shows the whole picture by itself, smaller, with all of the game's buttons and meters. It goes back a moment later, and at once when guns come out. **F3** switches it on and off by hand. **Always** and **Only by hand** are in the menu.

It pauses for the menu, the phone, cutscenes and when P1 is down. The choices are saved as `split_screen`, `split_layout`, `split_minimap`, `split_mouse_speed`, `split_auto_aim`, `split_same_car`, `split_dlss`, `split_p2_world` and `stop_frame_warp` in `coop.ini`.

## Crew

**F8 → Crew**. Each of these has its own switch.

- **P2's role**: Ghost (faster, a little less health), Heavy (much more health, slower), Sniper (closer zoom), Driver (faster cars).
- **Job score**: mark at least two people. When the last one is down or tied up, both see a grade, the time, who did what and who carried. Being noticed, noise, damage and a very slow pace cost points.
- **Bodies count (test)**: during a job you are told when a guard can see somebody you took out. After about four seconds in view he counts as found and costs points. Dragged at least three metres away and never seen, he counts as hidden and earns a few. This only changes the score. What guards do about a body is up to the game.
- **Slow moments**: time slows down when you are first noticed and when the last marked one falls.
- **P2's bag (test)**: P2 puts loot in his bag with E. When you stand together, the things are put at P1's feet, and P1 takes them the game's own way. They are P1's then, and can be sold as usual. Pickups go in the bag too while P1 is driving or far away. P2 can take what the game marks as something to carry, and every kind of thing he saw P1 take. The kinds are kept in `coop_loot.txt`.
- **Drag bodies**, **Hostages (test)**: see the keys below. With a body P2 only walks. People with their hands up run after about 12 seconds in which neither of you watches them. Tied ones stay.
- **Safe house (test)**: stand together on foot and pick **Crew → Safe house → Make this our safe house**. It is there again next time. At home together, on foot and with nobody fighting you:
  - Both of you rest until you are well, and ammo fills up, once every few minutes.
  - The car you came in is fixed and washed when it stands within about 35 m.
  - The police give up after 15 seconds per star. The countdown starts again when somebody fights you or you go out.
  - P2 gets the guns back that he had last time, and the story character he played.
  - The board shows your jobs, races and who carried. **Show the board** brings it back.
  - **Rest until the evening** and **Rest until the morning** put the clock at 22:00 or 7:00.

  Everything is kept in `coop_house.txt` next to `coop.ini`. Each part is tried by itself the first time. If the game closes then, only that part is off (`house_ammo`, `house_police`, `house_clock`, `house_car` or `house_look` in `coop.ini`). Switching the safe house off and on again tries it once more.
- **Contracts (test)**: **Crew → Contracts → Get a contract**. A contract is a place and a way to do it. Whatever the place guards is yours either way. Doing it as asked gives a small bonus on top, ten points more on the job's score, and a harder contract next time.
  - **Where:** P1's waypoint on the map, else the place P2 marked in the last minute and a half, else a place from the book. Any group of three or more guards you pass gets in the book by itself.
  - **What:** take out a number of guards (mark them first), P2 carries a number of things home, or bring a parked car from there home. Things and cars only come up where they have been seen.
  - **How:** both of you take some out, unnoticed, nobody else hurt, or the car in good shape. Unnoticed means that no guard goes for either of you. A gun with a suppressor is fine.
  - What P2 puts in his bag for a contract stays there until you are home together. Without a safe house, getting away from there is enough.
  - If it goes wrong you keep the haul. Get more than 300 m away and the contract is on again.
  - The bonus lies at P1's feet at home. The choice of places, the level and what you brought home are kept in `coop_house.txt`. Parts that were new when the game closed are off afterwards (`contract_people`, `contract_goods`, `contract_waypoint`).
- **Race tracks**: **Crew → Race tracks → New track**, then drive the way. The middle mouse button puts a gate where P2 is, whoever drives, and Y saves the track with three to ten gates. To race, pick the track, go to its first gate and press Y. Everybody at the start on GO takes part, alone it is a race against the clock. Each half shows its own next gate, how far it is and on which side, the time and your best. Nothing goes on the map. Up to six tracks are kept in `coop_house.txt`.
- **Season**: carrying a job and winning a track race give 2 points each, a race to a mark and driving a car home 1 each. First to 15 wins the season and the loser drives. The score is on the board at home and at the top of the Safe house page.
- **P2 limps when hurt (test)**, **Races**, and **Chaos (test)**, which is off by default.

## P1 Native Controls

With the standard camera, P1 uses the game prompts and VODKA's `bindings.ini` layout (editable live via `F10 → Controls`). These are the common defaults:

| Action | Keyboard and mouse | Xbox | PlayStation |
| --- | --- | --- | --- |
| Move / look | W A S D / mouse | Left / right stick | Left / right stick |
| Sprint / jump | Shift / Space | A / X | Cross / Square |
| Aim / fire | Right / left mouse button | LT / RT | L2 / R2 |
| Weapon wheel / reload | Tab / R | LB / B | L1 / Circle |
| Cover / interact | Q / E | RB / D-pad Right | R1 / D-pad Right |
| Enter or exit vehicle | F | Y | Triangle |
| Pause game | Esc or P | Start / Menu | Options |

## P1 Dynamic Camera Controls

Toggle **Dynamic camera** in the menu or with **F6**, **Ctrl+6** or **LB/L1 + R3**. On foot, with a supported weapon, P1 gains co-op auto-aim. Movement stays on W A S D or the left stick.

| Action | Keyboard and mouse | Xbox | PlayStation |
| --- | --- | --- | --- |
| Hold aim / fire | Right / left mouse button | LT / RT | L2 / R2 |
| Previous / next target while aiming | Q / E | LB / RB | L1 / R1 |
| Directional switch | Q / E | Flick right stick | Flick right stick |
| Jog while aiming | — | Hold A | Hold Cross |
| Switch between head and body while aiming | — | Click L3 | Click L3 |
| Mark the target for the team while aiming | — | Click R3 | Click R3 |
| Switch between look aim and lock-on while aiming | — | Hold R3 | Hold R3 |

**Look aim.** The gun follows the camera: turn with the right stick, and shots go where you look. The crosshair gently takes anyone near it and lets go when you look away. It is off by default. Hold R3 while aiming to switch, or under **Weapons & pickups → P1 look aim**. The choice is saved.

**Aim assist.** Pulling the aim trigger grabs someone near where you look, and a kill reaches for the next target. The crosshair slides onto the target and stays with them while the camera rests. **Weapons & pickups → P1 aim assist** sets the strength: Off, Light (no grab), Normal or Strong. It applies to look aim.

**Marks.** P1 and a keyboard player can mark up to nine people. Everyone sees the marks, through walls too: yellow while they have not noticed the team, red once they have. The line at the top of the screen counts both. A mark goes away when the person is down.

**Vibration.** With Dynamic Camera, P1's controller vibrates for each shot, stronger for a hit and strongest for a kill. Turn it off under **Weapons & pickups → P1 vibration**.

## P2–P4 Keyboard & Mouse

| Action | Input |
| --- | --- |
| Move | W A S D |
| Sprint | Hold Shift while moving. While aiming, Shift jogs instead of walking |
| Walk slowly | Hold Left Alt while moving |
| Jump, climb or vault | Space. The character turns to the held direction first and climbs if something is in the way |
| Take or leave cover | Q outside aim, next to a wall, vehicle or object |
| Aim / fire at the cursor | Right / left mouse button |
| Punch, or hit with a melee weapon | Left mouse button with fists (1) or a melee weapon (8). One click is one punch |
| Dodge | Space in a fist fight, to the side you hold. Without a direction he steps back. A hit in that moment does nothing |
| Block | Empty hands: hold the right mouse button and Space. Hits do much less. Space pressed right before a hit is a parry: it does nothing to P2 and the other one stumbles |
| Mark an enemy for the team | Middle mouse button on them. Again removes the mark |
| Take a downed enemy's gun, or one P1 dropped | E next to it |
| Get a copy of the gun in P1's hands | E right next to P1, if you do not have that gun |
| Say something / insult someone | V / B |
| Hands up! | V or B while aiming at someone. Everyone near them gives in, except armed people and whoever already fights |
| Rob someone with their hands up | E next to them, also while aiming |
| Tackle | E or a click of the left mouse button while sprinting at someone up to 4 m ahead, with or without a gun in his hand. Both go down, P2 is up first |
| Look around while sprinting | Hold Left Alt (split screen). The character keeps running the same way |
| Count down 3-2-1-go for both | Y |
| Fire together with P1 | Y while aiming. The gun goes off with P1's next shot. Again calls it off |
| Mark a place for the team | Middle mouse button with nobody under the crosshair (split screen) |
| Make a parked car the distraction (test) | J while looking at one up to about 30 m away: its alarm. J right beside one: P2 starts the engine. The nearest person who has not noticed the team comes to look |
| Whistle someone over | J. The nearest person who has not noticed the team comes to look |
| Drag a body / put it down (test) | Caps Lock next to it |
| Take someone with his hands up as a shield / let go (test) | Caps Lock next to him |
| Tie him up (test) | Hold Caps Lock next to him |
| Put loot in the bag (test) | E next to it |
| Race to a mark | Mark a place at least 30 m away, then Y |
| Sit down | U, on a free seat nearby or on the ground. Move to get up |
| Work out (test) | Shift+U does an exercise on the spot. Again for the next one, move to stop |
| Camera on the other shoulder | K (split screen) |
| Car lights off / on, look back in a car | L / hold Left Alt (split screen) |
| Breach (test) | Stand at a door, P1 at another one if you like, then Y without aiming. The doors fly open on GO |
| Ask P1 for the wheel, or give it back (test) | E, in the front seats of the same car |
| Turn a car back over | Space, once it lies still on its roof |
| Eat a snack | N. Gives back half of full health |
| Share food | E right next to P1, when one of you is hurt |
| Crouch | Tap Ctrl, or Z |
| Swim down / up | The crouch key / Space, in deep water |
| Aim / fire with the automatic lock | C / G |
| Previous / next target | Hold right mouse button or C, then tap Q / E |
| Select a weapon | 1 unarmed, 2 pistol, 3 SMG, 4 shotgun, 5 rifle, 6 sniper, 7 heavy, 8 melee, 9 throwable |
| Cycle every weapon | Mouse wheel, or Tab for the next one |
| Switch to the last weapon | X |
| Reload | R. An empty gun reloads by itself |
| Interact with a nearby pickup | E outside aim, with pickups enabled |
| Break free during a close attack | Space |
| Enter, carjack NPC, or exit vehicle | F |
| Get out fast and leave the engine running | F twice, quickly, as the driver |
| Bust a door open (test) | Sprint into it. Locked doors stay shut |
| Get back up when downed | Hold E |
| Catch up with P1, or get in P1's car | Hold T. From inside another car only when P1 is more than 120 m away |
| Show the key list on screen | Hold H |
| Pause game (host fallback) | Esc or P |

**Driving.** The gas pedal follows the key or trigger directly and stays down with the handbrake. **Weapons & pickups → P2-P4 car power (test)** adds top speed to the car a teammate drives.

**Real gunfire.** With Infinite Ammo, teammates fire their real gun and get the round back. Turn it off with **P2-P4 real gunfire** to use plain bullets as before.

**Magazines.** Teammates' guns hold as many rounds as the game says, and the display shows what is left in the magazine next to the rest. With Infinite Ammo the rest never runs out, but the gun still has to be reloaded. Turn it off under **Teamwork → Magazines and reloading**.

**People fear P2's gun (test).** Whoever P2 points a gun at puts his hands up, and runs once P2 looks away. Armed people fight back, and people who belong to a mission or a shop keep to their script. Hold-ups with V work as before.

**P2's gun and body (split screen).** His gun comes up as the game shows it instead of being there at once, stays up for a moment after a shot from the hip, and points where the shots go: while he stands and aims, the mod measures the barrel and raises it by what is missing. Small turns are for his arms, bigger ones for the whole of him. He turns his head to where the mouse looks (**P2 turns his head** in the menu).

**Hold-ups and tackles (test).** Turn them off under **Weapons & pickups**. People keep their hands up for about 25 seconds while the keyboard player stays near. The cash is made as a pickup at P1's feet, if the game has one. On a train or in a car P1 gets it once he stands still. People who sit stay in their seats. Food does not touch P1's own inventory, and the game's shops still serve P1 only.

**Getting in.** The keyboard player walks to the car and gets in like P1, breaking in when it is locked. Press F again to skip it. F at speed jumps out.

**Voice (test).** The character uses its own voice, so some have less to say. If the game closes while this is first tried, it is off the next time.

**Detail far apart (test).** The game picks how much detail people, cars and things get by where the camera was last, and with two players in turns that is always the other one. Far apart both of you lose your faces in your own half. **Split screen → Detail far apart** tells the game where the player of the next frame is. Way 1 does it for what the game itself measures from, Way 2 also for whoever works out a distance, Way 3 for everybody. If hair floats beside somebody, that way goes too far.

**Same detail for both (test).** For many people, cars and things the game keeps one level of detail each, by how far the camera is. With two cameras in turns that level can change with every picture: things pop, or stay plain because what they need never finishes loading. With this they keep the level that suits whoever of you is closer. The first time you are more than 25 m apart it only measures for four seconds, for the log. It covers the ones whose workings are known, not everything. **F8 → Split screen** turns it off.

**Sound for both (test).** The game listens where its camera is, and that jumps between the two of you with every frame. That is why the sound gets worse the further apart you are. What the sound goes by is found out once: when you are more than 30 m apart, the mod compares for about a minute or two how loud the speakers are with whose frame it is. Things near P2 may lose detail for a few seconds meanwhile. Only loudness is looked at, for everything the PC plays, and none of it is kept. From then on the game listens from P1 alone, in later sessions as well. Whatever is near P2 but far from P1 is then too quiet, so the mod plays shots and explosions around P2 itself, from the side they come from. Engines, steps and voices around a P2 who is far away are not heard. **F8 → Split screen** turns it off. To measure again, delete `sound_holds` and `sound_holds_tries` from `coop.ini`.

**World for both when far apart (test).** Beyond 120 m the game keeps the ground loaded between the two of you, not only around P1. P2 gets further before he runs out of road. **F8 → Split screen** turns it off.

**People report P2 (test).** Threaten, beat, rob or run somebody over as P2, take his car or his goods, shoot or kill, and whoever sees it runs. One of them calls the police: he has a red "Calling the police" over his head on both halves, and it takes him nine seconds. Stop him (a gun in his face is enough) and nobody comes. Shots are heard, everything else has to be seen, and a silencer counts.

The police know what the caller or an officer really saw, and nothing else. Both halves say what for: "P2 wanted: armed robbery, on foot". It says so again when they learn of something worse. For something small an officer comes, looks for P2 and keeps him there. He shoots when P2 points a gun, runs, or still has one in his hand after four seconds. For shots, a killing or a dead officer they shoot at once. As long as only P2 did something, the police leave P1 alone. Once P1 shoots, they want both. When no officer has seen P2 for a minute, it is over. **F8 → Teamwork** turns it off.

**Get each other up (test).** A blow that would kill P2 puts him on the ground instead, however big. P1 goes down when one more hit like the last would be too much. Nobody can hurt whoever lies there, and he has half a minute. Stand by him for two and a half seconds and he gets up with half his health. If the other one is down too, dead, in a car or more than 120 m away, there is no help, and not again within twelve seconds of getting up. One blow that takes more than half of P1's health at once can still kill him: then the game goes on as it always does. **F8 → Teamwork** turns it off.

When P2 does die, nobody brings the body back to life any more, as that froze the game once. Five seconds later (`clone_revive = auto`) another P2 comes near P1, with the same looks, guns, ammo and bag.

**FSR frame generation (test).** The same idea with AMD's FSR 3, run once for each player with only his own pictures. It makes the missing picture from the one before and the one after, so edges and people come out cleaner than with Smoother halves. The one after has to be there first, so both of you see everything one frame of the game later: about 40 ms at 25 frames per second. **Split screen → FSR frame generation** turns it off, and Smoother halves takes over. It needs DLSS and the `fsr` folder that comes with VODKA, and about 100 to 140 MB of video memory per player at 1920x1080. VODKA's own frame generation stays off.

**FSR 3x instead of 2x (test).** Two more pictures go up between two of the game's, so each half moves on three times for every picture the game draws of it instead of twice: at 30 frames per second in the game, 90 pictures reach the screen and each half changes 45 times a second. FSR 3 can only make the one in the middle, so the two at a third and at two thirds are that one, moved a sixth of the way back and on. It starts with 2x, tries 3x a few times for a few seconds and compares: when the game gets more than 9% slower, when the pictures come out in bunches or when there is no room for them, it goes back to 2x by itself and asks again later. You see everything about a third of a frame of the game later than with 2x. It takes about 40 MB more video memory at 1920x1080. **Split screen → FSR 3x instead of 2x** turns it off.

**Smoother halves (test).** The game draws the two of you in turns, so each half used to change only with every other frame. With **Split screen → Smoother halves** the missing one is made from that player's last picture, the depth in it and where his camera is by now. It needs DLSS. **Quicker camera** goes by the newest camera of all, a bit like Reflex 2, and is off at first because edges may wobble.

**Mouse aim.** A crosshair in the player's color follows the mouse. The character aims at that spot, locks a person under or next to the crosshair, and otherwise fires freely in that direction. The cursor stays inside the game window while a keyboard player is on foot. Alt+Tab releases it. Turn it off under **Weapons & pickups → Keyboard mouse aim**, or with `mouse_aim = off` in `runtime/shvi/coop.ini`, to use the automatic lock on the mouse buttons too.

Point at the head to aim at the head. Between two people near the crosshair, the one in clear view is preferred. The crosshair turns red on a target, flashes white on a hit and red on a kill, and shows your ammo while aiming.

**Weapon keys.** Press the same number again to step through weapons of that kind. Number keys work on foot and as a passenger.

**Changing keys.** Add any of these lines to `runtime/shvi/coop.ini` and restart: `key_forward`, `key_back`, `key_left`, `key_right`, `key_sprint`, `key_walk`, `key_jump`, `key_cover`, `key_aim`, `key_fire`, `key_lock_aim`, `key_lock_fire`, `key_previous_target`, `key_next_target`, `key_interact`, `key_vehicle`, `key_next_weapon`, `key_last_weapon`, `key_reload`, `key_crouch`, `key_mark`, `key_talk`, `key_insult`, `key_catch_up`, `key_help`, `key_look_around`, `key_eat`, `key_team`, `key_whistle`, `key_shoulder`, `key_lights`, `key_sit`. For example `key_cover = mouse4`. Use a letter, `space`, `shift`, `alt`, `tab`, `capslock`, `enter`, `up`, `down`, `left`, `right`, `comma`, `period`, `slash`, `semicolon`, `minus`, `equals`, or `mouse1` to `mouse5`. Ctrl and the number row are reserved.

**Cover.** Walk along the wall with the movement keys: he stays low and stops where it ends. Hold aim to shoot: over a low wall he stands up, beside a tall one he leans out. Release it to go back. Leave with Q, Space, Shift while moving, or by walking away from the wall. If the game does not take cover on its own, the character crouches at the wall instead.

**Vehicles.** Press F again to get in at once. If the game never starts getting in, the character is seated after a few seconds.

**Swapping seats (test).** Next to P1, P2 presses E and both read it. The moment P1 lets go of the gas, below about 60 km/h, they change seats while the car rolls on. P1 says no by driving on for 8 seconds, and E again takes it back. Driving, P2 gives the wheel to P1 with E at once. It needs a free back seat to climb over, so not in two-seaters. Turn it off under **Teamwork → Swap seats while driving**.

## P2–P4 Controller

| Action | Xbox | PlayStation |
| --- | --- | --- |
| Move / adjust pace | Left stick | Left stick |
| Sprint while moving | A or L3 | Cross or L3 |
| Jump | X | Square |
| Aim / fire | LT / RT | L2 / R2 |
| Switch targets while aiming | Flick right stick | Flick right stick |
| Cycle weapon | LB | L1 |
| Interact / pick up | B | Circle |
| Break free during a close attack | X or B | Square or Circle |
| Enter, carjack NPC, or exit vehicle | Y | Triangle |

### Auto-aim and Q/E

Aim to acquire an eligible human target. The lock stays on that target while valid. With **Friendly Fire** enabled, teammates are eligible too. Animals are excluded from co-op auto-aim.

Tap **Q** for the previous target or **E** for the next. Release the key before switching again. On a controller, flick the right stick left or right and return it to center between switches. P1 uses the shoulder buttons to switch targets in Dynamic Camera on foot. As a passenger, use Q/E, the D-pad or a right-stick flick. For P2–P4, LB/L1 cycles weapons on foot and as a passenger.

P2–P4 can switch on foot or as passengers with either camera. During a close attack, breaking free takes priority over switching with E. Release Ctrl before using keyboard aim or target switching.

## Vehicles

- **Entering & NPC carjacking**:
  - **P1** follows the game's native driving prompts. Near an ally-driven car, press `F`, `Y` or `Triangle` to enter a free passenger seat without displacing your teammate.
  - **P2–P4** press `F`, `Y` or `Triangle` near a vehicle. If the car is empty or driven by an **NPC**, P2–P4 take the driver seat (pulling the NPC driver out just like P1). If **P1 or another teammate** is driving or boarding the driver seat, P2–P4 take a free passenger seat.
- **Seat hold & voluntary wheel shuffle**:
  - When the driver exits a vehicle, passengers stay seated in their own seat instead of automatically taking over the wheel.
  - From the **front passenger seat**, if the driver seat is empty, press your accelerate control (`W` on keyboard without `Ctrl`, or `RT` / `R2` on gamepad without aiming) to move across to the wheel.
- **Driver camera control**:
  - Whoever is driving the vehicle (P1, P2, P3 or P4) controls the vehicle camera (`Right Stick` / `R3` on controller, or `Mouse` / `C` on keyboard/mouse).
  - When a teammate is driving, P1 can aim and fire from a passenger seat using co-op auto-aim. Use Q/E, the D-pad or a right-stick flick to switch targets. The driver keeps the camera.
  - When P1 opens the phone in **2D Overlay**, the driver can orbit the shared-vehicle camera with the right stick. R3 looks behind.

| P2–P4 driver action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Steer | A / D | Left stick | Left stick |
| Accelerate | W | RT | R2 |
| Brake, then reverse at low speed | S | LT | L2 |
| Handbrake | Space | A or RB | Cross or R1 |
| Strong acceleration on a straight | W with Left Shift | Press RT fully | Press R2 fully |
| Move vehicle camera / look behind | Mouse / C | Right stick / R3 | Right stick / R3 |
| Aim while driving | Hold right mouse button | Hold LB | Hold L1 |
| Fire while driving | Left mouse button or G | LB + RB or B | L1 + R1 or Circle |
| Cycle weapons while driving | Tab | X | Square |

While the driver aims, use the right stick or D-pad to switch targets. A / Cross still applies the handbrake. P1 can use their own right stick or mouse while holding the weapon wheel open.

As a passenger, use your normal aim, fire, target switching and weapon cycling inputs.

## Testing

With the co-op host active, assign P1 a device and create at least one teammate. Open **Testing** and select **Control P2** (or another active player) or **Cycle next character**. Use the D-pad to navigate while the left stick moves the selected player. Select **Control P1** to return. This temporary handoff leaves saved assignments intact.

## Fallback shortcuts

**F8**, **F6**, and **Ctrl+6** are normal shortcuts. The following Ctrl combinations are enabled only when the menu system is unavailable. Simply closing the menu does not enable them.

| Shortcut | Action |
| --- | --- |
| Ctrl+0 | Cycle control when Testing is available |
| Ctrl+1 | Request creation in the first available slot |
| Ctrl+2 | Reunite the team |
| Ctrl+3 | Retry a failed removal, otherwise remove the highest-numbered active clone |
| Ctrl+7 / 8 / 9 | Cycle and save an available device for active P2 / P3 / P4 respectively, outside demo mode |
| Ctrl+Q / E / R | Request experimental NPC appearance borrowing (Beta) for P2 / P3 / P4 respectively, on foot |

## Known limitations

Clones implement a focused subset of native actions. Host remapping for P1 does not redefine the plugin's clone shortcuts. Device assignment, driver camera routing, pause isolation and live Testing depend on `vodka-coop.exe`. If **Dynamic camera unavailable** appears, P1 retains native controls. See [known issues](README.md#known-issues--limitations) for gameplay and compatibility limits.
