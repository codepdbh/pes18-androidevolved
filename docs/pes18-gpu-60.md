# PES18-NX: 60 GPU optimisations (Chansey's method), docked 1080 lines

The user's request (2026-12-12): 20 pixel-identical GPU and shader optimisations, then 20 more, then 20 more; all 60
audited for correctness, applicability, compatibility and gain; the validated ones implemented in one batch, each with
its own A/B switch; A/B tested on the console; the combined set tested. Pixel-identical, no resolution change, no
frame generation. The replays and close-ups first.

## The measurement (console, docked, stock clocks, 1080 lines; out/hw/prof1, renut_gpu_profile = 10)

Blocks at or above 20 ms a frame (replays, close-ups; 959 frames): **31.4 ms a frame**. Blocks at or above 9 ms (the
match's camera and the replays; 2,425 frames): 20.1 ms.

| Work (heavy blocks) | ms a frame | Note |
|---|---|---|
| draws 1920x1248 (guest 1280x832) | 10.33 | PS D4E4AE8D 3.69 (3.4 draws, ~1.5 M px), FC22A4F1 3.49 (3.4 draws), BE2F7EB3 2.62 (1 draw) |
| draws 1920x1080 | 6.61 | PS F1B63FD0 3.04 (0.9 draws, 1.3 M px, 10 fetches), B286F160 0.54, DF3A40B2 0.61 (13 draws) |
| resolve host mip levels | 5.29 | UpdateResolveMipsLocked: a draw a level into a scratch target, then a copy into the level |
| resolves | 4.50 | colour resolves at 1.5x |
| depth resolves | 1.00 | |
| draws 960x540 | 1.27 | PS 5608A32B 0.99 |
| draws 192x4992 / 96x2496 | 1.19 | PS E4DBEBC3 (45 draws), 5FE7B8B5 |
| present and overlays | 0.75 | |
| the match's camera (9-20 ms blocks): crowd PS 600AC3E4 blended | 2.39 | 323 draws a frame |

Render thread 2-12 ms a frame: the GPU limits the frame (docked 1080), the CPU does not.

## The candidates

Status after the audit: **impl** (implemented, its A/B switch named), **exists** (already in the base: its key),
**no** (not pixel-identical or not applicable: why), **later** (needs a measurement first).

### Round 1 (20): the passes the profile names

1. Host mip levels drawn straight into the texture's level (a per-level view as the framebuffer), not a scratch
   target and a copy: the copy and its barriers go (5.29 ms block). Same filter, same texels.
2. Host mip levels limited to the levels a draw samples (the sampler's max LOD and the fetch's mip filter: a
   bilinear, non-mipmapped fetch reads level 0 only).
3. Host mip levels: one region union per frame, not one per resolve (several resolves into one destination a frame).
4. Host mip levels skipped for a destination no draw samples minified (texel to pixel ratio at or below 1 in every
   draw that reads it).
5. Colour resolves of a target that is handed over (banjo_deko3d_color_handover) checked for PES's 1280x832 surface:
   a resolve copy that can be a view.
6. Resolves at 1.5x copied as one 2D-engine blit, not a draw, where the formats match (the copy engine is faster than
   a full-screen draw on Maxwell for a plain copy).
7. Depth resolves: the ones nothing reads skipped (vivapinata_depth_resolve_skip: check it is on and fires).
8. PS D4E4AE8D / FC22A4F1: single-fetch full-screen passes at ~2.4 ns a pixel: their GLSL's ALU (287 lines, four
   discard paths) checked for constant folding that uam misses (the spec constants of the draw).
9. PS F1B63FD0 (10 fetches, 3 ms in one draw): fetches with the same coordinates merged, gather4 where four fetches
   read one channel of a 2x2 footprint.
10. PS BE2F7EB3 (13 fetches, a loop): the loop unrolled with its trip count as a spec constant.
11. Early fragment tests on full-screen passes whose shader writes no depth and discards nothing (the 1920x1248
    passes' depth attachment).
12. Depth attachment dropped from full-screen post-processing draws that neither test nor write depth (a color-only
    framebuffer: no depth compression traffic).
13. Render target compression (deko3d's compressed colour) for the 1920x1248 and 1920x1080 targets if not yet set.
14. Load ops: targets fully overwritten by a full-screen draw bound with "don't care" contents, not a load.
15. Store ops: depth targets discarded after their last use in the frame (no write-back of depth that is not read).
16. The crowd (PS 600AC3E4, 323 blended draws): draws of one material merged into instanced draws where the state and
    constants allow (existing merge_draws checked for why it misses them).
17. The crowd: zcull efficiency (the profile's zcull counters: rejected tiles) with a depth pre-pass already drawn.
18. 192x4992 / 96x2496 targets (45 and 5 draws): what they are (atlas strips?) and whether their draws are
    redundant frame to frame.
19. Present: the overlays' pass merged into the final copy (0.75 ms).
20. Texture sampler state: anisotropic filtering at the game's own level only (never above what the 360 used).

### Round 2 (20): the renderer's general paths

21. Descriptor updates: texture descriptor sets cached per draw content hash (render thread, GPU waits less).
22. Pipeline barriers between consecutive full-screen passes merged (one barrier for several transitions).
23. Scratch targets reused by size and format without a layout transition from UNDEFINED each time.
24. Clears done as fast clears (compression tag clears) where the target supports it.
25. Shadow map (1024x1024) depth-only draws: front-to-back order for zcull.
26. Uniform buffer uploads: only the changed ranges (constant upload size per draw).
27. Vertex fetch: static vertex streams kept in GPU memory between frames (no re-upload).
28. Index buffers: 16-bit kept 16-bit (not widened to 32).
29. The 960x540 pass (PS 5608A32B): sampled at its own size, mip-free; check its target's format width.
30. Blending: passes that blend with ONE, ZERO set to no blending (same result, less bandwidth).
31. Colour write masks: channels a pass never writes masked off.
32. MSAA: none in use docked (check: msaa_level_docked 1), nothing to do.
33. Texture formats: 16-bit-per-channel targets that hold 8-bit data (R16G16B16A16 where the game's format is 8888)
    kept at the game's format.
34. Render target size: 1280x832 surfaces (EDRAM tiles of the 360) drawn at 1920x1248: the 1248 rows past 1080 checked
    for whether anything is drawn there (scissor to the used rows).
35. Resolve of a 1280x832 surface: the rows past 720 (guest) not copied when unused.
36. Depth format: D24S8 where stencil is unused kept, D32F avoided (bandwidth).
37. Command buffer: fewer submits a frame (the render thread's submit runs, RENUT_SUBMIT_RUN_DRAWS 14).
38. GPU idle between frames (the CPU waits for the GPU at present: pacing): frames queued to 2.
39. Texture cache: textures used together placed with the same tiling (block linear heights matched).
40. Shader binaries: uam's register count (occupancy) for the heaviest shaders; recompile with a lower count where
    the GLSL allows.

### Round 3 (20): deeper or per-frame work

41. Per-frame constant buffers shared between passes with the same constants.
42. Post-processing chain: passes whose output equals their input (identity colour grading) found by content and
    skipped only when provably identical (same shader, constants that make it a copy).
43. Bloom / blur chains at quarter size kept at the guest's quarter of the scaled size (not 1.5x of quarter).
    *Not pixel-identical if it changes the size: audit only.*
44. Replays' depth of field: its blur passes' sample counts are the game's; their target format width checked.
45. Particle / rain draws: their overdraw at close range (pixels shaded) against the depth buffer's zcull.
46. Grass (pitch) shader: its fetches; detail textures sampled once.
47. Player shaders: skinning on the GPU vs the CPU path (vertex cost at close-ups).
48. Hair / alpha-tested materials: alpha to coverage vs discard (none with MSAA off).
49. Stadium crowd billboards: their texture atlas sampled with the right LOD bias (no oversampling).
50. Shadow map resolution: the game's; draws culled to the frustum (no off-screen draws).
51. Occlusion queries the game issues: answered without stalls.
52. Memory: the guest's texture uploads (shared memory) done once per change, not per frame.
53. Late latch: the render thread starts the next frame's GPU work while the GPU finishes (overlap).
54. Swapchain: present mode FIFO with 2 images vs 3 (latency vs stalls).
55. deko3d command memory: chunk sizes to avoid stalls on its ring.
56. Barriers on the GPU's cache flushes (tiled cache invalidate) only where a resolve is then sampled.
57. Pipeline creation hitches: the remaining run-time compiles (6-21 a session) predicted into the cache.
58. Texture descriptor heap: bindless indices stable across frames (fewer descriptor writes).
59. Zcull: storage kept across the frame's passes on one depth target (no zcull re-init).
60. The 1920x1248 passes' viewport: drawn only over the 1920x1080 the screen uses when the game samples only that.

## The audit

Filled in as each candidate is checked against the code and the profile (next step).

- **1 (host mips straight into the level): impl, pes18_gpu_mips_direct (A/B 701; 901 since the 987 sync, docs/ultimate-sync.md), off until measured.** plume's framebuffers take per-attachment views
  (`RenderFramebufferDesc::colorAttachmentViews`), and plume_deko3d's createFramebuffer sizes the framebuffer from the
  view's mipLevelOffset ("mip chains rendered level by level"). Needs per-level views and their sampler descriptors on
  the HostTexture (the source level i-1 sampled through its own view while level i is the target: different
  subresources, a barrier between). The draws are the same (same shader, sampler, texels): pixel-identical. Saves the
  copy of every level and its transitions: an estimate of 40-50 % of the 5.29 ms block. Lazy mips already on
  (banjo_renut_lazy_resolve_mips): the cost is real sampling of these destinations each frame.
- **2, 4 (host mips only where sampled minified): later, not pixel-identical as stated.** The host-only levels exist so
  a minified read of a scaled destination filters as the guest's one bilinear tap covers (render/textures.h,
  extra_levels: "sampled up to LOD log2(scale)"), whatever the guest fetch's mip filter. Skipping them is exact only for
  a draw proven never minified (per-draw LOD), which the bind (textures.cpp:2884, FlushResolveMipsLocked at every
  bind of a resolved texture) does not know. Needs a per-draw analysis first.
- **3 (one region union per frame): exists.** Lazy mips (banjo_renut_lazy_resolve_mips, on) widen one pending region
  across the resolves and build once at the first read.
- **5: exists** (banjo_deko3d_color_handover, on). **6:** to audit (2D-engine copy).
- **7: no** (vivapinata_depth_resolve_skip_unread: its A/B target 156 says "NOT exact in principle"; was: "depth resolves nothing has read left out until
  something does", exact): **A/B on the console** (depth resolves 0.92-1.00 ms).
- **11: exists** (banjo_deko3d_early_z, banjo_deko3d_uam_early_discards, on). **12, 13, 15:** depth compression on
  (banjo_deko3d_depth_compression); colour compression and the depth attachment of full-screen passes to audit.
- **14: exists** (banjo_deko3d_discard_clears, on); full-screen overwrite without load to audit.
- **16: exists, off** (banjo_renut_merge_draws, A/B 33): **A/B on the console** (the crowd, 323 draws).
- Also off and exact, for the A/B: asura_renut_clear_binds_cleared_only (clears bind only what they clear).
- **8 (D4E4AE8D / FC22A4F1): to measure.** One fetch, then the fetch's conversion in ALU when the draw's spec says so
  (the thresholds 0.251 / 0.376 / 0.753 a channel: the 360's PWL gamma, which no host format reproduces exactly; it
  stays), then two discard tests (a compare of z*w against a constant, the alpha test). The arithmetic does not explain
  ~2.4 ns a pixel at 1920x1248: fill or bandwidth is the suspect (target format, the depth attachment, the discards
  with early tests). Next: the pass's target format and a GPU counter split (renut_gpu_profile_counters by draw).

## Console A/B 1 (2026-12-12, out/hw/ab1, renut_006.log): inconclusive

Targets 33, 25, 28, 22, 26, 42, 151 and the control 1, 20 s halves, a 12 min route at 1080 docked: 2-3 pairs a
target. The control's halves differ by 12.3 ms of GPU (30.4 vs 18.1): the scene (play, replay, close-up) changes more
between halves than any target does, so none of the other differences (-2.4 to +8.2 ms) means anything. No key changed.
Next: a steady scene (one that costs the GPU the same frame after frame) and 2-3 targets a run with many pairs.

## The A/B bench (2026-12-12): the kick-off wait

out/hw/pes18_steady.toml: the UCL route's presses stop at 285 s, so the match waits at its kick-off (0:00, the whole
pitch, both teams, the crowd; sys-autopilot's PLUS did not pause it). At 1080 docked: GPU 26.11-26.22 ms a frame over
2.5 min (37.6-38.2 fps), render thread 4.9-5.7 ms: one frame's work, steady to about 0.1 ms. Every A/B below runs
there (targets with the control 1, 20 s halves, from 330 s on).

### A/B 701 (item 1, host mips straight into the level): **kept, on by default**

out/hw/ab701/renut_008.log, the kick-off bench, 1080 docked: on 25.49-25.58 ms of GPU a frame, off 26.96-27.04 ms:
**-1.46 ms a frame** (7 pairs on the bench, every one 1.41-1.49 ms; the control's halves 0.00-0.04 ms apart); 38.4-38.8
fps against 35.7-36.8. No stop. The same draws into another destination: pixel-identical by construction.
pes18_gpu_mips_direct = true.

### Bench A/B 2 (the base's exact keys on PES; out/hw/ab2/renut_010.log, item 1 on, GPU ~24.0 ms a frame)

| Target | Saved (off - on) | sd | Kept as |
|---|---|---|---|
| 1 control | +0.005 | 0.021 | |
| 33 banjo_renut_merge_draws | +0.007 | 0.034 | off (the base's default): nothing to merge in PES's frames |
| 73 banjo_deko3d_color_handover | +0.033 | 0.031 | on (default) |
| 151 vivapinata_shader_noearly | -0.007 | 0.015 | off (default): no GPU change, 0.35 ms more render thread |
| 152 vivapinata_shader_earlykill | +0.110 | 0.142 | on (default) |

The base's switches are already where PES wants them: the gains left are new work on what the profile names.

## Native guest-side 1080 (investigated 2026-12-13)

A PC run with --video_mode_width=1920 --video_mode_height=1080 (the guest's XGetVideoMode / VdQueryVideoMode answer
1080): PES 2018 still draws its 1280x832 and 1280x720 targets (RenderDoc, out/rdc/vm1080); only the swapchain grew.
The game does not size its targets from the video mode. A native 1080 frame would mean patching every target
allocation, viewport, resolve rectangle and the post-processing's texel-size constants in the guest code; one missed
constant changes the picture. Parked: Renut's scaled path stays, its overhead attacked directly.

## Replays and close-ups (console profile 2026-12-13, out/hw/rprof/renut_012.log) and the limit they show

The 4 blocks at or above 40 ms (66 frames): **72.4 ms of GPU a frame**. D4E4AE8D 13.01 ms and FC22A4F1 12.46 ms (4.2
draws a frame each; up to 11.7 M pixels shaded a frame by one of them, ~2.9 M a draw on a 2.4 M-pixel surface): the
close-ups' layered alpha-tested effect (one fetch, the alpha test and the zero-alpha kill, colour and depth written:
the crowd, not the grass: corrected 2026-12-23), at ~1.1 ns a pixel, bandwidth not arithmetic. Host mips 7.36, resolves 9.3, depth resolves 1.74.
Colour targets are already compressed on deko3d (plume_deko3d.cpp: every render target DkImageFlags_HwCompression;
item 13 exists).

**The 720-line control already misses 60 there.** The console at 720 lines docked (out/hw/base3/renut_003.log; scale
1: no host mips, no scaled resolves) ran the same kind of windows at 33.7-39.0 fps with the GPU at 22.4-29.5 ms a
frame. At 1080 lines the effect's pixels are 2.25 times as many: ~50-65 ms. Pixel-identical work on the renderer has
given 1.46 ms so far and the remaining exact candidates a few ms more at best: not the three- to four-fold cut a
16.67 ms close-up needs. Handheld (GPU at about half the docked clock) is further off.

What would reach 60 there is outside the rules as they stand (the user's decision): fewer or cheaper layers of the
effect (a graphical change), a higher GPU clock (overclock), or a lower resolution in those scenes (excluded).

## The revised targets against the console (2026-12-13)

- **1080 docked, the 60 / 30 switch on** (out/hw/tgt1/renut_013.log): the switch works (30 from the first replay,
  windows of 29.5-29.9 fps, the speed right: PES moves by elapsed time). But it never came back to 60: the match's
  play after it needed 22-27 ms of GPU a frame (29.5 fps windows held at 30). A free kick (its tutorial pop-up over the
  free-kick view, interactive) ran at 14.85 fps for 2 minutes: **66.6 ms of GPU a frame**, real work (the game thread
  waits ~900 ms a second at Swap's frames-ahead limit: the renderer is behind; no stall).
- **720 docked, the switch off** (out/hw/t720/renut_014.log; the route's presses held the replay controls, so most of
  the 12 minutes is one replay): replay windows 19.3-44.1 fps, **GPU 18-51.5 ms a frame** with no scaling at all; the
  earlier 720 run's play (base3) 57-60 fps at 10-13 ms.

So, on the console at stock clocks: interactive play at 1080 needs 22-27 ms (normal play) to 66 ms (free kick) against
16.67; replays at 1080 47-72 ms against 33.33; even 720 replays reach 51 ms. The exact renderer work found so far is
1.46 ms (item 1). Interactive 1080 / 60 and 30 fps replays at either resolution are beyond pixel-identical software
work on this GPU clock: the user's decision on the trade-off (clock, the heavy effects, the resolution in play).
