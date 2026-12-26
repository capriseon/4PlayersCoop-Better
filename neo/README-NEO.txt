Split screen NEO 5.4, for VODKA 0.9.0
====================================

Setup
  1. Use a second copy of your VODKA 0.9.0 folder if you want to keep the ordinary one apart. It is not required:
     nothing in it is changed.
  2. Put Play-NEO.cmd and the "coop" folder next to vodka.exe.
  3. Close the launcher and start Play-NEO.cmd. Keep its window open while you play.

P1 plays on the controller, P2 on mouse and keyboard. F8 opens the menu, H shows P2's keys. All keys: coop\CONTROLS.md.
To take your choices from the old version along, copy its runtime\shvi\coop.ini to coop\runtime\shvi\coop.ini.

New version
  Unzip it into the same folder and let it replace the files. Your choices (coop.ini, NEO's settings, the safe house) stay.

Settings
  NEO keeps its own copy of VODKA's settings. Yours come back when the game closes. If that window or the PC went down
  first, start Play-NEO.cmd once more and close the game: that puts them back.
  These stay off, because the two of you take turns at being drawn: frame generation, Frame Warp, motion blur
  and first-person view. DLSS 5 (Neural Rendering) may be on. The upscaler has to be DLSS. Everything else is yours to change with F10.

New in NEO 5.4
  Sharper halves: the game took the new lens in 5.3, but the mod misread what VODKA told it, stretched some pictures for
  three seconds and then gave up. Both are fixed: every picture now goes by the lens it was really built with.
  Animations: the helper for people who stand still in their pose waited for the wrong frame and never helped. It now
  helps in the frames that show them.
  The detail check that made the street change once per session is only done once, ever.
  DLSS 5 costs a lot: in your last log 20 frames per second with it and 30 without. "Neural rendering passes" at 1x in F10
  costs less than 2x.

New in NEO 5.3
  People only one of you sees: the game gave them its worst animation in every other frame, because the other player's
  picture did not show them. Now they keep the best one as long as either of you sees them. It goes for the two of you too.
  The sharper picture also has to know how far somebody walked since your last picture. The mod now measures what the
  game's own number means when only one of you sees him, and puts it right. That takes about half a minute.
  Sharper halves: 5.2 was refused by the game. This version changes the lens where the game writes it down.
  Some of P1's own texts may look flat with it. If that bothers you: F8, Split screen, "Sharper halves" off.
  Detail goes out further, and no longer comes and goes while you play.
  DLSS 5 works in split screen again. 5.2 stood in its way, and VODKA switched it off as soon as the split began.
  "Bounced light for each" is gone: your log shows that the light flickered two to three times as much with it.

New in NEO 5.2
  Sharper halves: with one half above the other, the game used to draw a whole picture for each of you and half of it was
  cut away. Now the whole picture is used for the part you see. If the game does not take it, everything stays as it was.
  P1's map, crosshair and numbers are gone from P2's half.
  Things keep the detail that suits whoever of you is closer, instead of changing with every picture. The first seconds
  apart are only measured, so those still look the old way.
  The light no longer jumps when you walk apart or together, and it is not tried out in plain view any more. More of what
  the light remembers is kept for each of you.
  All of these are under F8, Split screen, and can be switched off one by one.

New in NEO 5.1
  The freeze with FSR 3x is found and fixed. If its pictures ever wait for each other again, it goes back to 2x by itself.
  P2 hits people right in front of him, and heads that look out over what they hide behind.
  P2 blocks with right mouse and Space, with empty hands. Space right before the hit is a parry. Right mouse alone only
  picks somebody out, and Space does not jump meanwhile.
  Cars and what moves no longer jump forwards and back when the two players' frames take unequally long.
  DLSS 5 remembers each player's picture by itself, so the light should hold still. It needs more video memory, and is tried
  out after a while. F8, Split screen, "DLSS 5 for each (test)".
  Officers whom the game keeps on P1 shoot at P2 as well, and nobody minds P1 while only P2 is wanted.
  You can get each other up from 3.6 m away instead of 2.2 m.

New in NEO 5.0
  The freeze after P2 died is gone at the root: the game's own way of bringing him back, which sometimes never returned, is
  no longer used.
  P2's car camera holds still. Posts and signs behind the car no longer push it, and it no longer swings with frames of
  unequal length.
  P2's camera moves with his steps, about as much as P1's does. That is measured from P1's own camera while you play.
  P2 and the people near him are moved in every frame, also when P1 looks away from them.
  Right mouse with empty hands: P2 picks somebody out. The camera comes round, he looks at him, and hits go there. A flick of
  the mouse takes the next one. V greets and B insults. Once somebody is angry, V calms him down and B provokes him.
  P1's crosshair and weapon wheel no longer show in P2's half.
  Far apart, each player keeps his own bounced light. The mod compares it with the old way and keeps what flickers less.
  Fast turns: nobody is in the picture twice any more, and the edges no longer smear into stripes (Smoother halves).
  FSR 3x: two more pictures between two of the game's. It compares with 2x for a while and keeps what is smoother. It needs
  "FSR frame generation" to be on in F8, Split screen.
  Looks for different cards, DLSS 5 included: coop\preset.txt. "auto" picks one by your card, once.
  Nobody dies at once while the other one is up. He goes down for half a minute; stand by him for a moment and he gets up.
  The police know what P2 did, as far as somebody saw it, and whether he is on foot or drives. They go for him even when he
  does not shoot, and leave P1 alone until he does something himself.
  People mind P2's gun in their back, too, and drivers flee or get out.
  P2 tackles: E or a click while sprinting, with a gun in his hand as well. Both go down, and he is up first.
  P2's gun comes up with the game's own movement and points where he shoots. He turns like a person, and his head follows
  the mouse.
  Sound for both: the game listens from P1 instead of jumping between you, and shots around P2 are heard however far he is.
  To find out how, it measures how loud the PC is for a minute or two the first time you are apart. Only the loudness, and
  nothing is recorded.

New in NEO 4.10
  People mind what P2 does. Whoever sees him threaten, shoot, kill or steal a car runs, and one of them calls the police:
  nine seconds, with a red "Calling the police" over his head. Stop him and nobody comes. The stars are P1's.
  P2's gun also counts when he points it out of a car, and people far from P1 are no longer left out.
  A car that does not go when P2 steps on it gets its engine turned on, is woken up, and in the end pushed.
  What keeps P2 and his car awake far from P1 now starts at 30 m, not at 90, and in a car at 15 m.
  Beyond 120 m the game keeps the ground between the two of you, not only around P1. F8, Split screen, turns it off.
  People near P2 are asked to keep their detail, too.
  Something new holds up other new things for eight seconds only until it has worked once on your PC, not in every session.

New in NEO 4.9
  Play-NEO.cmd stops and says so when it is in a folder with an older VODKA.
  P2's car turned only a third to a half as far as his wheels should make it. While he holds A or D, the mod now asks for
  what is missing, as long as the car does not slide.
  The log compares P1's and P2's driving, and finds more about what refreshes the bounced light in one go. For that it
  reads the game's memory for a while during the first minutes, once.

New in NEO 4.8
  The crash while P2 aims (4.7, after about a minute) is caught and the game goes on.
  Far apart, the game is told where the right player is before it picks how much detail people, cars and things get.
  F8, Split screen, "Detail far apart (test)" has three ways and off. If hair floats, that way goes too far.
  P2's car camera takes over gently, holds on firmer the faster he drives, and looks into corners.
  While somebody drives fast, "More detail" pauses, so there is less to load. It comes back once you are slower.
  The log now looks for what refreshes the bounced light for only one of you. That fix comes after this version.

New in NEO 4.7
  FSR 3 frame generation for each half. Every player gets his own, so nothing of the other one gets into it. It starts by
  itself after a while, and right away from the second time on. You both see everything one frame later.
  F8, Split screen, "FSR frame generation" turns it off. Then Smoother halves takes over, without the extra frame.
  It uses the files in VODKA's "fsr" folder. VODKA's own frame generation still has to stay off.
  It needs 200 to 280 MB of video memory at 1920x1080. DLSS on Quality takes less than Native.

New in NEO 4.6
  The freeze with both players far apart: P2's camera asked the game something it could not answer, and the way out of that
  left the game waiting for ever. It now gets out of it one step at a time.
  P2 asks the game to draw his gun instead of having it put into his hand. If the game does not, it goes the old way.
  P2's bullets stay on whoever is under his crosshair, and ahead of somebody who runs. Less kick, less sway.
  The kick and the sound come with the shot, not with the click.
  No more black and white dots at the edges with Smoother halves. No piece of street in the map's place in the cinematic view.
  After a freeze the next start puts the logs of the last session together.

New in NEO 4.5
  P2's aim, the kick of his gun, and how fast he starts and stops now follow what was measured on P1.
  Pistols fire as fast as P2 clicks. His shots got the low end and the tail that the game leaves out.
  One click is one punch. P2 no longer fights on by himself, and right mouse really is a guard.
  Cover: P2 walks along the wall, leans out to shoot, and one wall that fails no longer spoils all the others.
  A new crosshair for P2, like P1's.
  In deep water the crouch key dives and Space goes up. He no longer walks on the sea floor.
  A dropped frame no longer makes the bounced light start over, and it takes about half the video memory.
  F8, Teamwork: "P2's gun has punch" and "P2 starts and stops like P1" turn those off. How loud: p2_gun_punch = soft, medium or strong in coop.ini.
  Once per version the game slows down for two seconds, to measure something for the log.

New in NEO 4.4
  Bounced light and shadows in corners build up again for each player, so they should no longer flicker.
  F8, Split screen, "Steady light" turns that off.
  The log compares P1 and P2: starting, stopping, aiming, shooting, reloading and what the camera does.

New in NEO 4.3
  Split screen comes back after the map, a menu, alt-tab or the cinematic camera. It could stay on one still picture.
  When P1's camera goes cinematic, P2 keeps his half.

New in NEO 4.2
  P1's half no longer jumps and tears while P2 moves.
  The halves no longer trade places during the first minute.
  A crash that came back now and then since the first split screen is caught, and the game goes on.
  P2's reload starts from an empty gun, so that the game plays it.
  Whatever is known to work on your PC starts within seconds instead of over a minute and a half.

New in NEO 4.1
  The crash shortly after coming near guards or a gang is gone.
  P2 finds guns, money and bags at his feet in busy places too.
  A new feature is no longer switched off at the next start when nothing went wrong.

New in NEO 4
  Smoother halves no longer tears the picture in the dark or pulls people apart. F8, Split screen turns it on or off.
  The two halves no longer trade places when a frame is dropped.
  Where P2 hits somebody counts: legs, arms, head. F8, Teamwork turns it off.
  coop\logs also gets a small list of how busy your NVIDIA card was, every five seconds.

If something goes wrong
  Each time the game closes, everything about it goes into one file: coop\logs\NEO-logs-....zip. Send that one.
  To play without the mod, start VODKA the way you always do. To remove it, delete Play-NEO.cmd and "coop".

Not in this first version: more than one controller, and the mouse for P1 when you take turns (F11).
The source is at https://github.com/capriseon/4PlayersCoop-Better, branch "neo". GPL-3.0-or-later.
