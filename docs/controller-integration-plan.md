# Controller integration: the plan (deliverable 1)

2026-12-26. For review; no game or port code was changed. Brief: `docs/next-phase-controller-integration.md`. Guide: NXCI
0.2.1-draft, `master` at `30fdeeb1`, fresh copy in `out/nxci-guide` (git-ignored).

Everything here is **S** (source or data inspection) unless marked otherwise. `RAW/n` = `out/pred/RAW/renut_recomp.n.cpp`
(the recompiled game code); addresses `0x82...` are in the game's image (`out/renut_image.bin`).

## 1. Hook points

"Hooked" = the port already hooks it. "New" = needs a new hook (decision D4).

| What | Where | State |
|---|---|---|
| Input read | `sdk/src/input/switch/switch_input_driver.cpp:1213` `Poll`; 9 sources already (`:1051` Setup) | ours |
| Buttons to the game's 52 logical buttons | `sub_825BBE58`, `app/src/pes18_players.cpp:741`; map text 0x82016070; changed live by `SetPadMap`, same file | hooked |
| Select Sides opens | constructor `sub_82BBD0D0`, `app/src/pes18_select_sides.inc:732` | hooked |
| Select Sides, each frame | `sub_82D9DDA0`, `.inc:797` | hooked |
| Select Sides closes | `sub_82BBEB68`, `.inc:804`; confirm to match `sub_82BBE068`, `.inc:859` | hooked |
| Match starts | `sub_83951020`, `.inc:1002` | hooked |
| Match is live | `sub_82A8EC70`, `.inc:1022`: once a controller a frame | hooked |
| Cinematics, replays | `sub_8292DC08`, `sub_83A17958`, `app/src/pes18_game_state.cpp:57`, `:65` | hooked |
| Pause menu opens | `sub_82ABBDC8` ('Match/MatchPause', table 0x8206A9E8), `RAW/227:9913` | new |
| Half time / match result | `sub_82BF4CE8` `RAW/224:12000`; `sub_82BF34C0` `RAW/229:11752` | new |
| Side setting from the pause menu | `sub_82BBD830` ('Match/MatchSideSetting', 0x8206ABB4), `RAW/332:11845` | new |
| Other Select Sides uses | `sub_82BBD7A8`, `RAW/343:11917`: exhibition, co-op, online | new |
| Command Configuration | `sub_82B934E8` `RAW/143:11308`; in a match `sub_82B93570` | new |

The pause menu's side setting uses the same screen as Select Sides, so pairing must be refused there. The match hooks can
tell the two apart without a new hook: a match that has started and not ended. **Not found yet:** the exact function that
closes the pause menu, and the one that ends a match (the result screen above is the candidate).

## 2. Where button pictures come from

1. **Text prompts: one font file.** `common/menu/font/ext_fnt.bin` (`dt11_x36.cpk`; names at 0x82136C98 and 0x82143CA8):
   102 small colour pictures at private-use characters. The buttons:

   | Characters | Picture |
   |---|---|
   | U+E000 to U+E003 | B, A, Y, X |
   | U+E004 to U+E007, again U+E0D8 to U+E0DB | RB, RT, LB, LT |
   | U+E008, U+E009 | Start, Back |
   | U+E00A, U+E00B, U+E00E, U+E00F | RS, LS, and both pressed |
   | U+E085 to U+E088, U+E092 | D-pad |

   They are 24x24 or 32x24 pixels in a 256-colour palette. Drawing our own pictures into these places when the file loads
   changes every text prompt at once, with no game art shipped. **Not found yet:** the function that loads this file.
2. **Command Configuration's controller picture:** `common/menu/mode/keyConfig.bin` (0x820A8918, table 0x83D318A8).
3. **Select Sides' controllers:** `common/menu/general/sideSelectX36.bin`, textures `sideSelectPad-0` to `-2`. The coloured
   outline belongs to the old pad's shape, so it is redrawn too.
4. **Set-piece help cards:** `game2dPlayGuide_*`, nine textures. Their contents are not looked at yet.

The renderer's texture replacer (`app/src/renut_engine/texture_tools.cpp:61`) says in its own comment that the base does not
build it. Whether this port can use it for 2 to 4 is checked first.

## 3. Players

- **The original has four:** descriptor 0x83D754E0 (`app/src/pes18_players.cpp:491`). The match engine itself already has 24
  human slots and reads controllers 0 to 7.
- **The port has eight:** `kMaxGuestUsers = 8` (`sdk/include/rex/input/device.h:18`), checked at compile time in the driver
  (`switch_input_driver.cpp:276`). It is kept as it is; NXCI is fitted to it.
- **H, reported by the user:** eight real controllers worked on v0.91.0 (seven single Joy-Cons and a full controller). No log
  was kept, so the eight-player report still needs one.
- **Limits:** the game's own "reconnect controller" pause follows users 1 to 4 only; Role Control keeps three a side;
  profiles exist for four.

## 4. Presets

Fixed table 0x820598E0, read by `sub_82AADE28` (`RAW/194:9390`). Original Xbox buttons, attacking:

| | X | A | B | Y |
|---|---|---|---|---|
| Type 1 | Shoot | Low pass | Lofted pass | Through ball |
| Type 2 | Lofted pass | Low pass | Shoot | Through ball |

The third type is the player's own. All three stay as they are.

## 5. What differs from the guide today

| Guide | Port now |
|---|---|
| Menus by letter, play by position | by letter everywhere (`input_xbox_layout = false`), except single sideways Joy-Cons |
| A lost controller gives neutral input for 1 s | repeats its last buttons for 1 s (`switch_input_driver.cpp:1213`, the grace branch) |
| Pairing opens by itself at Select Sides | never opens by itself |
| A "Controllers" menu item | none; L+R+ZR was the only way and is now off |
| Prompts name Switch buttons | Xbox pictures |
| Style question on first launch | none |
| All controllers lost: pause, then pairing | the game's own pause, users 1 to 4 only |

PES makes the two-table rule easy: menus and the match read **different** logical buttons, so turning only the match's four
(as `pes18_players.cpp` does for sideways Joy-Cons) needs no switching at pause or kick-off.

## 6. Order of work

One build per batch, each part behind its own switch, on a new local branch from `smooth-60`.

1. **Input:** neutral grace, positional play for every controller, player lock in a match, connect and disconnect events.
2. **Pairing:** automatic at Select Sides only, the "Controllers" item, pause first when every controller is lost.
3. **Prompts:** both picture styles in the font, the first-launch question, the setting. Screens that *describe* play
   (Command Configuration, the command list, help cards) use the play table; their footers use the menu table.
4. **Pictures:** Command Configuration, Select Sides, help cards. Only the guide's redistributable art.
5. **Checks:** the manifest with 0 errors, the guide's PC tests, short PC and emulator runs, then one batch on the Switch.
   One docked match against c4c40081 for speed.

**Languages:** this copy of the game has English, French, German, Italian, Dutch, Russian and Turkish. It has no Arabic, so
Arabic prompts can only be tested with separate localization work.

## 7. Decisions needed

**Answered 2026-12-26: "Approve all five"** (D1 by position, Type 1 chosen once by the player; D2 the menu keeps its combination, not in live
play; D3 cancel stays on Select Sides; D4 generated code on the branch, only for the functions named here; D5 yes). The version is v0.98.0.

- **D1. Play by position?** Recommended: yes, as the brief says. Type 1 then has low pass on B, shoot on Y, lofted pass on A
  and through ball on X. **Player 1's saved custom configuration already does this for attacking buttons, so it would be
  turned twice.** Proposed: the player selects Type 1 once in the game's own screen; no save is edited by the port. In
  defence the saved bytes look different from Type 1 (bottom and left swapped); to be compared on screen first.
- **D2. The port's settings menu** opens with A+B+X+Y+L+R. Recommended: keep it, but not during live play, and put
  "Controllers" and "Button prompts" in it. A row in PES's own menus would mean editing its Flash screens.
- **D3. Cancelling the pairing screen:** recommended: stay on Select Sides.
- **D4. New hooks** need `tools/direct_calls.py --redo`, which rewrites generated game code (so far allowed only on
  `codegen-cpu`). Recommended: allow it on the new branch, for the listed functions only. It may cost speed until the
  profile is retrained; the match in step 5 shows it.
- **D5. Reconnect pause for users 5 to 8** changes game logic outside input, prompts and pairing. Recommended: yes, because
  eight players are mandatory.

## 8. Notes for the guide so far

- Its recompilation advice relies on switching tables with the match state. A game with separate logical buttons for menus
  and play needs no switch: worth adding as the best case.
- Its inline-glyph section assumes the port controls the font renderer. PES's prompts are pictures in the game's own font
  file, which a port can redraw at load: missing from the guide.
- It has no advice for a player's saved custom layout that already makes up for by-letter mapping.
- The pairing trigger needs a warning for games that reuse the side-selection screen inside the pause menu.
