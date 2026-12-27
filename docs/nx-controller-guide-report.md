# Report for the NX Controller Integration Guide: PES18-NX v0.98.0

2026-12-26. For the guide's maintainer. Based on the guide's `master` at `30fdeeb1` (0.2.1-draft). Nothing in the guide was changed.

Evidence letters are the guide's: **S** source, **A** automated PC test, **P** the game run on the PC, **E** emulator, **H** hardware.
H here is one Switch OLED, firmware 23.0.0, docked, with one **virtual** Pro Controller (sys-autopilot). No real controller has been used
with this version, so this port **does not** make nxci hardware-validated for real controllers.

## 1. In short

- PES 2018 (Xbox 360, static recompilation) follows the guide in full: pairing, eight players, two mappings, prompts, first-start question, settings.
- It runs **nxci code in a real game**: `pairing.h` (`PairingTrigger`) decides when the applet opens, and `input_map.h` holds the action table the
  checks use. All seven headers are in the source, unchanged from `30fdeeb1` (compared file by file), but `player_slots.h`,
  `joycon.h`, `stick.h` and `settings_store.h` are not compiled in. `ControllerManager` was not used either: the port already had a nine-source driver, so there only the rules were followed.
- Seven things in the guide would have saved time or need a warning (section 4). Three of them are new techniques.

## 2. What was built

| Guide topic | What PES18-NX does | Evidence |
|---|---|---|
| Pairing trigger | `PairingTrigger` at Select Sides, once a visit, only when the controllers changed | P, H |
| Pairing from a menu | "Controllers" row in the port's settings menu | H |
| Cancel | stays on Select Sides, asked again at the next visit | H |
| No button combinations | the old L+R+ZR shortcut is gone; five shoulder combinations held 2 s in the main menu, two in open play: no applet | H |
| Every controller lost | the game pauses first, the applet is offered from the pause | built, not tested on hardware |
| Lost controller | neutral at once, seat kept, 1000 ms grace | S; open on hardware |
| Eight players | nine sources (handheld and No1-No8); handheld: console is P1, No k is P k+1 | P: 4 against 4 with eight simulated pads |
| Lost controller of P5-P8 | the original pauses for P1-P4 only; extended to all eight | P: P5 dropped, match paused, all sides kept |
| Two mappings | menus by letter, match by place | P; each action with a real controller is open |
| Prompts | the game's button font, Command Configuration's drawing, Select Sides' controllers, the title's START | P, E, H |
| First-start question | asked once, saved | E, H |
| Changing the style later | "Button prompts" row, from the **next start** | S |
| Manifest check | the guide's `check_controls.py`: 0 errors, 0 warnings | A |
| Guide's own tests | host 3286 passed, 0 failed; tools OK, 5 skipped | A |

Speed, one docked match each at stock clocks: 59.86 fps in play after the work, 59.88 before. No loss.

## 3. Mapping used

Type 1, the game's default:

| Action | Xbox 360 | Switch in a match |
|---|---|---|
| Low pass / pressure | A | **B** |
| Shoot / teammates' pressure | X | **Y** |
| Lofted pass / sliding tackle | B | **A** |
| Through ball / keeper out | Y | **X** |
| Change player / dash | LB / RB | L / R |
| Manual / special controls | LT / RT | ZL / ZR |

Menus: A confirms, B goes back.

## 4. Suggested changes to the guide

**4.1 `docs/input-mapping.md`, "Switching safely between contexts": the best case is no switch.**
PES reads different *logical* buttons in menus and in a match. Turning only the match's four faces gives both mappings at once, with no
`ContextMapper`, no neutral gate at pause, and nothing to go wrong at kick-off. Suggested rule: before looking for the menu state, check
whether the game has separate logical buttons for menus and play.

**4.2 `docs/input-mapping.md`, new paragraph: a player's saved custom layout.**
A player of an older by-letter version may have made a custom layout that already puts the actions in their places. Going to by-place turns it
twice. Do not edit the save. Tell the player to choose the default preset once, and say so in the release notes and first README screen.

**4.3 `docs/button-prompts.md` section 6, inline glyphs: the game's own picture font.**
The section assumes the port controls the font renderer. In PES the prompts are characters in the private-use range of a small picture font, in one
file. Redrawing those pictures in memory when the file is read changed the text prompts in all seven languages at once.
- The original file is unpacked in memory, our pictures go over the old ones, and the read returns the result. The disc's files do not change
  and no game art is shipped.
- Check size and CRC first; leave an unknown file alone.
- Repacked data can be larger than the original. PES18-NX moved it over data the console version never reads (other platforms' controller pictures).

**4.4 `docs/button-prompts.md` and `docs/controller-settings.md`: "applies without a restart" is not always possible.**
PES keeps its font in GPU memory after loading. The style then changes at the next start, and the settings row has to say so. Suggest wording it
as "without a restart where the game reloads its glyphs, otherwise from the next start, and say which".

**4.5 `docs/game-specific-integration.md`: prompts that the game resolves itself.**
PES's match cards ask "which button is this command on?" and look it up in the player's layout. If the match is turned by place and that table
is not, the cards name the wrong button. The goal-kick card did, until the game's command-to-picture table was turned too. Suggested check: open
one in-match card for each face button and press what it says.

**4.6 `docs/controller-pairing.md` section 3: the same screen inside the pause menu.**
PES reuses Select Sides for "Side Settings" in the pause menu. A trigger tied to the screen alone would open the applet mid-match. Here the
constructor gets a different argument from each caller, which tells them apart. Suggested warning: list every caller of the setup screen.

**4.7 `docs/multiplayer.md` section 6: the game's own limits for extra players.**
Going from four to eight, the match itself worked, but side features still counted to four. In PES: the reconnect pause (fixed here), role control
(three a side, left as it is) and player profiles (four, left as they are). Suggested: a checklist of features that count players separately.

**Smaller points**
- *Texts:* a rule that replaces controller words in the game's text files removed the word "Switch" from a few sentences. Read every changed line
  in every language.
- *Outline quads:* the companion-quad rule held here too: Select Sides has a controller, a shade and an outline, all redrawn together.
- *Scripted tests:* the applet waits for a person. An automated run needs a setting that turns automatic pairing off (here
  `pes18_pairing_at_sides`).
- *Without the console:* a PC build can stand in for the applet by confirming at once, so the trigger rules show in the log.

## 5. Text ready to add as `references/PES18-NX.md`

> **PES18-NX** (v0.98.0, GPL-3.0; static recompilation of PES 2018 for the Xbox 360). Uses nxci's `pairing.h` and `input_map.h` with its
> own nine-source driver, without `ControllerManager`. Automatic pairing at Select Sides through `PairingTrigger`; none in the pause menu's copy of that screen. Eight local
> players, and the reconnect pause extended from four to eight. Menus and play read different logical buttons, so no `ContextMapper` is needed.
> Prompts are redrawn in the game's picture font as the file is read; the style changes at the next start. Tested on a Switch OLED (23.0.0,
> docked) with one virtual Pro Controller; real controllers, handheld and docking in a match are open.

## 6. Hardware items still open

- Each action on its button with a real controller, in attack and defence.
- Eight real controllers with this version, players 5-8 taken away and put back, and the frame rate. An earlier version (v0.91.0) was reported by
  the maintainer to work with seven single Joy-Cons and one full controller; no log was kept.
- Every controller lost in a match: pause first, then the applet.
- Dropouts of 0.5 s, 2 s and 30 s; docking and undocking in a match.
- Handheld at 720p with this version; the saved style after a restart.
- No applet during a replay or a cut scene.

## 7. Where to look in the source

| Topic | File |
|---|---|
| Pairing rules | `app/src/pes18_controllers.cpp` |
| Action table, presets | `app/src/pes18_controls_table.h` |
| Match faces turned, players 5-8 | `app/src/pes18_players.cpp` |
| Prompts in the game's files | `app/src/pes18_prompts.cpp`, `tools/pes18_prompt_art.py` |
| Controllers, modes, grace | `sdk/src/input/switch/switch_input_driver.cpp` |
| Manifest check | `tools/controls/` |
| Full checklist | `docs/controller-integration-report.md` |
