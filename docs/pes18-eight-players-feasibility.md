# PES18-NX: eight local players, early feasibility (Phase 6), 2026-12-18

Scope: whether PES 2018 (Xbox 360 code, recompiled) can take eight simultaneous local human players on the Switch,
what stands in the way, and what the work would be. No implementation beyond the input layer was started; the full
work is Phase 14 and needs the user's go-ahead. Evidence is from PC traces and static reading of the recompiled code
(out/pred/RAW, 4077e006); details in docs/pes18-progress.md (2026-12-13 entries).

## Verdict

**Feasible in principle, not yet proven.** Everything traced so far is a fixed count of four with a known place:
the platform layer, the game's input middleware, its side-select screen and its per-user loops. All of these can be
widened by hooks without touching game data files. The one structure not yet found is the **match engine's
human-to-player assignment** (how many human cursors a match keeps per side). If that is a fixed four-slot array
inside the match state, eight players means relocating it, which is the largest and riskiest part. Until that is
traced, the honest estimate is "feasible with one open risk", not "feasible".

## The fours, layer by layer

| Layer | Where | Today | Status on `eight-players` |
|---|---|---|---|
| Platform (XInput users) | sdk/include/rex/input/device.h kMaxGuestUsers, input_system.cpp kPlacedPlayers | 4 on the Xbox 360 | **8 done** (SDK; input_test_connected_users to simulate pads) |
| Input middleware user count | descriptor 0x83D754E0 (+2 halfword = 4), read by sub_83618D60; enumeration sub_83618A20 / sub_836189B0 | 4 | count set by app/src/pes18_players.cpp (pes18_local_players); the game still asked users 0-3 because of the next row |
| Middleware pad table | static table 0x83E85340 (pointer 0x83E85358): users 0-3 at +0..+15, keyboard at +16; init sub_83618CD0, teardown sub_83618D78, update sub_836190A0, lookup sub_83618E40 (`cmplwi r5,4`) | 4 | **second 20-byte table for users 4-7** (pes18_players.cpp), hooks on the four functions, hook_bypass_check 0 bypassed |
| "Device of user N" callers | sub_8360EF18, 93 call sites in 85 functions | | 23 of them loop over users with a bound of 4 next to the call (825BADB0 82AB7740 82AB8EC0 82AB9040 82AB9720 82ABA1F8 82ABF648 82AC7B88 82BB3148 82BBD0D0 82C1AFD0 82C46E48 82C86F70 82CA7320 82CA88C0 82CC2E38 82D9A600 82DD14D8 831B7810 8327FE60 83951020 839595B0 83AF2E00); code after some of them indexes per-user arrays (82AB7740: `addi r11,r30,-4`): **mapped, not widened** |
| Side-select screen (controller -> side) | rows built by sub_82BBD0D0 `for (row = 0; row < 4; ++row)` (row object sub_82CA7DB0 / sub_82CA7230, attached by sub_82DA3CC8 to layout slot `row`) | 4 rows | rows 5-8 need four more layout slots (the screen's layout data) or a paged list: **not started** |
| Slot -> controller table | [0x83DE4D00]: a pointer to 4 u32 device ids (16 bytes from sub_825B49C8, refcount at 0x83DE4D04); made by sub_82BBC5C8, written by sub_82BBCC98 / sub_82BBD0D0; read by sub_82CA6900, 82CA69F8, 82CA7320, 82CA88C0 | 4 entries | 2026-12-18: sub_82CA6900 cycles a row's controller id through 0..31, skipping ids the four entries hold, and stores it at table[row] when the row index (sub_82D99C18: [this+88]+220) is below 4. A table of 8 needs the allocation (16 -> 32 bytes) and the `cmplwi 4` bounds in these four readers |
| Match engine human assignment | **not located** | ? | next experiment: pause > Select Sides after kick-off with two guest-memory dumps (pes18_diag_mem_dump), diff for the side/cursor records |

## What eight players would take (estimate, Phase 14)

1. Locate the match-side records (the open item above). One to two PC sessions.
2. Widen the 23 four-user loops and their per-user arrays: hooks that run each loop's body for users 4-7 against
   arrays of our own, the same pattern as the pad table. About 23 hooks, each verified by run_pc_verify.
3. The slot -> controller table: allocate 32 bytes, patch the four readers' bounds.
4. Side select: four more rows (layout data or a second page). This is UI data work and the most visible part.
5. Match engine: if the human cursor records are four per match, relocate them (the risk). If they are per player
   (22 records), widening only the controller lookup may be enough.
6. Testing: simulated pads on PC (input_test_connected_users = 8 plus input_script_p2-p4, extended to p5-p8), then
   eight physical controllers on the console (Switch HID takes eight).

Performance cost of eight humans: small (input reads and HUD cursors), within measurement noise **E**.

## Risks

- Per-user arrays in game state that are not next to a loop (fixed offsets +0..+12) would be missed by the loop
  census: each widened structure needs a write watch on PC to prove nothing indexes past it.
- Save data and personal data (button configs) are per user: users 5-8 need defaults that never touch the save.
- The console save currently does not take A at the kick-off (2026-12-18 runs): the controller settings per user
  matter for testing and must be read, not assumed.

## Next step (when authorised)

The pause > Select Sides dump experiment on PC, to answer the one open question before any Phase 14 work.

## 2026-12-22: Select Sides, why rows 5-8 are not a bound patch (static read of sub_82BBD0D0, out/pred/RAW)

The rows builder keeps the four rows inside the screen object itself (r28), packed between other fields:

| screen object field | what | per row |
|---|---|---|
| +96, +100, +104, +108 | row widgets (sub_82CA7DB0's result, `stwu r3,4(r30)` from +92) | 4 words |
| +118..+121 | the row's side, copied from the match side table (+0x36545 + row) | 4 bytes |
| +122, +123 | a per-user byte (+0x3655D + row) of a HOME / an AWAY user, then +128, +132 (the slot -> controller table), +136 | other fields |

Each widget is attached to layout slot `row` of one layout element (sub_82DA3CC8(screen, [0x83D32274+4], row, widget)):
the screen's layout data has four slots. The second loop (82BBD494) fills a 4-entry stack array of device ids from
sub_82F9C718 (`cmplwi r31,4`) and marks used ids in a 32-byte map. So eight rows need, together:
1. a larger screen object (the constructor's size) or the per-row arrays moved out of it, with every method that reads
   +96..+108 / +118..+121 patched (the census of those readers is the first job);
2. four more layout slots (the layout file's nodes, or a second page of four rows reusing slots 0-3);
3. the slot -> controller table (+132 / [0x83DE4D00], 16 bytes) grown to 32 and its four readers' bounds;
4. colours 5-8: the row palette is chosen by the widget (by row index, not traced).

A second page of four rows (users 5-8 shown in the same four slots, LB/RB to switch) avoids the layout data and keeps
the object size; it is the recommended first implementation. Not started in code.

What is already in place for users 5-8: the platform and middleware take eight pads; the match side table holds 24
users and users 5-8 get sides by pes18_extra_players_sides ("1,2,1,2", verified in the PC log); the PLUS+MINUS chord is
tracked per pad (switch_input_driver.cpp: each pad's own combo_also state), so pads 1-8 each open the menu.

### 2026-12-22: the target (the user's AI-generated mockup of the PC / PS3 layout, out/ref/select_sides_8_target.webp; a visual target only)
One page of eight rows (no paging), the same row widget at a smaller height: User 1-4 cyan, red, green, yellow; User 5-8
blue, magenta, orange, purple; footer LB "Normal" RB and the A / B / X / LT RT prompts unchanged. So the second-page
fallback above is out. The PC/PS3 builds draw eight rows from layout data of the same family, so the first check is
whether the Xbox 360 screen's layout element already has slots 4-7 (the cpk data is compressed: a grep of the disc
finds no "cmnPlateChoiceArea"). Next, on PC: log the child count of the layout element sub_82DA3CC8 attaches to
(the first argument's node for [0x83D32274+4]); 8 = code-only work (items 1, 3, 4 above), 4 = the layout's nodes must
be added at load (cloned from slot 3, rows re-spaced to the target's height).
Constraints (the user, 2026-12-22): the eight rows fit between the Xbox 360 screen's own header and footer (its real
bounds, the mockup's spacing only as a guide); cloned slots 5-8 scale their text, badges and icons with the row height.
The per-row arrays are not widened in place (+96..+108 and +118..+121 have other fields right after them): rows 4-7
live in a sidecar array keyed by the screen object, and only the code that indexes by row is redirected for row >= 4.

### 2026-12-22: the PC check: the Xbox 360 layout has four slots (out/pc_runs/sides_slot4b)
pes18_diag_sides_slot = 4 (app/src/pes18_players.cpp: hooks on sub_82BBD0D0 and sub_82DA3CC8), 8 simulated pads,
Select Sides at 181-211 s. The rows attach to the one layout element **'sideSelectX36'** (the screen's only record;
the code names no other side-select layout: the game image holds only sideSelectX36 and sideSelectX36Window). Row 0
sent to slot 4 is drawn at the element's origin (top-left, over the HOME header; out/ref/sides_slot4_probe.png) and
row 0's panel stays empty, with no error: **slots 0-3 only**. So eight rows = slot-4 path:
1. rows 4-7: their widgets made as rows 0-3 are (sub_82CA7DB0), attached to any slot, then given their own position
   and scale (the widget's transform: to find next, by a memory diff of one widget at slot 0 and at slot 4);
2. rows 0-3 re-spaced and scaled to half height (their slot nodes' transforms, or the widgets' own) so eight fit
   between the header (y 88 at 720p) and the LB / RB footer (y 565): ~60 px a row;
3. the four light row panels belong to the layout (one per slot): rows 4-7 need panels too (drawn as part of the
   cloned widgets or four more panel nodes);
4. sidecar arrays for rows 4-7 (widget pointers, sides) keyed by the screen object; the 16-byte slot -> controller
   table grown to 32 in a sidecar; colours 5-8 (blue, magenta, orange, purple) from the widget's colour index.
Hooks added for this work need `python tools/direct_calls.py --redo --gen app/generated` once (8 files; callers of
an unhooked function call __imp__ directly, so a new hook is not reached until then).
- Transform search, step 1 (out/pc_runs/sides_dump0 vs sides_dump5, pes18_diag_sides_dump): the row widget (128
  bytes, sub_82CA7DB0 -> sub_82CA7230, base class sub_82DA5808 like the screen; it loads layouts of its own by name via
  sub_82DA0D68 / sub_82DA3728) and the first 1 KB of [widget + 88] hold no position that changes with the slot: the
  only pixel-range floats (239.43, 56.35 at +0x124 / +0x140 of [widget + 88]) are the same for every row and for slot 4.
  The slot's transform lives in the layout's scene-graph nodes. Next: the node that sub_82D9B120 (the queued attach's
  resolver) parents the widget under, and its matrix or offset, read at the resolve (a hook there, not a memory diff).

## 2026-12-22: the side-select layout, read and changed (PC runs sides_tree2, sides_clip1, sides_clip2)

(Replaces the section of c14ecab3, which had three things wrong: 4104 is not the scale, sub_82D9B120 is the detach and not
the attach, and the backgrounds can be re-spaced without stretching one over two rows.)

The layouts are played by Konami's Flash player (AFP; ActionScript 3 clips). The element 'sideSelectX36' has 15 children:
sideSelectWindow_0..3 (the slots, type 1), plate_0..3 (the row backgrounds: siblings of the slots, drawn below them), two
frame plates, LB / RB, HOME, AWAY and the "Normal" text. A row is a nested layout 'sideSelectX36Window' that follows its
slot's position and scale. A node's clip id is [[node + 52] + 8].

| Property (get sub_8331E760, set sub_83320128, by pointer) | Meaning |
|---|---|
| 4096 | local position x, y |
| 4097 | rotation |
| 4098 | depth |
| 4099 | scale x, y (separate: non-uniform works) |
| 4100 | colour, 4 floats |
| 4104 | global position |

Measured at the screen's "all rows loaded" step (sub_82BBDB00, vtable + 0x6C, returns 1 once):

| Clip | x | y | scale | depth |
|---|---|---|---|---|
| plate_0 / slot 0 | -474.00 | -270.65 | 14.220, 1.740 | 1 / 5 |
| plate_1 / slot 1 | -474.00 | -150.65 | 14.220, 1.740 | 2 / 6 |
| plate_2 / slot 2 | -474.00 | -30.65 | 14.220, 1.740 | 3 / 7 |
| plate_3 / slot 3 | -474.00 | 89.30 | 14.220, 1.740 | 4 / 8 |

A plate is a 66.67-pixel square, anchored at its top left: 14.22 x 1.74 is 948 x 116. Screen x = 640 + x, y = 360 + y
(rounded: the first plate's top is at 89-90).

Results:

- Rows 1-4 at a pitch of 60, full width: y = -270.65 + 60 k, plate scale 14.22, 0.84, slot scale 14.22, 0.87
  (out/ref/sides_rows1-4_60px.png; the 4-row screen is out/ref/sides_4rows_baseline.png).
- Slot scaling squashes the row's content (controllers 100 x 35): the row's own clips need x scale 0.5 about their centres.
  Their clips are not in the node's child map (empty); they are the row clip's Flash children (sub_8331B740: 0 parent,
  1 first child, 3 next, 4 previous).
- The animation does not take the values back: 0 of 20 clips changed in the first six checks, half a second apart, and no
  later change was logged. Setting them once is enough so far (not checked: the screen's closing, a side change).
- The screen's per-frame virtuals are vtable + 0x18 (sub_82D9DDA0) and + 0x9C (sub_82BBCE98).
- Clones: four clips made in plate_3 (sub_8331BB58) with its definition got ids and the right global positions, and were not
  drawn. They lack flag 0x02000000, which sub_832E3E48 sets when it instantiates a definition of any kind; the probe used
  the sprites' path (sub_832E77C8 / 832E1240 / 832E05A0). To test: definition (+44) and package (+268), then
  sub_832E3E48(clip). Not yet shown to work.

sub_82BBD8B8 (called when the rows have loaded) keeps at most 3 controllers a side and 6 in all, sending the others back to
the middle, when the byte at screen + 114 is set: to lift for eight. sub_82BBDB00, sub_82BBCE98, sub_82BBEC28, sub_82BBEFF0
and the constructor also loop over exactly four rows.

## 2026-12-22: eight players on the PC (app/src/pes18_select_sides.inc, app/src/pes18_players.cpp)

State: done on the PC, verified with eight simulated pads (last build and run u2). No
console match has run any of this. v0.91.0 (2026-12-22) is the first Switch build with it: promoted, booted to the main
menu, and the user has had eight real controllers in it (seven single Joy-Cons, one full controller).

| What | Hook | Verified (out/pc_runs) |
|---|---|---|
| Rows 5-8: the game's own row widgets, made for users 4-7, in a sidecar (g_sides) | sub_82BBD0D0, 82BBDB00, 82BBEB68, 82D9DDA0 | e6, u1 |
| Backgrounds 5-8: children of plate_3 with their own '_r' movie 'cmnPlateChoiceArea' | in sub_82BBDB00 | e6, u1 |
| Row contents: controllers and silhouettes at 0.70 both ways (70 x 50 at 720p), arrows 0.80, the name outside the controller (left on HOME, right on AWAY, by the column's own name clip), the game's grey controller silhouettes kept in the middle column (rows 2-8; the game gives row 1 none); blue, magenta, orange, purple, and a plain red for user 2 | each frame, in 82D9DDA0 | f1 (users 3 and 6 changed sides, their names with them), u2 (the silhouettes back, no overlap): out/ref/sides_8rows_default.png, sides_8rows_4v4.png |
| Users 5-8 start in the middle, user 1 on HOME, 2-4 in the middle as before | pes18_extra_players_sides "" | u1 |
| The 52 logical buttons of users 5-8 (without them no press of theirs exists, menus or match) | sub_825BBE58 | e6, m1 |
| Left / right on rows 5-8 (the menus' cursor object has four entries) | sub_82DA0350 | e6, m4 |
| Rows 5-8 wait while a dialog is open | sub_82D9A568 | m3 (m2 showed the fault) |
| The focus lists (four users, indexed unchecked) not asked for users 4-7 | sub_82DA7CE0 | m1-m5, no fault |
| Sides, data and controllers of users 5-8 into the match table (entries 4-7) | sub_82BBE068, 82BBEC28 | m1, m3, m4 |
| Role Control's three a side counted over eight rows; nobody hidden past six pads | sub_82BBD8B8, 82BBC7A8, 82BBC8E0 | s1 |
| What a change of sides resets, for users 5-8 | sub_82BBC650 | runs in m4, its effect not checked |
| Menus opened by users 5-8: user 0's focus list and cursor, their own pad | sub_82DA5808, 82DA5958, 82D99BB8, 82D99C18, 82DA7948, 82DA8068, 82D9A600, 82D9BDF0, 82D9F6F0, 8360EF18 | m4 |
| Match cursors and radar rings in the Select Sides colours; the grey of nobody's footballer left alone | sub_83A22878 | f1: all eight at their exact colour and full opacity in five frames, the hollow grey marker unchanged; out/ref/match_cursors_8.png |
| The four-row screen with pes18_local_players 4 | none of the above acts | g4: no pixel over a difference of 24 (of 255) from out/ref/sides_4rows_baseline.png at the start; users 2 and 4 then moved as in the game |

The match (m1, m3, m4): human slots 1-4 on HOME with pads 0-3, 5-8 on AWAY with pads 4-7, eight different footballers;
each pad's stick and buttons reached its own controller's input only. The engine makes 24 human slots and reads
controllers 0-7 itself (sub_82948908, 82A8EC70, 82A8E7A8, 83951020).

The pause menu (m4): user 5 opened it, moved to Select Sides, opened it, went to the middle and back, left it and resumed;
user 1's RIGHT meanwhile moved nothing. User 8 changed from AWAY to HOME there, and his human slot followed (side 0);
then he opened the pause menu himself, moved to Replay and resumed.

Cursor colours: sub_82D56500 packs red, green, blue, alpha from the top byte down (two wrong orders were tried first; the
second put red in the alpha byte, so user 5 was almost invisible).

Limits left as they are:
- "Normal" has no limit a side. "Role Control" keeps three: the mode has three roles a side (the table's 2 x 3 bytes at
  +141), a fourth user would steer nobody.
- The pad manager (sub_831BCC80's class; masks of users 0-3) follows no pad of users 5-8: pulling one out does not bring
  the game's "reconnect" pause. Achievements stay with the profiles of users 1-4.
- Vibration goes out by the pad's own user number (sub_8339EFC0); no vibration was seen in the PC runs for any user.
- The name is drawn only beside a user who has a side (the game's own rule); a long personal-data name was not tried.

Commits (local): d5e66cfd 5a9b1a80 b2385258 53b9618a 75b65452 c14ecab3 23ba8e94 429d75cf a89958ee e9c8374c e61e19ce
96b7b523.

### The Switch's pads: No1-No8 and the sideways Joy-Con (2026-12-22; in v0.91.0)

Until this change the Switch driver took four wireless pads, so no build could have had real pads 5-8 (the PC checks above
used simulated pads, which do not go through it). Lifted from 4 to 8:

| Where | Before | Now |
|---|---|---|
| switch_input_driver.h: kPlayerCount / kSlotCount | 4 / 5 | 8 / 9 (the handheld and No1-No8) |
| switch_input_driver.cpp Setup: padConfigureInput and the pad list | No1-No4 | No1-No8 |
| window_switch.cpp: the menu's own padConfigureInput | 4: the first opening of the settings menu would have dropped No5-No8 | kMaxGuestUsers (8) |
| Button maps: g_tables, their overrides, the input_pN_* keys | 4 | 8 (input_p5_* to input_p8_* new) |
| slot_numbers.h: PlayerNumberOfSlot | players 1-4 | players 1-8 |
| switch_pairing_plan.h (input_switch_pairing_plan, off): applet limit, AssignPlayerNumber | 4; three beside the handheld | 8; seven beside the handheld |
| The controller applet (L+R+ZR): player_count_max | 4 | 8 |
| The settings menu: Controls tabs | P1-P4 | P1-P8; tabs not chosen shrink to "P5" when the names do not fit |
| app/pes18_switch.toml (the file written when there is none) | [input_p1]-[input_p4] | [input_p1]-[input_p8] |

Already for eight, not changed: the guest users and their assignment (kMaxGuestUsers), both rumble senders (nine keys), and
everything kept in a slot (stick turn, PLUS+MINUS chord, menu shortcuts, tap latch, disconnect grace, rumble state).
Left at four on purpose: XAM's sign-in, names and key events (the game has four profiles; it reads pads 5-8 by
XamInputGetState), and the input_script_p2-_p4 test scripts.

**A single Joy-Con held sideways** (input_joycon_sideways, on by default; sdk/include/rex/input/switch/sideways_joycon.h).
The rail is on top; SL is at the left hand and SR at the right hand on both Joy-Cons.

| Place | Left Joy-Con | Right Joy-Con | Xbox 360 | In PES (Type 1: with the ball / without) |
|---|---|---|---|---|
| Rail, left | SL | SL | LB | Cursor Change |
| Rail, right | SR | SR | RB | Dash |
| Small end button | L | R | LT | Manual Controls / - |
| Large end button | ZL | ZR | RT | Special Controls |
| Face right | Down | X | menus A (confirm); match B | Lofted Pass / Sliding Tackle |
| Face bottom | Left | A | menus B (back); match A | Low Pass / Pressure |
| Face left | Up | B | menus Y; match X | Shoot / COM Teammates Pressure |
| Face top | Right | Y | menus X; match Y | Through Ball / GK runs towards the ball |
| Round button | - | + | Start | pause |
| Stick, stick click | stick | stick | left stick, LS | Player Movement |

The PES column is read off the game's own Command Configuration screen (PC run cmd2, out/ref/pes_command_type1.jpg).
The faces of a sideways Joy-Con (the user's choice, v0.92.0): the menus and the match apart. v0.91.0 had the menus' everywhere (by
letter, the player file's input_xbox_layout = false), v0.91.1 the match's everywhere.
The game reads them as different logical buttons (its mapping text at 0x82016070): the menus 35 / 36 (back, confirm), 19 / 22 and 37-44; the
match, through each player's Command Configuration (sub_82AAB6A0), the raw set, 0 shoot, 1 low pass, 2 lofted pass, 3 through ball. The driver
gives the menus' buttons and names the users with a sideways Joy-Con (g_sideways_users); pes18_players.cpp gives those users the text with its first
four entries turned (sub_836125E0, which locks; taken up at the pad's next update), and sub_82A8EC70's hook puts the match's own confirm and
back (actions 2 and 3) back. A player whose map sets a, b, x or y is left alone. PC runs j1 (each face of a turned user gives the action bits of a
normal user's, users 1 and 5), j3 (turned at 352 s in play: no disconnect; pause menu and its dialogs right confirms, bottom goes back).
v0.92.0 still failed on the user's Switch: their player 1 has a Command Configuration of its own (by position already, for a full controller with
the buttons by letter), so the faces were turned twice. Since v0.93.0 the match reads a user with a sideways Joy-Con with the game's Type 1, in a
copy (sub_82A8EC70's hook, which then goes on to sub_82A8E7A8); the saved configuration stays, for that user's other controllers. The 18 bytes a
user: the type at +1 (0 Type 1, 1 Type 2, 2 own), at +2 the function of logical 0-7 attacking, at +10 defending; the fixed types at 0x820598E0.
Functions 0 through ball, 1 shoot, 2 lofted, 3 low pass; action bits 12-15 attacking and 16-19 defending are functions 0, 2, 3, 1.
PC runs j4 (that configuration on every user: the Switch's own action bits, 22004 / 84008 / 11000 / 48000 for A / B / X / Y) and j6 (the same,
user 1 turned: right 22004 lofted, bottom 44008 low pass, top 11000 through ball, left 88000 shoot).
Turning a user in play (a controller swapped) opens the pause menu, as a reconnected pad does.
**The end's two buttons** can be switched off for a sideways Joy-Con (input_joycon_sideways_end_buttons, a row in the settings menu).
A player's map still names the places as a full controller does (a = "A" is the right button) and wins over the default.

- Before, SL and SR were LT and RT, and L / ZL / R / ZR did nothing. No Back, D-pad or right stick: there are no buttons left.
- The player's map works on these places. A map that names SL or SR has that button to itself, so nothing fires twice:
  lb = "L, SL" is LB only; lt = "ZL, SL" makes SL press LT and not LB; lb = "R" with rb = "L" swaps SL and SR as well.
- Menu chords come from two-handed controllers only (Pro Controller, Joy-Con pair, handheld), all eight. A sideways Joy-Con's
  shoulders make no chord: SL + SR + ZR is LB + RB + RT in play, not L+R+ZR's controller applet. Its + or - no longer waits
  80 ms for the other one.
- SL + SR + PLUS as a chord for it is not there: a combo naming SL means the SL of both Joy-Cons, so one cannot give it.
- Two-handed controllers: buttons, chords and maps as before.

Checked without a build: the devkitA64 compiler over the real build's flags with -fsyntax-only (switch_input_driver.cpp,
window_switch.cpp, input_system.cpp, game_menu.cpp, main.cpp, gamer_picture.cpp: no error, no warning in a changed file), the PC's
clang over game_menu.cpp, static_asserts for the bits against libnx and for the three eights, tools/tests/sideways_joycon_test.cpp
(all static_asserts), and the new expectations of slot_numbers_test / switch_pairing_plan_test evaluated by the compiler.
Correction: docs/pes18-bottleneck-report.md says the PLUS+MINUS chord is per pad for all eight; until this change that was four.

### v0.91.0, promoted (2026-12-22)

On the card, hashes checked before and after the boot check: pes18.nro 5732160d..., the DKSH cache 4e5d2052... (5,171 records in
the cache and in its index), deko3d_glsl.bin and pes18.toml as before; lsfg/Cache not touched. Boot check (out/hw/bootcheck0910,
docked, one virtual Pro Controller): main menu, about 59 fps with a capture every 10 s, 0 error lines, 0 shader compiles, the
game enumerates 8 controllers and asks for users 0-7, users 5-8 have the button mapping. PLUS + MINUS opens the settings menu,
the P1-P8 tabs fit and read well at 720 lines, + closes it and pad 1 still works. Then closed, the play settings back.
Before promotion:


Commit f841b28b = b724846a + the version number. tools/build_switch_release.bat, incremental, no PGO training: 365 compiles
(356 of them app/generated files that direct_calls.py had changed since v0.90.1), link 0 errors, 37 min, lowest C: 29.5 GB.

- NRO SHA-256 5732160d2da208e946d7113e3d70d33cf382d1aee8c4178c2f3cfd5f51666b60, 141,681,577 bytes, stamp f841b28bb5.
- fixed_ctx_check: 103,893 functions of the game, 0 change x27, 0 host calls without RexGuestCall.
- Link warnings: the kinds of v0.90.1 (rex_ctx_reg / x27 seen in several units 218 times, 215 then; two Vulkan header versions;
  stb_image; wmadec). Compile: -Wattributes visibility notes of the SDK's headers, as in every build that compiles rexinput.
- In the machine code: padConfigureInput is called with 8 in the driver and in the menu (4 in v0.90.1), the applet's
  player_count_max is 8; the P5-P8 keys and the Select Sides code are in, and not in v0.90.1's ELF.
- PGO profile: still v0.90.0's; textures.cpp no longer fits it, as in v0.90.1. The renderer has no change since v0.90.1.
- Staged in out/hw/staged_v0.91.0 (SHA256SUMS.txt): sd/ holds pes18.nro, the 5,171-record DKSH cache with its index,
  deko3d_glsl.bin and pes18.toml (both as on the card), and the ELF beside it. Nothing of LSFG's.
- v0.90.1 kept: out/hw/stable/pes18_stable_v0901.nro and out/hw/elf/renut_v0.90.1_0e8a2739.elf.

### v0.93.0, called v0.91.1 since (2026-12-23; docs/pes18-release-names.md)

09d1cf17; NRO SHA-256 65361878cc0596e18efb0861e784d9080166af9846a87f1948f9039917112c74; incremental, 0 errors; fixed_ctx_check 103,893
functions, 0 change x27. The Type 1 rule for sideways Joy-Cons, the end buttons' switch, the splash's sound and its hold (above).
- Sound (app/src/pes18_splash_sound.h, the page's two sounds; pes18_boot_splash_volume, 2 = twice the page's level): AudioSystem::PlayHostClip mixes
  it into the game's own output, which the splash opens 1.3 s before the game does; one device, nothing to hand over.
- Hold: the renderer's draw count is 0 on the Switch, so the game's own draws are counted; the black before the logo is 40 frames there (563 on
  the PC), so 8 of the same few are enough.
- Console, jc2 (user 1 turned, the card's own save: its configuration is 02 00020301 04060507 00020103 07050406): A / B / X / Y gave 22004 /
  44008 / 11000 / 88000, as on the PC; the menu row switches and is written to pes18.toml when the menu closes.
- Console, jc3: three clips given to the output, the game waited 5.84 s, its opening then whole; title and first dialog reached. How it sounds,
  and real Joy-Cons, are the user's to check.
- On the card, hashes checked; staged in out/hw/staged_v0.93.0 with DKSH v095 (5,184 records). out/hw/stable stays v0.91.0.

### v0.92.0 (2026-12-22)

1fb2dabd; NRO SHA-256 9dec8e3d50ccd1684b0142110a61c0d1ea122a0b2c323e6a2d96f240e03724cc; 26.5 min, 0 errors, no new warning kind;
fixed_ctx_check 103,893 functions, 0 change x27. The faces above, and the boot splash (pes18_boot_splash, on; app/src/pes18_boot_splash.cpp):
the user's page (tools/bootsplash/source.html), its still layers drawn by the page itself (tools/bootsplash/export.py, app/bootsplash, 595 KB), the
motion here, through the renderer's immediate drawer (on the PC the app's Dear ImGui is not the one the overlay records). 8.25 s from the first
overlay frame; the game loads under it and its thread waits in D3DDevice_Swap from the first frame that draws more after 60 frames of the same few
(PC: frame 210, 4 -> 5 draws, the KONAMI logo's white), 4.5 s there; the logo then shows 2.8 s of its usual 3.1. Not seen on the console yet: if the
draw counts differ there the logo would play under the splash (pes18_diag_boot_frames logs them, pes18_boot_splash_hold_draws sets a number).
On the card, hash checked (staged in out/hw/staged_v0.92.0; cache 5,173 records). No remote boot check: the virtual controller is still stale.

### v0.91.1 (2026-12-22)

49bd1681; NRO SHA-256 48058beecde51af2586562933e787b44f84cfcc8adeacf2ad6c92b2d2f8b406b; one functional line (Poll: the by-position
table for a sideways Joy-Con; seen in the machine code). Incremental, 43 min, 0 errors, no warning kind that v0.91.0 did not have;
fixed_ctx_check 103,893 functions, 0 change x27. DKSH v094: 5,173 records (2 from the user's match). Staged in
out/hw/staged_v0.91.1 and on the card, hashes checked. No boot check yet: the remote virtual controller went stale when
the real pads were paired (sys-autopilot answers 500, rc 0x1c24ca, until the console restarts), so PES could not be started
remotely. out/hw/stable stays v0.91.0 until the user has passed the new default; so the harness's post step must not be used
meanwhile (it would put v0.91.0 back).

### Checklist for real pads 5-8 (the user, v0.91.0: eight real controllers work; item 10's face buttons fixed in v0.91.1)

1. Connect eight pads; each one's stick moves its own row in Select Sides, in the order of the player lights
   (input_switch_player_numbers).
2. Choose 4v4, confirm, kick off: four cursors a side, in the rows' colours.
3. Each pad in turn: move, pass, change player. Only its own cursor answers.
4. START from pad 5 and from pad 8: that pad moves the menu, opens and leaves Select Sides, resumes. Other pads do not.
5. (Pad 1 done in the boot check.) PLUS + MINUS on pads 5-8 (two-handed ones) opens the settings menu; after closing it pads 5-8 still work.
6. A tackle or a shot by users 5-8: the right pad vibrates.
7. Pull out pad 6 in play and put it back: no reconnect pause is expected; does it come back as user 6?
8. Frame rate in a 4v4 against a one-player match.
9. The controller applet (L+R+ZR let go, on a two-handed controller): it offers eight places and shows single Joy-Cons sideways.
10. A left and a right Joy-Con sideways, one of them as player 5 or later: menus right confirms, bottom back; match bottom passes, left shoots; SL changes player and SR dashes on both; stick up is
    up; L or R and ZL or ZR are LT and RT; + or - pauses.
11. Pro Controllers, a Joy-Con pair and single Joy-Cons in one match; a single Joy-Con's SL + SR + ZR opens nothing.
12. The P5-P8 Controls tabs (read well at 720 lines in the boot check): at 1080 lines too, a change applies at once and is still there after a restart.
