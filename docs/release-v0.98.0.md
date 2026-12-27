# PES18-NX v0.98.0

Your own game disc is needed (PES 2018, Xbox 360, Europe). With the web installer: choose the disc's folder or ISO and it writes the SD card.
By hand: copy this folder's content to `sdmc:/switch/pes18-nx/` and the extracted disc to its `game_root`.
Not 1.0: short stutters at scene changes are still possible. No shader cache is included: keep yours when updating; on a new
install the first matches stutter while the game makes it.

**Controllers**
- The game now shows the Switch's buttons everywhere: menus, help lines, set piece cards, Command Configuration, Select Sides. The first
  start asks for the look (the Switch's, or the game's with the Switch's names); "Button prompts" in the settings menu changes it.
- In a match the buttons go by their place, as on the original controller: B low pass, Y shoot, A lofted pass, X through ball. Menus: A
  confirms, B goes back. **If you made your own Command Configuration before, choose Type 1 in it once.**
- The console's controller screen opens at Select Sides when the controllers changed, or from "Controllers" in the settings menu. No button
  combination opens it any more.
- A controller lost in a match pauses it, now for players 5-8 too, and the others keep their places.
- Up to eight local players (not yet tried with eight real controllers).

**Mods**
- Xbox 360 mods go in `mods`, a folder for each with its `.cpk` files. They are read in place of the game's own files, which stay as they
  are; delete the folder to remove a mod. The web installer puts them there for you.
- Language mods (text and commentary) work: choose the language in Extras, System Settings, Language Settings.
- A mod that changes the game's program (a changed `default.xex`, new leagues or modes) works only for its files.

**Speed (stock clocks)**
- Docked 1920x1080 and handheld 1280x720 in play; replays and cut scenes 1280x720 at 30.

The settings menu: + and - together, or A+B+X+Y+L+R, not in open play.
