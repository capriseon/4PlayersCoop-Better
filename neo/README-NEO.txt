Split screen NEO 4.4, for VODKA 0.9.0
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
  These stay off, because the two of you take turns at being drawn: frame generation, Frame Warp, motion blur, Neural
  Rendering (DLSS 5) and first-person view. The upscaler has to be DLSS. Everything else is yours to change with F10.

New in NEO 4.4
  Bounced light and shadows in corners build up again for each player, so they should no longer flicker.
  F8, Split screen, "Steady light" turns that off.
  The log compares P1 and P2: starting, stopping, aiming, shooting, reloading and what the camera does.

New in NEO 4.3
  Split screen comes back after the map, a menu, alt-tab or the cinematic camera. It could stay on one still picture.
  When P1's camera goes cinematic, P2 keeps his half.
  P1's camera no longer goes cinematic by itself while he waits in split screen.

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
