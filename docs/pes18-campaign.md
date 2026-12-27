# PES18-NX combined campaign: ledger, checklist, next action

Started 2026-12-13 from branch `eight-players` (the isolated development branch; `main` stays the protected stable
branch). This file is the resume point after a context reset: read **Next action** first.

## Next action

0. Freeze (2026-12-14): the TLS-region exclusion (91989078) is the candidate fix; Ryujinx run tls1 checks [window
   tls] and [gm scan]. Next console test only with the user's authorisation (see the 2026-12-14 note at the end).
1. PC build out/build_pc_regen4.log (post_codegen with base 756-759 + pes18_guest_bounds step). Then: hook check,
   run_pc_verify, a PC run with pes18_diag_tall_rows (do draws/resolves reach rows 720-831 of the 1280x832 tiled
   surfaces?) and the replay-state log ([pes18 replay] lines vs captures).
2. Console shader-level stock profile out/hw/shaderprof (NRO 6b1b5959): per-shader ms in play and replays.
3. Refresh localized_bulk.txt from out/hw/prof_stock with tools/switch_hot_bulk.py --merge once the tree is final
   (it refused while the tree was mid-restore), for the next regen.
4. Eight players: the match-side controller/team assignment (pause > Select Sides dump experiment: pause right after
   kick-off at ~216 s; two dumps per run, the dump now stops below 0xA0000000).
5. Switch build + console check of the replay hook and the five widened loops.

## Measured starting point (stock clocks, verified by the profile's clock line)

See docs/pes18-progress.md "Bottlenecks at stock clocks". Gameplay 37.9 fps, GPU 27.1 ms; replay viewer ~10.4 fps,
GPU 95.9 ms; CPU 2.39 of 3 cores at 38 fps.

## Reference status

| Reference | Status | What it gave PES |
|---|---|---|
| Ultimate base upstream | synced to c6a1beaa (ports 756-759: game-code batch 3, memory predictor, rr6_frames_ahead, natives fix, BOLT dropped from the prompts) | needs a regen |
| PES 2018 Android recomp (GPL-3.0, refs/pes2018-recomp @821bd80) | read: docs/performance.md, PES2018.md, runtime/pes_hooks.cpp, match_state.h, kernel/yield_backoff.h, issue 2 | yield back-off: not needed here (0 yields/sleeps on every busy thread in play); small render passes clipped the crowd there (do not crop by clear rectangles); their match state is a procedure-name hook at 82F9CCE8 (PES 2017 address naming; to check on our build); the "replay camera 0x83A17958 +8, state 5 to 6" is NOT in that repository or its issue: verified independently below |
| renut-nx deko3d-renderer.md / record-time-draw-path.md | read (outline + RAG) | N&B fur: `skinonce` (vertex re-skinning per shell). PES grass is pixel-bound (11.7 M px a frame), so likely not transferable; check D4E4/FC22's vertex cost first |
| renut-nx four-core-mode.md | read in full | needs a forwarder and an NPDM under sdmc:/atmosphere/contents/<id>/exefs: **outside the authorized folder, needs the user's approval**. Candidate occupant: PES's sound thread (83B94D88, 50 % of a core, time-based) |
| sa2-nx gpu-optimisation-candidates.md | 404 (the file is not at that path) | to look for under another name |
| Viva Pinata ports 87, 92, 99 | in the tree: vivapinata_tiles_once on (nothing to do: PES draws one 1280x832 surface, no predicated tiles), shader_earlykill on (acts on alpha-tested shaders: grass to check), port 92 fetch simplification | |
| SSASR port 462 dirty rect | on and acting: every colour resolve copies in part (169 M px cumulative at 10 min) | the remaining resolve cost is what they still copy |
| Project G.E.C.K. ports 751-752 | `renut_early_depth_shaders` empty for PES | candidates: grass and stadium shaders that write depth without discard |
| Sleeping Dogs / Tekken 6 / GTA IV ports 402, 403, 422 | present, off by default | PES's busy threads make 0 yields and 0 short sleeps in play: lock contention is not visible; census before enabling |
| PGR4 ports 710-714 | present (exact) | |
| NFS MW platform notes | outline read (threads, clocks, presentation) | nothing PES-specific beyond what the base has |
| Crash of the Titans NOTES.md | tiling sections read | its fix (one command-buffer pass, tile packets honoured) is what Renut's API-level capture already does: PES's draw log shows 0 replayed command buffers, so no geometry is repeated per tile; the tiling only grows the target to the tiles' extent (832 guest rows), measured by pes18_diag_tall_rows |
| Max Payne 3 PS4 DEVELOPMENT.md | read | audio wait in Sleep(0) steps on the main thread (PES: 0 sleeps on the main thread in play, not present); native mixer (lead for CRI's mixer); priorities/affinity balancing (PS4-specific; Horizon time-slices 0x3B) |
| Pinyon Shift survey | 404 at the given path | |
| FoxDen, Sider | not read (PC builds, 64-bit code: structures only, no addresses) | |

## Ledger (bottleneck -> technique -> status)

| # | Bottleneck (ms, stock) | Technique | Status | Expected | Risk | Verification |
|---|---|---|---|---|---|---|
| 1 | game state 60/30 | cinematic marker sub_8292DC08 (done, console-verified) + replay state machine sub_83A17958 (+8) | marker in; state machine verifying | correctness | low | PC captures every 2 s against transitions; console |
| 2 | host mip levels 3.6 / 7.1 | skip levels no draw samples; build levels at first sampling | investigating | up to 3.6 / 7.1 ms | low if pixel-identical | sampled-LOD census, frame diff |
| 3 | colour resolves 3.6 / 8.6 | hand-over of more destinations (scaled with levels refused today), partial-surface hand-over | todo | 1-5 ms | medium | render-target compares |
| 4 | main pass 1248 rows (10.2 / 43.8) | prove rows 1080-1247 unused, then scissor | CLOSED, no gain: no draw's viewport reaches past the 720-row header (pes18_diag_tall_rows, rg4 run: 0 of ~50-110 k draws per 10 s), so the rows are never rasterized; resolves name the whole 832 rows but dirty-rect copies only changed rows | up to ~1.4 / ~5.9 ms | high (Android port clipped the crowd) | producer/consumer trace, captures |
| 5 | grass shells D4E4/FC22 (~5.7 / ~35) | early depth, earlykill check, instruction/register cuts, sampler specialization | todo | large in replays | medium | uam disassembly, A/B, captures |
| 6 | replay render mode (3.5x play) | find the extra passes: shadow map (3.8), draw count, grass density, LOD | todo | large | medium | per-pass GPU profile play vs replay |
| 7 | CPU: 3 job workers 9.6 ms/frame each | fresh stock bulk list + regen; worker functions are real FP/vector work (no polling) | regen pending | 10-20 % of worker time | low (exact copies + guard) | run_pc_verify, console profile |
| 8 | CPU: CRI ADX2 (Atom) sound thread 83B94D88, 50 % of a core (the image's CRI Atom 2.12 / ASR / ADX / HCA strings) | per-voice update natives; or core 3 (needs approval) | todo | up to half a core | low / needs approval | profile, audio census |
| 9 | free kick 66.6 ms frame | fresh deterministic stock profile; check display quantization | todo | | | |
| 10 | eight players | 23 four-user loops, the side-select rows, match human records | mapped | mandatory | high | simulated pads, then 8 physical |

## Checklist

- [x] Stock-clock baseline with clock line (out/hw/prof_stock)
- [x] Base ports 756-759 synced (built in the next regen)
- [x] Game state 60/30 from the cinematic marker (console: 9 stretches switched)
- [x] Replay state machine: states 1->2->4->5->6->1 per replay on PC (rg4); console check pending
- [ ] Host mips census and fix
- [x] 1248-row trace (no gain: rows never drawn)
- [ ] Grass shader disassembly and A/B
- [ ] Regen with fresh stock bulk list + base 756-759
- [ ] Free-kick deterministic profile
- [ ] Handheld clocks and 720p handheld baseline (needs the console undocked: the user)
- [ ] Four-core mode prepared (forwarder needs approval)
- [ ] Eight players: side-select rows, 23 loops, 4v4

## Notes added during the campaign

- CRI thread hot spots (uninlined profile): sub_83BA02D0 (13 %) and sub_83BA0148 (9 %) are VMX FFT butterfly stages
  (vmulfp / vnmsubfp / vmaddfp with constant vperm masks), most likely HCA's inverse transform: a NEON native for the
  pair is a candidate (exact: same operation order, verified by the guard). sub_83BD03A0 (5 %) is a large
  scalar routine (1523 instructions).
- The side-select screen builds 4 rows in sub_82BBD0D0 (`row < 4`, layout slot per row).
- Stock shader-level profile (out/hw/shaderprof/renut_021.log, NRO 6b1b5959, CPU 1020 / GPU 768):
  - Gameplay 25.5 ms: F1B63FD0 3.9 ms (one 1920x1080 draw, 1.7 M px: 2.3 ns a pixel; 10 fetches, 35 exp/log/pow,
    mostly the per-fetch format/gamma conversion), host mips 3.5, BE2F7EB3 3.2 (one 1248-row draw, 11 fetches),
    grass D4E4 + FC22 4.3 (2.0 M px), 1280x832 resolves 1.8 (8.3 M px a frame), 1280x720 resolves 1.2, depth
    resolves 1.0, 5608A32B at 960x540 1.0, present 0.76.
  - Replay 112 ms: grass 45.2 (16 M px), 634A326B 15.2 (replay only: 36 draws, 13.1 M px, 7 discards),
    host mips 7.1, DC82BB6D blended 5.2 (74 draws, 8.9 M px), 1280x832 resolves 3.9 (14.8 M px), 1280x720 resolves
    3.3, BE2F 3.3, shadow map 2.4 (275 depth draws), F1B6 2.1.
  - Next GPU checks: does the conversion code in F1B6 / BE2F fold at pipeline creation (sasrt_gpu_plain_fetches
    counts 0 in play windows)? uam instruction counts of the specialized variants; why 8.3 M px of 1280x832 resolves
    a frame (3.5 surfaces' worth).
- 2026-12-13 evening, the user's handheld match (forwarder, four cores; out/hw/user_hh):
  - Four cores verified: `process cores 0xF, system core 3`; CRI ADX2's thread and the base's deko3d command stage on
    core 3; core 3 idle 1-4 % for most of the match (saturated). Handheld stock clocks verified: CPU 1020, GPU 460.8,
    memory 1331.2 MHz. Handheld 720p: 55-67 fps windows, the three job workers 50-75 % each: CPU-limited in part.
    To measure: four cores with CRI on core 3, four cores with pes18_cri_system_core = false (the stage alone there),
    three cores.
  - Flicker: 64 [flash] textures (DXT1/DXT5 over 8_8_8_8 UI destinations). Fixed two gaps of the encoder write-back
    (commit 6fc5fd33: store cards marked; reinterpreted destinations written back at every resolve). Console run
    flicker2: 12 [flash] lines, the 12 destinations written back at every resolve; the scoreboard drew as white boxes
    for its first capture (325 s) and right 4 s later: a first-appearance case still to explain. The pause at 300 s
    came before kick-off on the console (match at ~325 s): the Game Plan screen was not reached.
  - The user's two screenshots are in the Switch album (outside the authorized folder): asked for.
- 2026-12-13 night, the console freeze (run kits2, build ea757eb7, log renut_028):
  - The run was in four-core mode (`process cores 0xF`): since the user's forwarder became the first HOME icon, the
    takeover scenario's R + A launched hbmenu inside the forwarder's process. So were flicker2 and kits1 (no freeze).
  - The log's last readable line (20:37:36, ~70 s, the match load): `[gm] fallbacks: ... 1 chunks mapped page by page
    (first failed map 0xD401)`; then SD garbage (power-off). 0xD401 = kernel error 106 InvalidMemoryState: part of a
    guest chunk's destination in a view already mapped. The fallback (port 56, mk9-nx's boot hang) maps page by page
    and counts the chunk as mapped; a page that failed for another reason then faults for ever (FaultIn answers "already
    there" and the handler emulates). Five other runs of the same and earlier builds had no fallback at all.
  - The CPU profile of the frozen run (rex_profile.prev.log): core 3 still 47-56 % idle in the last window (~70 s): not
    starved before the freeze. A fault loop on a core-3 thread (CRI ADX2 at 0x2D, the command stage at 0x2E) would
    starve the system's services there (sys-autopilot timed out): the hypothesis for a whole-console freeze where three
    cores would only hang the game.
  - Diagnostics added: mem_fault_watch (a 1 s watchdog logging the fallback's failed pages with their result, and the
    faults repeating on chunks counted as mapped with address and core); write-back start/end with its time.
  - Kept: out/hw/stable/pes18_stable_224c1de7.nro (the build the user played a full match with, from its ELF).
- 2026-12-13 night, the controlled reproduction (repro1, the user's one authorized test): aborted before the match.
  The takeover of the forwarder starts PES directly; the diagnostics build (db233ad9) crashed at boot ("The software was
  closed because an error occurred"): its game log stops right after the guest window's creation, where the new fault
  watch started a thread inside the first AllocFixed. Not the freeze. Fixed: the watch starts from the pre-launch hook
  (StartGuestFaultWatch). The stable NRO (224c1de7) and the player settings were put back; no further test without the
  user's go-ahead.
- 2026-12-13 night, the second controlled test (repro2, build e42afb9b): not a freeze. Every launch of the diagnostics
  builds (db233ad9, e42afb9b: three in three, logs renut_030 to renut_032) stopped about 1.7 s after start, each log
  ending where the fault watch's thread was being started (inside AllocFixed for the first, at the pre-launch hook for
  the second): a std::thread on the Switch (the SDK's thread wraps expect pthreads to be guest threads). The "10
  minutes of play" were the console at the error dialog; the close step's A on HOME then relaunched the forwarder once
  (renut_032), which crashed the same way. The freeze is still not reproduced.
  Fixed (not yet run): the watch is a libnx thread (RexGmStartWatch: threadCreate, priority 0x3B) writing to stderr
  (rex_stderr.log, flushed), as the stall watch writes outside the logger. The close scenario's A must not run when no
  software is open: to change before the next test. Stable NRO 224c1de7 and the player settings back on the card.
- 2026-12-13 22:41-22:48, the third controlled test (repro3, build d7004322; four cores through the forwarder):
  - Startup: fine (the libnx-thread fault watch no longer stops the NRO). Main menu at 52 fps on a screenshot.
  - The checked driver (tools/autopilot/pes18_checked_run.py) misread two signals and was corrected while the same
    launch ran (no relaunch): a log the game holds open reads as 0 bytes / HTTP 404 through sys-autopilot (it was
    taken for a disconnect, then for a failed startup); liveness is now the game's own captures folder (a closed file
    every 3 s), and only a failure to reach sys-autopilot counts as a disconnect.
  - The game ran: a new capture between every check from 230 s to 385 s; the last screenshot (368 s) shows the match
    at 2:14, rendering right. At 395 s sys-autopilot reset the connection (WinError 10054): all automated testing
    stopped there, nothing sent after it. The console's state (frozen or not) is for the user to see.
  - Same moment as before: the first minutes of a match, four cores. The game's log, rex_stderr.log (the fault
    watch's lines) and rex_profile.log can only be read after the console is back.
- 2026-12-14, after test 3 (no hardware since; the user's rule: no console test until the freeze is explained and a
  test is authorised):
  - Test 3's logs (repro3/after): the game was not hung (the replay viewer with the input script over), no fallback.
    The one real hang stays kits2 (renut_028): 1 chunk mapped page by page (first failed map 0xD401), 0 unmaps page
    by page before it, so no page was left behind by a failed unmap. Window at 0x575F800000 (39-bit address space).
  - Ryujinx isolation (the user's rule, STREET12-NX may run its own emulator): PES18-NX's own copy of the emulator
    in C:\github\PES18-NX\emu\ryujinx (STREET12-NX's binaries without their portable folder) and emu\dotnet; data
    root C:\github\PES18-NX\ryu-data\pes18 (config, keys, SD, saves, shader caches, logs). tools/run_ryujinx.ps1
    defaults to them, refuses only when its own exe runs, never touches another Ryujinx and marks a run beside one
    as not a benchmark. memfix1 had never run (the old default D:\New folder\... no longer exists).
  - memfix2 (Ryujinx): the game ended at 36 s on RexSpecLoadSelfTest (the deliberate load behind the last physical
    view; Ryujinx delivers no data abort). Skipped without a loader now. memfix3: 420 s, input script to 390 s, no
    invalid access, [gm watch] running.
  - Credible cause of the 0xD401: the kernel places each new thread's TLS page itself, in its TLS/IO region (64 GB at
    random in a 39-bit space; no svcGetInfo names it). virtmemFindAslr can put the 4.5 GB window over it, and the
    window is mostly unmapped (lazy views), so a TLS page can land inside it: the next chunk map there fails 0xD401,
    and the guest's accesses at that address read and write the thread's TLS (its IPC buffer) without any fault:
    garbage IPC to system services would explain a whole-console hang. Fits: rare, at match load (thread churn), four
    cores / 39-bit. The 12-13 bad-page fix cannot stop it (no fault happens there).
  - Fix (91989078): RexGmInit reserves 64 GB (2 GB in 36-bit) on each side of the main thread's TLS while it finds
    the window (mem_window_avoid_tls, default on); [window tls] logs window, TLS and overlap; failed pages record
    their MemType (foreign: not ProcessMem); the watch scans the window every 10 s ([gm scan] in rex_stderr.log).
  - To confirm on the console (needs the user's authorisation): [window tls] says "is outside", [gm scan] foreign
    blocks 0, no fallback over a long four-core match; and, if a fallback ever happens again, its page type.
  - tls1 (Ryujinx, build 91989078, 420 s, input script to 390 s, no invalid access): [window tls] window
    0xD53600000-0xE73601000, main thread TLS 0x8004200, exclusion used, window outside it. [gm scan]: types seen
    mask 0x8001 (Unmapped and ProcessMem only: the views' type is as assumed), 0 foreign blocks. Ryujinx puts its
    TLS region at the bottom of the address space without randomisation, so it cannot reproduce the overlap; only the
    console can confirm.
- 2026-12-14 05:08, the fourth controlled test (tls_hw1, build 91989078, four cores through the forwarder; the user's
  authorisation for one test): the stable 224c1de7 NRO and the player toml were checked on the card (hashes equal),
  the test NRO (sha256 04170e08...) and out/hw/pes18_kits.toml put in their place, HOME checked on a screenshot
  (nothing running, the forwarder highlighted). One A at t=0.3 s; the game made renut_034.log by 10 s and a capture
  by 12 s; at 21.9 s sys-autopilot reset the connection (ConnectionResetError 104). All automated testing stopped
  there; nothing sent after it. The card still holds the TEST NRO and the TEST toml (input_script): to restore only
  with the user's go-ahead to reconnect. Not yet read: renut_034.log ([window tls]), rex_stderr.log ([gm scan], [gm
  watch]), rex_profile.log (clocks, cores).
  - A second hypothesis to weigh against the TLS one: three of the four sys-autopilot drops (kits2 at ~70 s, repro3
    at 395 s, tls_hw1 at 22 s) came in four-core mode with the CRI thread and the command stage pinned on core 3 at
    priorities 0x2D/0x2E; system services on core 3 starved by them would drop sys-autopilot whether or not memory
    is involved. The logs decide: a TLS overlap or foreign block in [window tls]/[gm scan], or core 3 saturated in
    the profile's last window.
- 2026-12-14 05:12-05:20, tls_hw1's logs (the user's permission to reconnect, collect, close and restore):
  - The game was NOT frozen: on reconnect (uptime 26358 s, no reboot) PES was at kick-off of the match, 37 fps on
    screen, its log continuous to 05:15:57. Closed by HOME, X, the prompt checked on a screenshot, A; HOME then showed
    no "Playing". Stable 224c1de7 NRO and the player toml back (hashes equal to out/hw/stable and dist).
  - Startup lines: [window tls] window 0x4E62A00000-0x4F82A01000, main thread TLS 0x146B9FC200, kept out of
    0x46B9FC200-0x246B9FC200 (used), window outside. rex_profile.log: CPU 1020 / GPU 768 / memory 1600 MHz (stock),
    process cores 4 (mask 0xF); "process cores 0xF, system core 3" in the game log.
  - Memory: no [gm] fallback line, [gm scan] at +0 s mask 0x8001, 0 foreign blocks, and no later scan line (it prints
    on change only): no 0xD401, no foreign page all run. One run: not proof the collision is gone.
  - Core 3 (threads pinned there alone, % of one core per 10 s window): 4-9 % around the 22 s drop, 12-16 % in the
    menus, 34-49 % in the match (the CRI thread 27-42 %, the command stage 2-7 %, the Audio Worker ~1.4 %). Not
    saturated by our threads at the drop. The system's own share of core 3 is not in the profile.
  - Deadlock: none (the game went on through the menus into the match after the drop).
  - sys-autopilot: dropped at 22 s while the game ran normally; answered status and a screenshot ~7 min later, reset
    on the next captures listing and two status calls, answered again 30 s later; and after PES was closed it reset
    once more during the 11th download of a 6 MB capture. So the drops of tests 3 and 4 are sys-autopilot's own
    connectivity (with PES running or not), not a hang of the game or of the console. kits2 (the user restarted the
    console, SD garbage) stays the one real system hang.
  - rex_crash.log (6 entries, first read now): std::terminate (std::system_error ENOSYS) then diagAbortWithResult
    0xD159, all from ea757eb7+changes and db233ad9: the std::thread in AllocFixed at boot (repro1/repro2's known
    crash, fixed in d7004322). None is from kits2 or tls_hw1.
  - Captures: side select (the 3x4 slot grid) and a replay viewer render right; capture names repeat across runs, so
    their run is not certain. The kick-off screenshot (this run): crests and name bands right.
  - Safer four-core layout (pending a console comparison): pes18_cri_system_core now false by default (the CRI thread
    on cores 0-2 with the game's threads; core 3 keeps the command stage at 0x2E and the Audio Worker at 0x2B). The
    base's porting notes: Horizon's file-system services share core 3, an audio mixer there made SD reads 4-7 ms
    against 0.96 ms, and a streaming game keeps its heaviest threads off core 3. NetherSX2_nx's original pins its
    background threads alone on core 3 without priority changes; the base adds the mixer at 0x2D and the stage at
    0x2E (below the audio output 0x2A and Audio Worker 0x2B). Four-core mode is not disabled.
  - The comparison (same NRO out/hw/test/pes18_cores_pending.nro, same route, out/hw/pes18_cores_{A,B,C}.toml, one
    authorised launch each through the forwarder): A banjo_system_core = 0 (core 3 left to the system: three cores
    for the game), B banjo_system_core = 1 with the CRI thread off core 3 (the new default), C as tls_hw1 (CRI on core
    3). Measured each: fps per window, core-3 load, sys-autopilot response time (the driver now records status_ms
    each check and lists the captures folder every 30 s), SD read SLOW lines, audio gaps, [gm] lines.
  - Driver: refuses to start without Pillow (the close check needs it; msys2's python has none, so tls_hw1's close
    was done by hand on screenshots): run it with out/venv/Scripts/python.exe.
- 2026-12-14 05:38-06:20, the A/B/C core comparison (the user's authorisation; one launch each through the forwarder,
  docked 1080 native, dynamic resolution off, stock clocks (checked in each profile), the same NRO
  out/hw/test/pes18_cores_pending.nro (sha256 75ca3247...) and route; tomls out/hw/pes18_cores_{A,B,C}.toml differ only
  in banjo_system_core / pes18_cri_system_core; captures every 15 s, driver screenshots every 300 s, captures listed
  every 30 s; stable NRO and player toml put back and checked after each run). Numbers: tools/pes18_cores_compare.py.
  Segment 200-450 s (covered by all three; the same content by the input script):
    A core 3 left to the system:  37.9 fps, 1 % low 9.7, p99 90.2 ms, render thread 11.4 ms, GPU 33.7 ms,
                                  SD SLOW reads 88 (mean 31.7 ms, max 1517), core-3 pinned load 0 %
    B four cores, CRI off core 3: 39.3 fps, 1 % low 8.3, p99 40.9 ms, render thread 9.2 ms, GPU 23.7 ms,
                                  SLOW reads 107 (mean 23.9 ms, max 1073), core-3 pinned load mean 7.1 % (max 10.3)
    C four cores, CRI on core 3:  36.2 fps, 1 % low 7.7, p99 45.1 ms, render thread 6.5 ms, GPU 22.5 ms,
                                  SLOW reads 138 (mean 17.0 ms, max 617), core-3 pinned load mean 29.1 % (max 108 %)
  Menus (< 200 s): 55.6-55.9 fps in all three. Audio: 0 requests without data in all;
  silent gaps A 3, B 1, C 0. Memory: no fallback, no foreign block in any run. sys-autopilot status median 59 / 64.5 /
  66 ms. Every run lost sys-autopilot (A at 565 s, B at 461 s, C at 570 s) with the game alive each time (reconnected
  within 30 s; two screenshots 6 s apart differed: replay viewer animating, the match clock 14:01 -> 14:41), A too,
  where none of our threads ran on core 3: the drops are not caused by the core-3 layout. Graphics: menus, side
  select, stadium cinematics, the centre-circle banner, the match HUD and the replay viewer all render right.
  - Chosen: B (the new default, pes18_cri_system_core false, four cores kept). Best fps and p99 of the three in the
    shared segment, core 3 left mostly free (7 % against C's 29 % and saturation peaks); A loses the command stage
    (render thread +2.2 ms, GPU time +10 ms a frame, p99 twice B's). One run each: the fps differences (4-8 %) are
    within what one run can show; the core-3 load difference is not.
  - Still far from the targets: the match at 36-39 fps (GPU 22-24 ms a frame), cinematics and replays 13-25 fps (GPU
    36-73 ms): GPU-bound, the main campaign's work.
- 2026-12-14, base ports 758-766 (commit 2fceec78; baseline tag baseline-pre-sync-760-2026-12-14 and the bundle
  C:\github\PES18-NX\backup\pes18-nx_pre-sync-758_2026-12-14.bundle before it). tools/ult_port_sync.py: 58 files
  merged clean, 16 new, 0 conflicts; the guest-bounds step, the write-back fixes and the system-core layout stay.
  - prefetch_ahead.txt / silent_stores.txt held Beautiful Katamari's 48 rules and 11 stores (one rule, 827A5B44
    "ahead", had landed in PES's code): emptied (docs/memory-predictor.md step 1); PES's own from its recordings.
  - The predictor's tests need devkitPro's clang64, not on this PC: they take RENUT_CLANG (llvm-mingw clang 23);
    prefetch_ahead / prefetch_tune / prefetch_rel_earlier / silent_stores / codegen_stamp / batch4 tests pass.
  - Port audit against PES's console logs (cores_B, renut_036):
    758 (switch_thread_cores "NAME=0xF@3", switch_overlay_own_thread): off upstream, its final form never on a console;
        not taken. To compare against configuration B only by its own console A/B.
    759 (renut_marks_learn_most 16, renut_fallback_groups_compared): on. PES never logged "chunks learned" (the
        8-chunk limit never reached); the fallback-groups half can lower the render thread where deltas go without
        marks: PC A/B on the render thread's time.
    760 (renut_interval_memo_gate): on. PES's interval memo answers nothing ("0.0 MB not read again" in every report):
        the gate stops asking it; the same answers.
    761 (renut_handover_min_texels 4097): PES's read-back resolves are 64x16 and 80x45, none 64x64: not the kit /
        crest / UI corruption (that was the DXT write-backs, fixed 2026-12-13). Kept as the base has it.
    762 (codegen stamp): taken; codegen.ps1 passes --ignore-stamp.
    763 (rel, --earlier): taken with the tools; used in PES's own search.
    764-766 (game-code batch 4, LTO link): taken; need this regen.
  - input_script_reads_per_s (sdk/src/input/input_system.cpp): the script's clock in the game's controller reads, so
    the slow recorder build reaches the same screens as a normal run.

### 2026-12-18: first console runs of the synced build (4077e006 + 317099d8; out/hw/base767_d1..d3)

Docked 1080, stock clocks, configuration B (core 3: command stage + Audio Worker), the 767 shader package and DKSH
cache (out/dksh/deko3d_shaders_767.bin, then the same with run 1's 111 run-time compiles appended).
- **Route.** The HOME tab's featured tiles rotate between boots (LEAGUE / AFC Champions League / EDIT / FREE TRAINING
  in the tile the old route picked), so the old timed route wandered (d1: an Xbox Live prompt, then Europa League "New"
  and its group stage: that run may have begun a Europa League save in PES's own test save data on the card). New
  route (out/hw/route_matchtab2.txt): RB to the MATCH tab, PLAY NOW, Exhibition Match (no save), side select, Live
  Update "No". On the console the kick-off took no A in 6 minutes (d2: 0:00 on the clock from 377 to 703 s, the world
  animating); presses cycling A, X, B from 330 s kicked off (d3). The console's save may map pass elsewhere or the
  kick-off wants another button: to settle before the route is relied on.
- **d3 (720 s planned; sys-autopilot reset its connection at 553 s, the game alive at 19:06 of the match when it
  answered again; closed by hand with the checked close).** Play 340-510 s (Estadio de Escorpiao, Union v Kobenhavn,
  random Play Now teams): 49-53 fps in open play, GPU 16-19 ms a frame, render thread 4-5.5 ms; replays / close-ups
  21-23 fps at GPU 39-41 ms. Menus 55-60 fps. No 0xD401 fallback, 0 foreign blocks, audio 0 underruns.
  Against B (old build, 2026-12-14): 38-40 fps at GPU 23.7 ms in play. Not a controlled A/B (other stadium, teams and
  cameras; B's draws a frame 300-440, d3's 180-290): the stadium and teams have to be fixed before the gain is
  quoted. Still GPU-bound in play (16-19 ms against 16.7) and in cinematics (39-41 ms against 33.3).
- d1 and d2 never played a match (menus and an un-kicked-off kick-off): not baselines.

### 2026-12-18: graphical work on the synced build
- **Regression suite** (tools/pes18_gfx_regress.py, PC): scenarios `menus` (title, main menu, the five tabs) and `match`
  (the MATCH-tab route, kick-off, four minutes with HUD and replays); per run the [flash] count, first-sight
  write-backs, refused formats, pure-white / magenta 16x16 blocks, black captures, and a contact sheet. Baseline
  `before767`: menus 0 flash, match 26.
- **First sight of a reinterpreted card (pes18_flash_first_writeback, on).** A texture made from guest memory over a
  resolve destination is the stale-card path; the 2026-12-13 fix writes such a destination back at its later resolves
  only. Added: at the first sight, a UI-sized destination whose pages the store cards show unwritten since its resolve
  is written back before the texture is made. Measured: PC match 31 first sights and console fix767_d1 32, every one
  with its memory written since the resolve (the CPU's newer data, or the encoder write-back already there), so no
  stale first sight occurred in these runs and the guard wrote nothing back. Kept as a guard, not claimed as a fix.
- **Encoder write-back stalls (console fix767_d1):** single write-backs of 281 ms, 554 ms and 2,019 ms ("[pes18
  writeback] N done in"): each waits for the GPU. A bottleneck-report item (hitches), not a picture fault.
- The user's two album screenshots never reached the repository (outside the authorized folder); the reported
  symptoms (menus, substitution cards) are what the suite targets. A substitution scenario is still to add.

### 2026-12-18 (evening): the user's glitch screenshots (reference/graphical-glitches, 28 album shots)
Classes: A team-select panels (#5 #7 #21: crest replaced by arrow glyphs, white triangles, panels missing while the
list scrolls); B lineup players torn (#10 #11); C kit DXT block noise (#2, 2026-12-13, before that day's write-back
fixes); D stadium big screens (#1 #3 #14: crests as stripes, a dash pattern); #12 the HOME tab's tile animation
flicker (the user's note).
- **Reproduced on the PC** (so not deko3d-specific): B at the lineup's player swap (269 s with the MATCH-tab route); A at
  every team-list scroll step (tools/pes18_flicker_scan.py on a 600-frame video: one-frame whole-UI faults ~18 frames
  after a press). Both gone with rr6_frames_ahead 0: data read late, one frame ahead.
- **B root cause (RenderDoc, D3D12 back end; RenderDoc 1.46 in C:\github\PES18-NX\tools-ext with the user's approval):**
  out/pc_runs/lineup_rdc capture 07: the player models render right into their 364x720 target; then the full-screen
  copy pass (event 226, 3 vertices) drew with (-2,2)(-2,-2)(2,2) instead of its own (-1,1)(-1,-3)(3,1): the next draw's
  vertices, written by the game for the next frame before the render thread read this one's. Fix: the base's
  sasrt_renut_kick_stream_copies (a kick's dynamic streams copied on the game thread), on in
  app/pes18_switch_defaults.toml. PC lineup: no torn frame; team select: the crest/panel corruption gone.
- **A, what remains with the copies on:** one-frame faults where the game's UI batches an element (6 vertices, its own
  clip rectangle in c241-c244) into the 96-vertex glyph batch (one 102-vertex draw) and draws it unclipped: a white
  shape, a missing header. The vertices are right (RenderDoc ts_rdc 06/07); the game's batching differs by frame
  timing. Open.
- **Kits (C):** PC celebration close-ups clean (out/pc_runs/longmatch 451/454 s); not reproduced, not claimed fixed.
- **Stadium screens (D):** needs a stadium with a big screen; KONAMI Stadium has none. Open.
- **Cost of the copies:** PC 78-129 ms a 10 s of the game thread; console menus/lineup 75 ms a 10 s (kc1b). Match
  figures pending (sys-autopilot drops cut kc1 twice).

### The game's own frame-rate targets (D3DRS_PRESENTINTERVAL, logged by the new hook; out/pc_runs/longmatch)
Interval 1 (60 fps) in open play; interval 2 (30 fps) for the pre-match fly-over, replays (auto and the replay
viewer), set pieces (goal kicks with their tip, the keeper's), the goal celebration and "Today's Goals". The user's
targets (60 in play, 30 allowed for set pieces, replays, celebrations, entrances) are the original game's.
pes18_game_state's cinematic marker could follow this interval instead (exact, from the game).

### Console route incident
The A/X/B in-match cycle (runs fix767_d1 and earlier PC runs) pressed X in the replay viewer ("Save Replay") and A
("Create New"): fix767_d1's log shows XamContentCreate 'REPLAY00000000' / 'REPLAY00000001' and "'REPLAY00000000'
written again" in PES's save data on the card (/switch/pes18-nx). The route is A/B only since (out/hw/route_matchtab3.txt,
the suite's match_route).

### Eight players: the dump experiment
Select Sides moved HOME -> AWAY: the screen's own icon list (0x6FDA0288: 1 HOME, 2 AWAY, a node of 0x48 bytes) changes;
with the change accepted (B) the paused match's memory still changes in ~800k words (crowd, camera, UI): the match-side
assignment is not isolated yet (a candidate 0x83E1A154 is a kernel object's state). Next: dump at the kick-off with the
pad on HOME vs a run with it on AWAY (two runs, the same frame), keyed on controller-index values.
- Console kc runs (2026-12-18 late, out/hw/kc0, kc1b, kc1c; NRO ef9f8f2f): sys-autopilot reset its connection in every
  run (43, 250, 458, 593 s), the game alive each time (closed by hand with the checked close). kc1c's route missed the
  MATCH tab (RB before the menu) and A started Skills Training (Dribbling); its log shows only opens of existing save
  content, nothing written. Route now LB, LB, RB at 160-165 s (out/hw/route_matchtab4.txt). The in-match cost of the
  kick copies on the console is still to measure.

### 2026-12-19: kick copies on the console, the controlled A/B (out/hw/ab2_k1 vs ab2_k0; route5, B only)
Both runs: the same NRO (35c87af3, 767kc), the same DKSH cache, stock clocks, the match from 330 s; ab2_k0 adds
sasrt_renut_kick_stream_copies = false. Medians of the 10 s windows (play: GPU < 26 ms a frame; replay: the rest):

| run | play windows | fps | render thread ms | GPU ms | replay windows | fps | GPU ms | kick copy ms / 10 s |
|---|---|---|---|---|---|---|---|---|
| ab2_k1 (copies on) | 26 | 48.0 | 5.39 | 19.7 | 10 | 17.5 | 53.0 | 192 (scan + checks + copy) |
| ab2_k0 (copies off) | 21 | 49.8 | 5.07 | 18.1 | 15 | 15.4 | 60.8 | 0 |

The copies cost ~1.9 % of the game thread (192 ms in 10 s). The 1.8 fps gap in play comes with a 1.6 ms GPU gap, which
the copies (CPU, game thread) do not explain: the two matches' scenes differ (camera, replays: 10 vs 15 windows), so
the gap is within run-to-run spread and the copies stay on (they fix the lineup tearing, B). Neither run wrote save
data (XamContentCreate mode 3 opens only). Play is below 60 on the GPU (18-20 ms a frame) with or without them.

### 2026-12-19: Select Sides traced with a guest memory watch (PC; pes18_diag_read_watch, app/src/pes18_players.cpp)
The indirect-call census across the close (snapshots every 10 s) found only 5 targets new in the close's window
(82D90E30 -> 8248BA70 / 8248BBF0, 30 calls each; 82BD1960 -> 82AF8058; 839399D0 -> 837A58D0; 82D9F6F0 -> 82CA6808): the
close's work is in direct calls. The heap moves between runs (0x6FDA0288 held another object the next run), so the new
watch finds its words itself: diff,T1,T2,T3,T4,TO keeps the words that read 1, 2, 1, 2 at four seconds (HOME, AWAY,
HOME, AWAY), puts PAGE_GUARD on their pages and logs every access by host instruction with four callers (symbolised
from renut.pdb: the guest functions), first/last second and the value written. Routes in out/pc_runs/sides_dump.
- The screen's own state (route_pattern: RIGHT, LEFT, RIGHT inside one opening; 240k words read 1, 1 kept): a word at
  heap offset 0xD1C4 (706FD1C4, then 7073D1C4), written by sub_82D8CB68 <- sub_82D916F8 <- sub_8392BD18 (the UI
  module beside the census's 82D90E30) and recycled once the screen closes (0 / 2 / 1.0f by sub_83923DC0).
- The applied assignment (route_applied: AWAY, close, HOME, close, AWAY, close, resume; checked on the captures;
  245k words read 1 at the first second, 3 kept): 6FF34998 and 6FF349D8 (0x40 apart) read once at the resume (438.18 s)
  by sub_83490C50 <- sub_83491790 <- sub_835FF150 <- sub_835FF9A8, and 706FF67C set to 0 after the resume by
  sub_82984B90 <- sub_82984FF8 <- sub_829852D8. Nothing reads them in play: the match copies the assignment at the
  resume. Next: watch what sub_835FF150's chain writes at the resume (the per-frame controller -> side table).
- The UI (pes18_local_players 4 vs 8, out/pc_runs/side4 / side8 at 180 s, identical): four fixed rows, the centre
  controllers of pads 2-4 coloured red, yellow, green (rows 3 / 4: yellow / green; the user's 8-player reference has
  User 3 green, User 4 yellow), pads 5-8 not shown; footer LB "Normal" RB. Eight rows and the colours 5-8 need the
  screen's layout and its colour table: not started.

### 2026-12-19: #12, the HOME tab's tile animation (PC, 900-frame half-size videos at 110 s, tools/pes18_flicker_scan.py)
- Kick copies off (the PC default; out/pc_runs/home12): 5 flagged frames, one every ~97 captured frames (~0.93 s, the
  animation's loop): for one frame the background's grey light shards draw over the tiles and the selected tile's
  cyan panel drops out (flick_0490.jpg) - the user's #12.
- sasrt_renut_kick_stream_copies = true (the console's setting since ef9f8f2f; home12_kc): 0 flagged.
- rr6_frames_ahead = 0 (home12_fa0): 0 flagged.
Same class as B (dynamic vertices read one frame late); fixed on the PC by the kick copies. The user's shot predates
them (2026-12-14); console confirmation at the next console session.

### 2026-12-19: pre-sync controlled run (out/hw/presync; stable 224c1de7, the kc0 toml and route)
sys-autopilot reset at 690 s (ping and TCP fine, /status reset; 8 lost pings in 780 s), the game alive (two different
screenshots, 43 fps in play), closed with the checked close, post restored the stable NRO, the player toml and the card's
DKSH cache. No save written. Results in docs/pes18-bottleneck-report.md (Clarifications): the sync is worth ~2.5 ms of
GPU a frame in play (main pass -1.4, resolves -1.1).

### 2026-12-19: free kicks and penalties, the game's own PresentInterval (PC, EXTRAS > TRAINING > FREE TRAINING)
Route: 170:LB (EXTRAS), A (TRAINING), DOWN, A (FREE TRAINING), A x5 through the side / team / kick-off screens; the
Training Menu opens by itself (~288 s): DOWN to Training Type, RIGHT once Free Kick, twice Penalty Kick (then Left /
Right Corner Kick, Free Training), DOWN x6 to OK, A. Free kick: the spot moved with the left stick (LSRIGHT@1.2 -> 35 m
with the goal in view; @3 or more lands in the box and the game makes it a penalty), then A, A (help, strategies),
B@0.4 to shoot. Penalty: X shoots here (B does not), the run-up and power bar seen. Runs out/pc_runs/sp_fk6, sp_pk2,
sp_fk4/5 (penalties from a spot in the box).

| Scene | Interval the game asks for |
|---|---|
| Free kick (35 m and 62 m) | 2 (30 fps) from the set-piece camera (+ two one-frame 1/2 flips within 50 ms), through aiming, the kick and ~3.3 s of the ball's flight; 1 (60 fps) when play resumes. Seven cycles, the same each time |
| Penalty kick (11 m training and spots at 8-11 m) | 1 (60 fps) throughout: the camera, aiming, the run-up, the shot and the keeper's reaction |
| Throw-ins, open play (earlier: out/pc_runs/longmatch, setpieces2) | 1 |
| Corners | 1 after a ~2 s cut at 2 |
| Goal kicks, replays, celebrations, intros, half-time | 2 |

The 60/30 mapping is complete for the set pieces: the game itself holds free kicks at 30 and penalties at 60, so the
switch follows D3DRS_PRESENTINTERVAL (state 94, logged by Pes18PresentIntervalHook) rather than a scene list. Caveat:
the training mode's set pieces, not a match's (the same set-piece code by every sign: the same cameras and menus).

### 2026-12-19: A's remainder (team-select scroll, PC, 1200-frame half-size videos at 231 s; route5 + DOWN x15)
- Kick copies on, rr6_frames_ahead 1 (out/pc_runs/tsv_kc): 2 flagged frames. Frame 1195: the AWAY header gone, the
  AWAY list's white unclipped shape, and on the HOME panel the **stat bars recoloured: FW drawn green (MF's colour), MF
  blue (DF's), DF empty**, each bar taking the next bar's data - the user's "stat bars" item, in the same frame as the
  102-vertex batch fault. Frame 230: the AWAY list's shape only.
- Kick copies on, rr6_frames_ahead 0 (tsv_kcfa0): **0 flagged in 1200 frames.**
- sasrt_renut_diag_kick_late (tsv_late): in the scroll's 10 s window 889,385 of 896,291 fills were converted from the
  kick copies (1,398,718 / 1,401,244 the window before); 6,906 fills (0.8 %) still read guest memory at the conversion,
  one frame late; 1,714-5,154 late reads a 10 s kept out by the copies.
So the remainder is late data the copies do not cover, not the game's batching alone: with nothing read late (frames
ahead 0) the fault does not happen, and the faulty frame shows per-element data shifted by one element. Candidates: the
0.8 % of fills not noted at the kick, and shader constants (not part of the copies). Next: log which draws convert
without a copy in the scroll (stream kind, address, the draw's shader) and whether the bars' colour constants are read
at the kick or later. A fix there is a correctness change in the renderer, not optimisation.

### 2026-12-19: on the Switch OLED (767kc NRO, kick copies on; card restored after each run, no save written)
- **#12 and the UI's tint (out/hw/vis12; pes18_vis12.toml):** the HOME tab held from 60 s; bursts of 20 captures (the
  console's PNG capture takes ~0.6 s each, so a burst samples frames, not consecutive ones). 60 samples, none off its
  burst's median (no shard over the tiles, no dropped panel), no purple tint. At the PC's rate without the copies (one
  bad frame every ~0.93 s; 42 fps during the bursts) 60 samples would catch one with ~79 % probability: good evidence,
  not proof. The checked run's startup check stopped at 167 s (the burst lines pushed the frame and press lines out of
  the log tail it reads: a checker miss, the game alive on HOME at 42 fps), then the checked close.
- **Kits (C) and tint in a match (out/hw/viskit; pes18_viskit.toml, route5):** 67 captures 335-939 s (UNI v KNH, the
  same match the pre-sync run played), with celebration close-ups (425, 434 s) and replays: kits clean, no DXT block
  noise, no purple tint. Run closed by the checker (RESULT 0), 15 lost pings in 960 s.

### 2026-12-19: the lineup's player swap with the kick copies (PC, out/pc_runs/swap_kc2, 1300 frames from 284 s)
The AWAY model swaps between frames 1242 and 1243 (checked frame by frame): clean, no torn model; the scan flags 0 of
1300. On the Switch the swap cannot be recorded frame by frame (no consecutive-frame capture there; std::thread video
buffers would need ~0.5 GB): B's console check stays the one torn-frame-free sample of 2026-12-18.

### Stadiums (the lineup's STADIUM, LEFT from KICK-OFF, A; RIGHT cycles 17 entries)
Home Ground, Camp Nou, Giuseppe Meazza, San Siro, St. Jakob-Park, Estadio do Morumbi, Estadio Urbano Caldeira, El
Monumental, Estadio Alberto J. Armando, Saitama Stadium 2002, KONAMI Stadium, Metropole Arena, Estadio de Escorpiao,
Estadio del Nuevo Triunfo, Burg Stadion, PES LEAGUE Stadium, Random (out/pc_runs/stad3).

### 2026-12-19: A's remainder, what it is not (team-select scroll, 1200 frames each, kick copies on, frames ahead 1)
- **Uncovered vertex fills.** A kick copies a noted buffer's pages only once the render thread's fills read them within
  32 frames (g_fill_page_stamp), so a stream on a page not filled lately converts from guest memory at its first
  sight. Tried: small buffers copied whole regardless of the stamps (a trial key, 64 KB and 1 MB): coverage 99.2 % ->
  99.9 % (uncovered fills in the scroll's window 6,906 -> 834-858), copy volume ~1.55-1.70 GB a 10 s (about twice), and
  **still 2 faults in 1200** with the same signature. Reverted.
- **Index buffers.** Indices are read from guest memory when the render thread prepares a draw, outside the copies.
  Tried: the device's index buffer noted at each draw and its indices read from the kick's copy (trial key): the path
  was never taken in the scroll (0 index reads: these UI draws are not indexed), 3 and 3 faults in two runs. Reverted.
- Left: data the copies do not cover at all - textures the game rewrites every frame (the glyph / panel atlases,
  uploaded by the render thread from guest memory when it binds them) and per-draw state read late. The faulty
  frames' signature (an element taking the next element's look, a white unclipped glyph-batch shape) fits a texture
  read a frame late better than vertices. Next: count the scroll's dynamic texture re-uploads per frame and log
  their addresses in a faulty window; then the same treatment as the streams (a copy at the kick, or a hold of the
  render thread's upload until the kick's copy) if one of them is the atlas.

### 2026-12-19: crowd audit (one pass; PC, random teams with Y, kick copies on, 1400-frame half-size videos)
Clips: kick-off intros and pans at Metropole Arena, Burg Stadion, Estadio del Nuevo Triunfo and Saitama Stadium 2002,
open play, the loading tips (out/pc_runs/crowd_*): **0 flagged in 7,000 frames**; sample frames show complete stands,
varied shirt colours, no black / flat / grey spectators, no missing rows. The console's 1080p capture of a stand
(out/hw/viskit, 704 s) is the same. Not covered: night / rain (the stadium menu's presses missed; daytime clips), and
the PC's "1080" runs drew at 720 (the docked height keys are the Switch's), so the native-1080p crowd evidence is the
console's. The 360's crowd is low-detail by design (2D-ish far rows, simple front rows): nothing here was beyond it.

### 2026-12-19: Game Plan and Camera Settings (PC, kick copies on)
Camera Settings in the pause menu (out/pc_runs/gameplan, 0 of 1400), a goal kick's help and aiming (gameplan2, 0 of
1400), the lineup's Game Plan with random teams (gameplan4: New Zealand v FK Bunyodkor, its formation and player
screens under the "Simple Settings?" prompt, 0 of 1400; gameplan5 stopped at a second prompt, "To use Simple
Settings ... OK", 0 of 1400). Past both prompts: gameplan6 (below).

### 2026-12-19: A's remainder, small textures (pes18_diag_texture_uploads, pes18_kick_texture_copies; both off)
The scroll uploads only 28-90 textures a 10 s, nearly all 16x16 (format 6) from a pool at 0x167x-0x16Ax, each 1-4
times, every one a deferred read (guest memory at the kick's flush, on the render thread). Kick copies of the small
bound textures (noted at each draw, copied whole at the kick, the texture fills run before the copies are dropped):
38-40 % of those fills read from the copies (47 of 125, 26 of 68), the game thread's copy time +120-140 ms a 10 s, and
**2 and 1 faults** in 1400 frames: not the cause. Left in the tree off (no effect at the defaults).

### 2026-12-19: A fixed on the PC by frames ahead 0 in the menus (pes18_menu_frames_ahead0, on in the Switch defaults)
With every copy of late data ruled out, the faults are the game's UI batching under one-frame-ahead timing (the
RenderDoc finding of 2026-12-18: an element merged into the glyph batch with its clip constants unused). The render
thread now notes per frame whether a draw had the 1280x832 scene depth target (the UI binds a 1280x720 one); after 30
frames without, the game's Swap waits as with frames ahead 0, and the first scene frame restores rr6_frames_ahead
("[pes18 ahead]" lines: frames ahead 0 from boot, back to 1 at the kick-off, out/pc_runs/m0_match). Scroll
(out/pc_runs/tsv_m03): 0 faults of A's kind in 1400 frames; the 2 frames flagged are the list caught mid-scroll
(rows between positions, header, bars and panels right). Cost: the PC's menus 165 -> 63 fps (no overlap); the console
menus' rate (54-60 fps before) is to be measured with the next Switch build, batched with the Phase 10 rebuild.

### 2026-12-19: eight players, the live controller -> side table (not found yet: what is ruled out)
Runs out/pc_runs/sides_in12, sides_in01, sides_par (pes18_diag_read_watch; play resumed with presses so the input code
runs). 1/2 words: only the screen's UI nodes (0x40 apart; read once at the resume by sub_83490C50, then by the UI's
sub_834B5990). 0/1 words: 4012C010 and 401AE40C, read and written all through play by the input middleware's
sub_83632CA0 -> sub_8365C9A8 / sub_8365CCF0 - but the side-vs-parity route (a close with no change: the side reads
0 1 1 0 1, the closes' parity 0 1 0 1 0) drops both: they count the closes. What follows the side: the screen's own
4-entry table (reads [side, 2, 3, 4], beside the name "cmnPlateChoiceArea"), 1.0f animation objects, and words the
match's code reuses in play. So the applied side is not a 4-byte 0/1 or 1/2 value that play reads. Next: the same
filter on bytes (SIZE 1) and on a per-user bit mask, and the input middleware's user -> team calls (sub_8360EF18's
93 sites) watched at a press in play.

### 2026-12-19: eight players, the live controller -> side table FOUND (out/pc_runs/sides_b12)
The side filter on single bytes (1 / 2, the route with a no-change close): byte 409C654D reads 1 2 2 1 2 (HOME, AWAY,
AWAY, HOME, AWAY) and in play is read ~500 times a second by sub_831D49C8 (from the match engine: sub_83A38C98 /
sub_83A39170 <- sub_83A2F1F8 <- sub_83A375B8 <- sub_83A28F58) and once by sub_83951020 (one of the 23 functions that
loop over 4 users). sub_831D49C8's code: `for i in 0..23: count byte[obj + 0x36545 + i] == 1` (HOME), then the same for
2 (AWAY), each compared with 2. So: **object 0x40990008 (this run), a byte per user at +0x36545, 24 entries, 0 =
unassigned (the centre), 1 = HOME, 2 = AWAY; user 1 is entry 0** (the word read 01 02 00 00 with user 1 on AWAY: the
01 before it is another field). The engine's table already holds 24 users: the four-user limit is the UI's (four rows)
and the 23 loops bounded by 4, not this table. Game Plan past both prompts (gameplan6, random teams): 0 of 1400.
Palette 5-8 (RenderDoc of Select Sides): not done, folded into Phase 14.
