# Taking the base's later ports into PES18-NX

The branch `ultimate` starts at the base's commit 8ebba8188c5ce57ff14eb52a569c95b9b9916d34 ("Port 736", 2026-12-11),
its whole tree. Later base ports come in with the base's own tool (docs/building.md section 7):

```
python tools/ult_port_sync.py --base <BASE_DIR> --port <PES18_DIR> --range 8ebba81..<base commit> --dry-run
```

then without `--dry-run`, conflicts resolved by hand, the build and its tests. Record each sync here: the range taken,
the files merged, the conflicts, the tests.

| Date | Range | Notes |
|---|---|---|
| 2026-12-11 | start at 8ebba81 | the base's whole tree |
| 2026-12-12 | ports 737-753 (18f5224c), 754-755 (9635e42b) | tools/ult_port_sync.py by commit |
| 2026-12-13 | to c6a1beaa (54f29311) | ports 755-757 and the predictor's fitting; 0 conflicts |
| 2026-12-14 | to 225f7fa4 (2fceec78) | ports 758-766; 58 merged, 16 new, 0 conflicts; Katamari's prefetch_ahead.txt / silent_stores.txt emptied; port audit in docs/pes18-campaign.md |
| 2026-12-19 | 14672d47..4618885d (ports 949-987) | 65 clean, 60 new, 0 conflicts, 7 HAND (ports 949/977 merged by hand); see below |

## 2026-12-18: LAST 225f7fa4 -> NEWEST 14672d47 (checkpoint tag baseline-pre-sync-767-2026-12-18, bundle in backup\)

The base's 14 commits, oldest first: 67a15767 (767-773), a822b289 (774-790), 21f24c88 (791), 82908e86 (792-793),
f4ee8fea (794-795), c9cc4171 (796-901), 16a656e8 (902), e25bae25 (natives library), f0d4fb1a (903), 8f48c3d5 (904-905),
4b09b30e (906-907), 906d6a25 (908-909, 906 fixes), d800cb15 (910-948), 14672d47 (the sync prompt, --range takes every commit).

What they ask of this port (the changelog, off-by-default and the prompts since LAST):
- Code generation again from the raw output (generator 768/769, post_codegen, localize 813/833, codegen_batch8 906, prefetch_ahead).
- Shader package and DKSH cache again (794 raw inputs and uam 16-18, 861, 862, 890, 915/916, 946).
- Katamari's lists out: RENUT_HOT_OPT_ROOTS (800, banjo_hot_opt.inc), RENUT_KATAMARI_SDK_NATIVES (907), the trail / run-ahead
  rules (779, 908), prefetch_ab.txt (798): none of Katamari's may run in PES.
- Fixed guest-register checks (778/788/789): fixed_ctx_check.py after every Switch build; one RENUT_FIXED_CTX_CHECK=ON run.
- RENUT_LATE_FORMS_CHECK=ON PC run; the poison run.
- PES's own predictor work: prefetch rules, run-ahead `run` rules (runahead_rules.py), the trail list (trail_tune.py), each
  timed on the console before a release.
- XMA: the "[xma] split" line in the heaviest scene; banjo_xma_frame_cache stays the base's default.
- Off-by-default keys to A/B in PES later: 834/835 (PES 2013's unmarked groups, offscreen scale), 920/921, 938/939.
- Not for this port: LSFG (902-905, frame generation is not allowed), MAKO (945-948, upscaling: native resolution only).

### Validation (2026-12-18, on 4077e006)
- rexglue.exe rebuilt; codegen 403 written / 408 unchanged (one unresolved call 0x83BF3A74 from 0x83BF3B48, as before);
  post_codegen 78 min, unhooked_d3d_check: 101203 functions, none needs a hook. Trees in out/pred/RAW and out/pred/GEN.
- PC build (RENUT=ON) clean; hook_bypass_check: 340 hooked, 0 bypassed.
- PC verify run to a match (out/pc_runs/verify_767, 600 s, the usual menu route): native copies 0 differences, generated-code
  self-checks, r1 mirror, call-reload and stack forwards 0 differences; a match on the pitch with a correct picture.
  input_script: 1670 reads in the first 30 s = 55.7 a second (input_script_reads_per_s for the recorder build).
- Tests: uam rebuilt (out/build_deko3d_tools.bat, uam 1.1.0); uam_pgr3_gpu_round_test ALL OK (needs the venv Python for
  numpy); localize_inlined_cap_test OK.
- Shader package (switch_shaders.ps1; PY must be a Windows Python, the msys one cannot open Windows paths).
- Switch build: fixed_ctx_check 101406 functions, 0 change x27, 0 host calls without RexGuestCall. NRO copied to
  out/hw/test/pes18_767.nro.
- Ryujinx build folder app/out/switch-ryu: the same cache but RENUT_PREFETCH_AHEAD=OFF and RENUT_FIXED_CTX_CHECK=ON.
- Ryujinx (out/emu_runs/ryu767, 600 s, switch-ryu build, renut_prefetch_selftest = false): the match and a goal
  celebration at 1080; the fixed-register check never stopped; [gm scan] 0 foreign blocks. Its pipeline list
  (out/dksh/pipeline_list_ryu767.bin) gave the DKSH cache out/dksh/deko3d_shaders_767.bin: --raw-inputs layouts of 65
  vertex shaders, 3547 variants, 0 failed (with the 2026-12-12 list and predictions).
- PC poison run (out/pc_runs/poison_767, banjo_hot_poison_dead, guard off, 600 s): no crash, the match and a replay,
  pictures correct.
- RENUT_LATE_FORMS_CHECK=ON (Switch folder switch-ryu, with RENUT_PREFETCH_AHEAD=OFF and RENUT_FIXED_CTX_CHECK=ON; Ryujinx run out/emu_runs/ryu767lf, 600 s to a match): 506,919,694 stack vectors' addresses and 115,488,071 lanes compared, 0 differences. Still to do: the "[xma] split" line (not printed by this build's default keys).
- **Trap (2026-12-18): never configure a second PC build folder over the same app/generated.** A fresh folder has no
  ninja record of the codegen edge (app/generated/rexglue.cmake: rexglue codegen, then post_codegen appended by
  app/CMakeLists.txt), so its first build runs both; the generator leaves unchanged files as they are, and post_codegen
  then runs over an already processed tree (stack_forward "restored 925", the PCH's NEON block lost, 467 files
  different). It also relinks the shared sdk\out\win-amd64\rexglue.exe and touches app/renut_manifest.toml, which makes
  the main folder's codegen edge dirty too. Recovery used: app/generated copied back from out/pred/GEN, rexglue relinked
  alone (--target rexglue), then every file of app/generated touched so the edge is older than its outputs (a full
  recompile of the generated objects). The RENUT_LATE_FORMS_CHECK run goes in a Switch folder instead (a cross build has
  no codegen edge).

## 2026-12-19: 14672d47 -> 4618885d, ports 949-987 (checkpoint tag baseline-pre-sync-987-2026-12-19, bundle in backup\)

`ult_port_sync.py --range 14672d47..4618885d`: 65 clean, 60 copied (new), 0 conflicts, 19 skipped (docs, Katamari), 7 HAND.
- HAND, port 949 (c3b6d22b): d3d_native.h, d3d_native_state.cpp, hooks/device.cpp, hooks/resource.cpp, hooks/shader.cpp
  applied with `patch -F3` from the base's diff; one hunk by hand: A/B 717's AddRef / Release through the hook's base
  (BANJO_RENUT_HOOK_RAW) on PES's own addresses sub_8241A950 / sub_8241A9C8 (the count word at +4, as Katamari's).
  Without the header queued.cpp (taken clean) did not compile (SetterHot round3 / round4).
- HAND, port 977 (cbb77d8b): hooks/device.cpp's one hunk (fuzz 3). tools/tests/call_reloads_default_test.py is not in
  the port under that path (left out).
- A/B id clash: the base now uses 700-758. pes18_gpu_mips_direct's in-run A/B moved from 701 to **901** (PES's own ids
  901 and up; the A/B table holds ids below 1024). docs/pes18-gpu-60.md and the bottleneck report's "A/B 701" for
  mips_direct mean 901 from this sync on.

### Validation (2026-12-19)
- Code generation: out/pred/RAW (the generator is unchanged since 767) and post_codegen on it; the trees in out/pred/RAW
  and out/pred/GEN987. **Trap, again:** port 977 changes sdk/ sources, so the PC build relinks rexglue.exe and its codegen
  edge runs post_codegen over a processed tree; two builds started at once both ran it (dead_ctx_defs "still has the
  macros of this step after restore()", stack_forward failed). Recovery: RAW back into app/generated and one PC build alone,
  whose own edge ran post_codegen once on the fresh tree (that also records the edge as built).
- PC build clean; unhooked_d3d_check 101203 functions, none needs a hook; hook_bypass_check 340 hooked, 0 bypassed.
- PC verify run (out/pc_runs/sync987_match, 430 s, route_matchtab5): menus at frames ahead 0 after 30 frames, back to
  rr6_frames_ahead at the first scene; a match and a behind-the-goal replay (the scan's 65 flags are the net moving
  across the picture, checked on the frames); no crash.
- uam rebuilt (port 949's colour-output check, renut_deko3d_uam_final_check on). Shader package: 558 compiled, 0 failed
  (PY = the venv's Python: the msys one cannot open Windows paths; the same for run_ryujinx.ps1's emu_toml_check, port 983).
- tools/emu_toml_check.py (port 983) imported make_katamari_tomls.apply (a Katamari tool this port does not take): the
  function is in the check itself now; emu_toml_check_test ok.
- DKSH cache out/dksh/deko3d_shaders_987.bin (the 767 lists and predictions): 3547 variants, 0 failed, **byte-identical
  to deko3d_shaders_767.bin** (the final check recompiled nothing for PES's shaders).
- Switch build: fixed_ctx_check 101638 functions, 0 change x27, 0 host calls without RexGuestCall. NRO
  out/hw/test/pes18_987.nro (md5 e53056c5).
- Defaults kept: banjo_renut_smaa_after_ps = "" (0 frames), msaa_level = 1, LSFG mode 0 with its rows out of the in-game
  menu (menu_hidden_rows), its code dormant.
- Ryujinx (out/emu_runs/ryu987, switch-ryu build: RENUT_PREFETCH_AHEAD=OFF, RENUT_FIXED_CTX_CHECK=ON,
  RENUT_LATE_FORMS_CHECK=ON; 600 s): a match and a replay at 1080 with a correct picture; the fixed-register check never
  stopped; [late forms] 528,017,367 stack vectors' addresses and 121,664,219 lanes compared, 0 differences.
- Console (OLED, docked 1080, stock, forwarder launch, four cores granted): out/hw/s987_c1 (banjo_system_core 1) to a
  match; s987_c2 / s987_c2b (2): menu stalls, kept 1. Results in docs/pes18-bottleneck-report.md "Post-sync 987".
  The stable 224c1de7 NRO, the player toml and the card's DKSH cache were put back after each run (hashes checked);
  stacks_profile.flag removed.
- Console run tooling: with the game log locked while the game runs, pes18_checked_run's liveness is the captures
  folder, so --stall must exceed nfsmw_captura_cada_s (the first run, captures every 60 s with --stall 60, stopped as
  "frozen" while the game sat at the main menu at 60 fps; watched again with --attach, closed normally).

## 2026-12-21: 4618885d..5c5e409a (masagrator PR #5)
sdk/src/ui/switch_perf.cpp: clkrst and ts sessions no longer leaked (applied as is). No other base commit since 987.
The PR as merged does not compile (switch_perf.cpp:966, a missing parenthesis after clkrstOpenSession(...)): fixed here.
