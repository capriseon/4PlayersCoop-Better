Split screen NEO 3, for VODKA 0.9.0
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

New in NEO 3
  Smoother halves: the frame each of you misses while the other one is drawn is now filled in. The first time ever it
  switches itself on after about a minute and a half of split screen, after that right away. F8, Split screen turns it on
  or off at once. Quicker camera, right below it, is off at first.
  coop\logs also gets a small list of how busy your NVIDIA card was, every five seconds.

If something goes wrong
  Each time the game closes, everything about it goes into one file: coop\logs\NEO-logs-....zip. Send that one.
  To play without the mod, start VODKA the way you always do. To remove it, delete Play-NEO.cmd and "coop".

Not in this first version: more than one controller, and the mouse for P1 when you take turns (F11).
The source is at https://github.com/capriseon/4PlayersCoop-Better, branch "neo". GPL-3.0-or-later.
