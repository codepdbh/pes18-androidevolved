# Controller integration: what was done and what was checked (v0.98.0, 2026-12-26)

The guide: NX-Controller-Integration-Guide, master, fetched 2026-12-26 (commit 30fdeeb10906). The plan and the user's five answers:
[controller-integration-plan.md](controller-integration-plan.md). Evidence: S source, A automated PC test, P the game run on the PC, E the
emulator, H the console (model, firmware and controllers named). H here: Switch OLED, firmware 23.0.0, docked, build 5dff2260, run ctlh1 (pictures out/hw/ctlh1; no log file was kept),
one VIRTUAL Pro Controller of sys-autopilot. No real controller has been used yet: what needs one is open.

## 1. What the port does now

| Guide | PES18-NX | Where |
|---|---|---|
| Menus by letter, play by place | the game reads its menus and its match from different logical buttons: only the match's four faces are turned | `pes18_players.cpp` (mapping text), `pes18_controls_table.h` |
| Nine sources, one player each | the handheld and No1-No8; in handheld mode the console is player 1 and No1-No7 are 2-8 | `switch_input_driver.cpp`, `input_switch_pairing_plan` |
| A lost controller: neutral, 1 s | neutral at once, its player kept | `input_switch_grace_neutral` |
| Pairing only from the game's state | Select Sides before a match, when the controllers changed; "Controllers" in the settings menu; after the pause when every controller is gone | `pes18_controllers.cpp` |
| No button combination | none opens the controller screen. The settings menu keeps + and - (or A+B+X+Y+L+R), not in open play (the user's answer 2) | `switch_input_driver.cpp` |
| Every prompt names the Switch button | the button font, Command Configuration's drawing, Select Sides' controllers and the title's START, changed as the game reads them; the disc's files stay as they are | `pes18_prompts.cpp`, `tools/pes18_prompt_art.py` |
| A match prompt inside a menu names the match's button | the game's own table from its commands to its pictures is turned with the match's faces | `PromptsMatchByPlace` |
| The style asked once | at the first start, kept in pes18.toml, "Button prompts" in the settings menu (from the next start) | `game_menu.cpp`, `pes18_prompt_style` |
| Eight players | as before; and the game pauses when a controller of players 5-8 goes, as it does for 1-4 (the user's answer 5) | `PauseForLostController` |

No generated function was added to the hooks: `tools/direct_calls.py --redo` was not needed, the generated code is the same as c4c40081's.

## 2. Presets (read from the game, 0x820598E0)

| | Low pass / pressure | Shoot / COM pressure | Lofted pass / tackle | Through ball / GK | Player change | Dash | Manual | Special |
|---|---|---|---|---|---|---|---|---|
| Type 1 | B | Y | A | X | L | R | ZL | ZR |
| Type 2 | B | A | Y | X | L | ZR | ZL | R |

The third type is the player's own. A layout made for the old buttons by letter is turned twice now: Type 1 has to be chosen once. The user's
own layout differs from Type 1 in one more thing: defending, B and Y are the other way round.

## 3. Checklist

Sections and wording follow the guide's validation-checklist.md. [x] passed, [ ] open.

**Build and automated**
- [x] A: the guide's host tests: 3286 passed, 0 failed; its tool tests: OK (5 skipped)
- [x] A: `tools/controls/check.py` (the guide's `check_controls.py` over `tools/controls/controls.json`, with the list printed from the C++ table):
  0 errors, 0 warnings; the mapping text and the picture table agree with the C++ table
- [x] A: every changed file compiles for the Switch
- [x] A: the corrected texts of all seven languages read one by one (rule run over the game's text files)

**Pairing**
- [x] P: asks once on entering Select Sides (ctl1, ctl2, p8), not at the Select Sides inside a pause
- [x] P: open play is told from the pause menu (ctl1: four pauses, each off and on again)
- [x] H: the applet at Select Sides, eight places; cancelled: stays on Select Sides, asked again at the next visit; confirmed: not asked again
- [x] H: from "Controllers" in the settings menu, and back into the menu
- [x] H: L+R+ZR, L+R+ZL, L+ZL+ZR, R+ZL+ZR and L+R+ZL+ZR held 2 s in the main menu, L+R+ZR and all four in open play: no applet
- [x] H: A+B+X+Y+L+R in open play: nothing; + pauses; + and - in the pause: the settings menu
- [ ] H: the same through a replay and a cut scene
- [ ] H: every controller switched off in a match: pause first, then the applet

**Input**
- [x] P: the match's faces turned for users 1-8, the menus' not (ctl2, p8)
- [ ] H: each action of Type 1 on its button, in attack and in defence
- [ ] H: a controller off for 0.5 s, 2 s and 30 s; docking and undocking in a match

**Eight players**
- [x] P: eight rows and colours, 4 against 4, the match's list has all eight with their sides (p8)
- [x] P: user 5's controller goes in a match: the match pauses, all eight keep their sides (p8)
- [ ] H: eight real controllers, each its own footballer; 5 to 8 taken away and put back; the frame rate

**Pictures and texts**
- [x] P: with the match by place, the goal kick card names A (lofted pass), its button by place (gk, 515 s)
- [x] P: title, menus, footers, Select Sides, team select, match menu, loading tip, set piece card, pause menu, Command Configuration (every line ends on
  its button), both styles
- [x] E, H: the question at the first start; answered with the buttons, written to pes18.toml, the game goes on
- [x] H: 1080p docked: title, main menu, Play Now, Select Sides, team select, match menu, pause menu
- [ ] H: the answer kept over a restart; 720p handheld

## 4. Eight-player validation

Kept as it was (docs/pes18-eight-players-feasibility.md); PC run p8 with this phase's build as above. With real controllers: open, never done.

## 5. The guide itself: what this port found

- The guide's two-table idea fits a game that reads its menus and its match apart without a `ContextMapper`: the change of context needs no
  neutral gate there, as no button changes its meaning.
- "Settings -> Button prompts applies without a restart" is not reached: the game keeps its font in the GPU's memory. Said in the row's help.
- A game may resolve a prompt by the player's saved layout (PES does, for its match commands): a paragraph on this in
  game-specific-integration.md would help the next port. Nothing in the guide was changed.

## 6. Speed against c4c40081

The release build is now e4a78a76 (mods folder, first-start settings); the numbers are 1ce231b2's.

c1 (v0.98.0, 1ce231b2) and v2 (c4c40081): the same scripted match, fixed 1080, stock clocks (CPU 1020 / GPU 768 / memory 1600), docked, 2026-12-26.
One match each. For c1 the script's match buttons went by letter as in v2 and the controller screen was off (a script cannot answer it).

| | fps in play | 1 % low | Lost refreshes/min | Windows with none | GPU ms | Input to display | CPU of 400 % |
|---|---|---|---|---|---|---|---|
| c1, v0.98.0 | 59.86 | 45.3 | 6.3 | 38/43 | 10.5 | 21.9 ms | 146 |
| v2, c4c40081 | 59.88 | 45.1 | 7.0 | 37/44 | 11.1 | 22.7 ms | 154 |

No loss of speed. 0 error lines in both. The single pauses of 210-300 ms (the display service's, smooth60 ledger 13p) are in both builds: in windows of
near-60 fps five in c1, five in v2, two in v1 (c4c40081 too). Not cured, and one match does not say whether their number changed.
`fixed_ctx_check.py`: 0 faults; `pgo_profile_check.py`: 0 functions changed since the profile.

## 7. For the maintainer to decide

- Publishing v0.98.0: nothing was pushed or uploaded.
- The game's own sentences about the online service ("You are not signed in to Xbox Live.") are left as they are: they name a service, no button.
- The Pro Controller picture was made with an image generator from public-domain photographs (the guide's own note): the guide allows it, CC0.
