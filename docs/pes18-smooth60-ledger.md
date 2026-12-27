# PES18-NX smoothness campaign: ledger (from 2026-12-25)

Branch `smooth-60` (local, from `eight-players` 8fc5bc1a). Rollback: NRO 7dc199de (on the card), 65361878 (stable slot).
Goal: no late frames, dropped frames or microstutter. Targets: 60 fps in active play, 30 in replays, celebrations and cuts, 1920x1080
docked, 1280x720 handheld, stock clocks, no frame generation, upscaling or cuts in quality. Average fps is not the measure.
Older ledgers: pes18-gpu-60.md, pes18-bottleneck-report.md (phase 12), pes18-campaign.md, pes18-stable60.md, pes18-kit-glitches.md.

M = measured on the Switch, S = simulated, C = read in the code, ? = not known yet.

## 1. How to measure (what was wrong before)

- **The display shows finished images in order, one a refresh.** The old counters ("late" refreshes, "images never shown") assume the
  newest one wins, so jitter counted as a late frame plus a dropped one (correlation 0.99). Really lost refreshes = refreshes - refreshes
  with a new image - images never shown. 2,985 play windows: counted 52.9 a minute, really lost **20.4** (M).
- Play only: 60-mode windows (presentation interval not 2), after 345 s, 55 fps and over. `out/hw/perf/judder.py` counts menus: do not use it
  for play. Its 900p / automatic / 720p comparison is void.
- Scripts (out/hw/perf): lost.py (lost refreshes by cause), playcmp.py, hitchkind.py (each frame of 33 ms and over by cause), afterwb.py and wbplay.py
  (write-backs), passcost.py (GPU by pass and shader at a height and mode), thrcmp.py.
- Different teams and stadiums a run: differences of a few lost refreshes a minute between two runs mean nothing.
- sys-autopilot: screenshots, no stop at any of them (M). File requests during a run do stop the game (M, 2026-12-20): none during a clean run.

## 2. Where the lost refreshes come from (M, existing logs)

On the current builds (fd, fn, fk2, cg3, cg4) 52-81 % of the 10 s play windows lose none. The rest is in few windows:

| Cause | Evidence | Ours to fix? |
|---|---|---|
| The match's load and intro, one window a run | 14-48 refreshes; kit and card write-backs, 350 ms | partly (the game's CPU reads those) |
| Paired freezes ~130 + ~290 ms, about 1 s apart | the display service's queue call blocks (`display_queue_max_ms`) | no: outside PES; count apart |
| GPU over budget at 1080 in heavy matches | 16 % of the 1080 windows, 19-21 ms | see 4 |
| Our own resolution changes | 44 of 73 long render-thread frames, 29 ms each | yes: a fixed height has none |
| Full-screen images copied to memory | 28 of 73; 14-60 a match in 30 fps scenes, 40-117 ms each. Windows with one: longest frame 72 ms, without 46 | yes: 3a |
| Small overruns | 11 % | 3b |

**Correction (12-25, second pass).** Most of the big "losses" above are 10 s windows that are partly a 30 fps scene (its repeats count as lost).
In windows that are 60 fps play from end to end (`left60.py`), lost refreshes a minute: autod 1.9, fd 1.3, fn 4.6, fk2 10.6, mA 3.0, cp1 2.9,
cg3 9.1, cg4 1.9, n900 5.0; about 75 % of the windows lose none (M). The frames of 40 ms and over in those nine runs (~54 min; `longf.py`):

| Frames | Cause |
|---|---|
| 30 | render thread: almost all the 1280x720 write-back, ~38 ms (3a) |
| 29 | the video output stops (below) |
| 1 | GPU |
| 56 | the game's side, about one a minute, 40-90 ms, not explained: the report's waits are only the Swap thread's. ~4 sit on tiny slow rereads of dt11_x36.cpk (3-4.6 KB, 46-105 ms) |

**The paired freezes are pauses of the video output (M):** the 10 s window has 579-580 vsync events, not 600. 140 pairs in 784 minutes, menus
too, always ~61, ~182 or ~291 s apart, in spells of hours, none in handheld. No tie to our reports or screenshots. A TV in standby that checks
its HDMI inputs would look like this (not proven): have the TV on and showing the Switch in a comparison run.

## 3. Changes on this branch (each behind its own switch, all off by default)

| # | Switch | What | State |
|---|---|---|---|
| a | `pes18_writeback_screen_images = false` | 1280x720, 640x360, 320x180, 160x90 images stay on the GPU (no write-back, no wait of the game's thread); one read through another format is written back at that first sight | PC matches sm2-sm6: pictures right (kits, crowd, pause, replay, celebration); the page detector (self-test 4 of 4) saw 0 reads and 0 writes of 451,910 armed images by the game's CPU. Switch: to be measured. Before: (run sm1 never reached one: the first detector slowed the game to 4 fps and the route's presses missed; its "0 reads" covers menus and the intro only) |
| b | `pes18_frame_debt_ms` (0-33) | STREET12 a2439bd9: a late frame no longer pushes every later one back | unit test passes; S: repeats 65 -> 7 a minute with the game thread near its limit, 7.3 -> 5.4 in light play, for 8-13 ms more delay |
| d | `pes18_row_alias_any_rows` | the finished frame is shown from its target although the two images differ in their count of 128-row tile blocks (1248 against 1080 rows): one full-frame copy a frame less | written; not measured |
| c | (counter) | `[display]` "in order, one a refresh": the true repeats, by A/B 1001 half | written |

## 4. Native 1080 docked: the GPU's budget (M, stock clocks)

| Height, mode | GPU median / 90th / max ms | Windows over budget |
|---|---|---|
| 1080, 60 fps (231 windows) | 12.9 / 19.4 / 21.2 | 16 % |
| 900, 60 fps | 13.5 / 15.2 / 16.0 | 0 % |
| 720, 30 fps | 23.3 / 39.6 / 43.0 | 17 % |
| 1080, 30 fps (13 windows only) | 75.2 / 105.4 / 107.8 | 76 % |

The heaviest quarter of play at 1080 (u0, u1, g1: night rain; 22.1 ms): pitch F1B63FD0 3.0, resolves 3.0, tonemap BE2F7EB3 2.25, crowd D4E4AE8D +
FC22A4F1 3.8, depth resolves 1.45, 981D6EB6 1.2, present 0.8.

## 5. Tried or ruled out: do not repeat

| Idea | Verdict |
|---|---|
| Bulk codegen (localized_bulk 681 -> 1,543) | no gain (cg3 / cg4, 2026-12-24) |
| uam register pressure; gpr32 | GPU 41 % slower; no effect on PES's shaders |
| Pacing margin 12 ms; CRI thread on the spare core | no fewer late frames; +1 fps, noise |
| Resolve + host level in one compute pass (A/B 903) | exact but slower |
| merge_draws, colour hand-over, shader_noearly / earlykill, preshader, fetch_scale_spec, wipe_overwritten | 0.00-0.1 ms |
| Cropping the 1248-row surfaces | nothing is drawn past row 1080 |
| Early depth for the crowd | not exact (it writes depth and discards) |
| One-pass crowd | empty stands |
| SD card reads as the cause of stops | 6 near a slow read, 15.7 expected by chance |
| PES 2013's constant uploads; Ultimate Base ports 985-987 | already in our base |
| STREET12's resolve level readback fix | PES's are two 1x1 luminance values a frame, read by a GPU fence, no wait |

## 6. Other ports: what was read

STREET12-NX v1.0.0, Ultimate Base (changelog 985-987, Space Marine study), NFSMW-NX measuring, SwitchWakerHD's hitch profiler, renut-nx's deko3d
renderer (sections 13-20), PES 2013 Recomp's readme. M2A-NX: nothing new on frame timing. Memory
predictor: lowers the average CPU load only and needs codegen: not for this campaign. WOTW-NX: a folder without source; BARNYARD-NX: no folder of
that name on this PC.

## 7. Uneven time steps: answered, not a cause (M, PC, 12-25)

The camera's matrix of every drawn frame was recorded (`pes18_diag_camera`; readers `out/hw/perf/campl.py`, `camvel.py`) and every word of the
game's memory that changes each frame like a time step was scanned (`PES18_DT_SCAN`, 8.5 M words -> 6,072; `dtscan.py`).

- No word holds a measured time step; the only running clock is the kernel's own tick count. The game makes one fixed step a frame.
- In open play the camera moves in every frame (3 standing frames in 42 s of moving play). About one bump a second of moving play is the camera's
  own: always one fast frame, then two or three slow ones (a new ball target), not a slow and a fast one side by side.
- Replays and cut-scenes move on every other frame or on two of three: the game's animation rate, not ours.
- So lost refreshes and long frames are the right measure of play; nothing is to be gained by smoothing the clock.

## 8. The unexplained long frames of play (M, existing logs)

They are waits, not work: the main thread does its usual 11-14 ms, GD ~4, render 3-8. Known kinds: one a run at ~413-421 s; the same 3,500-byte
read of dt11_x36.cpk at 31092736 (50 and 105 ms); memory blocks for images; the rest unknown. They do not happen on the PC (longest play frame
37 ms), so the Switch has to name them: `pes18_stall_notes = 40` writes who waited for whom in each frame that long (thread, object, setter, callers).

Small rereads: the range cache leaves reads under 256 KB to the card; 24-53 slow ones (>= 10 ms) a run were read before.
`masseffect_io_ranges_min_kb = 0` caches them; the PC match sm4: no error, 285 hits.

## 9. Lost profile in the shipped build (M)

The compiler's profile is matched by line number. 7dc199de's threading_switch.cpp (every wait and wake of the game's threads), switch_perf.cpp,
xboxkrnl_io.cpp, the audio, input and window files had shifted lines, so their functions were built without it. Line markers are now in all of them.

## 10. Comparison runs

`out/hw/perf/cmp60.py [FROM=s] RUN...`: windows that are 60 fps play from end to end; video-output stops and 30 fps scenes apart; fps, 1 % and
0.1 % lows, percentiles, lost refreshes, long frames, input delay, GPU, CPU, clocks. Screenshots only at 382 s (menus) and the end; no file
transfer during a run.

| Run | Build | Match | Lost/min | Clean windows | Frames >= 33 / 50 ms | 1 % / 0.1 % low | GPU mean | Input to display |
|---|---|---|---|---|---|---|---|---|
| sA | 7dc199de | Amiens, day (`pes18_sA.toml`, FROM=690) | 3.4 | 16 of 23 | 3 / 1 | 37.2 / 34.0 | 12.1 ms | 21.1 ms |
| sA2 | 7dc199de | same toml as sA | 1.0 | 21 of 25 | 2 / 0 | 38.1 / 36.2 | 12.5 ms | 21.7 ms |
| sB | dcd71f05 | sA + write-back off, row alias, small-read cache, stall notes (`pes18_sB.toml`) | 16.3 (one 795 ms freeze) | 14 of 18 | 1 / 1 | 35.9 / 34.2 | 14.6 ms | 22.6 ms |
| sBc | dcd71f05 | sB without the stall notes | 2.7 | 15 of 18 | 2 / 1 | 36.8 / 34.8 | 13.9 ms | 24.0 ms |
| sBc2 | dcd71f05 | as sBc | 9.0 | 10 of 18 | 2 / 1 | 36.7 / 34.5 | 13.2 ms | 22.9 ms |
| sN | dcd71f05 | sBc at a fixed 1080 in play | 450 (52.5 fps) | 0 of 16 | 2 / 1 | 34.4 / 32.5 | 19.0 ms | 50.6 ms |

Order run: A A B B N B (not ABBA). Same teams, stadium, weather and presses; the ball's course differs, so the GPU load does too. Every A and B
match began play at 900 lines and stepped to 810 (at 707 / 730 s in A, 1009 / 952 / 791 s in B), so the B runs drew more pixels for longer.

Result:
- Write-backs of 1280x720 / 640x360 images: 53-54 a match in A, 0 in sB (counted there); their 38 ms frames did not come back in B.
- No gain in lost refreshes shown: A 1.0-3.4 a minute, B 2.7-16.3. dcd71f05 is NOT promoted; its switches stay off by default.
- `pes18_frame_debt_ms` was not on in any of these runs: untested on the Switch.
- The step 900 -> 810 lines costs one frame of 50-63 ms, once a match.

## 11. The hand-off stall (M: existing logs of 45 runs)

The 795 ms (sB) and 239 ms (sBc2) freezes are the render thread waiting for the command stage to finish its last present
(`WaitStageCall`, "waited N ms for the stage's last present": 780 and 231 ms). Not the screenshot (12 s later in sB). Not new: the same wait
of 60-1,314 ms stands in most runs since kit2, on many builds. The cadence hold is capped at 2 refreshes, so it is not that. Which call of the
stage blocks (its submit, or the queueing of the image) is not known: time them apart in the stage before trying a fix.

## 12. Native 1080 docked at stock clocks: not reached

sN: GPU 19.0 ms mean, over 16.4 ms in all 16 play windows, 52.5 fps. About 2.5 ms too much before any margin; losses start near 13 ms, so
smooth play needs about 5-6 ms less. The picture-neutral GPU changes measured so far (docs/pes18-gpu-60.md) gave 1.46 ms (already in) and
0.0-0.1 ms each. A limit of what has been tried, not a proof that nothing else exists.

### 11b. The hand-off stall's cause (M, 2026-12-25)

- The stage's busy time (whole of each chunk, the present call included) never holds the stall: about 90 waits of 150 ms and over in older logs.
- sB's 795 ms: the hitch watch gives "renut stage" 3 ms of CPU. It sleeps 200 us, then does not get core 3 back. It is pinned to core 3 at
  priority 0x2E; PES's own threads there take ~8 % in all, and its audio (0x2A / 0x2B) kept running. So something outside PES between those
  priorities holds the core. Which service: not known.
- Candidate fix: `banjo_deko3d_command_stage_priority = 43` (0x2B). NOT tested yet: sP never started (the launch pressed A on another game).
- Added: "[pes18 stage]" (how late the stage wakes, lock time; by half of the in-run A/B 1002: the key's priority / 0x2E) and, in the present
  waits' line, the stage's cadence hold and image queueing apart.
- `banjo_deko3d_command_stage_float` (cores 1-3) is the second candidate; it cost another port 3.3 % fps.
- The 19.0 ms of sN already has the host levels off (classes 15), RG11B10 and the 8-bit post chain: skipping FXAA's unread host level saves nothing.

### 11c. Stage priority 0x2B, first match (sP, dcd71f05, fixed 1080; M, 2026-12-25)

| Match | Longest wait for the stage's present | Waits >= 20 ms | Sound fill gaps > 30 ms |
|---|---|---|---|
| sBc / sBc2 / sN (0x2E) | 342 / 512 / 568 ms | 8 / 12 / 12 | 20 / 12 / 18 |
| **sP (0x2B)** | **4.4 ms** | **0** | **0** (longest 24 ms) |

One match, with the stall notes and the GPU profile on. The in-match A/B (sS, 1002) is to confirm it. Frames of 42-73 ms are still there with no
stage wait of note (sP: 8 after 690 s), several beside a "[pes18 writeback]" of 256x128 (~22 ms): the next hitch to look at.

### 12b. Native 1080 profile (sP; 40 five-second blocks of pure 1080 play, mean 19.60 ms with the profile's own cost)

BE381856 (one full-screen draw) 3.31; resolves 2.60; tonemap BE2F7EB3 2.47; **crowd D4E4AE8D 2.34 + FC22A4F1 2.28 (3 draws each)**; depth
resolves 1.02; present 0.88; shadow map 0.59; crowd atlas 0.57 + 0.38; players 9FD7754E 0.57.

- The crowd is drawn twice a frame (stad3 capture: 12 draws, 264 k indices a pass, depth Less with writes, stencil on). A draw costs about the same
  at 1280x832 as at 1920x1248 (medians ~0.7 / ~0.8 ms; content differs), so "the cost is fill" (2026-12-20) is in doubt: maybe its vertices.
- sV (running): all pixels off / on in turns (pgr3_gpu_diag_nofill 1, A/B 432) with the profile by shader: what is left is vertex work.
- `pgr3_gpu_view_cull` knows only PGR3's vertex shaders: no use as it is.
- STREET12-NX (33d4b46a): no GPU setting that PES lacks; the differences are CPU and audio keys.

### 12c. What the crowd's 4.6 ms is NOT (M, 2026-12-25)

- sV (dcd71f05, A/B 432, 15 s halves; pure 1080 blocks): pixels on, the two crowd passes 3.68 ms a frame (20 blocks, 5.7 draws); pixels off,
  **0.004 ms** (4 blocks, 3.6 draws). So not vertices: leaving out people outside the view gains nothing. Everything without pixels: 4.15 ms a
  frame (6 blocks, some with replays in them), of it resolves 1.33, present 0.74, shadow map 0.63.
- Compiled size of the variants the Switch build asks for (emulator run smooth2's pipeline list, PC uam): crowd D4E4AE8D **13** instructions, FC22A4F1 **17** (generic 175 / 121);
  pitch BE381856 308-319 (generic 1367); tonemap BE2F7EB3 174-207 (generic 1238); players 9FD7754E 507-603. The formats are already constants there.
  So the crowd is not arithmetic either: what is left is depth / colour / stencil traffic, late depth (discard + depth write) and overdraw.
- `renut_early_depth_shaders` stays out: these shaders discard on their texel, the depth would be written in the gaps.
- Next: `pes18_diag_ps_state` (measurement, NOT exact): one crowd pass without depth writes / colour / stencil, the other pass the control.

### 11d. Stage priority 0x2B confirmed inside one match (sS, 4aedb86a, fixed 1080, A/B 1002, 20 s halves; M, 2026-12-25)

| Half | Late >= 2 / 16 / 100 ms after its 200 us sleep | Late in all | Worst | Worst wait for g_mutex |
|---|---|---|---|---|
| **0x2B** (2.03 M sleeps) | 272 / **0** / 0 | **0.63 s** | **3.3 ms** | 1.3 ms |
| 0x2E (1.82 M sleeps) | 3386 / 17 / 0 | 10.6 s | 46.8 ms | 13.8 ms |

- Render-thread waits >= 20 ms: 673 s 327 ms and 553 s 56 ms, in windows that were ~97 % the 0x2E half; 283 s 27 ms in a 0x2B window (menus).
- Two halves of the hand-over: the cadence hold is never over 0.7 ms; queueing the image worst 40 ms, in the 673 s window (0x2E).
- The 327 ms itself is not in the lateness after a sleep (worst there 23.7 ms): the stage lost the core while working. Same cause, not timed apart.
- Sound gaps over 30 ms: 8 (sP, 0x2B throughout: 0; sN, 0x2E: 18).
- **Keep: `banjo_deko3d_command_stage_priority = 43`** (to become PES18's default with the next build that is a candidate).
- It does not raise the fps at native 1080 (53.3 in play; GPU 18.7 ms): that is the GPU's.

### 11e. STREET12-NX's late-frame recovery (pes18_frame_debt_ms = 16, A/B 1001, sD, 4aedb86a, fixed 1080; M, 2026-12-25)

- Play after 690 s: on 50.03 fps (18 windows, GPU 19.74 ms), off 50.05 fps (16 windows, 19.35 ms). Repeated images: on 1356 / 8251 refreshes
  (16.4 %, 14 windows), off 962 / 6437 (14.9 %, 11 windows). Input to display 49.9 ms (sS 49.5).
- **No gain while the GPU is over the budget: left at 0.** To be tried again only when the GPU mean is under ~15 ms.

### 12d. Where this stands (2026-12-25, 14:26; stopped at the usage limit)

- sX1 (e09740c9, MEASUREMENT, crowd pass D4E4AE8D without depth writes; 49 pure 1080 blocks, mean 20.14 ms): D4E4AE8D 2.82 ms at 3.3 draws
  (sP 2.34 at 3.0), FC22A4F1 2.14 at 3.3 (sP 2.28 at 3.0). A draw costs no less without them: **the depth writes are not the crowd's cost.**
- sX2 (FC22A4F1 without colour writes, plus the resolve split by source: `resolve parts | ...`) was still running; NOT read yet.
  Its queue (chain3.sh) puts 7dc199de and the play toml back by itself: check the card's hashes first.
- **Lead: `pes18_post_handover`** (e2d79100, off, A/B 433): PGR3's exact post hand-over (1.2 ms there) for PES's full-screen vertex shader
  9288EE9028350D84 / 80DDBE675E865AAC. In sP ~4423 of 4750 colour resolves left in the image per 10 s were copied after all, 3977 for a draw
  writing the target. How many of those are full-screen passes is NOT known: `pes18_diag_handover_writers` counts them.
- Build 298f3d5f = out/hw/smooth4 (NRO, ELF, map): compiled only. Still to do, in order: fixed_ctx_check, pgo_profile_check, emulator with
  out/hw/pes18_ryupp.toml (magenta poison) and pes18_ryuph.toml, then a console A/B 433 at fixed 1080.
- After that: the readback removal (`pes18_writeback_screen_images`) on its own, PGO retraining, docked validation, then 720p handheld.

### 12e. sX2 (e09740c9, MEASUREMENT: crowd pass FC22A4F1 without colour writes, resolves split; 69 play blocks, mean 18.86 ms; M, 2026-12-25)

- FC22A4F1 without colour 1.59 ms, D4E4AE8D as it is 1.71 ms, 2.8 draws each (sP, both as they are: 2.28 / 2.34 at 3.0). Ratio 0.93 against 0.97:
  **the colour writes are not the crowd's main cost either.** Left: overdraw, the stencil test, late depth (discard). Not explained yet.
- Resolves' own draws a frame: colour 1280x832 format 20 **1.01 ms** (3.1), HDR 1280x720 format 78 **0.62 ms** (1.1), depth 1280x832 0.57 ms + 0.40 ms of
  barriers. So `pes18_post_handover` can save at most ~1.6 ms of copies, if every one is unneeded.
- The card after it: toml e6d164a9, NRO 7dc199de (both read back).

### 12f. Which resolves could be a swap instead of a copy (emulator, 298f3d5f, `pes18_diag_handover_writers`; 2026-12-25)

- PES's full-screen passes are ONE triangle (strip of 3), not a rectangle: the proof refused all of them ("why 0"). a1dc9d7f takes a triangle: its
  facing against the cull mode, and the rect's four corner pixel centres inside all edges by 1/16 px (convex: so all between). Brute force: 20,000
  random triangles, 179 accepted, 0 wrongly.
- Open play, a frame: 1 copy forced by the draw without a pixel shader before the crowd's second pass (must stay: that pass covers a part),
  1 by the tonemap BE2F7EB3 (can be a swap, ~0.33 ms). The HDR copy's cause in play: not known yet.
- **The 1280x832 target's resolves into 1280x720 textures (3.1 a frame, 1.01 ms) never reach the hand-over**: the row alias is taken only for the
  scanned-out texture unless `ssasr_handover_pingpong` (A/B 303) is on. To be tested with it (toml only): out/hw/pes18_ryurp.toml (poison), then sH.
- Depth hand-over: the first refusals all say "words true". Not looked at further.
- onpes.py knows a third HOME position (PES in the middle of the row). A build launched with `start ... x.bat` can hang at a `cmd /K` prompt: use
  `start /b /belownormal /wait cmd /c x.bat < /dev/null`.

### 11f. The full-screen write-backs on their own (sW, 298f3d5f, fixed 1080, `pes18_writeback_screen_images = true`, priority 0x2B; M, 2026-12-25)

- On (sW): 39 write-backs of screen images (25 of 1280x720, 5 of 640x360, 5 of 320x180, 4 of 160x90), up to 75.6 ms each; four play frames of 44-62 ms
  (916, 970, 1004, 1018 s) with the render thread at 34.8-36.3 ms (4-6 ms otherwise). Off (sN, sP, sS): 0 such write-backs, no such frame.
- Mean fps and 1 % low do not move (56.95 / 43.2 against 56.93 / 43.9 and 57.52 / 45.6): it is a hitch fix, not a rate.
- **Keep: `pes18_writeback_screen_images = false`.** Menus, kits, crests, crowd, scoreboard seen right in the emulator and in the matches' pictures.
  A substitution's screens: NOT checked yet; to do before it goes into a candidate.
- Left: write-backs of 256x128 (20-23 ms) beside frames of 42-57 ms (972, 1006 s), in every run. Next hitch to look at.

### 12g. smooth5 (57a14087) in the emulator with everything on: WRONG PICTURE, not for the console (2026-12-25)

- smooth5p (row hand-over + pes18_post_handover + magenta poison + draw census at 330 s): 0 errors, no pure magenta in 29 pictures, but from 365 s the crowd's
  stands are green / orange blocks and one stadium shot is nearly white. No older emulator (40 looked at) or console picture is like it.
- The row hand-over was never taken in that run (its targets were 720 rows high there), so it is not the suspect; left: the swap at the tonemap pass, the
  poison, the draw census. smooth5A (`ssasr_handover_pingpong` alone) and smooth5B (`pes18_post_handover` alone), no diagnostics, are to tell.
- Counts from it (census, 7 frames, 1600x900): the two crowd passes pass **0.128 M samples each a frame** (45,096 indices, ~15,000 triangles), 9 % of the
  screen. So overdraw of passing pixels is not the crowd's cost either. (That frame's picture was wrong: count again on a right one.)
  Hypothesis, NOT tested: texture cache misses, each person a large atlas cell minified to a few pixels without smaller levels.
- With the swap on, a frame of play still draws only 3 small resolves at once (1x1, 640x360, 160x3328 part) + 1 forced by the draw without a pixel shader.

- **Corrections (same day).** (1) smooth5A (row hand-over alone, no diagnostics) shows a wrong band in the first 192 lines of 1080 at the 720-line scenes; smooth5p's fault ends
  at line 192 (720 lines) and 154 (900 lines): both are 128 drawn lines, one block of tiles. So the row hand-over IS the suspect, through a row alias with fewer tile blocks than
  its target (6 of 7, 8 of 9); "never taken" above was wrong (only its small targets were refused). smooth5B ended before its match: no answer on `pes18_post_handover`.
  The console has shown the finished frame through such an alias (9 of 10) in sN..sW with right pictures, so the emulator's own handling is possible. smooth5C: 540 lines, 5 of 5 blocks.
  (2) The census counts samples that PASS: pixels the crowd's shader discards are not in the 0.128 M, so overdraw by the transparent parts is NOT ruled out.
- The crowd atlas's extra host level costs the crowd nothing: 0.80 ms a draw with it (rainB), 0.78 without (sP).

### 12h. The emulator cannot judge a row alias (2026-12-25)

- smooth5C (540 lines, 5 of 5 tile blocks, both halves on): the wrong strip is still there (first 128 drawn lines, an earlier stage of the frame), so the count of tile blocks is not the cause.
- smooth5D, the control: the settings sN / sS / sW ran with on the console (fixed 1080, `pes18_row_alias_any_rows`, NO row hand-over, NO post hand-over): **the match is black** from 381 s while the
  alias is bound (609 binds). The console bound it 16,000-19,000 times a match (sS, sW, sX2, sP) and its pictures are right. So the emulator does not show memory written through one image and read
  through a shorter one; earlier emulator runs bound it only ~100 times. Row hand-over pictures must be checked on the console.
- smooth5E (`pes18_post_handover` alone) still had the scan-out alias on: black for the same reason, no answer. smooth5F: alias off (`ssasr_scanout_rows_handover = false`), magenta poison on.
- **smooth6F (c7143700, post hand-over alone, no alias): the strip is there too.** Cause found: the copy of the 1-pixel top row. Its memory runs from the first tile of the row of tiles to the
  start of the last one, and the emulator rewrites that whole stretch: the strip is 128 drawn lines high and ends one 16-pixel tile before the right edge (predicted x 1888 at 540 lines, found 1888;
  1900.8 at 900, found 1901). An emulator fault, not the swap's. But those copies (3-4 a frame) go through the copy engine, which plume fences with a full barrier before and after: a cost on the console.
- `pes18_post_fill_draw` (new, off): the edges are drawn with the resolve copy's pipeline instead. Build smooth7, emulator smooth7G (`pes18_ryuG.toml`).
- smooth7G (40973e14, edges drawn AFTER the pass as pgr3's fill does): strip gone, but the first row and column held old texels (row 1 differs from row 2 by 43-51, right builds 5-7):
  PES's passes do write them (their edge lies on the pixel centres; the proof only does not count on it), and the later fill overwrote them. Fixed in 81090704: filled BEFORE the pass.
- **smooth8G (69658c8f, ctx check ok): right.** Edges as in smooth2, no strip, no magenta with the poison on, 0 errors; crowd, kits, scoreboard, replay scene right. Cleared for the console.
- sH on smooth8: A/B 303 (row hand-over) and 433 (post hand-over) in turn, 20 s halves, fixed 1080; pictures at 480-600 s, the draw census (pixel shader runs) at ~640 s, measured from 690 s.

### 12i. sH (69658c8f, fixed 1080, A/B 303 and 433) and the crowd's real cost (2026-12-25)

- **Pictures on the console right**: 11 of open play at 960-1040 s over a whole 80 s round of both switches, menus with kits and team sheets too. No strip, edges as their neighbours.
- **The saving is NOT shown.** In play GPU off minus on: row hand-over +0.90, +0.69 ms (earlier pairs mix scenes: -6.8..+4.4); post hand-over +1.11, -0.70, +0.54. The scene changes more between
  20 s halves than the switch does. Whole match: 52.44 fps, GPU 18.9 ms (sW 18.5, sS 18.7). Next: halves of 4 s.
- **Census (8 frames, near the kick-off): each crowd pass RUNS its shader on 0.877 M pixels a frame and keeps 0.104 M (12 %).** The same cards, the same kept counts draw by draw (74,742 / 45,795) in both passes;
  only ~1,400 triangles are on screen, ~700 pixels each. About 1 texel read a pixel from a cell shrunk 4-8 times: nearly each read its own cache line (~2.3 ms is what that much memory traffic takes; not proven).
- What the passes are: D4E4AE8D writes the atlas's values, resolve, FC22A4F1 draws the same cards again with the same discard (it reads the atlas's zw) and writes TEXCOORD1; 4C9BEF61 puts the two together on
  0.108 M pixels. Two passes because of EDRAM. FC22's vertex shader C26452AF is a superset of D4E4's 29120F9C (TEXCOORD0 and 1). **Drawn once into two targets it would save about a whole pass (~2.3 ms) and
  maybe a resolve (0.33 ms).** To prove first: the same positions bit for bit, the same discard, what the resolve between them clears. First a measurement that skips the second pass.

### 12j. Drawing the crowd once: what is proven so far (2026-12-25)

- **Same positions, proven from the code.** VS 29120F9C (pass 1) and C26452AF (pass 2): identical input part, identical operations for gl_Position and TEXCOORD0, both `invariant gl_Position`.
  The one difference is the literal that scales the input's w: c255.z in one, c255.y in the other, and both hold 0x46FFFE00 (32767.0), read from the raw shader containers.
- **Same discard in both pixel shaders** (z * w of the same atlas texel against c255.x). The alpha test differs (atlas alpha against TEXCOORD1.w): it must be off, still to check.
- On the console the kept counts are the same draw by draw (74,742 / 45,795).
- Open: how depth and stencil are reset between the passes, and what the no-pixel-shader triangle does (PC draw log dl1).

### 12k. The crowd's second pass: rejected early instead of merged (2026-12-25; pes18_crowd_keep_depth, A/B 1004; UNTESTED)

- PC draw log dl1, the same in all 12 frames sampled: clear of all (depth 1, stencil 0); D4E4AE8D draws (dc 00708717: LESS + write, stencil ALWAYS / REPLACE, bit 0x10); resolve;
  a triangle with no pixel shader (dc 00700211: stencil EQUAL 1, every operation KEEP: it changes nothing); **clear flags 10: the depth alone**; the same FC22A4F1 draws (dc 00700217: LESS + write, stencil EQUAL 0x10); resolve.
- So the second pass rebuilds the depth the first one left. The change: that clear is not made, the second pass tests EQUAL and writes no depth. A shader that discards may then be depth-tested before it runs.
  The discard's threshold is the same in both shaders (c255.x 0x3F7F7F7F); the alpha test is off in both, checked per draw.
- Exact except where two kept cards have the same depth to the bit. Check on the console: the second pass' samples must add up to the stencil's pixels (107,649 in the frame of 12i).
- Guards: the first pass must start on a target just cleared; nothing may write the depth between; each second draw must read what the first pass' did, or the clear is made after all.
- Expected: at most ~2 ms of the pass' 2.28 ms. Cheaper to build than drawing once into two targets, which stays as the next step (~2.3 ms and a resolve).

### 12l. pes18_crowd_keep_depth on the PC (crowd2, 2026-12-25)

- First run (crowd1) crashed at the first crowd: ClearTargets reads the colour whatever it clears, and got a null pointer. Fixed in a4f180c7.
- crowd2: the match ran to its end (620 s). 19,726 second passes drawn on the first one's depth; 1,275 clears made after all, every one in the first seconds with the crowd; 0 partial, 0 with the depth
  touched between, 0 not from a cleared target. In all 18 frames logged every second-pass draw had dc 00700223 (EQUAL, no write). The crowd looks right in play.
- Still open: the ties (console census), the time saved, the emulator's picture.
- Shader loading is not the limit (user's question): sH, sW and sS had 0 shader compiles and 0 draws that waited for one, over the whole match.

### 12m. smooth9 (ce2b023d): the crowd's fix never ran in the emulator (2026-12-25)

- smooth9M: fixed_ctx rc 0, 0 magenta pixels in 30 pictures, edges as their neighbours. But not one pes18_crowd_keep_depth line: the change was never reached, so these pictures say nothing about it.
- Cause (from the code and the 98.9 % fast draws; to be confirmed by smooth10M's counters): the crowd was recognised on the full draw path only, and deko3d's fast path takes its draws first. The PC has no fast path.
- Now the vertex shader is looked up before the paths split, and the report also counts the times the change declines. A check in the emulator needs the counters, not only the pictures.

### 12n. smooth10 (3e1d4afd): the crowd's fix runs in the emulator, picture right (2026-12-25)

- fixed_ctx rc 0; 0 magenta pixels in 30 pictures. smooth10M: 1,673 second passes on the first one's depth, 128 clears made after all, 0 partial, 0 touched, 0 another state. PC crowd3: 19,270 / 1,131 / 0.
- Red between the spectators was looked at: it is the stadium's seats (runs without the change show the same, blue where the seats are blue).
- Next: sK on the console, fixed 1080, 4 s halves over 303, 433, 1003 (second pass left out, a measurement) and 1004 (this change), with the census near 620 s for the ties.

### 12o. sK (3e1d4afd, fixed 1080, 4 s halves; log renut_213, 2026-12-25)

| A/B | pairs in play | GPU off - on, mean | 95 % |
|---|---|---|---|
| 303 row hand-over | 7 | +0.54 ms | -0.31..+1.35 |
| 433 post hand-over | 7 | -0.36 ms | -0.96..+0.18 |
| **1003 second crowd pass left out** | 9 | **-2.01 ms** (fps 52.5 -> 58.0) | -2.56..-1.42 |
| 1004 kept depth | - | not measured: it was off | |

- **The second crowd pass costs 2.0 ms a frame in play**: the most that rejecting it early or drawing the crowd once can save.
- pes18_crowd_keep_depth ran for 918 passes, then turned itself off at 21:14:11 (704 s, a new scene): "drew 2 of 6 cards' draws". Likely cause: the comparison held SharedConstants::vertex_fetch_slots, the
  offsets of the HOST's copies, which move while the buffers are first copied. The pictures at 990-1040 s are therefore of the original method, not of the change.
- The two image swaps: still no proven saving (7 pairs each).

### 12p. The crowd's comparison read the draw before's viewport (2026-12-25)

- PC crowd4 (40dd8ca6): 15,466 second passes on the kept depth in play, then every one refused in the replay (4,935 clears made after all): "draw 1 of 6 differs: viewport[3] 832 / 720". The check ran before SetViewport, so
  g_bound held the draw's before it: the first draw of a pass was compared by whatever came before the pass, and a real change would have been seen a draw late. Now the draw's own ViewportState is compared.
- sK's stop ("2 of 6") was put down to the host copies' offsets (12o): a likely cause, not proven; the log now names the word.
- PC crowd5 (ce8e07a9, viewport fix): ran to the end, 19,801 second passes on the kept depth, 0 clears made after all, 0 draws that differed, the replay at the end included.
- smooth11 (5b13493c, from ce8e07a9): fixed_ctx rc 0. Emulator smooth11M: 1,801 second passes on the kept depth, 0 clears made after all, 0 draws that differed, 0 magenta in 29 pictures, crowd right. Next: sC on the console (1004 and 303, 4 s halves).

### 12q. sC (5b13493c, fixed 1080, 4 s halves; log renut_214, 2026-12-25): the kept depth saves about 1.6 ms, but ties exist

| A/B | pairs in play | GPU off - on | 95 % |
|---|---|---|---|
| **1004 kept depth** | 12 | mean +2.20, median +1.75 ms (one pair +8.97, a scene change; without it mean **+1.58**) | 0.97..2.12 without it |
| 303 row hand-over | 15 | +0.10 ms | -0.70..+0.78: no gain shown |

- 12,663 second passes on the kept depth, 0 clears made after all, 0 draws that differed. Pictures at 990-1025 s right to the eye.
- Census (4 frames at 760 s): FC22A4F1 runs its shader on 0.281 M pixels, D4E4AE8D (the same cards, not helped) on 2.643 M: **89 % fewer**.
- **NOT proven exact:** pass 2 counts 280,951 samples, the crowd covers 173,583 pixels (4C9BEF61): ~107,000 more, so cards with the same depth to the bit exist. Samples = shader runs in every draw, so the count may be
  taken before the discard (no depth or stencil write: early test). Then the extra may be the cards' transparent edges (harmless) or kept pixels (the last card wins instead of the first: a different picture).
  Next: count after the discard, by a stencil write in pass 2 (a measurement). Not to be kept as a default before that.
- Correction to 12q: the census of sC was taken in a 1280x720 scene (replay or cut-scene), not in open play at 1080: the 89 % and the ties are from there. The A/B's times are from play.
- smooth12 (e06c8480, `pes18_crowd_tie_test`: pass 2 in three turns, a frame each): fixed_ctx rc 0; PC crowd6 24,601 and emulator smooth12T 1,201 second passes, 0 clears made after all, 0 magenta in 30 pictures, crowd right. Next: sT on the console.

### 12r. sT (e06c8480, log renut_215, 2026-12-25): the ties counted; the stencil cannot break them cheaply

Census of 7 frames at 760 s, a 1280x720 scene (replay). "Covered" = 4C9BEF61's pixels.

| Turn of pass 2 | frames | shader runs | kept - covered |
|---|---|---|---|
| as it is (EQUAL, no writes) | 2 | 0.69-0.70 M | +11, 0 |
| stencil write that rejects nothing (count after the discard) | 2 | 9.51-9.55 M | 0, **+2** |
| only the first of equal depths draws | 3 | 9.47-9.56 M | 0, 0, 0 |

- **Solid ties are real but few here** (2 pixels of 688,162). So the kept depth is not strictly pixel-identical. sC's scene had ~107,000 extra in the plain turn, whose count may include transparent pixels: not settled, that scene did not come back.
- **Any stencil write in pass 2 loses the early rejection** (9.5 M runs, as many as pass 1): the tie-break is exact but saves nothing. Dropped.
- Next: both passes drawn once into two targets, LESS + write as the game's: the first of equal depths wins in both, so exact by construction, and it can save the whole pass (2.0 ms in play, 12o).
- In this replay each crowd pass runs its shader on 9.3 M pixels a frame at 1280x720 (0.8 M kept): the crowd weighs far more in replays than in play.
- User's request: L+R+ZR no longer opens the controller applet (26bfc879; play settings out/hw/play/pes18.toml, f8064377).

### 12s. pes18_crowd_merge (9b8b02f8, off, A/B 1005): both crowd passes as one draw with two outputs (2026-12-26)

- First pass drawn with the second's vertex shader and a pixel shader with both outputs (its text made at run time from D4E4AE8D's), into the
  target and an image of our own; the second pass left out when each of its draws reads what the first's did, the image swapped in.
  One LESS + write pass: the first of equal depths stays in both outputs, as in the game's own two passes.
- c13 (the fog, read by the second pass alone) is taken from the last second pass and compared when it comes. PC match crowd7: it moved 8 times
  in the whole match, so nearly every pass can merge. The PC itself never merges (deko3d only): there it runs as kept depth.

### 12t. Maxwell's tiled caching (sasrt_gpu_tiled_cache, A/B 102; sL2, e06c8480, fixed 1080, kept crowd depth, 4 s halves; M, 2026-12-26)

- 26 pairs in play: **slower by 1.27 ms** (95 % 0.66-2.05, median 0.81): on 18.78 ms 51.8 fps, off 17.50 ms 55.4 fps. No errors. **Stays off.**

### 12u. The merge in the emulator, and a dark crowd in the A/B's off half (2026-12-26)

- smooth13 (022aad96, from 9b8b02f8): fixed_ctx rc 0. Emulator smooth13Mg: 598 of 601 second passes merged, 3 as the game draws them, 0 magenta, crowd right.
- smooth13Mab (A/B 1004): in the OFF half (the game's own two passes) the crowd is dark, one colour: as if the second pass were rejected.
  smooth13Kab (kept depth alone, no merge): the same, so it is not the merge. On halves right in both. smooth8G (no crowd key) right.
- PC crowd9ab (A/B 1004): right in both halves: not the shared code. Left: the emulator or the deko3d path. Not seen in sC's six play pictures
  on the console (a quarter of the time off), which does not prove it: sM1 takes 20 pictures.

### 12v. Two more candidates (2026-12-26, not measured yet)
- **pes18_tonemap_branch (A/B 1006, f48c3c3c):** ps BE2F7EB3 (2.47 ms) works its edge smoothing out for every pixel, then
  selects by _616. The same formulas behind a branch: 174 -> 144 machine instructions with an edge, about 67 without
  (counted on the Switch's own variants, out/hw/perf/mxdis.py). pes18_tonemap_branch_verify works both ways out and paints
  a pixel that differs magenta. The gain depends on how many pixels have an edge: only the console tells.
- **pes18_depth_rows_handover (A/B 1007, written, not built):** depth resolves cost 1.02 ms in play. Per frame: the shadow
  map's (already handed over) and the scene depth's, 1280x832 -> 4021011C's first 720 rows, drawn because the heights
  differ. In the PC trace nothing samples it in a play frame; on the console (sL2) its first read came after 39,849
  resolves, in a replay. So: left in the target's image, drawn when sampled; a clear of the stencil alone does not end it.
- The replay-like frames (15 of 18 traced) resolve it twice with only a no-write draw between: the second is a repeat.

### 12w. sM1 (022aad96, 2026-12-26): the merged crowd on the console, fixed 1080, 4 s halves
- **1004 (merged / as the game draws it), 15 pairs in play:** GPU 17.02 against 18.91 ms: **1.90 ms saved** (95 % 0.92-2.59);
  57.4 against 52.2 fps.
- **1005 (merged / two passes on kept depth), 21 pairs:** 0.50 ms more saved (95 % 0.03-0.89). And exact by construction.
- 10,122 second passes drawn with the first, fog moved 9 times, 0 draws that differed, 0 error lines.
- 17 play pictures (every 4 s; the game's own drawing on about a quarter of the time): the crowd normal in all. The dark
  crowd of the emulator's off half was not seen here: the emulator's, most likely; its cause is not found.
- **Kept: pes18_crowd_merge is a default of the next candidate.** Still ~0.35 ms over 16.67, and more is needed for headroom.
- **Corrected before any run:** the next clear of the scene depth (flags 7F, with the 1280x720 colour target) covers 720 of its
  832 rows, so the image cannot be handed to the texture there and 53df6939 would have drawn every copy after all. Now a
  copy nothing has read when that clear comes is dropped; one read later than that is counted, logged as a warning and turns
  the switch off for the run. Right only while the log says "0 READ AFTER DROPPED".
- Pitch shader BE381856 read through: at most 10-20 of 308 instructions are the same for every pixel (~0.2 ms). Not now.

### 12x. sT0 (9abd1dd5, 2026-12-26): the effect's branch 2.75 ms SLOWER, and why
- **1006, 27 pairs in play:** on 20.03 ms 48.4 fps, off 17.28 ms 54.0 fps (95 % of the difference 2.04-3.42). Pictures right.
- **Cause: the shader ran unspecialised.** Its key's pipeline waits in QueueOrWait until PipelineShaderLoaded is told of the
  shader, which only the game's own shaders are; so the generic text (every conversion read at run time) was drawn all match.
  The log has only its generic variants (constants 901, 909), never the full set. The instruction counts were of the full set.
- **The merged crowd shader the same** (sM1's log: constant 901 only): its 1.90 ms is with a generic shader.
- Fixed: both tell PipelineShaderLoaded. To check in every run from now on: a "run-time variant" line with constants 926/950.

### 12y. smooth15 (c94548da) in the emulator: the depth copy still drawn in play
- 107 pictures right; the verify corner is magenta, nothing outside it: the effect's comparison does run, both ways equal.
- fixed_ctx_check rc 0. But play still draws one left-out depth resolve a frame ("other"): the next frame's first clear (flags F,
  colour alone) binds the depth target and draws it before the depth's own clear (7F) can drop it. No draw between the resolve
  and that clear writes depth or stencil (trace, frame 96026).
- Fixed: that clear leaves the depth unbound. New log line with the target's size and the counts.

### 12z. smooth16 (dfcc1a30) in the emulator: 110 pictures right, the shaders specialised, the wrong path tested
- ctx rc 0; 0 magenta outside the corner; the merged crowd's and the effect's variants now carry constants 903/926/950.
- The depth copy still drawn: under pes18_play_height_auto_docked play makes its targets anew at 1280x720, so the copy is of the
  whole target and the stencil's clear drew it. At fixed 1080 (the Switch's test) the target keeps the 1280x832 the cinematics
  grew it to. ryuDf = the same check at fixed 1080. The 1280x720 case covered in the code too (next build).

### 13a. smooth16Df and sT1 (dfcc1a30, fixed 1080, 4 s halves, 2026-12-26)
- Emulator at fixed 1080: 113 pictures right; every scene depth copy of play dropped unread (2400 of 2400 clears), 0 read after.
- **1007, the scene depth's copy left out: 1.57 ms saved** (13 pairs in play, median 1.43, 95 % 0.53-2.67): on 15.77 ms 57.9 fps, off
  17.34 ms 56.0 fps. On the Switch 10343 dropped, 2604 drawn when sampled (replays), 0 read after dropped. **Kept.**
- **1006, the effect's branch, now specialised (variants with 903/926/950 in the log): nothing** (12 pairs, -0.04 ms, 95 %
  -1.01..0.72). Not kept: stays off.
- Eight pictures right (play, celebration, replays with the blur). 0 error lines. 7dc199de / f8064377 restored.
- No full-size copy is left in play's census: 1x1, 640x360, 128x128 a frame.

### 13b. smooth17 (bfec0688) in the emulator, automatic height
- ctx rc 0, 107 pictures right, 0 errors. Play's 1280x720 depth target: the copy takes the image at the whole clear (425 of 425 in
  10 s, 0 drawn after all). So the saving should hold under the automatic height as well; not measured on the Switch yet.
- Running: sC1 (all kept changes, nothing switched, clean) and sQ (the same with the GPU profile), smooth16, fixed 1080.

### 13c. sC1: every kept change together, clean, fixed 1080 (dfcc1a30; sQ = the same with the profile; 2026-12-26)
| Run | fps in play | 1 % / 0.1 % low | ms 50/90/99/99.9 | lost refreshes a min | windows with none | GPU | input |
|---|---|---|---|---|---|---|---|
| sN (dcd71f05, before) | 52.52 | 34.4 / 32.5 | 20.12 / 24.38 / 27.88 / 30.12 | 450 | 0 of 16 | 19.0 ms | 50.6 ms |
| **sC1** | **59.65** | 35.8 / 33.7 | 17.38 / 22.38 / 26.38 / 28.38 | **21.5** | 8 of 17 | **15.4 ms** | 26.6 ms |
| sQ (profiled) | 59.16 | 35.4 / 31.9 | 17.38 / 22.62 / 26.38 / 28.88 | 49.5 | 9 of 20 | 15.2 ms | 29.1 ms |
(cmp60.py FROM=690: without it 11.2 ms, menus counted in.) CPU 1020, GPU 768, memory 1600. 7dc199de / f8064377 restored.
- Profile, play at 1080 (15.39 ms): pitch BE381856 3.50, resolves 2.02, effect BE2F7EB3 2.22, merged crowd 1.70, present 0.89,
  9FD7754E 0.75, player atlas 0.54 + 0.37, shadow map 0.53, 5608A32B 0.38, 4C9BEF61 0.34, depth resolves 0.28.
- A full-size copy a frame is forced by a draw that writes nothing: vs 9288EE90, no pixel shader, dc 00700211 (no Z, stencil EQUAL,
  every operation KEEP), between the crowd's passes. Next: leave it out; the merged crowd's swap then gives that image away.

### 13d. sR (dfcc1a30): the copies NOT split (my toml lacked sasrt_gpu_diag_profile_vs)
- Resolves 2.10 ms of 15.88 at 1080 play, under one label. What it does show: the empty full-screen draw forces one full-size copy
  in every frame of play (598 of 598), and is the only draw that does. To repeat as sR2 with the missing key.

### 13e. pes18_crowd_image on the Switch (b0b1fe3b): nothing saved, because it never acted (sT2, sR2)
- sT2, A/B 1008: 28 pairs, off-on -0.24 ms (median 0.00, 95 % -0.73..0.12). "0 images given, 0 copied after all" though every empty draw
  was left out: the emulator had 965 given, but at AUTOMATIC height (1280x720 target). At fixed 1080 the target has 832 rows, and
  pes18_crowd_keep_depth's own clear of the rows under the picture bound the colour target: the copy made there. The clear now binds
  the depth alone. Lesson: check at fixed 1080 (ryuCf), the Switch's own route.
- sR2 (copies split, 15.73 ms): HDR scene 1280x720 f78 0.57 ms (1.1 a frame), 1280x832 f20 0.56 ms (2.1), 128x3328 0.21, 640x360 0.13;
  depth clears 0.14 + 0.14. All full-size ones are first left out, then drawn after all; by whom is not known for the HDR one and one of
  the 832 ones: "[pes18 forced]" added (pes18_diag_handover_writers), return addresses for addr2line.
- sR2 clean numbers (profiled): 59.81 fps, 12 lost refreshes a minute, 9 of 19 windows with none.

### 13f. Who forces the other full-size copies (emulator, 9a330b45, "[pes18 forced]")
- HDR scene 4012D0A8 -> 40210618: `ClearTargets`' EDRAM aliases. The next frame's first clear (4012CF04, 1280x832) is made in the HDR target
  too (same EDRAM base), bound as for a draw: the resolve copied out, then overwritten whole. The HDR target's own clear does the same to
  4012CF04 (720 of 832 rows). New `pes18_alias_clear_takes` (A/B 1009): the texture takes the image; the rows left out are drawn back.
- The emulator does not hand the 1280x832 target over with its settings: the crowd's image (1008) at fixed 1080 can only be counted on the Switch.

### 13g. sT2b (9a330b45, A/B 1008 with the depth-only clear): acts, too small to measure
- 6714 images given, 0 copied after all, 0 errors, pictures right. Off-on -0.10 ms mean, 0.19 median (20 pairs, 95 % -0.95..0.62): the
  expected ~0.28 ms is under this match's noise. To be judged by the split profile (sR3 against sR2) instead.
- "[pes18 forced]" on the Switch: the HDR scene and 40210B14 (from the 1280x832 target) are forced by ClearTargets' EDRAM aliases, as in 13f.

### 13h. pes18_alias_clear_takes in the emulator (4d6020e3); the black radar
- Fixed 1080 (Af, Af2, B2) and automatic height (Ac): no full-size copy forced any more, ~24,000-31,000 images given a run, 0 lost, 0 errors,
  0 magenta. Pictures right but for Af's radar.
- **Black radar (open, not from 1008/1009):** the HUD texture of the radar and name-plate icons without its transparency, for the whole
  match. 1 of 4 runs with 1009 on; the same in smooth13Mab and smooth13M5b, before either change. 3 of 42 emulator runs kept; in none of
  the Switch's or the PC's pictures (`out/hw/perf/radar.py`, 6083 pictures). Magenta.py cannot see it: run radar.py after each run too.

### 13i. sT3, sR3 (4d6020e3): the full-size copies are gone
- sT3, A/B 1009: off-on **0.68 ms** (median 0.97, 35 pairs, 95 % -0.06..1.38: likely, not proven by this match alone); 40,801 images given,
  0 lost, 0 errors, pictures right, no black radar.
- sR3 (copies split; 1008 and 1009 on) against sR2: HDR scene 0.57 -> 0, 1280x832 0.56 -> 0, the rows drawn back +0.12 (0.09 -> 0.21):
  **about 1.0 ms of copies a frame less**. Pure 1080 play 14.41 ms (sQ 15.39, sR 15.88). **Kept, both.**
- sR3's play: **59.97 fps, 1.7 lost refreshes a minute, 16 of 21 windows with none**, longest frame 35 ms, input 24.0 ms (profiled run;
  sR2 59.81, 12.0, 9 of 19). To be repeated clean: sC2, sC3.
- Left at 1080: pitch 3.28, crowd 2.20, effect 2.14, present 0.88, 128x3328 atlas copies 0.30, clears of the scene depth 0.32, edges 0.21.

### 13j. sC2, sC3: the result repeats, clean (4d6020e3, every kept change, fixed 1080)
| Run | fps in play | 1 % / 0.1 % low | lost refreshes a min | windows with none | longest | GPU | input |
|---|---|---|---|---|---|---|---|
| sC1 (before 13e-13i) | 59.65 | 35.8 / 33.7 | 21.5 | 8/17 | 55 ms | 15.4 | 26.6 |
| **sC2** | **59.91** | 37.1 / 35.4 | **3.6** | 11/15 | 32 ms | 14.7 | 24.2 |
| **sC3** | **59.92** | 36.5 / 34.3 | **4.7** | 17/23 | 49 ms | 14.6 | 23.2 |
- What is still lost (`perf/losers.py`): in pure play 1-4 at a time where the GPU's 99th is 16.6-17.9 ms; and one hitch of 50-60 ms at the
  cuts between replay (720) and play (1080): the targets are made anew. Windows with such a cut are NOT in the table (mixed windows); their
  large counts (20-44) are mostly the 30 fps part of the window, not losses.
- Next: sV1 (replays at 1080 as well: no height switch), sU1 (a substitution on the Switch, pictures).
- Substitution in the emulator (subst3): Game Plan, portraits, the bench scene and the card right with the write-back off; one black picture at
  the cut back to play (single black pictures at cuts are in other runs too).

### 13k. sV1: replays at 1080 (no height switch) - not kept; defaults set
- Replays and cuts at 1080: 26.5 fps (worst 22.2), GPU 32.7 ms: they do not hold 30. **Replays stay at 720** (the user, 2026-12-26: acceptable if
  the transitions are smooth). Play itself as in sC2/sC3: 59.94 fps, 4.0 lost refreshes a minute.
- The render thread's longest frame at a cut: 50-80 ms at 720/1080, 25 ms with no height switch: the other height's targets are made anew (they go
  after 300 idle frames). To be tested: `sasrt_retire_idle_targets_frames = 7200` (sW1).
- In steady play (sC2, sC3, sR3) no refresh was lost in windows under 14 ms of GPU, 5 of 30 windows at 14-15, 11 of 18 at 15-16. To be tested:
  `pes18_pacing_margin_ms = 12` (sW1).
- a5e245f5: every kept change on by default (writeback off, row alias, post hand-over, crowd, clears, stage priority 0x2B, small reads cached).
- From here (the user): changes batched in one build, one match for several switches, full repeats only for the final validation.

### 13l. sU1 (4d6020e3): a substitution on the Switch, write-back off - pictures right
- START, Game Plan, a substitution, its card at the next stop, a goal, the celebration, close-ups and replays; 63 pictures, 0 errors, no black
  radar. Kits, names, numbers, crests, portraits and the card right. **`pes18_writeback_screen_images = false` kept** (13.3's open check closed).
- The protected profile pgo-inplace: checksum ab114eb7 as before.

### 13m. sW1 (4d6020e3): margin 12 ms and both target sets kept - neither kept; the PC check
- `pes18_pacing_margin_ms = 12`: 59.98 fps, 1.7 lost refreshes a minute, but a lighter match (GPU 14.2, 2 windows over 15 ms). At equal load
  (GPU 14-15 ms) 6 of 12 windows lost some, against 10 of 36 at 8 ms: no proof of a gain; input +2 ms. **Stays at 8.**
- `sasrt_retire_idle_targets_frames = 7200`: longest frame at a cut 52 ms (median) against 55-56, the render thread 45 against 50-59: noise-sized.
  sV1, with no height switch at all, had 62 ms: the cut's long frame is mostly the new scene, not the switch. **Stays at 300.**
- PC build 3db17e91 with nothing set (the new defaults): a match with a goal and replays, 148 pictures, 0 errors, pictures right.
- The training build (s60gen) starts and plays in the emulator, 0 errors.

### 13n. The final build's profile (pgo-inplace-s60) and a mistake on the way
- The training build (s60gen, a5e245f5) was made in app/out/switch-pgo-gen-cg, the codegen experiment's folder. build_switch.bat passes CMAKE_EXTRA to
  a NEW folder only, so it kept pgo-inplace-cg as its path; and app/generated's restored files are older than that folder's objects, so ninja did not
  compile them again: the 402 game-code files were the experiment's (all 402 differ). **The training holds for the renderer and the SDK, not for the
  game code.** The first merge was added into pgo-inplace-cg; that folder was made again from its own stream (out/hw/cg2/streams).
- pgo-inplace-s60 = pgo-inplace's files for the game code (417: renut_recomp, banjo_hot shards; the same code since that training) + today's for the
  other 426; one summary over all. Counts of unchanged files: today's 1.5-1.7 times the old ones (a longer match).
- pgo-inplace (protected): checksum ab114eb7, untouched.
- The final build: `out/regen/build_final_s60.bat` (sets the path with cmake first and checks build.ninja).
- The video output's pauses (section 2) in this round's matches, left out of cmp60's play windows: sC2 1 window, sR3 3, sC3 / sV1 / sU1 / sW1 none.

### 13o. The final build: smooth21, NRO c4c40081 (a5e245f5's code, pgo-inplace-s60)
- fixed_ctx_check rc 0; pgo_profile_check: textures, draw, queued 0 functions without a profile, 0 changed (smooth20: draw.cpp 48 / 21).
- Emulator at fixed 1080 (final21): 109 pictures, 0 errors, 0 magenta, no black radar.
- Final docked matches: v1 (new, its own defaults), vA (7dc199de, sA's toml), v2 (new).

### 13p. Final docked matches (2026-12-26, clean; CPU 1020 / GPU 768 / memory 1600)
| Run | Build | Lines in play | fps in play | Lost refreshes/min | Windows with none | GPU ms | Input to display | Longest in play |
|---|---|---|---|---|---|---|---|---|
| v1 | smooth21 c4c40081 | 1080 fixed | 59.99 | 1.2 | 20/24 | 13.8 | 21.8 ms | 30 ms |
| vA | 7dc199de | 900, then 810 | 59.97 | 1.4 | 15/17 | 12.3 | 24.0 ms | 39 ms |
| v2 | smooth21 c4c40081 | 1080 fixed | 59.86 | 8.1 | 15/20 | 14.5 | 23.6 ms | 34 ms |
- 0 error lines in all three; 7dc199de / f8064377 restored (hashes read back). Play windows only: windows holding a cut or a video-output pause are not in the table.
- v2: 20 of its losses are one window (763 s, GPU mean 17.05 ms, longest 28 ms): over the 16.7 ms budget. **1080 is not held in the heaviest moments.**
- Cuts: one frame of 48-58 ms, both builds' known behaviour.
- Video output pauses (display service's queue call 124-294 ms) in all three, 7dc199de too. Whether the TV was on is not known.
- 103 ms (v1, 943 s) and 146 ms (v2, 843 s) without a display wait: in mixed windows, not explained.
- The green/blue shards in final21's last picture: the game's replay wipe; the same in pcfinal (524 s) and on the Switch (sU1 q983).

### 13q. Handheld 720p, one match (2026-12-26): h1, smooth21 c4c40081, stock clocks, on battery
- CPU 1020 / GPU 460.8 / memory 1600: `pes18_handheld_ram_1600` takes effect.
- Play (26 windows): 60.00 fps, 0.2 lost refreshes/min, 25 of 26 windows with none, longest 28 ms, GPU 9.5 ms (99th 10.1), input to display 23.5 ms.
- 30 fps scenes: 30.0 fps. Longest frame of the match part 63 ms, at a cut. No display-service pause. 0 error lines.
- One match, day / fine, fixed teams; night rain in handheld not run with this build (12-24: 14.7-14.9 ms GPU at 460/1600 before this branch's savings).
- 7dc199de / f8064377 restored (hashes read back). sys-clk file c2fc0748, untouched.
- For use: NRO c4c40081 + the play toml with `pes18_play_height_auto_docked = false`. Not on the card, not promoted: the user's word.

### 13r. Installed (2026-12-26, the user's word)
- On the card: NRO c4c40081 (out/hw/smooth21) + out/hw/play_s60/pes18.toml (ae93e075: as f8064377 with `pes18_play_height_auto_docked = false`); both hashes read back.
- Rollback: 7dc199de (out/hw/staged_v0.91.1_7dc199de) + out/hw/play/pes18.toml (f8064377). Stable slot: still 65361878. No tag, nothing pushed.

### 14. v0.98.0, the controller phase (2026-12-26): no loss of speed
c1 (1ce231b2, commit 986a318e) against v2 (c4c40081): 59.86 / 59.88 fps in play, GPU 10.5 / 11.1 ms, 6.3 / 7.0 lost refreshes a minute (cmp60.py). Table and
limits: docs/controller-integration-report.md, section 6. The tuning was not retrained: 0 functions changed since the profile.
