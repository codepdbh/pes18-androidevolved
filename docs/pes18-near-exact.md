# PES18-NX: the not-exact forms and their censuses

The method: docs/off-by-default.md section 2a and the porting prompt's step 7 (the rebasing prompt's step 6). Each
census is a PC run in gameplay (PES_CENSUS_SCENES, below), not menus. A form whose census counts stays off until the
user decides, with its sites here. **No census has run yet**: every row says what it waits for. Nothing in this table
is a measurement until a number is written in it.

## The scenes (PES_CENSUS_SCENES)

Exhibition matches in several stadiums, day / night and weather; kickoff, open play, sprinting, tackles, shots,
goalkeeper saves, set pieces, replays, cutscenes, substitutions, half time, full time, extra time and penalties;
training; Master League; Become a Legend; the Champions League; local multiplayer 1v1 and 2v2; saves and loads; long
play. A scene no run reached is written as not covered. Modded-season tests come after the unmodified game is stable.

## The runs

| Run | Build | What it played | Windows |
|---|---|---|---|
| cg13_exh1 (2026-12-12, 900 s) | PC, the emulated GPU (`banjo_renderer = emulated`, Renut's hooks unregistered), BLUR_FPCR_ONE_MODE OFF | title, storage device, first-run save, the top menu, online dialogs, **Become a Legend's creation** (player, nationality, first press conference), its career menu, the pre-match settings: **no gameplay** (the census build reached the top menu later, so the route's presses landed elsewhere) | 89 |
| cg13_exh2 (2026-12-12, 1,200 s) | as above | the top menu, its tiles and online dialogs, MATCH > Exhibition (PLAY NOW: Exhibition / Random Selection / Versus), team selection (Ligue 1, Eredivisie, other Latin American teams; AS Monaco v Atlético Nacional), the pre-match screen and its kit selection: **no gameplay** (the presses cycled kits from 617 s) | 119 |
| **cg13_exh3** (2026-12-12, 1,200 s) | as above | the route to a Champions League exhibition (Arsenal v Arsenal), Live Update prompt, team selection, the game tips, **kickoff at about 400 s, then open play, sprinting and tackles (the random sticks from 400 s), a goalkeeper save, set pieces, a goal kick, through 900 s+**: the first gameplay census | 119 |

exh2's numbers (menus and the exhibition set-up): CG-13 0 in all 119 windows (27,367 flush-mode switches and 13,687
FPU-mode regions a second); near-exact #1 **76**, #2 0, #17 0 / 0 / 0, #41 0, #42 0 of 32,050,689, #5 0; FPSCR
310,227 writes (up or down 0); denormal singles through float copies **180**; 2,055 of 251,384,091 single operations
with an input that is not a single, relaxed 1 within one ulp, the rest the same; r1 mirror 18,060,814,758 calls, stack
forwards 445,946, call reloads 4,627,967: 0 differences each; threading a second: handle lookups 4,601 (17 found the
lock taken), critical-section waits 81, **mutant waits 1,111** (thread_mutant_acquire_fast's bar), PulseEvent and
SignalObjectAndWait 0; audio FL FR RL RR filled, C and LFE 0.

Renut's census lines (the delta layout guard, the snapshot verify, the N18 census, the capture pool, the fast path's
epoch raises, the record heap, the acted census) need Renut drawing: not in these runs (its hooks are not placed).

## Which forms are on

| Form | State | Why |
|---|---|---|
| CG-13 (`BLUR_FPCR_ONE_MODE`) | ON in the Switch build (the base's default), OFF on the PC | census done (exh1-3): counts in gameplay at sites whose small values only decay; kept on, **the user to confirm** |
| BLUR_NEAR_EXACT #2, #5, #17 | OFF | census clean in menus and gameplay: cleared, to build with BLUR_NX_ONLY and check (PC verify, Ryujinx) |
| BLUR_NEAR_EXACT #1, #41, #42; REX_SSASR_PURE_FLUSH | OFF | their censuses count |
| kernel_handle_lookup_striped | OFF | census fine; on after its check run |
| Relaxed floats | OFF | the user's decision (census: no result changed) |
| Everything else in this table | OFF (the base's defaults) | its census or check is not done yet |

## The table

| Item | Census / check | Numbers per window | Sites | Verdict |
|---|---|---|---|---|
| a. CG-13 | tools/cg13_census.ps1, a census file a scene | exh1, exh2 (menus): 0 in all 89 / 119 windows. **exh3 (gameplay): 50 of 119 windows met denormals, at most 9 regions a second of 34,002** (67,861 flush-mode switches a second) | `sub_82805B18` 1,076 (renut_recomp.67.cpp:7679, the stretch before `vmaddfp v6,v11,v12,v0`: lfs / stfs copies of three floats into an object and one `fmuls f12,f13,f0` of an object field by a read-only constant, stored: no division, normalisation or compare against zero); `sub_835E8488` 276 (no scalar float instruction in its stretch: the flag came from code before it); `sub_833C6458`, `sub_832DC240`, `sub_8345E2D0` 1 each; the rest the base's own FormsSelfCheck | **keep BLUR_FPCR_ONE_MODE ON** (every site's small value only decays): my reading, for the user to confirm |
| b. BLUR_NEAR_EXACT #1 | signalling NaNs at float copy stores | exh1 78, exh2 76, **exh3 118** | no site counter for #1 in the base (census_sites.py lists flush-mode sites only) | **counts: off** |
| b. #2 NaNs into float-to-integer | | exh1, exh2, exh3: 0 | | **cleared** (only through BLUR_NX_ONLY); its build and PC verify pending |
| b. #17 divisions by zero, INT_MIN / -1 | | exh1, exh2, exh3: 0, 0, 0 unsigned | | **cleared**; its build and PC verify pending |
| b. #41 float compares with a NaN | | exh1 0, exh2 0, **exh3 162** | | **counts: off** |
| b. #42 vector max/min lanes that differ | | exh1 0 of 17.8 M, exh2 0 of 32.1 M, **exh3 10,215,214 of 22,656,239 (45 %)** | | **counts: off** |
| b. #5 integer compares copying XER[SO] = 1 | | exh1, exh2, exh3: 0 | | **cleared**; its build and PC verify pending |
| b. related #3 / #4 FPSCR writes and reads | | exh3 (gameplay): 2,536,926 writes (1,691,284 changing the mode, 845,642 to toward-zero), up or down 0. exh1: 180,738 writes (120,492 changing the mode, 60,246 to a mode other than nearest), 180,738 reads; the guest's rounding mode: nearest 120,492, toward zero 60,246, **up or down 0** (fp_sign_ops' condition holds) | | recorded |
| c. BLUR_NX_R1_ASSUME | r1_preserve.py --near-exact; r1 mirror of the guard build | pending | | |
| d. BLUR_LOCALIZE_ABI_TRUST | ABI breakers (setjmp / longjmp at 0x8329F860 / 0x8329FB30, XDK assembly); guard race | pending | | |
| e. frame elisions, SASRT_HOT_LR_ELIDE | SSASR_STALE_CENSUS build; lockstep frame capture | pending | | |
| f. BANJO_GENERATED_NO_TRAPPING_MATH | tools/fp_env_files.py lists every FPSCR file | 2026-12-12: 16 generated files write the guest FPSCR; they keep -ftrapping-math (the rest compile without it) | | **checked** (static) |
| g. loose loop barriers | tools/find_self_loops.py on the Switch ELF | 2026-12-12, app/out/switch/renut: 21 self-branches, 4 in recompiled functions, each the guest's own `b .` (0x48000000): sub_832D45C8 after a call that does not return, sub_83B6CFE0 past a tail branch (unreached), sub_833642F0, sub_83373D88 | none polls memory | **cleared**: halts, no spin on a guest word |
| h. NaN signs, loose forwarding | guard race on the PC and on ARM | pending | | |
| i. relaxed floats | "[census] ssasr non-exact"; SSASR_GUARD_RELAXED_FLAGS; sasrt_test_vmx_fuzz | exh1 1,882 of 119.0 M; exh2 2,055 of 251.4 M (1 within one ulp); **exh3 1,918 of 890,451,066, all the same result** | | the guard build and the fuzz pending; **the user's decision** |
| j. REX_SSASR_PURE_FLUSH | REX_NX_CENSUS 40 (a's run) | exh1 184, exh2 180, **exh3 2,354** denormal singles through float copies | | **counts: off** |
| k. LiveOut trimming | the poison race; tools/cc_exit_census.py | cc_exit_census (2026-12-12): 27,532 indirect call sites, 3 read an EXIT_DEAD register after the call: 836CC580 and 82C99D88 only past calls to the throw helpers 83298140 / 83298178 (no return: an exception object built, then `bl 832A53B0`), 83BF3A7C on its error path into a varargs report; none reads a value the indirect callee left. cc_entry_census: pointer-reached functions reading v0 or v32-v63 on entry: none | | the census **clean**; the poison race pending |
| l. kernel_handle_lookup_striped | "Threading keys": lookups / s, lock taken | exh1 3,426 (11 lock taken), exh2 4,601 (17), exh3 3,271 a second (9) | | **census fine** (the lock found taken in every run); its check run with it on (PC, then Ryujinx) pending, then on |
| l. kernel_critsec_direct_futex | critical-section waits / s | exh1 42, exh2 81, exh3 43 a second | | under ~100: **off** |
| l. thread_mutant_acquire_fast | mutant waits / s | exh1 669, **exh2 1,111** (menus), exh3 703 a second (gameplay) | | at the bar in menus only: **off** for now; a candidate for a check run |
| l. thread_event_pulse_exact | PulseEvent and SignalObjectAndWait on an event | 0.0 and 0.0 in all three | | **off** (no pulses) |
| l. REX_THREADING_HORIZON_WAITS | the profile's waits; a Ryujinx run | pending | | |
| m. merged vector loads | RENUT_HOT_MERGED_LOADS_VERIFY plain run | pending: no machine copies yet (no profile) | | |
| m. guard prefix re-run | "[hot] native copies" summary | pending | | |
| m. ports 413-459 lines (epoch raises, oob, four-slot, lock checks, record heap, spin lock) | a's run | pending (Renut lines need the hooks) | | |
| n. acted census (cull-both, EDRAM stencil) | tools/acted_census.py over Ryujinx and console logs | pending: no deko3d log | | |
| o. ports 612-623 | uam mul-zero-wins picture; resolve readback; split draws; dynamic res; player keys | pending | | |
| p. ports 624-637 | declarations; level readback; GpuLoadShaderConstantF4Pointer (lead: sub_82427148 / 0x82427338); achievement 0 | pending | | |
| q. ports 639-656 | card groups line; one device on one thread (deferred chain) | pending | | |
| r. ports 658-662 | picture A/B by key; draw-path callees | pending | | |
| SSASR_CALL_RELOADS | REX_STACK_FWD_VERIFY in the hooked builds | pending | | |
| ssasr_submit_worker / setter log / draw runs / tags narrow | snapshot verify; N18 census | pending (Renut) | | |
| ssasr_code_blocks_data, ssasr_capture_pool_mb | their log lines | pending | | |

## The exact forms' checks in the census runs

exh3 (gameplay): r1 mirror 11,633,333,782 calls, 46 link-register write-backs; stack forwards 7,304,348; call
reload forwards 29,326,529: **0 differences each**. #32: 65,536 words written by guest compare-and-swaps (the table
full), 55,057 by one thread only (24.8 M of 40.0 M CAS). #38: 18,709,729,782 card marks. Audio: FL FR RL RR filled
(1,451 of 1,717 frames), C and LFE 0. Indirect calls 152,992 a second, 5,898 sites, 80.5 % to their busiest target
(out/indirect_exh3.txt).


| Check | exh1 (menus, BaL setup, 900 s) |
|---|---|
| r1 mirror ("[verify] r1 mirror checked") | 13,263,637,187 calls, 31 link-register write-backs proven redundant checked; **0 differences** |
| stack forwards (tools/stack_forward.py) against the real load | 66,547; **0 differences** |
| call reload forwards (tools/call_reloads.py) | 2,928,279; **0 differences** |
| generated-code self-checks | 70,767,130 loads folded to read-only constants, 20,107,437 critical-section owners from the PCR; 0 differences |
| audio channels with sound (speaker config 0x00010001) | FL 1,813, FR 1,813, C 0, LFE 0, **RL 1,813, RR 1,813** of 1,863 frames: the game fills the rears as well (quadraphonic), not the centre or LFE. The stereo check (audio_speaker_config = 1) is a run of its own, pending |
| indirect calls | 138,672 a second; 4,489 sites, 3,915 always one target, 78.8 % of calls to their site's busiest target (census file out/indirect_exh1.txt) |
| kernel exports (cumulative, top) | NtYieldExecution 3.9 billion (a spinning wait), NtWaitForSingleObjectEx, NtReleaseMutant, KeQueryPerformanceFrequency, KeSetEvent ... |

## The reference's own not-exact choices

pes2018-recomp's XenonRecomp settings (config/PES.active.toml) turn on ctr / xer / reserved / cr as locals: the
same family as the base's audit-free codegen keys (exact). Its runtime's not-exact options (frame generation, BC to
ASTC, MSAA changes) belong to its Android renderer and have no counterpart here. None counts as a census for this table.
