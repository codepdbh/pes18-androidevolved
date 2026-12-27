# PES18-NX on the ultimate base: the inventory

PES18-NX is a new native Switch port of Pro Evolution Soccer 2018 (Xbox 360, Europe, title 4A3007D3, `default.xex`
version 16, base 16, image base 0x82000000, entry 0x824366D8, SHA-256
18d1e93ee219bd590b2558b6004b05785a36e3bcb01219ef0bccb4bab3552c5d, checked on the local file 2026-12-11). It is not a
rebase of an earlier Switch port: no PES18-NX NRO, console profile, PGO profile, toml or hot list was ever shipped. The
game-specific reference is an Android recompilation, sharifhidayatulloh/pes2018-recomp.

## Starting points

| What | Branch | Commit | Date |
|---|---|---|---|
| ultimate base (renut_nx_ultimate_base) | main | 8ebba8188c5ce57ff14eb52a569c95b9b9916d34 ("Port 736") | 2026-12-11 |
| ultimate installer (renut_nx_ultimate_installer) | main | 3f8d5d8cc806e35c484ffdc1ac15ad81aeec704d (base port 733) | 2026-12-11 |
| reference (pes2018-recomp) | pes2018 | 821bd80db1f0f71ba15857fe23c83c3bbaa6d522 | 2026-12-02 |
| this port | ultimate | starts at the base commit above, whole tree | 2026-12-11 |

The branch holds the base's whole tree (SDK, Renut, plume, tools, build, docs) with its history, so
`tools/ult_port_sync.py --range 8ebba81..<later base commit>` brings the base's later ports in (docs/ultimate-sync.md).
`git ls-files` of the branch at its start equals the base's: 24,620 files, FFmpeg's configure-made headers (port 190)
included.

## The XDK

`tools/xex_info.py` on `default.xex`: every library is 2.0.21256.0 (XAPILIB, XBOXKRNL, XAUDIO2, D3DX9, **D3D9LTCG**,
XGRAPHC, XMCOREL ...), the kernel and XAM imported at 2.0.21256 (min 2.0.17349), compiler 16.0.11886, linker
10.0.11886. **PES_XDK = 2.0.21256, Direct3D linked with link-time code generation.** The base's nearest notes
(docs/xdk-notes.md): 2.0.20871 (asura-nx, S4ep2-XBLA-nx; LTCG), 2.0.20209 (ilomilo-nx, bangaio-nx), 2.0.21250
(pacman-nx's title update). Peggle 2 (peggle2-nx, docs/xdk-versions.md) is the same 2.0.21256 build; its repository
was not fetched here (not in this port's list of sources), so it is a lead for the D3D hooks, not an input. The
base's signature tables cover only 2.0.5632 and 2.0.6534: every Renut hook is placed by hand (shape, call sites,
`tools/arg_regs_compare.py`), as asura-nx did at 20871.

## The lineage

- The base credits no PES port (README credits, ultimate-fixes.md rows, a search of the whole base for "PES", "Pro
  Evolution", "pes2017", "pes2018", the reference's authors): none.
- The reference did not start from banjo-nx, renut-nx or the base's ancestors. It is a fork of dzakyraf/pes2017-recomp:
  hedge-dev's XenonRecomp for the code (not ReXGlue), an Android runtime of its own (its kernel, a PM4 GPU that
  consumes the ring on Vulkan, its audio), and a Kotlin launcher. It shares no ancestor commit with the base, so there
  is no "port then / base then / base now" comparison: every piece is sorted below on its own.
- "The work since the base last took from it": the base never took from it, so its whole history (84 commits, the last
  821bd80) is the range.

## List a: this game's own layer (to graft)

Each is one commit with its reason; the column says what is taken. Addresses are checked against this image before
they are used (the reference read the same `default.xex`; its build line: XenonRecomp, 0 jump-table errors).

| Piece (reference) | What it is | Graft |
|---|---|---|
| `config/PES.toml` functions: fix_ladders (4), fixbounds (226), vtable leaves (15) | function boundaries XenonAnalyse missed | Evidence only. ReXGlue's own analysis and the base's tools (pointer_fixpoint, runtime_gap_resolver, switch_check, built_ptr_scan) make this port's `app/config/renut_funcs.toml` / `app/overrides.toml`; a reference entry is added only where the base's tools leave the same gap, with the reference named as the lead. |
| `config/pes_switch_extra.toml` (2 jump tables), `pes_switch_tables.toml` (generated) | jump tables XenonAnalyse missed | Checked against ReXGlue's tables (tools/switch_check.py); added to overrides.toml only where the generator misses them. |
| PES.toml save/restore helper addresses (restgprlr_14 0x83299AF0 ...) | the prologue helpers | ReXGlue finds them itself; recorded as a cross-check. |
| `runtime/title.h` T_ENTRY_POINT, T_DATA_TimeStampBundlePtr / DebugMonitorPtr | the entry, two import records | Not needed: ReXGlue's loader resolves both from the XEX (kept as a cross-check in the notes). |
| `runtime/title.h` T_D3D_Present 0x824198E0, T_D3D_BlockOnFence 0x824170F8; pes_hooks.cpp fence poll 0x82417C38, ring kicks 0x824164B8 / 0x8242CCF8 | D3D addresses | Leads for Renut's hook map at 2.0.21256 (step 5): Present is where Renut's Swap hook goes. The hooks' bodies are the Android GPU's (yield in a spin, wait after a kick) and are not taken. |
| `pes_hooks.cpp` Intro/ProcInstall start state (0x82FDDB20) and FirstFlow/ProcSystemDataSave (0x82F9CCE8) | the first-run flow ends the title / never saves on the Android runtime | Graft only if the base's SDK shows the same fault (tested: the first-run flow on the PC). Both are workarounds for how that runtime answered the install manager and the content enumerator; the base's XAM content layer may answer as the console does. |
| `runtime/title.h` T_DATA_Aspect16x9 / 16x9b | widescreen wider than 16:9 | Left behind: the Switch is 16:9 (720p / 1080p), the game's own aspect. |
| install title id / XEX hash (`runtime/install/install.cpp`) | the installer's check of the disc | The player's install check goes in the web installer's game.json (step 10 list), not the runtime. |
| `launcher/playerdata_layout.h`, `tools/playerdata_layout.py`, patch importer (`android/` Kotlin + `launcher/mods.cpp`), docs/patches.md | the PATCHES importer: CON/STFS data packs to `dlc/SYSTEM00000000`, the edit save, backups | Its *format knowledge* is this game's (DpFileList.bin, the 0xAD0E / 0x971A STFS layouts, where a data pack and an edit file go). The Android UI is not. Graft: a PC-side importer script for the Switch layout (step 10's notes), with attribution, once the SDK's content folder for DLC/data packs is confirmed on the PC. |
| icon, wordmark (`launcher/icon`) | the Android app's art | Left behind (it is the reference's own art); the Switch icon is made for PES18-NX from the player's game files only if the base's forwarder needs one (`tools/switch/icon`). |
| docs/PES2018.md, PORTING.md, rendering.md, textures.md, shaders.md, performance.md | findings on this game | Read; their findings about the game (CPK layout, first-run flow, kit compositions, replays' heap crash) go into docs/pes18-ultimate-notes.md where they apply. |
| Game-specific tools: cpkls.py, kits.sh, to_match.sh / to_ml.sh / to_exhibition.sh (input macros), intromatch.macro | scene navigation and data listing | The menu paths they encode are the lead for this port's input_script (PES_CENSUS_SCENES); the scripts themselves are adb/Android shell and are not taken. |

## List b: general work the base already has (left behind; the base's form)

| Reference piece | Base form |
|---|---|
| XenonRecomp, its fixbounds / ladders / switch tools | ReXGlue codegen + tools/post_codegen.py, pointer_fixpoint.py, switch_check.py, built_ptr_scan.py (port 191) |
| Android kernel (`runtime/kernel`), 70 stubbed imports | the SDK's xboxkrnl / XAM (sdk/src/kernel), with the ports' fixes |
| PM4 ring GPU on Vulkan (`runtime/gpu`), its arena, ring kick waits, fence-poll yield | Renut at D3D level (deko3d on the Switch, Vulkan on the PC); the SDK's PM4 GPU for the PC bring-up; the Xenon spin-hint yield (port 144) |
| BC -> ASTC texture decode (`tests/bc*_astc*`, `tools/astc_check`) | Maxwell samples BC natively through deko3d: nothing to take |
| audio (`runtime/apu`, docs/audio.md), XMP music query fix (1c9aba9) | the SDK's XMA decoder with the XMA frame cache v2 (port 134), XMP throttling (port 144); the XMP outputs checked on this game's run |
| frame generation (docs/frame-generation.md) | LSFG (off by default, base) |
| crash / hang / stutter monitors, telemetry, heap trace | the SDK's exception handler, banjo_stall_watch_seconds (port 592), the profiler's 10 s lines |
| performance presets, dynamic quality on heat | dynamic resolution (banjo_renut_dynamic_*), the Switch is not heat-limited the same way |
| pipeline cache on disk | the DKSH cache (tools/deko3d_variant_cache.py) |
| guest memory, image move, watchpoints | the SDK's memory layer and the governor |
| sign-in for extra pads | guest sign-in for players 2-4 (base) |
| save backup / restore in the app | not a runtime piece; the Switch keeps saves in the port's folder |

## List c: general work the base has in no form

| Reference piece | Decision |
|---|---|
| touch controls, Android gamepad mapping, the Kotlin launcher | Left behind: not a Switch need. |
| custom GPU driver (Turnip) | Left behind: Android only. |
| the CON/STFS data-pack extraction rules (0xAD0E / 0x971A layouts, DpFileList.bin inner file) | Partly in the base (tools/stfs_extract.py extracts LIVE/PIRS/CON). The DpFileList and edit-save placement is PES's: list a. Anything general found while adapting it (a layout stfs_extract.py does not read) is a handoff (step 11). |

## The base's Katamari layer (goes)

Taken out in one commit, the list as the porting prompt names it: `app/src/katamari_keys.cpp` and
`app/src/katamari_builtin_config.h.in` (their generic keys kept under a PES18 file), `app/src/cpu/katamari_stage_diag.cpp`,
`app/src/cpu/katamari_wmv_ffmpeg.cpp`, the Katamari lists and natives (`app/src/cpu/hot/hand.txt`, `localized*.txt`,
`banjo_hand_natives.h`'s Katamari functions), game-code batch 1's lists (`app/indirect_promotions.txt`,
`app/indirect_no_cache.txt`, `app/config/hot_edges.txt`, `app/config/hot_functions.txt`; `out/hot_insns.json` and
`out/hot_entries.json` are not in the tree), `pgo/` and `pgo-inplace/`, its tomls (`app/katamari_switch*.toml`,
`tools/make_katamari_tomls.py`, `dist/switch/katamari-nx`), its codegen config (`app/renut_config.toml`'s functions,
`app/config/renut_funcs.toml`, `app/overrides.toml`), the D3D hooks' Katamari addresses (`app/src/renut_engine/gpu/d3d/hooks/*.cpp`,
`resource.cpp`'s kGameNoLargePagesVa / kHiZOwnerVa), its DLC pack list, its shader file records (tools/katamari_files.py,
katamari_shader_files.py), the forwarder's Katamari json / npdm and icon. `docs/katamari-notes.md` stays as the base's
worked example (a doc, not code).

## The player's install

`sdmc:/switch/pes18-nx/`: `pes18.nro`, `pes18.toml` (written from the compiled-in defaults when missing), the game
files beside them as the base's Switch layout expects (step 10 confirms the folder names from the SDK's path config).
These names stay for every later release. The key map from the reference's settings to the base's keys is in
docs/pes18-ultimate-notes.md.

## Commits (one per piece)

Kept current in the progress log (docs/pes18-progress.md) and summed up here as they land. Up to 2026-12-12:

| Commit | Piece | Why it is needed |
|---|---|---|
| 8248626b | the inventory, notes, progress log; pc_env.bat's local override | the plan before code moves; this PC's tool folders (street12-nx's form) |
| d4f59282 | Katamari's game layer out | the porting prompt's step 1: its lists, natives, PGO, tomls, hooks' registration |
| e19caf4e | PES 2018's codegen config (list a) | the game's own: setjmp / longjmp, nine tail-jump-only functions |
| f3293d81 | 222 Renut state hooks at PES 2018's addresses (list a) | the game's XDK: its render and sampler state tables |
| 1bb83df5, 961f132b, 62ff439e, 8e0f1b2a, 25f6491b | function boundaries (list a) | each a PC run's stop ("unregistered function"), with its evidence; no reference entry was needed |
| 0dbf815d | `kernel_deferred_overlapped_delay_ms = 100` (list a) | the storage-device OK stopped the game at 0 ms |
| 4c62d38e | build_pc.bat builds glslangValidator (list c: a base fix) | a fresh clone's PC build stopped; handed off (out/handoff) |

Nothing from the reference project's code has been grafted so far: every fix the game needed came from the base's
tools or this game's own runs. The reference's first-run hooks (Intro/ProcInstall, ProcSystemDataSave) were not needed:
the base's XAM content layer saves the system data and reaches the top menu without them (run menu7).
