# PES18-NX bottleneck report (Phase 5), 2026-12-18

Build under test: `eight-players` at 4077e006 (Ultimate Base 14672d47) + 10779e1e; Switch OLED, docked 1080, stock clocks
(CPU 1020 / GPU 768 / memory 1600 MHz, read back from the profile's clock line), configuration B (core 3: command stage
and Audio Worker only). **M** = measured on the console, **P** = measured on the PC, **E** = estimate. No optimisation in
this report has been started: the directive holds broad performance work until the independently researched references
arrive. Sources: out/hw/prof_stock (2026-12-14, old build, per-pass GPU profile), out/hw/cores_A/B/C (2026-12-14),
out/hw/base767_d1..d3 and fix767_d1 (2026-12-18, this build), docs/pes18-progress.md, docs/pes18-campaign.md.

## Where the frame goes

| Scene (docked 1080) | Frame rate | GPU ms a frame | Render thread ms | Target | Gap | Limiter |
|---|---|---|---|---|---|---|
| Open play, this build (d3, 340-510 s, one stadium) | 49-53 fps **M** | 16-19 **M** | 4-5.5 **M** | 60 (16.7 ms) | GPU 0-2.3 ms over | GPU |
| Open play, old build (B, 2026-12-14, another stadium) | 39.3 fps **M** | 23.7 **M** | 9.2 **M** | 60 | | GPU |
| Replays / close-ups, this build | 21-23 fps **M** | 39-41 **M** | 9-13 **M** | 30 (33.3 ms) | GPU 6-8 ms over | GPU |
| Replay viewer, old build (wide camera) | ~10.4 fps **M** | 95.9 **M** | | 30 | | GPU |
| Menus | 54-60 fps **M** | 9-10 **M** | 7-8 **M** | 60 | | small hitches |
| Handheld 720 (old build, 2026-12-13) | 55-67 fps windows **M** | | | 60 | | CPU in part (job workers 50-75 %) |

The open-play numbers for the two builds are not a controlled A/B (other stadium, teams and cameras: d3 draws 180-290 a
frame, B 300-440). A fixed-stadium pair is the first item of the next console session.

## Bottlenecks

| ID | Subsystem | Priority | Source location | Reproduction | Measured cost | Frequency | Evidence | Root cause | Dependencies | Previous experiments | Implementation (proposed) | Potential improvements | Estimated benefit | Risks | Confidence |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| B1 | GPU, replays and close-ups | P1 | Renut draw path; game's replay render mode (state machine sub_83A17958) | any replay; route_matchtab2 + a goal | GPU 39-41 ms **M** (this build), 95.9 ms in the viewer **M** (old) against 33.3 | every replay, celebration, walk-out | per-pass profile (prof_stock): main pass 43.8 ms (178 draws), 1080 pass 23.5 ms (216 draws), 1024x1024 shadow map 3.8 ms (484 draws, none in play), resolves + mips 16.7 ms | the game's heavier replay mode: closer cameras, shadow map, denser grass shading (11.7 M grass px a frame vs 1.2 M in play) | B2, B3, B4 | game state 60/30 holds these at 30 (console-verified); pes18_cinematic_fps | per-shader profile of a replay on this build; then B2-B4 | grass shader cuts, mip/resolve savings, shadow-map cost | 6-15 ms **E** | picture changes if any shader edit is not exact | medium |
| B2 | GPU, the crowd D4E4AE8D / FC22A4F1 | P1 | the two pixel shaders (out/deko3d_shaders/glsl_opt) | play and replays | ~32 % of a replay frame **M** (old shader split); ~5.7 ms play / ~35 ms replay **E** from that share | every frame with grass | shader split; both discard on the blade texture (own clip + alpha test) | fill: alpha-tested shells over the whole pitch, early depth impossible where they write depth | B1 | renut_early_depth_shaders not applicable (discard); zcull, colour/depth compression already on | uam disassembly; instruction and register cuts; sampler specialisation; exact-only | fewer ALU / texture ops a pixel | 2-10 ms in replays **E** | visual drift if inexact; must pass difftest | medium |
| B3 | GPU, host mip generation | P2 | textures.cpp UpdateResolveMipsLocked / FlushResolveMipsLocked | play and replays | 3.6 ms play / 7.1-7.4 ms replays **M** (old) | every frame | per-pass profile | levels made on the host for resolve destinations the game samples with mips | B1 | banjo_renut_lazy_resolve_mips (on) | census of the levels actually sampled; skip levels no draw reads | levels made only where sampled | up to 3.6 / 7.1 ms **E** | a level sampled later must still exist (pixel-identical check) | medium |
| B4 | GPU, colour and depth resolves | P2 | draw.cpp resolve path, SSASR dirty rects (port 462) | play and replays | 3.6 + 1.0 ms play, 8.6 ms replays **M** (old) | every frame | per-pass profile; port 462 acting (169 M px partial copies in 10 min) | copies of the 1280x832 EDRAM surface's regions the game resolves | | hand-over of whole destinations (scaled ones refused today) | hand-over of more destinations, partial-surface hand-over | fewer copies | 1-5 ms **E** | render-target equality must hold | medium |
| B5 | GPU, open play remainder | P1 | main 3D pass 1920x1248 (10.2 ms old **M**) and 1080 pass (6.1 ms old **M**) | open play | GPU 16-19 ms **M** this build; needs 16.7 or less for 60 | every frame | profile lines; Swap's frames-ahead limit 59 waits a second (the game thread waits ~95 %) | GPU-bound at stock clocks after the sync's GPU gains | B2-B4 | 1248-row trace: rows past 720 never rasterized (closed, no gain) | per-pass profile on this build at a fixed stadium | B2-B4 savings in play | reaching 60 in open play **E** | as B2-B4 | medium |
| B6 | Hitches, encoder write-back stalls | P1 | draw.cpp ReadBackResolveImageLocked (pes18_resolve_reinterpret_readback) | match load, kits, substitution cards | single stalls of 281, 554 and 2,019 ms **M** (fix767_d1) | a few a match | "[pes18 writeback] N done in" lines | each write-back waits for the GPU (SubmitAndWaitLocked) on the render thread | | rate rule, per-frame cut-offs (2026-12-13) | an asynchronous write-back (readback queued, copied into guest memory when its fence passes, game reads gated by the existing Pes18RecentWriteBack wait) | no multi-frame stall | removes 0.3-2 s hitches **E** | the game must not read the memory before the copy lands (the kit loader writes it soon after) | medium-low |
| B7 | CPU, three JobGraph workers | P2 | game code (hot bulk list localized_bulk.txt) | open play | 9.6 ms a frame each, 36 % of a core **M** (old) | every frame | profile | real FP/vector work (no polling, 0 yields) | | hot batch (581 functions localized) | fresh stock bulk list from out/hw/prof_stock; memory predictor rules from PC recordings (recorder build, input_script_reads_per_s 55.7 measured) | worker time | 10-20 % of worker time **E** | exact copies + guard | medium |
| B8 | CPU, CRI ADX2 sound thread 83B94D88 | P2 | CRI Atom 2.12 per-voice update loop | always | ~50 % of a core **M** (old), time-based | always | profile | the middleware's own update loop | four-core (B config keeps it off core 3) | pes18_cri_system_core: C (CRI on core 3) was worse (core 3 load 29 %, peaks 108 %) | per-voice update natives | half a core freed | up to 0.5 core **E** | audio correctness; needs audio census | low-medium |
| B9 | CPU ceiling at 60 fps | P2 | whole process | open play at 60 | 2.39 of 3 cores at 38 fps **M**; scaled to 60 fps ~3.3 cores **E** | | profile | CPU work grows with frame rate | B7, B8, four-core B | config B measured best of A/B/C | as B7/B8 | | CPU cap ~54-55 fps **E** if the GPU were free | | medium |
| B10 | Free kicks / set pieces | P3 | | free kick | 66.6 ms frames **M** (old) | each set piece | old profile | not profiled on this build | B1 | | deterministic set-piece profile | | 30 fps target is allowed there | | low |
| B11 | Shader compiles at run time | P3 | banjo_renut_deko3d.cpp (uam thread) | first sight of a pipeline | 111 compiles, avg 549 ms each, in run d1 **M** (cache from Ryujinx's list) | first run after a package change | "uam N compiles" lines | the DKSH cache lacks console-only variants | | DKSH cache 767 (3,547 variants) + the grown card cache | ship the grown cache; predictor (deko3d_variant_predict.py) | no compile hitches | removes compile stalls **E** | none (cache only) | high |
| B12 | Tooling, sys-autopilot drops | P3 | sys-autopilot 1.5.0 | any console run | resets in d2 post, d3 at 553 s, and earlier runs **M** | ~1 per 20-40 min | driver records; game alive each time | the sysmodule resets its sockets | | stop-and-check rule works | retry layer in the step tool (done for post), shorter transfers | | test reliability | | high |

## Stability (this build, docked, stock)

Five console runs on 2026-12-18 (about 55 minutes of game time): no 0xD401 fallback line, 0 foreign blocks in the
guest window, no freeze, no crash; audio 0 underruns. One connectivity drop with the game alive. Not yet a long-run
proof: a full-match soak and handheld runs are still to do.

## Not bottlenecks (closed)

- Main pass 1248 rows: the extra rows are never rasterized (rg4 run, 0 draws past row 720).
- Yields / lock contention: 0 yields and 0 short sleeps on the busy threads in play.
- Run-ahead, trail, prefetch-ahead helpers: PES has no rules, so they are idle (no cost, no gain).

## Post-sync breakdown (2026-12-19; stock clocks, docked 1080; all **M**)

Sources: console runs out/hw/ab2_k1 (kick copies on, the shipping setting) and ab2_k0 (off), NRO 767kc (35c87af3), the
same match route (route5), renut_gpu_profile = 10 (per-pass GPU timer queries, 10 s windows) and rex_profile.log
(per-thread CPU, 10 s windows). Play = windows at 12-26 ms GPU / >= 40 fps, replay = >= 26 ms GPU / < 30 fps; medians
over the windows (k1 / k0). Parsers: the per-pass and per-thread scripts in this session (block medians, so the pass
rows do not add exactly to the total).

### GPU per pass

| Pass | Play k1 / k0 ms | Replay and cinematics k1 / k0 ms |
|---|---|---|
| Frame total (median; range) | **19.9 / 18.8** (16.1-25.6) against 16.7 | **53.7 / 58.2** (28.2-111) against 33.3 |
| Main 3D, 1920x1080 colour+depth | 5.8 / 5.7 (82-84 draws) | 11.3 / 12.2 (109-125 draws) |
| 1920x1248 colour+depth (the EDRAM-shaped pass) | 3.5 / 3.5 (141 draws) | 14.8 / 11.3 (100-131 draws) |
| Colour resolves | 3.5 / 3.3 | 8.1 / 9.9 |
| Host mip levels of resolve destinations | 3.3 / 3.0 | 6.9 / 8.4 |
| Depth resolves | 1.0 / 1.0 | 1.1 / 1.1 |
| 960x540 colour (half-res post) | 0.9 / 0.9 | 3.1 / 4.9 |
| Present and overlays | 0.8 / 0.8 | 0.7 / 0.7 |
| Tall shadow/atlas 192x4992 | 0.5 / 0.2 | <0.1 |
| 1920x1248 / 1080 colour-only | <0.1 | 1.3-2.4 |
| 1024x1024 depth (shadow map) | 0 | 0.6-0.9 (58-103 draws) |

In play the copies (colour + depth resolves + host mips) are **7.3-7.8 ms, ~39 % of the GPU frame**, more than the
main 3D pass; the 60 fps gap is 2.1-3.2 ms. In replays both 3D passes double and the copies grow to ~16-19 ms.

### CPU per thread (share of one core; play at 48.9 / 49.5 fps, replay at 22.9 / 18.5 fps)

| Thread | Play k1 / k0 | Replay k1 / k0 | ms a frame in play (k1, E from share / fps) |
|---|---|---|---|
| JobGraph workers (3, together) | 113.6 / 121.8 % | 52.2 / 56.7 % | ~7.7 each |
| Main XThread (game thread) | 32.3 / 33.1 % | 20.7 / 21.7 % | ~6.6 (the rest of its frame waits on Swap's frames-ahead limit) |
| CRI ADX2 sound (XT@83B94D88) | 31.7 / 35.0 % | 32.8 / 32.4 % | time-based, not per frame |
| renut render | 24.3 / 23.4 % | 15.9 / 17.1 % | ~5.0 |
| GD::CMD_EXECUTE | 9.3 % | 5.6 % | ~1.9 |
| renut stage (core 3) | 5.1 % | 3.2 % | |
| uam compile | 3.2 % | 8.0 % | compiles of variants missing from the cache (B11) |
| Process total | 237 / 252 % of 400 | 156 / 162 % | core 3 idle 46.6 % in play |

**Corrected 2026-12-19 (the user's question):** the game's threads are pinned to cores 0-2 (mask 0x7; the process
holds four cores, mask 0xF). Summed by each thread's own affinity mask, the threads on cores 0-2 use **229 / 243 % of
300** in play at 48.9 / 49.5 fps (CRI sound 32 / 35 %, the rest 197 / 208 %, about 2.0-2.1 cores); the threads on core 3
use 8 %. Scaled to 60 fps (**E**, linear in frames; the sound thread is time-based and stays): **274 / 288 % of 300**,
91-96 % of three cores. The earlier figure here (185-200 %, from the process total minus core 3's busy share) was wrong:
core 3's busy share is mostly the system's own work, not this process's. So at 60 fps the CPU is the next wall after the
GPU, with ~4-9 % of three cores to spare and less for eight players. Play is GPU-bound today (B5); replays too.

### What this changes in the table above
- B3 + B4 (copies and host mips) are the largest single GPU item in play, not P2: 7.3-7.8 ms **M** against a 2.1-3.2 ms
  gap. Raised to P1, still under the directive's hold on broad optimisation.
- The kick stream copies (lineup fix) cost the game thread ~1.9 % and do not move the GPU numbers beyond run-to-run
  spread (campaign doc, 2026-12-19 A/B).

### Clarifications (2026-12-19, the user's questions)

**pes18_gpu_mips_direct** (A/B 701, 901 since the 987 sync, -1.46 ms of GPU a frame on the console, 2026-12-12) is on in ab2_k0 / ab2_k1: its
default is true (app/src/renut_engine/gpu/render/textures.cpp) and neither pes18_kc0.toml / pes18_kc1.toml nor
app/pes18_switch_defaults.toml sets it. The pre-sync stable build (224c1de7) has it on too.

**Where the old 27.1 ms gameplay / 95.9 ms replay-viewer frames went.** A controlled pre-sync run (out/hw/presync,
2026-12-19: the stable 224c1de7 NRO, the same toml and route as ab2_k0, its own DKSH cache; the run ended on a
sys-autopilot reset at 690 s with the game alive at 43 fps, then the checked close; card restored, no save written):

| Play, frame-weighted means | pre-sync 224c1de7 | post-sync ab2_k0 | difference |
|---|---|---|---|
| Frame rate (median of 10 s windows) | 42.6 fps | 49.8 fps | +7.2 |
| GPU ms a frame | 21.71 | 19.22 | -2.49 |
| Main 3D 1920x1080 colour+depth | 7.14 (82 draws) | 5.74 (82) | -1.40 |
| Colour resolves | 4.47 | 3.33 | -1.14 |
| 1920x1248 colour+depth | 3.79 (145) | 3.91 (141) | +0.12 |
| Host mips / depth resolves | 3.06 / 0.98 | 3.02 / 0.99 | 0 |
| 960x540 post / present / tall targets | 0.92 / 0.75 / 0.46 | 0.93 / 0.77 / 0.35 | 0 |

The sync (4077e006) is worth ~2.5 ms of GPU a frame in play on this route: the main 3D pass and the colour resolves.
The rest of the drop from 27.1 ms is the scene: the old profile (out/hw/prof_stock, 6b1b5959, another route and
stadium, 300-440 draws) spent 10.2 ms in the 1248-row pass, which takes 3.8 ms here with either build. The pre-sync run
played other teams (UNI v KNH at 34:23 on its last screenshot) at a similar draw count (82 / 145), so the pair is
controlled for build and route, not exactly for teams. Replay windows are not comparable between runs (which replays
happen, and their cameras, decide them: pre-sync 40.8 ms median, post-sync 53.7-58.2 ms); the 95.9 ms figure was the
manual replay viewer's wide camera, not reached by this route.

**The remaining ~2.5 ms in play** (19.67 ms in ab2_k1 = main 5.78 + 1248 pass 3.78 + copies 7.61 + 2.50): half-size
post pass 960x540 0.93, present and overlays 0.76, the tall targets 192x4992 colour+depth 0.41 (20 draws) and 96x2496
0.22 (both shadow-cascade / atlas shaped), 1x1 / small passes 0.18.

### Core 3 (the user: all four cores are allowed when the launch permits it without starving the system)

- **Why 0x7.** The launch already grants four cores: the forwarder's NPDM (sdmc:/atmosphere/contents/05E2F6C0909FB000/
  exefs/main.npdm, in place in every run's log) allows CPU 0-3, and the profile reads "process cores 4 (mask 0xF)". The
  game threads stay on 0-2 by PES18-NX's own setting, not the environment: banjo_system_core = 1 (SDK
  threading_switch.cpp; the kc / presync tomls set it, the shipped default is 1 as well): audio, the XMA decoder, the
  XAudio mixer and shader compiles pinned to core 3, every other thread on 0-2. banjo_system_core = 2 (already
  implemented) lets the other threads use core 3 too; 0 leaves core 3 to the system.
- **What runs on core 3 now (play, ab2_k1):** this process's threads 8 % of the core (renut stage 5.1 %, the Audio Worker
  1.4 %, the audio output thread 1.3 %, the mixer); core 3 is 46.6 % idle (median; 47.7 % pre-sync), so the system's own
  services (Horizon, sysmodules including sys-autopilot) use ~45 %.
- **Earlier evidence (2026-12-14, old build):** C (CRI's sound thread on core 3, pes18_cri_system_core = true) left core 3
  32.5 % idle in median and **5.7 % at its worst window** (cores_C), against B's 49.7 / 39.6 %: the system close to
  starved, and B kept as the default.
- **Viability.** Core 3 has ~0.45 of a core idle. Moving CRI there (32-38 % of a core, time-based) would leave ~10 % idle
  and was measured to dip near 0: not viable without a starvation guard. Expanding the 0x3B-priority game threads to
  four cores (banjo_system_core = 2) is the better candidate: Horizon's services on core 3 are expected (**E**, not measured here) to run at higher priority and
  preempt them, so the services keep their time and the workers take only idle time (~+45 % of a core, a ceiling of
  ~345 % against the 274-288 % projected at 60 fps). Its risks: a JobGraph job preempted on core 3 holds up its frame
  (the graph waits for its slowest job), and the render thread / stage must stay off it. The test: banjo_system_core 2
  against 1 on the same route, with core 3's idle minimum, sys-autopilot's resets, audio gaps and the frame-time 1 %
  lows as the pass criteria. Not started: it is optimisation, held until the visual checks are done.

## Post-sync 987 (ports 949-987, 2026-12-19; console, docked 1080, stock clocks; **M** unless marked)

Build: out/hw/test/pes18_987.nro (2777ffc7, md5 e53056c5), launched from the HOME forwarder. The log reads "process
cores 0xF, system core 3 ... forwarder NPDM in place": **four cores granted**. DKSH: the 987 cache is byte-identical to
the 767 cache (port 949's uam final check recompiled nothing for PES), so the runs used the card-grown 767 cache
(out/hw/base767_d3, a superset) like the earlier A/B runs. stacks_profile.flag (empty, logs/rex/) for the per-thread
profile; audio_switch_buffer_log on. Route: route5 to a match, B only (out/hw/pes18_s987_core{1,2}.toml).

### Menus with pes18_menu_frames_ahead0 (run s987_c1)
- Frames ahead 0 after 30 frames without a scene, back to rr6_frames_ahead at the first scene (both lines logged once).
- Menus (31 ten-second windows from boot to the first scene at 344 s): **median 57.8 fps**, 20 windows at 57 or more.
  The 9 windows under 45 fps are the scripted team-select / lineup loads (the 0.1 % lows there are single 0.7-2.5 s
  load frames, as before the change). On the PC run the same switch gave 60-63 fps menus (out/pc_runs/sync987_match).
- Kick-off: the switch back to frames ahead 1 at the first scene, no hitch line beyond the loads. Pause is not
  exercised by this route (not measured).

### 4-core A/B: banjo_system_core 1 against 2 (four_core_mode exists, default true; banjo_system_core_max_pct does not exist)
Same NRO, toml, cache and route; only banjo_system_core differs (2 = the game's threads on 0xF; 1 = 0x7, audio /
XMA / mixer / shader compiles on core 3).

| | 1 (s987_c1) | 2 (s987_c2, s987_c2b) |
|---|---|---|
| Game threads' mask | 0x7 | 0xF |
| Long frames in the first 240 s (0.1 % low frame > 500 ms) | 7, from 162 s on (the team-select loads) | 14 / 12, **every ~20 s from 42 s** in the main menu, up to **3.3 s** |
| Route | to a match (a corner and its replay at 399 s) | **both runs lost the 170 s RB press** in an 803-882 ms stall and went into Skills Training |
| Menus median fps | 57.8 | 56.8 / 56.3 |
| Core 3 idle (median / min) | 45.3 / 29.2 % in menus; 44.2 / 32.6 % in play | 36.4 / 26.7 % in menus (c2b) |
| Audio (audio_switch_buffer_log) | 0 drops; 46 s of 639 with a missing 256-frame block | 0 drops; 41 s of 654 (c2b) |
| Match play | 48.9 fps, process 245 % of 400 | not comparable (Skills Training, 44.6 fps) |

**Correction (2026-12-19, Phase 12 step 1): the verdict below is confounded.** The diagnostic run p12diag, with banjo_system_core = **1**, showed the same main-menu stalls (1-3 s about every 20 s from 65 s on) and also lost the 170 s press into Skills Training: the stalls are the main menu's own (s987_c1 happened not to show them), not core 2's. banjo_system_core stays 1 (the default, the user's instruction for Phase 12); a fair core-2 test needs the @3r route below on a match. Original text: **Verdict: keep banjo_system_core = 1.** With the game's threads allowed on core 3, the main menu stalls 0.7-3.3 s
about every 20 s, in both runs, where 1 runs it at 57-60 fps: what the earlier note expected as the risk (a job
preempted on core 3 by the system holds up its frame). Audio showed no glitch difference (no drops in either). No real
gain to weigh it against: the menus are slower and the stalls lose input. Core 3 stays as it is: this process 7-8 % of it,
~45 % idle for the system.

### DKSH registers (tools/pes18_dksh_regs.py; Maxwell occupancy = warps of 64 by registers)
Package out/deko3d_shaders/dksh (558 programs, unchanged by the sync) and the cache's 3547 variants:

| Shader | Role (stadium capture, tools/rdc_ps_names.py + the DXIL match, **P**) | gprs | occupancy | scratch |
|---|---|---|---|---|
| ps_D4E4AE8D | crowd: draws reading the 128x3328 crowd atlas into the scene (12 draws, 263k verts) | 19 | 100 % | 0 |
| ps_FC22A4F1 | crowd (the same atlas, second pass) | 14 | 100 % | 0 |
| ps_E4DBEBC3 | crowd atlas: drawn into the 128x3328 target | 19 | 100 % | 0 |
| ps_F1B63FD0 | (named by the user; not in this capture) | 40 | 80 % | 0 |
| ps_BA3439A7 | pitch: 54 tiles of 192 verts, grass 512x256 + the 1024x1024 shadow map | 39 | 80 % | 0 |
| ps_4970E5BE | stadium structure (1024x1024 BC2/BC3 + mask) | 40 | 80 % | 0 |
| ps_81F23DFD | players (103 draws, 293k verts) | 25 | 100 % | 0 |
| vs_A757B6B5 | crowd atlas vertex shader | 42 | 66 % | 0 |

- 1 spilling program in the package (vs_A70C4F70, 29 gprs, 16 KB scratch; 2 variants in the cache, 46 gprs) and 48
  with 64+ registers (the most: ps_9EBF35F2, 95, 33 %). **None of them is drawn in the gameplay stadium frame** (44
  shader pairs matched): they belong to other scenes (replays / menus / cut-scenes, not identified yet).
- So register pressure is not what limits play: the scene's shaders run at 66-100 % occupancy without spills.

### DkCounter_ZcullStats
Already there: renut_gpu_profile = N with **renut_gpu_profile_counters = true** writes, for each pass of the GPU profile,
the pixels shaded and the 8 ZcullStats words a frame (backend/gpu_profile.cpp: DkCounter 10 FragmentShaderInvocations
and 3 ZcullStats at every mark). Easy: one toml key on the next profile run; not run in this pass.

### Phase 11-12 levers (flagged only; no change made)
- **Resolves (7.3-7.8 ms of the frame).** (Corrected in Phase 12 step 1: the 362 below were the window before kick-off;
  in match play the colour hand-over takes 0 resolves, see "Phase 12 step 1".) The colour hand-over is on (banjo_deko3d_color_handover) but saves nothing in
  PES: in play 362 resolves in 10 s were left in their target and **all 362 were drawn after all**, each for "a draw
  writing the target" (the game resolves, then keeps drawing into the same EDRAM target); the depth hand-over took 0.
  Candidates, each pixel-checked and A/B timed, never copied blindly: a partial / dirty-rect resolve of only what
  changed since the last resolve of that target (TheSimpsonsGameRecomp's single-pass, mipped and partial resolves);
  the off-by-default `sasrt_gpu_lazy_depth_resolve` (A/B 104), `ssasr_handover_pingpong` (its full-cover proof knows
  ssasr-nx's full-screen vertex shader only: PES needs its own), `renut_handover_retry_failed`;
  `dmc_renut_handover_fullscreen_take` (port 347). `banjo_deko3d_depth_handover` is already on and does nothing here:
  not a lever by itself.
- **Discards.** plume never calls dkCmdBufDiscardColor / dkCmdBufDiscardDepthStencil: targets fully redrawn or cleared
  after a resolve could be discarded (tile memory not written back). Needs a proof per target (the next use clears or
  covers it); a measured, exact candidate.
- **Mips.** pes18_gpu_mips_direct (now A/B 901) is on; the remaining mip work is inside the resolve figure.
- **Replays / grass.** renut-nx's fur and sa2-nx's trimming for the grass passes; early_fragment_tests is 0 on the
  scene's pixel shaders (the column above): do not force it on passes that discard (alpha-tested crowd and grass).
- **CPU / audio.** CRI stays on 0-2 (pes18_cri_system_core = false); blur-nx's tools/stereo_mix.py for CRI's mixing cost;
  audio_switch_pump_pairs stays off unless the user approves it.
- **Build.** Chansey's order: build_switch_release.bat with IN_PLACE=ON, GUARD_FORMS=OFF, BANJO_SWITCH_SDK_OBJECT_OPT, a
  fresh PGO profile then LTO, the in-place copies, the 9 library natives, PES-only predictor rules.
- Deferred: D (the stadium big screen). A night / rain crowd spot-check on the console is noted for a later run.

## Phase 12 step 1: diagnostic pass (2026-12-19; console, docked 1080, stock clocks, banjo_system_core 1; **M**)

Build out/hw/test/pes18_p12a.nro (2777ffc7 + the diagnostics below; fixed_ctx_check clean). New keys, all off by default:
`pes18_diag_resolve_census` ("[pes18 resolves]": drawn resolves by size / rows / levels / format),
`pes18_diag_resolve_mips` ("[pes18 mips]": the fetches that make a host level, by filter and size),
`pes18_resolve_mips_point_skip` (A/B 902, below). Runs: p12diag (counters, census, pause), ab902b (kick-off bench),
ab902p (A/B in play), p12shaders (banjo_renut_diag_gpu_shaders + sasrt_gpu_diag_profile_vs, a match and its replays).

**Route fix.** Three runs lost the 170 s RB in a main-menu stall (Skills Training instead of a match). Menu presses are
now `T:KEY@3r` (held for three controller reads, never missed): ab902p and p12shaders reached the match. The kick-off
bench = route5's presses before 334 s with @3r and nothing after (the old ab701 route now ends in an Xbox Live dialog).

### Resolves in play (pes18_diag_resolve_census, 40 fps, a frame)
| Count | Source -> destination | Rows copied | Note |
|---|---|---|---|
| 5 | 1280x832 fmt 20 -> 1280x720 (host 1920x1248 -> 1920x1080, **RGBA8**; fmt = plume RenderFormat: 20 RGBA8, 10 RGBA16F, 11 RGBA16) | 1280x720 | the post chain; each destination has a host level |
| 2 | 128x3328 fmt 20 (the crowd atlas, host 192x4992) | whole | host level |
| 1 | 1280x720 fmt 10 -> 1280x720 | whole | host level |
| 1 | 640x360 fmt 11 | whole | host level |
| 1 | depth 1280x832 -> 1280x720 fmt 34 | 1280x720 | |
| 2 + 1 | 1x1 fmt 34, 160x128 -> 128x128 | | small |
- **The 168 extra lines (1080-1247) are never copied**: every 1280x832 resolve copies its first 720 rows (1080 host
  rows) already. Whether something samples those rows of the target itself is not traced (no consumer seen).
- **The colour hand-over takes nothing in match play** (0 resolves a 10 s): the 1280x832 -> 1280x720 copies are "part of
  the target into another size" and every destination has a host level (banjo_renut_host_mips), which the hand-over
  and ssasr_handover_pingpong both refuse (a destination's host level cannot live in the target's image). Its cover
  proof also wants scale 1.0 and ssasr's full-screen vertex shader. So the "rotate the image instead of copying" idea
  does not apply as long as those destinations need host levels.
- Pause (450-458 s, Skills Training in that run): no frames-ahead switch (the scene stays), 1 % lows as in play.

### Host levels (pes18_diag_resolve_mips) and A/B 902
- 13 host levels built a frame in play: the crowd atlas (192x4992, **only ever fetched point-filtered**: 3229 point, 0
  linear in 10 s), 1920x1080 FP16 (first fetch half point, half linear), 1920x1080 fmt 10 and 960x540 fmt 11 (linear).
- A/B 902 (pes18_resolve_mips_point_skip, exact: a point fetch's sampler has maxLOD 0) at the kick-off bench: GPU on
  16.89-16.96 / off 16.92-16.97 ms (steady halves): **no gain**. In play (ab902p) the levels a point fetch left were built
  by a linear fetch moments later ("made" = "left" in every window); play halves too noisy to read. **902 stays off.**
- The levels are really read, so the lever is making them cheaper: a single pass that writes level 0 and the host
  level while reading the source once (the mip pass now reads the just-written level 0 again: ~8.3 MB a 1920x1080 RGBA8
  destination). Exact: texture_mip_ps averages Loads of level 0, whose texels are the source's bits.

### GPU per shader (p12shaders; renut_gpu_profile + banjo_renut_diag_gpu_shaders; ms a frame)
| Play (27 blocks, 18.48 ms mean) | ms | Replays / heavy (12 blocks, 51.87 ms mean) | ms |
|---|---|---|---|
| PS 600AC3E4 blended (1080 pass, 47 draws) | 2.34 | **crowd PS D4E4AE8D** (1248 pass) | **6.49** |
| resolve host mip levels | 2.13 | **crowd PS FC22A4F1** | **6.22** |
| PS F1B63FD0 (1 draw, 10 textures) | 1.94 | resolve host mip levels | 6.00 |
| PS BE2F7EB3 (1 draw, 11 textures; 1248 pass) | 1.68 | resolve 1280x720 fmt 10 | 3.14 |
| resolve 1280x720 fmt 10 | 1.23 | PS BE2F7EB3 | 3.02 |
| PS 981D6EB6 blended | 1.08 | PS F1B63FD0 | 2.21 |
| depth resolves | 0.94 | resolve 1280x832 fmt 20 | 2.07 |
| resolve 1280x832 fmt 20 | 0.91 | resolve 640x360 fmt 11 | 2.01 |
- **High-register shaders:** 8 of the 48 are drawn in play (0E8893B9, 015B623A, 14A2421D, 3E5968FF, 8D59357F,
  AAE1F0D9, BA17DC41, E77E2CC0) and 4 in replays (1415277B, 846D35D2, AAE1F0D9, E77E2CC0), none among the costly rows.
  The spilling vertex shader (A70C4F70) is in neither (the VS split covers draws without a pixel shader only).
- **Replays: the crowd (D4E4AE8D / FC22A4F1; "grass" here from 2026-12-20 to 12-23 was wrong: PC runs with either left out draw empty stands) are 12.7 ms of 52.** Its shader is one fetch and three discards (19 / 14 registers, full
  occupancy); the cost is fill. The shells **write depth** (Less, stencil on; stadium capture), so early fragment
  tests would not be exact: not forced (as the user said). Exact options left: none cheap (order and format are the
  game's).
- **ZcullStats** (renut_gpu_profile_counters; the counters add ~4.6 ms to the profile, so their run's totals are
  inflated): only words 0 and 1 are non-zero; the scene passes read about 13-21 % of word 0 in word 1 (1248-row pass
  290031 / 38971, 1080 pass 222916 / 47468), post passes 0. The 1248-row pass shades 6.6 M pixels a frame over 2.4 M:
  about 2.8x overdraw. (What each word counts is not confirmed against Maxwell's documentation.)

### Next (P1 order, each pixel-checked and A/B timed)
1. Single-pass resolve + host level for the destinations whose level was read last frame (fallback: today's lazy
   build): ~1-2 ms in play, more in replays (mips 6.0 ms there). Needs a compute host shader (plume deko3d has compute).
2. The 1280x720 fmt 10 resolve (1.23 ms play / 3.14 replays): what it feeds and whether a copy can be avoided.
3. P2: the single 10-texture draws F1B63FD0 / BE2F7EB3 (likely the pitch; 3.6 ms play) and the blended 600AC3E4.

## Phase 12 P1 (2026-12-20; console, docked 1080, stock clocks, banjo_system_core 1; **M**)

Build out/hw/test/pes18_p12b.nro (703546e0 + below; fixed_ctx_check clean). Runs: ab903b (kick-off bench, A/B 903 with its
texel check), match_c1 / match_c2 (route5 with @3r menu presses, B in play, a pause 450-458 s, the frame-counted census;
banjo_system_core 1 / 2, nothing else different).

### A/B 903: resolve + host level in one compute pass (pes18_resolve_mip_fused) - exact, **slower, off**
- resolve_mip_{rgba8,rgba16f,rgba16}_cs: each thread loads a 2x2 block of the target once, stores it to level 0 and
  stores texture_mip_ps's average (same loads, same order, / 4) to level 1. Only for a level-0, 2D destination of the
  target's format with one host level that is up to date, an even rect; otherwise the usual path.
- **Exact:** pes18_resolve_mip_fused_check (level 1 read back, made again by the mip draw, read back, compared): 0 of
  518,400 texels different, every check.
- **Slower:** bench halves (steady, GPU ~20.5): fused on 20.53 / 20.55 ms, off 17.98 / 17.98 ms (the same run). The
  destinations need load / store use (DkImageFlags_UsageLoadStore), which costs ~1 ms by itself (the earlier bench
  without it: 16.9 ms): compute stores and uncompressed targets cost more than the copy draw plus the mip draw.
  Kept in the tree, off (A/B 903, its check).

### Per frame, play against replay (match_c1; pes18_diag_resolve_census / _mips with frames; windows by fps)
| A frame | play (24,160 frames) | replay / cinematic (2,660) |
|---|---|---|
| resolves 1280x832 RGBA8 -> 1280x720 (the post chain) | 1.37 | **3.69** |
| resolves 640x360 RGBA16 | 0.98 | 2.78 |
| resolves 1280x720 RGBA16F (the HDR scene, read by the tonemap) | 0.98 | 1.32 |
| host levels 1920x1080 RGBA8 | 1.46 | **3.78** |
| host levels crowd atlas 192x4992 (point-only) | 0.80 | **4.03** |
| host levels 960x540 RGBA16 | 0 | 2.00 |
| host levels 1920x1080 RGBA16F | 0.96 | 1.42 |
Replays run a longer post chain (2.7x the post resolves and their levels) and draw 5x the crowd atlas levels: that is
the 6.0 ms of levels and the ~7.5 ms of resolves (format 10 3.14, post chain 2.07, 640x360 2.01) of the 51.9 ms frame.

### The format-10 resolve and discards
- The 1280x720 RGBA16F resolve is the HDR scene copied for the tonemap / composite pass (PS BE2F7EB3: one full-screen
  triangle, viewport 1280x720 guest, reads that texture; stadium capture). Its destination has a host level that is
  read (linear fetches), so neither hand-over applies; it is a 16.6 MB copy, bandwidth-bound.
- dkCmdBufDiscardColor / DiscardDepthStencil: clean at the scene target after its last resolve of the frame (its next
  use is a whole clear, PC trace) and after the HDR resolve, but the Tegra X1 renders immediately (no tile memory to
  skip writing back) and the next operation is already a fast whole clear: no gain expected, not wired.
- The extra 168 host lines: no full-screen pass shades them (BE2F7EB3's viewport is 720 guest rows) and no resolve
  copies them: nothing to trim.

### P2 shader notes (from p12shaders and the stadium capture)
- **600AC3E4** (play's top row, 2.34 ms): one texture, three discards, blended, into the 1080 pass; in a few windows
  ~640 draws a frame and 5.7 ms (a scene-specific effect: not in the stadium frame; to be caught in a capture).
- **F1B63FD0** (1.94 ms): one draw, 10 texture reads, 40 registers (80 % occupancy), the 1080 scene pass.
- **BE2F7EB3** (1.68 ms play / 3.02 replay): the full-screen tonemap / composite (above), 31 registers.
- **Crowd D4E4AE8D / FC22A4F1** (12.7 ms of a replay): the first discard (the vertex shader's kill) already comes before
  the one texture fetch; the other two test the fetched texel; after them only the output conversion: no lighting or
  fog runs before a discard, nothing to move earlier. The crowd writes depth: early fragment tests not exact.
- **Replay frame (51.9 ms):** crowd 12.7, resolves ~7.5, host levels 6.0, BE2F7EB3 3.0, F1B63FD0 2.2, depth resolves 1.2,
  ~25 post passes of 0.2-1.0 ms (960x540 and 1080 targets) ~11, present 0.8. The 16 KB-scratch vertex shader A70C4F70
  never appears (the VS split covers draws without a pixel shader; its PS pairing stays unproven).

### Core 1 against core 2 in a match (match_c1 / match_c2, the same route, both to the match and the pause)
| | banjo_system_core 1 | 2 |
|---|---|---|
| Match windows median fps (32 / 33 windows) | **36.3** | 27.4 |
| Core 3 idle, play (median / min) | 43.3 / 42.0 % | 21.2 / **7.2 %** |
| Core 3 idle, replays and cinematics | 30.2 / 22.0 % | 18.8 / **2.9 %** |
| Audio (missing 256-frame blocks, drops) | 35 s of 315, 0 drops | 36 s of 300, 0 drops |
**Keep 1.** With the game's threads allowed on core 3, the system's core falls to 3 % idle and the match runs slower.

### Pause under pes18_menu_frames_ahead0 (match_c1)
The pause menu opened at 450 s over the match and closed at 458 s (captures 452 / 460 s). No frames-ahead switch (the scene
stays). The first pause hitched **4.6 s**: 38 shader variants compiled at run time (uam, 1.2 s each) that the test's DKSH
cache (base767_d3) lacks; the card's own cache grows with them (the run's grown cache: out/hw/match_c1/logs/
deko3d_shaders_after.bin). Not a frames-ahead effect.

### Found: 1-4.6 s frames in matches, every ~20-60 s, in every build since at least 2026-12-12 (**stability**)
**Resolved 2026-12-20 (section "The match freezes" below): test-harness artifacts, plus the write-backs' slow CPU copy.**
- After kick-off: match_c1 1.3-4.6 s frames at 354, 388, 408, 428, 458, 500 ... 698 s; viskit (2026-12-19, old build) 2-3.3 s
  about every 60 s; ab2_k1, base767_d3, cores_B 1.1-2.5 s. Not at the kick-off bench (ab701). Not shader compiles (none after
  kick-off) and not slow reads (two of 435 / 510 ms, elsewhere).
- During those frames (rex_profile "during the hitches"): the main thread spins in NtYieldExecution from sub_8397C458
  (84 %), the job workers and FilePostProcess wait on objects, and the render thread is busy, mostly in
  ReadBackResolveImageLocked (QueueResolveReadbackLocked from ResolveTargetsLockedImpl): resolve destinations read back
  to guest memory (the "[pes18 writeback]" ones read through another format): 1280x720 ones 190-230 ms each, three in a
  row, 2-4 s of read-back a 10 s around kick-off.
- Next: a per-read-back log (duration, destination, caller, frame) and what sub_8397C458 waits for, to tie each long
  frame to its cause; then an asynchronous or GPU-side path for those destinations (the reinterpretation done on the GPU
  instead of a CPU round trip).

## The match freezes (2026-12-20; console, docked 1080, stock clocks, banjo_system_core 1; **M**)

Instrumented build out/hw/test/pes18_p12c.nro: `pes18_diag_writeback` ("[pes18 wb]" a line per resolve write-back with its
rule, destination, frames since its last and the time split record / GPU wait / CPU; "[pes18 hitch]" each render-thread
frame over 300 ms with the write-backs inside it and how long the render thread was busy). Runs freeze1-6, wbfast.

**What the freezes were (each step one run):**
1. **The kick-off burst** (one 4.9 s and several 0.5-1.3 s frames around 335-346 s): resolve write-backs to guest memory,
   10-12 a frame. The time was the **CPU's conversion** (74 %: 15.7 of 21.3 s over a run), ~200 ns a texel: the read-back
   buffer was CPU-uncached (each 4-byte load from uncached memory) and each texel did a 64-bit division. Not the GPU wait.
2. **Render-thread freezes of ~4 s** (render thread busy, no write-back): the stall watchdog's dump (banjo_stall_watch_seconds
   = 2) shows the render thread in pthread_mutex_lock inside spdlog's file sink while the audio output thread, logging
   "[audio-buffers]" every second, sits in fsdev_write (an SD card write lasting seconds). **log_file_writer = false** (every
   test toml since 2026-12-12) is spdlog's synchronous sink: every thread that logs waits for the card. With **log_file_writer =
   true** (the player toml's, and the shipped defaults have the log off) those freezes are gone, and so are the audio gaps (the
   match's missing 256-frame blocks 35 s of 315 -> 0; the largest fill gap 3.9 s -> 23 ms).
3. **Game freezes of 4.4-5.6 s** (render thread idle, waiting for the game; every ~26 s with the harness checking every 10 s,
   every ~46 s checking every 40 s): **the test harness**. sys-autopilot's file requests during the run (a read of the game's
   open log, the listing of the captures folder) hold the card; the game's next file access waits. A run with one check at
   300 s (freeze6): **no freeze from 8 s to 302 s**; the freezes that came were at the harness's requests (302 s: its check;
   389 / 392 s: the log fetch retried against the locked log; 463 s: the folder listing of the close).
4. **Run-time shader variants** still compile while new scenes appear (the 977 / 990 specialisations): "uam: blocking
   (prebuild waits)" lines; each run's cache grows (the user's card cache grows the same way). Saved:
   out/dksh/deko3d_shaders_grown_{match_c1,freeze1,freeze2,freeze3}.bin (the 38 pause variants included) for the shipped
   cache later.

So players (log off by default, or the writer thread; no sys-autopilot polling) do not get the mid-match freezes; what was
real for them is the kick-off write-back burst, now cut (below).

**The CPU's view of the write-backs:** are those pixels read on the CPU, or reinterpreted on the GPU? Both, by rule: "read
through another format" destinations (only UI ones, 128x128-512x512, in these runs) are GPU reinterpretations of memory a
resolve wrote ([flash] path: a texture made from guest memory); the large ones (1280x720, 640x360, 364x720 kits, 256x2048
crowd swatches) are written back by the "first uses" rule (the first resolves of a destination: kits and swatches the CPU
packs). No GPU-side reinterpretation shortcut applies to the "first uses" ones; making their copy cheap does.

### Fix: pes18_writeback_fast (on, A/B 904) - the same bytes, 5.9x less CPU
The read-back buffer CPU-cached (plume drops its lines at map(), so the reads see the GPU's writes), each column's host
texel looked up once. wbfast against freeze5 / 6 (medians a write-back):
| Destination (host) | before: total / CPU | after: total / CPU |
|---|---|---|
| 1280x720 (1920x1080) | 193.9 / 185.2 ms | **45.5 / 36.5** |
| 512x512 (768x768) | 132.7 / 52.9 | 75.3 / 10.4 (the rest the GPU wait) |
| 640x360 (960x540) | 58.1 / 53.0 | 19.3 / 14.6 |
| 364x720 kits (546x1080) | 60.2 / 52.8 | 18.3 / 10.5 |
| All (333 / 344 write-backs a run) | 26.8 s (CPU 20.8) | **9.5 s (CPU 3.6)** |
The kick-off burst's frames: 1.0 / 1.2 / 1.3 s -> 0.37 / 0.37 s. Kits, faces, crests, numbers and the scoreboard right in
the lineup and the match (wbfast captures 302 / 423 s).

### What this means for earlier numbers
Every console run of this session (and those since 2026-12-12) had log_file_writer = false and the harness polling: their
fps medians and 1 % lows include these freezes. GPU-time A/B halves (902, 903) and per-pass GPU profiles are unaffected.
The core 1 / core 2 comparison had the same logging on both sides, so its direction holds. Timing runs from now on: log_file_writer
= true and a quiet harness (memory note pes18-console-run-liveness).

## Artifact-free docked baseline (2026-12-20; 755111ab; docked 1080, stock clocks; **M**)
The first run without the harness's file requests (`pes18_checked_run.py --quiet`: launch, /status once a minute, one
liveness check and the close at the end) and with `log_file_writer = true`. Route5 (menu presses @3r, B in play, a pause
450-458 s), banjo_system_core 1, the grown DKSH cache (out/dksh/deko3d_shaders_grown_wbfast.bin). out/hw/base_docked.
| | fps (10 s windows) | frame p50 / p90 / p99 | GPU a frame | render thread |
|---|---|---|---|---|
| Menus (boot to kick-off, 30 windows) | **median 59.8, min 57.8** (all >= 57) | | | |
| Open play (28 windows, 352-693 s) | **46.8-52.4** (median ~49) | 19.1-22.4 / 23-27 / 26-44 ms | 16.6-21.4 ms | 3.5-5.7 ms |
| Replays / cinematics (433-453 s) | 18.7-25.6 | 26-34 / 54-110 ms | 28-47 ms | 7-10 ms |
- Audio clean: match 3 missing 256-frame blocks in 445 s, largest fill gap 28 ms, 0 drops.
- Long frames: 433 s (314 ms, a replay start); 703 s (5.9 s: the harness's end-of-run folder listing). The kick-off
  write-back burst no longer shows as a long frame (pes18_writeback_fast).
- **Targets:** menus met (60). Open play is GPU-bound at ~19-20 ms (target 16.67: ~3.5 ms short). Replays ~28-47 ms GPU
  (target 33.3).
- P2 note: 600AC3E4 is the **main menu's** UI (83-180 s of p12shaders: 5.7 ms of a 15.3 ms menu frame, ~640 blended draws),
  not gameplay; the earlier "play" list mixed menu blocks in. Play only (after kick-off, p12shaders): F1B63FD0 3.45 ms,
  BE2F7EB3 2.99, host levels 2.96, HDR resolve 2.16, post-chain resolves 1.61, depth resolves 0.94 (with the per-shader
  split's own overhead; mean 20.9 ms).

## Phase 12 P2: off-by-default audit (2026-12-20; kick-off bench, quiet harness, docked 1080, stock; **M**)
In-run A/B at the kick-off bench (GPU ~17.5 ms steady), 15 s halves. out/hw/audit1 (six targets), audit2 (three).
| Key (A/B) | on / off GPU ms (cycles) | Verdict |
|---|---|---|
| ssasr_gpu_texel_step_size (332) | 17.49-17.62 / 17.84-18.11 (7) | **-0.33 ms, kept on** (pes18_switch_defaults.toml) |
| ssasr_gpu_preshader (334) | 17.49-17.61 / 17.54-17.93 (5; -0.04 after the first) | noise, render +0.07: off |
| ssasr_gpu_fetch_scale_spec (307) | 17.49-17.51 / 17.53-17.55 (2) | none: off |
| vivapinata_shader_noearly (151) | 17.50-17.54 / 17.49-17.59 (2) | none: off |
| blur_renut_wipe_overwritten (218) | 17.50-17.53 / 17.50-17.51 (3) | none: off |
| control (1) | 17.51-17.63 / 17.50-17.62 | the noise floor (+-0.05) |
- Already folded: the per-fetch conversion branches are specialisation constants (950, 926): nothing left there.
- Audio census (audio2): the game fills FL, FR, RL, RR (C and LFE 0) with the 5.1 speaker config: a stereo config
  could halve the mixer's channels (blur-nx: +8 %); a mix change, measured later, not turned on by itself.
- **A/B 905 (pes18_mips_skip_unwritten), reverted:** a resolve into a guest level the host skips (port 627) no longer
  marking the host levels pending. Match run out/hw/ab905 (quiet): the crowd atlas's host level was still built 2.6-3.2
  times a frame in every window, so those level resolves are not what re-marks it (they go to other host textures, the
  96x2496 ones); no measurable gain: the change was taken out. Open: the atlas (192x4992) is marked pending ~2.6 times a
  frame while the census counts 0.25 drawn resolves into it a frame (play).

## Phase 12 CPU: PGO + LTO release build (2026-12-20; c297f72e; docked 1080, stock clocks; **M**)
One clean Chansey-order build: fresh PGO profile (instrumented switch-pgo-gen, route5 match on the console,
out/pgo_streams/train1 merged into pgo-inplace: 842 .gcda), then `tools/build_switch_release.bat` (LTO,
BANJO_SWITCH_SDK_OBJECT_OPT, in-place copies, guard forms off, release shaders: deko3d_glsl.bin beside the NRO).
pgo_profile_check: 0 functions not in the profile; fixed_ctx_check clean. NRO out/hw/test/pes18_rel1.nro (141 MB).
Run out/hw/rel1: the base_docked route and toml (quiet harness, log writer on), DKSH cache out/hw/ab905's grown one.
| Median of 10 s windows | base_docked (755111ab, plain) | rel1 (PGO + LTO) |
|---|---|---|
| Menus fps / render thread | 59.8 / 6.24 ms | 59.6 / **3.32 ms** |
| Open play fps (windows with GPU < 23 ms) | 48.9 (35 windows) | **51.4** (28) |
| Open play frame p50 / GPU / render thread | 20.9 / 19.54 / 4.99 ms | 19.9 / 18.65 / **3.04 ms** |
| Replays / cinematics (GPU >= 28 ms) | 24.8 fps, GPU 37.9 (6 windows) | 16.9 fps, GPU 51.7 (14: a goal and its replays) |
- The render thread's CPU time falls 40-47 % everywhere; play stays GPU-bound (GPU ~18.7 ms against 16.67): the
  remaining gap is the GPU's. The heavy windows are different content (rel1's match had a goal: 14 replay windows at
  GPU 44-77 ms, as p12shaders' 52 ms replays), not a regression; menu and play GPU per window match base_docked.
- Audio clean (missing256 once, 0 drops, largest fill gap 21.7 ms); 4 background uam compiles, 0 blocking (as base).
  The 5.99 s frame at 71 is the harness's end-of-run listing (as base_docked's 703 s).
- **The 9 library natives: not added.** PGO arc activity of the 55 matched functions = 0.0065 % of the run's (the
  busiest, sub_8259EA10 / 8259EAA0, 1.5 M arcs each against 58.8 % for the already localized sub_83B9EFA0): no
  measurable gain is possible, and each would cost a profile retrain.
- pes18_compare_step: PES18_GLSL puts a release package beside the NRO for a run and post deletes it (the stable
  224c1de7 build reads deko3d_glsl.bin beside itself first).
- **Merged DKSH cache (item 4):** tools/pes18_dksh_merge.py (union by key; a key with different bytes in two caches
  stops it) over the post-987 grown caches, newest first (rel1, pgotrain, ab905, audit2/1, base_docked, wbfast,
  freeze6/5, match_c2/c1, p12shaders, p12diag, ab902p, s987_c2b): out/dksh/deko3d_shaders_merged_rel1.bin, 4,298
  records (rel1's 4,230 + 68), 26.4 MB, index checked. To be regrown once on the final build before shipping.

## Phase 12 GPU levers at native 1080 (2026-12-20; docked, stock clocks; **M**)
Builds out/hw/test/pes18_p12f-k.nro (841de78c + the A/B keys below; fixed_ctx_check clean). DKSH: the merged cache.
In-run A/B halves are only readable at the **kick-off bench** (steady scene, +-0.05 ms): in a match the control (A/B 1)
itself swings +-12-17 ms between halves (scale912, hm914), so match halves are content, not the change.

| A/B | What | Bench GPU on / off (ms) | Verdict |
|---|---|---|---|
| 906-911 | host level skipped at the bind, level 0 sampled (pes18_host_mips_skip) | 14.37 / 14.38 | fires too rarely: the atlas's fetches all carry a guest mip range, the post textures bind through the memo paths. Superseded by 914 / the class switch |
| **914** (measurement only) | no host level rebuilt at all | **14.37 / 17.89 (-3.5)** | the ceiling of banjo_renut_host_mips off at the bench (4 builds a frame: three RGBA8 1920x1080, one FP16) |
| 912 | pes13_offscreen_scale (1x for targets not shaped like the screen: the atlas, 1280x832 views, 256x2048, ...) | 14.36 / 14.37 | no gain: reverted to off |
| 913 | pes18_half_post_1x (the 640x360 chain at 1x) | 14.36 / 14.87 (-0.5, 5 cycles) | NOT exact; kept as an option, off |
| 915 (meas.) | host levels: only the RGBA8 1920x1080 post class built | 13.60 / 15.09 | that class: **1.47 ms** (3 builds a frame) |
| 916 (meas.) | host levels: only the FP16 1920x1080 HDR class built | 13.62 / 15.03 | that class: **1.42 ms** (1 build a frame: a 16 MB read) |
| **920** | renut_format_7e3_rg11b10: the 7e3 HDR target (guest format 63, host FP16) as 11:11:10 float | **14.50 / 16.97 (-2.5)**, fps 59.2 / 57.4 | NOT exact by format; visual check V1 / V2 |
| **921** | renut_post_process_precision "Game": bloom / DOF / SSAO buffers at the console's 8 bits (host RGBA16 -> RGBA8) | **14.49 / 15.10 (-0.6)** | the console's own precision; visual check V1 / V2 |
- The crowd atlas mystery: one texture (pes18_diag_resolve_mips "textures 1"), fetched point-only, found pending at every
  fetch (~4 builds a frame in play: the game resolves into it and draws from it in turns, the census counted only part of
  those resolves). A point fetch's sampler has maxLOD 0, so the level is built and never read (902's case, not retested).
- pes18_gpu_mips_direct (901) is already on (-1.46 ms, 2026-12-12): the 3.5 ms is what the builds cost with it.
- Hardware compression: plume_deko3d asks DkImageFlags_HwCompression for every colour target and (depthCompression on)
  every depth target; only the swapchain is uncompressed (required). Nothing to fix.
- Shadow map: D24S8 host depth (banjo_deko3d_depth24: the Xenos's own 4 bytes; D16 would only lose precision); AF is the
  game's own (cap 0; 64.8 k samplers without AF, 712 with).
- 7e3 HDR targets as R11G11B10F: renut_format_7e3_rg11b10 exists (NOT exact: no alpha, fewer mantissa bits; read at start).
- **Visual check of 920 / 921: redone (V1 / V2 below).** The first comparison was void: captures are named by index and
  second, names repeat across runs, and the files fetched by guessed names were one older run's image. compare_step post
  now fetches captures by the exact names in the game log (PES18_CAPS).
- benchoff (host levels off at creation, kick-off GPU 18.6 ms for 8 minutes, then 14.4 / 13.5) against benchoff2 (the same
  settings, 13.3 ms): new spec-constant variants of the levers compiled in the background while the generic variant drew
  (191 run-time compiles; the grown DKSH cache keeps them). A first-run effect, not the levers. A/B 73 (colour hand-over)
  with host levels off: +0.08 ms (13.32 / 13.24), no gain either way.
- **V1 / V2 (kick-off bench, in-run A/B 920, 921, control; captures by exact name):** V1 host levels on, V2 every
  host-level class off at creation (pes18_host_mips_off_classes 31). GPU a frame, all on / 920 off / 921 off:
  V1 14.47 / 16.92 / 15.08 ms, V2 **13.07** / 14.30 / 13.64 ms (control +-0.02). Host levels off: -1.4 ms with RG11B10
  (-2.6 with FP16: the HDR level's read halves with RG11B10). All four levers together: about -4.4 ms at this scene.
  (V1 and V2 had different weather, cloudy and hazy sun: their images are not compared with each other.)
- **Visual, inside one run (V2's captures, out/hw/v2/caps; the A/B schedule is fixed from launch, so each capture's half
  is known from the log):** 921's off halves (16-bit post) are in the same group as the all-on captures: the top band is
  bit-identical and a same-pose full-frame difference is 0.40-0.44 levels, the animation's own (on against on). 920's
  off halves (FP16) differ: same-pose mean 1.44-1.53 levels; on static pixels FP16 minus RG11B10 = +0.97 / +1.01 / +1.06
  (R / G / B): a uniform darkening of about 1/255, no tint, no banding seen (out/hw/rg11_crop.png, 2x zoom).
  **920 and 921 on by default** (pes18_switch_defaults.toml).

### Native 1080 with the levers (release NRO pes18_rel1.nro, full match route, quiet, log writer on; **M**)
| Median of 10 s windows | rel1 (no levers) | rel1x (RG11B10 + 8-bit post) |
|---|---|---|
| Menus fps | 59.6 | 59.8 |
| Open play fps / frame p50 / p90 / GPU | 51.4 / 19.9 / 23.9 / 18.65 ms | **57.3 / 18.1 / 22.1 / 16.70 ms** |
| Replays / cinematics fps / GPU | 16.9 / 51.7 ms (14 windows, a goal) | 21.2 / 43.2 ms (12) |
- Open play is at the edge of 60 (GPU median 16.70 against 16.67) but not locked; replays stay over 33.3 ms. Next:
  rel1y (the same with banjo_renut_host_mips off), rel900 and rel972 (fixed docked resolutions, host levels on).

### Fixed docked resolutions and host levels off (release NRO, full match route each, RG11B10 + 8-bit post; **M**)
| Run | Play fps (median) | frame p50 / p90 | GPU a frame | windows at 59+ fps | Replays / heavy GPU |
|---|---|---|---|---|---|
| rel1x 1920x1080 | 57.3 | 18.1 / 22.1 | 16.70 | 6 of 31 | 43.2 ms |
| rel972 1728x972 | 56.8 | 18.1 / 22.6 | 16.99 | 9 of 35 | 40.1 |
| rel900 1600x900 | 56.7 | 17.9 / 22.4 | 16.44 | 9 of 37 | 30.9 |
| rel1y 1080, host levels off | **59.3** | 17.6 / 22.1 | 14.82 | 25 of 40 | 39.1 |
| rel900y 900, host levels off | **59.2** | 17.4 / 21.9 | 13.20 | 23 of 40 | 33.2 |
- A lower resolution barely moves the GPU's frame (16.4-17.0 ms at 900-1080: the host-level builds, resolves and fixed
  passes do not scale); host levels off does (-1.9 ms at 1080).
- With host levels off, play stays at ~59.2 fps at 1080 and at 900 alike although the GPU has ~3.5 ms of room at 900:
  the last misses (p90 ~22 ms) are not the GPU's. The game thread waits on Swap's frames-ahead limit ~920-970 ms a
  second; no CPU thread is saturated (JobGraph workers 104 % over three, main 36 %, CRI 33 %).
- **Stop condition 1 (the user's): fixed 1600x900 misses a locked 60 in open play after step 1.** Paused for the user.

### The user's choice: native 1080 with host levels off by class (2026-12-20)
- The ~22 ms frames (one short cycle): the "p50 17.6 / p90 22" are the game thread's intervals, which jitter around
  vsync; the output itself is 59.3 fps (594 frames in 10 s: ~6 missed vsyncs). The misses are occasional real spikes: the
  render thread at 36-42 ms every ~16 s next to commentary reads (dt41_eng_all.cpk, a 12.7 ms slow read), 117-170 ms at
  replay ends (the 1280x720 write-back, 37 ms) and the cinematic switches. No pacing fault: logged, not chased.
- visA / visB (test NRO p12o, one match each, RG11B10 + 8-bit post): pes18_host_mips_off_classes 0 / 15 (atlas, RGBA8
  post, the HDR scene in FP16 or RG11B10, 960x540; kits and faces keep theirs). Play 55.5 / **58.8** fps (GPU 16.05 /
  14.17 ms), replays and cinematics GPU 37.9 / **29.1** ms. Captures by exact name: play, set pieces, replays, close-ups,
  HUD: no shimmer or artifact seen at 1:1 on lines, nets, boards, kits. **Default: classes 15**, 1080, dynamic off.
- **Correction (2026-12-20): rel900, rel972, rel900y and rep900 all drew at 1080.** Their logs say "0 composites scaled
  up for the HUD": the internal resolution applies only to frames with the final composite named by
  banjo_renut_smaa_after_ps, and PES never had its own (the key's default, 981A6A58F2ABFA42, is Nuts & Bolts'; PES's toml
  emptied it on 2026-12-19 to keep SMAA off). So the 900 / 972 rows above measure 1080 run to run (16.4-17.0 ms GPU, the
  same), and rel900y repeats rel1y. Under test (c900): F1B63FD04CF03982 (the 1920x1080 10-texture composite before the
  HUD) as the composite, with renut_aa_docked / _handheld "Off" so no anti-aliasing runs.
- **c900 / c900b:** F1B63FD0 is not the composite (it draws in the 1280x720 FP16 scene pass); the RenderDoc pass list of the
  kick-off frame (out/rdc/kickoff3_01/passes.txt) puts the tonemap BE2F7EB33377CBFC first in the 1280x832 RGBA8 pass the
  HUD is drawn over. With it named and AA off (c900b, a real 1600x900: 445 composites scaled up a window, HUD and menus
  sharp at 1080 in the captures): play GPU 12.96 ms against 14.17 at 1080 (visB) but **58.6 fps against 58.8**: open
  play is no longer GPU-bound, so 1080 stays the default (the user's choice). Defaults now name BE2F7EB3 and set
  renut_aa_docked / _handheld "Off" (no SMAA or FXAA pass, as before), so the menu's 900 / 972 rows and the optional
  replay height work.
- **Replay-only height (rep900b, 1080 play, 900 in cinematics, composite named):** the switch works (composites scaled up
  in the cinematic windows only); replay GPU 42.7 ms in its 4 heavy windows against 29-46 ms at 1080 across runs (content):
  no measurable gain, the key stays 0 (off).
- **Release NRO rebuilt (2026-12-20 22:25, app/out/switch-pgo-use/renut.nro, 141.4 MB):** the PGO profile of the first
  training (functions changed since lose their profile), LTO, in-place copies; fixed_ctx_check clean. Not promoted yet.
- **Item 4, first pass (nightrain run, test NRO p12p, Home Ground):** the STADIUM screen's rows are Stadium (Home Ground by
  default) / Time (Random, Day, Night) / Season / Weather (Random, Rainy, Fine) / Length of grass / Pitch conditions. The
  route's second Time press was lost (Day, random weather), so night / rain is still to do; the match itself ran clean to
  half-time (two goals, celebration, replay wipe, half-time stats) at 1080 with the final settings.
- **Eight players, triage (out/eight_players_loops23.txt):** of the 23 four-user loops, 7 run often in a match by the PGO
  counts (825BADB0, 82DD14D8, 82D9A600, 82ABF648, 831B7810, 82C46E48, 839595B0) and 7 never ran on the profiled route.
  The common shape is `for u in 0..3: dev = sub_8360EF18(&u); if (dev) dev->vtable(...)`; several keep per-user state in
  bitsets (`u >> 5`, `1 << u`: room for 32), a few index small per-user arrays (82AB7740, 8327FE60 bytes at +45 / +69 /
  +117, 82CA88C0 words) that need their own storage for users 4-7.
- **Stopped 2026-12-20 ~22:40: C: at 9.6 GB free** (the user's stop condition). The drop is outside this project (another
  checkout's PC build wrote 2.3 + 0.5 GB files tonight); PES18-NX's own outputs did not grow.

## Item 4 (2026-12-21; release NRO rel3 = all of the above + the eight-player code; out/hw/item4)
One scripted run: Arsenal (HOME) v Liverpool (AWAY), STADIUM Home Ground / Night / Rainy, Game Plan in (Lineup / Edit
Position) and out, the pre-match "If you return to the previous screen, your Game Plan and Strip settings will be lost.
Proceed?" dialog answered No, kick-off, B through play, to the half-time stats (0-3).
- Menus to half-time ran without a stall or crash; the dialog and Game Plan navigation behave. Rain and the floodlit
  crowd render; no artifact seen in the captures. The stadium big screen is not in any captured camera: screen D is not
  confirmed either way from this run.
- **Night + rain is much heavier than day:** open play 46.8 fps median (GPU 20.7 ms; day runs 14-15 ms), replays and the
  half-time stats screen ~75 ms GPU (13 fps). Night / rain docked misses 60 / 30; not chased (the user: no side quests).
- Render thread 3.0 -> 3.8 ms in play against rel1x (part the heavier scene, part the PGO profile: render/textures.cpp
  119 of 404 functions changed since training); play is GPU-bound, PGO not retrained.
- Route notes for later runs: the STADIUM rows' values cycle Random -> Day -> Night (Time) and Random -> Fine -> Rainy
  (Weather); the English League's team list opens on Arsenal FC, Liverpool FC 8 down; the league list's top is English
  League (14 UP from Argentine League). sys-autopilot (3.5 days up) resets for minutes at a time: the quiet run's /status
  is now a heartbeat that notes a reset instead of stopping.

## Item 5 (eight players) and Item 6 (promotion), 2026-12-21
- **Loops:** six "any user / first user" scans widened to 8 (app/config/pes18_guest_bounds.txt, applied in place with
  tools/pes18_guest_bounds.py, which now also takes `li`); the other loops of the 23 were read and are not user loops or
  must stay 4 (reasons in the list).
- **Sides of users 5-8:** the match engine's side table (0x36545: 24 entries) is written by sub_82BBE068 (the side-select
  rows applied; called repeatedly while the match is set up), sub_82FDDD88 and sub_8327FE60 (not called in exhibition).
  After each, app/src/pes18_players.cpp gives users 4-7 with a connected controller the sides of
  pes18_extra_players_sides (default "1,2,1,2"), a teammate's colour byte and themselves as controller.
  eight3 (input_test_connected_users 8, test NRO p12r): "after sub_82BBE068: 4 of users 5-8 given sides; sides 1-8 now
  1 0 0 0 1 2 1 2" every call; the match stable (58.1 fps, GPU 13.8 ms). Not verified: users 5-8 steering players
  (only idle test pads; no input scripts for pads 5-8), and the side-select screen still shows four rows (users 1-4,
  palette blue / pink / yellow / green); rows and colours 5-8 are not added.
- **Promoted (sdmc:/switch/pes18-nx/, replacing 224c1de7):** pes18.nro = the final PGO + LTO release build (sha256
  22d569bd1df06b0d..., out/hw/stable/pes18_stable_final.nro), deko3d_glsl.bin (558 shaders, the release package it reads),
  deko3d_shaders.bin + .idx = out/dksh/deko3d_shaders_final.bin (4,823 shaders: the grown caches of every run since rel1x
  merged), pes18.toml = dist/switch/configs/pes18_docked1080.toml (the player toml, unchanged). Boot check (bootcheck):
  main menu, GLSL package loaded, no error lines. The old stable NRO and cache stay in out/hw/stable (_224c1de7).
  pes18_compare_step now restores this build, its GLSL package and the final cache after test runs.
- **Pending:** handheld 720p (needs the OLED undocked), night / rain performance (47 fps play, ~75 ms heavy scenes),
  the stadium big screen D (not in any captured camera), eight players' in-match control with real controllers 5-8.

## 2026-12-21 (lean pass): 720 default, frame cap, live menu, LSFG status
- Internal resolution 720 by default docked and handheld (display 1080 docked: HUD sharp, 3D upscaled); 900 / 972 / 1080
  in the menu; dynamic resolution off and both rows hidden. Neither toml empties banjo_renut_smaa_after_ps.
- frame_cap "60" by default (menu: 30-60 in steps of 5, Game, Off; renutFrameLimit, app/src/pes18_keys.cpp). **Match tick
  not verified:** no fixed-step / delta-time evidence found in this pass; the cinematic hold already presents replays at
  30. Item4's night run (play ~47 fps) advanced the match clock ~3.7 game-seconds per second (3:37 at 711 s -> 22:08 at
  1010 s). Next: one run with frame_cap 30, the same clock reading against a 60 fps run; if slower, find the match
  update's step (not patched blind).
- **LSFG (2026-12-21):** the base's frame generation (app/thirdparty/lsfg-deko3d, from Cemu-nx 1.3.3, the lsfg-vk lineage)
  is shown again in the menu, off by default: modes 30 x2 / 25 x2 / 20 x2, Performance or Quality, live from the menu.
  The shader cache is the player's (renut_nx_ultimate_installer turns their Lossless.dll into
  lsfg/Cache/{Performance,Quality}; read from sdmc:/config/lsfg/Cache/Deko3D first, then sdmc:/switch/pes18-nx/lsfg/Cache);
  no DLL or shader is in the repo or the package. Model: the lsfg-vk lineage is built on LSFG 3.x (3.1); LSFG 4
  (Lossless Scaling, 2026-12-18) is not what this code was written for: untested here, use a 3.1 Lossless.dll.
- **PLUS + MINUS** (input_menu_combo_also, the base's second combo) opens the in-game menu: a lone PLUS or MINUS reaches the
  game 80 ms late and neither reaches it while both are held. Live rows: resolution (targets made anew), frame cap, LSFG,
  FPS counter; restart-only keys say "Read at start" in their help.

## v0.90.0 (2026-12-22; JohnJames; promoted to sdmc:/switch/pes18-nx/)
- Release build sha256 2513b45601cd55f3... (PGO + LTO, in place): 720 internal resolution by default (docked and
  handheld; 900 / 972 / 1080 in the menu), frame cap 60 (30 selectable), PLUS + MINUS opens the menu, LSFG rows shown and
  off, base 5c5e409a (switch_perf sessions; its missing parenthesis fixed), NRO author JohnJames, version 0.90.0, the
  user's icon. DKSH out/dksh/deko3d_shaders_v090.bin (4,823). Boot check: main menu, no error lines, combo active.
- **Full speed at 30 fps (spd30, frame_cap 30, 720 docked):** the match clock in open play advances 51-58 game seconds per
  5-7 wall seconds (10:38 at 519 s -> 16:51 at 561 s: 373 / 42 = 8.9x), real time for a 10-minute match (9x). A
  tick-per-frame game would show 4.5x at 30: PES 2018 advances by elapsed time, so no tick patch. Frame drops are covered by
  the same mechanism (not measured separately: the 60 fps reference run was cut by a sys-autopilot reset).
- LSFG not benchmarked: no shader cache on the card (sdmc:/config/lsfg/Cache and sdmc:/switch/pes18-nx/lsfg/Cache absent);
  it needs the installer's LSFG step with the player's own Lossless.dll (3.1).
- Next: eight players' Select Sides rows / palettes 5-8 and control with real pads 5-8; LSFG with a cache; night / rain.

## 2026-12-22: v0.90.1 pass (LSFG, 30 fps pacing, dips, eight players)

Console: docked, stock clocks, 720p, the v0.90.0 NRO with test tomls (out/hw/pc30, pc60, lsP, lsQ; kick-off bench
route, captures every 15 s). Handheld not run (the console is docked; sys-autopilot cannot undock it).

**LSFG.** C:\github\PES18-NX\Lossless.dll is Lossless Scaling 3.2.2.0 (SHA-256 626B196D...F0EB, 7,521,280 bytes, file
date 2026-11-22, before LSFG 4's 2026-12-18): the LSFG 3.1 shader set, which the installer's preparer
(ultimate-installer/wasm/lsfgprep-bundle.js, run in node) recognised: Performance and Quality, 26 files each, now on
the card in /switch/pes18-nx/lsfg/Cache/ (local copy C:\github\PES18-NX\lsfg-cache, outside the repo). .gitignore
excludes Lossless*.dll, lsfg-vk.dll and every lsfg/Cache/; tools/package_switch.ps1 refuses a package holding them.

| 30 x2, docked 720p, 82 windows of 10 s | Performance | Quality |
|---|---|---|
| LSFG GPU a real frame (median, range) | 4.0 ms (3.5-5.1) | 6.4 ms (5.4-7.0) |
| shown fps (median, p10) | 59.5, 57.4 | 59.5, 55.8 |
| real fps (median) | 29.8 | 29.8 |
| windows at >= 58 shown | 70 of 81 | 64 of 80 |

Ghosting: the two dumps (renut_lsfg_dump, from 2 min) fell in the main menu; the generated frame smears the scrolling
news ticker ("data, design" garbled), so moving HUD text ghosts. Ball and pitch lines in play were not captured.
Input latency feel: not measurable remotely. 25 x2 / 20 x2 not run (non-divisors of 60 Hz: uneven 1-2 refresh images).

**Choppy 30 fps: root cause and fix.** PES ran with banjo_display_sync off, so the 30 cap's limiter slept on its own
33.3 ms timer whose phase slid against the panel's refresh: an image finished just after a refresh waited one more,
and some images stayed three refreshes (the key's own description; the base's Katamari defaults have it on). Now on,
with the base's street12_present_two_refreshes (port 697). pc30, refreshes between images (1 / 2 / 3 / 4+) a 10 s
window: light play 0 / 301 / 0 / 0 to 4 / 288 / 0 / 2 (97-100 % two refreshes); three-refresh images only in the GPU-heavy
windows (e.g. 4 / 111 / 91 / 24). pc60: light play 584-601 of 601 one refresh apart. The menu's caps are Game, 30, 60, Off.

**Dips, by cause (pc30 / pc60 10 s windows: frame p50/p99/longest, render thread, GPU):**
1. Test captures (test tomls only): a 110-140 ms render-thread stall in two of every three windows, the 15 s capture
   rhythm; windows without a capture have render longest ~25 ms (pc30) / ~5 ms (pc60). Not in the player's file.
2. Shader variants missing from the DKSH cache: pc30 compiled 49 at run time (one BLOCKING: a 705 ms frame), pc60
   two BLOCKING (1,537 ms and 667 ms frames); spd30 (another stadium) none. Each is appended to the card's cache and
   never compiled again. Merged: out/dksh/deko3d_shaders_v091.bin, 5,145 records (v0.90.0 + 322).
3. GPU-heavy scenes (replays, close-ups, crowds): GPU 45-57 ms a frame at 720p, so those images last three refreshes
   at the 30 cap and run 20-45 fps at 60. Fill work, not pacing.
4. Diagnostics: the card's pes18.toml was a measurement file (log_level info, stall watch 5 s, the fps overlay). Now a
   play file: log, reports, stall watch, perf counters and overlay at the build's defaults (all off).
Live resolution changes in the menu: not measured this pass.

**Match clock.** 30 cap: 8.9x (spd30). 60 cap (pc60): 9.0x over 29:10 -> 33:49 in 31 s of open play, 8.3x over 78 s
with dead balls (9x = a 10-minute match in real time). Spans with a dip and spans with a stoppage could not be told
apart from the captures, so the during-dip speed is shown by mechanism (PES moves by elapsed time), not measured alone.

**Eight players.** Select Sides keeps its four rows inside the screen object (+96..+108 widgets, +118..+121 sides)
and attaches them to four layout slots: details and the plan (sidecar arrays, one page of eight rows inside the
Xbox 360 header/footer) in docs/pes18-eight-players-feasibility.md. Not implemented this pass. The PLUS+MINUS chord
is per pad (all eight).

**Promoted: v0.90.1** (5a9b1a80; PGO + LTO release, SHA-256 0e8a27393e6d8cec...; fixed_ctx_check: 103,866 functions,
0 change x27; PGO profile as v0.90.0, textures.cpp stale). On the card: pes18.nro (hash checked), deko3d_glsl.bin
unchanged (558 shaders), DKSH cache 5,145 records, pes18.toml the play file. Boot check (out/hw/bootcheck091): main
menu, 0 error lines, the limiter on the display's refresh, menus 581-587 of 587 images one refresh apart.
Backup: out/hw/stable/pes18_stable_v090.nro.

## 2026-12-22 (evening): queued console pass on v0.90.1 (LSFG in play, live resolution, DKSH)

Docked, stock clocks, the v0.90.1 NRO (0e8a2739...), kick-off bench route, a match against the computer. Runs: lsP2, lsQ2
(LSFG), resL (control, 720p, no switch), resL2, resL3 (switches). After each: stable NRO, player toml and GLSL cache back.

**A stall of our own tool, first.** At the end of every run the harness lists /switch/pes18-nx/capturas (4,799 files:
43 s even with the game closed). Listing holds the SD card: one 32 KB game read took 24.5 s, the picture stopped for about
34 s in one or two pieces, sys-autopilot stopped answering, and the game then went on by itself. It is in all five
runs, the control too, always at the harness's end time. Not the game, not LSFG, not a resolution change; the player
file takes no captures. The figures below leave it out. To do: empty that folder, or stop listing it.

**LSFG 30 x2 in play, 720p** (switched on live in the menu; 10 s windows of the match, different matches a mode):

| | Performance | Quality |
|---|---|---|
| LSFG GPU a real frame (median, range) | 4.4 ms (3.7-4.9) | 6.4 ms (5.8-7.0) |
| open play, real / shown fps | about 30 / 60 | about 30 / 60 |
| replays and cutscenes, real fps | down to 21-24 | down to 16-27 |
| BLOCKING shader compiles / errors | 2 / 0 | 0 / 0 |

Dumps (previous, generated, next; out/hw/lsP2/dump, out/hw/lsQ2/dump, not in git): scoreboard, names and cursors stay solid in
both; only a changing clock digit blends. Performance: pitch lines double in camera pans, the ad boards' text doubles, the
crowd smears. Quality: lines and slow boards clearly cleaner, board text still soft. Running players and their shadows
ghost in both. Not the same scenes, so this is a description, not a pixel comparison. Latency feel: not measurable remotely.

**Live resolution (resL3: 720, 900, 972, 1080, 972, 900, 720, 1080, 720 in one match).** All applied, when the menu
closes; no crash, no error line, no BLOCKING compile. Longest frame at each switch:

| Switch | Longest frame |
|---|---|
| 720 -> 900 | 66 ms |
| 900 -> 972 | 76 ms |
| 972 -> 1080 | 90 ms |
| 1080 -> 972 | under 60 ms |
| 972 -> 900 | 113 ms (233 ms 3 s later: the game cutting to its half-rate mode, new textures) |
| 900 -> 720 | 68 ms |
| 720 -> 1080 | 69 ms |
| 1080 -> 720 | 151 ms (inside a heavy scene: 218 ms before the switch) |

So a switch costs one frame of about 65-150 ms. Game captures cost 146 and 88 ms (+303 s, +603 s; the test toml only) and
none fell on a switch. resL2, with lost remote presses, gave the same picture between 720 and 972 (50-81 ms; two readings
of 159 and 257 ms sit on captures and cannot be told apart).

| Lines (10 s windows, light to heavy scenes) | fps | GPU |
|---|---|---|
| 720 | 51-60 | 11-15 ms |
| 900 | 37-60 | 14-26 ms |
| 972 | 37-56 | 16-26 ms |
| 1080 | 45-53 | 17-22 ms |

The scenes differ, so the rows are not a like-for-like comparison (the 37 fps at 900 and 972 are replays).

**DKSH.** The five runs added 22 records to the card's cache (3 of them in resL3), none blocking there. Merged:
out/dksh/deko3d_shaders_v093.bin, 5,171 records, 34,696,060 bytes, every record of v091 (5,149) unchanged in it. The card already
holds this same file. out/hw/stable keeps its 5,149-record copy.

**Eight-player Switch build: held.** C: stood at 10.6 GB against the 10.5 GB floor; the ELF, the NRO and the LTO's
temporary files need several hundred MB. v0.90.1 stays the promoted build.
