PES18-NX: PES 2018 (Xbox 360, Europe, title 4A3007D3) on the Nintendo Switch
==========================================================================

A ReXGlue static recompilation on the renut_nx_ultimate base: its SDK fork, its post-codegen CPU passes and Renut's
Direct3D-level renderer on plume's deko3d back end. Your own game files are needed; nothing of the game is in this
package except the recompiled code.

Credits: Renut's renderer by masterspike52 (its author permits its reuse in these ports), the renut_nx_ultimate base
and the ports it gathers, pes2018-recomp by sharifhidayatulloh (the resolve write-back idea behind the kit fix,
GPL-3.0). GPL-3.0 where the sources are.

SD card layout
--------------
sdmc:/switch/pes18-nx/pes18.nro               the program
sdmc:/switch/pes18-nx/deko3d_shaders.bin      the shader cache and its .idx: the program makes and fills them itself. Updating?
                                              Keep yours. Without one the first matches stutter while it fills
sdmc:/switch/pes18-nx/game_root/              your extracted disc: default.xex and the rest (extract the ISO; the ISO
                                              itself is not read)
sdmc:/switch/pes18-nx/mods/NAME/              optional: Xbox 360 mods, a folder for each with its .cpk files (dt10_x36.cpk, ...). They
                                              are read in place of the game's; delete the folder to remove the mod. If two mods
                                              have the same file, the last folder by name counts. A mod that also changes the game's
                                              program (a changed default.xex, new leagues or modes) works only for its files.
                                              Language mods work: choose the language in Extras,
                                              System Settings, Language Settings
sdmc:/switch/pes18-nx/pes18.toml              optional: settings over the built-in ones (the only toml the NRO reads)

Picture and speed
-----------------
Docked: 1920x1080 in play, 1280x720 in replays and cut scenes. Handheld: 1280x720. Made for 60 fps in play at the console's
own clocks; short stutters at scene changes are still possible, so this is not called 1.0.

Logs
----
With log_file_writer = true in pes18.toml, sdmc:/switch/pes18-nx/logs/ holds the run's log. Please keep the whole pes18-nx folder's logs (and any *.log the
run leaves in sdmc:/switch/) with a description of what was on screen.

Controllers (v0.98.0)
---------------------
The first start asks which button pictures to show: the Switch's own look, or the game's look with the Switch's names. It can be
changed later under "Button prompts" in the settings menu (from the next start).

Menus: A confirms, B goes back. In a match the buttons go by their place, as on the original controller. With the game's Type 1:
B low pass, Y shoot, A lofted pass, X through ball, L change player, R dash, ZL manual controls, ZR special controls, + pause.
Did you already make a Command Configuration of your own that put these on their places? Choose Type 1 in it once (or set it again),
or its buttons are turned twice. input_play_by_position = false in pes18.toml gives the match the buttons by their letters, as before.

Up to eight players: any mix of Pro Controllers, Joy-Con pairs and single Joy-Cons. The console's controller screen opens at
Select Sides when the controllers changed, and from "Controllers" in the settings menu; no button combination opens it.
In handheld mode the console is player 1 and the controllers are players 2-8.
When a player's controller goes in a match, the game pauses; the others keep their places.

Single Joy-Cons are held sideways: SL = L (change player), SR = R (dash), the Joy-Con's own L or R = ZL, its ZL or ZR = ZR, + or -
= pause. In the menus right confirms and bottom goes back; in a match bottom passes, left shoots, top is the through ball and right
the lofted pass, whatever Command Configuration the player has saved in the game. Its two end buttons can be switched off:
"Joy-Con end buttons" in the settings menu, or input_joycon_sideways_end_buttons = false in pes18.toml.

The settings menu opens with + and - together, or A + B + X + Y + L + R, everywhere but in open play (pause first).
pes18_boot_splash = false in pes18.toml leaves out the start-up screen and its sound.
Button pictures: Kenney (www.kenney.nl, CC0). Controller picture: CC0, from the NX Controller Integration Guide (its code: BSD-3-Clause).

This is an independent, unofficial project. It is not affiliated with, sponsored by or endorsed by Nintendo, Konami or Microsoft.
Nintendo, Nintendo Switch, the Nintendo Switch logo and Pro Controller are trademarks of Nintendo. Controller pictures identify the
genuine product's buttons for instructional purposes only.
