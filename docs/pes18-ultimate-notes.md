# PES18-NX notes

Pro Evolution Soccer 2018 (Xbox 360, Europe, 4A3007D3) on the ultimate base. The inventory is
[ultimate-rebase-plan.md](ultimate-rebase-plan.md); the not-exact census table is [pes18-near-exact.md](pes18-near-exact.md);
the day-by-day log is [pes18-progress.md](pes18-progress.md).

## The game

- `default.xex`: 31,674,368 bytes, SHA-256 18d1e93ee219bd590b2558b6004b05785a36e3bcb01219ef0bccb4bab3552c5d (the
  reference's build input; its own docs give no hash of their own beyond "the 2018 XEX hash" in its installer).
  Original PE name PES2018Master_x36_Release.exe, built 2017-07-20 (Revision.txt: `[15899][branches/Product/MASTER]`).
- XEX execution info: media 0304E06C, version 0.0.0.16, base 0.0.0.16, title 4A3007D3, disc 1 of 1; alternate title
  4A3007D1. Image 0x1F60000 bytes at 0x82000000, entry 0x824366D8.
- PES_XDK = 2.0.21256 (all libraries, D3D9LTCG: Direct3D linked with link-time code generation).
- The game folder: `default.xex`, 36 CPK archives (`dt00_x36.cpk` ... `dt90_x36.cpk`, the `*_all.cpk` and the
  language archives) and `nxeart` (729,088 bytes), about 7.3 GB; `$SystemUpdate` and `su2008d200_00000000` are disc
  content the game does not read. No title update or DLC is used.

## The player's install

| | |
|---|---|
| Folder | `sdmc:/switch/pes18-nx/` |
| NRO | `pes18.nro` |
| Settings | `pes18.toml` (written from the compiled-in defaults when missing) |

## The reference's settings and the base's keys

The reference (pes2018-recomp) reads environment variables `PES17_*` set by its Android launcher (docs/switches.md).
Most belong to its own Android renderer and have no meaning on Renut. The ones a player sees:

| Reference | What it does there | Base key | Default here |
|---|---|---|---|
| `PES17_FPS_LIMIT` | frames a second cap (60 = the console's pacing) | `frame_cap` ("Game" paces as the game's presentation interval) | the base's |
| `PES17_MSAA`, `PES17_NO_MSAA` | the game's MSAA surfaces at n samples / at 1 | `msaa_level` (1 / 2 / 4) | 1 (base); the game's own count is the user's decision |
| `PES17_SCALE` | 2x / 3x render scale | `banjo_renut_dynamic_*` / resolution keys | the base's (720p) |
| `PES17_ASPECT` | wider than 16:9 | none (the Switch is 16:9) | unsupported |
| `PES17_FRAMEGEN` | frame generation | LSFG (`lsfg_*`, off) | off |
| `PES17_MAX_ANISO` | anisotropy cap | the base's sampler keys | the base's |
| `PES17_YIELD_SLEEP_US` | spin-wait sleeps | the Xenon spin-hint yield (port 144) | the base's |
| `PES17_INPUT_SCRIPT` | timed pad presses | `input_script` | per run |
| `PES17_RUN_SECONDS`, `PES17_WATCHDOG` | test run length, hang dumps | run scripts' `-Seconds`, `banjo_stall_watch_seconds` | per run |
| `PES17_NO_AUTO_SAVE_DEVICE` | leave the save-device prompt to the game | the SDK's content device (always the port's save folder) | n/a |
| `PES17_NO_AUDIO` | no playback device | none | n/a |
| `PES17_ARENA_MB`, `PES17_TEXTURE_BUDGET_MB`, pipeline / shader cache files, BC / ASTC, telemetry, traces | its Android renderer | none: Renut's own (record heap, DKSH cache) | unsupported |

## Decisions

- **The PC bring-up uses the SDK's PM4 GPU first** (`tools/build_pc.bat` with RENUT=OFF, the base's documented route
  until a game's Renut hooks are placed): the reference never had D3D-level hooks, so Renut's 300-odd hooks are
  placed at this game's XDK from scratch. Gameplay on the PC through the PM4 GPU is the baseline the Renut hooks are
  then compared against.
- **The commit identity** is a project noreply address (out/ has the reason); rewrite before any push.

## Code generation

- One module (no `[[modules]]` in the manifest: `default.xex` only), so the base's post-codegen runs as in Katamari on
  the one flat folder `app/generated` (step 2 of the work has nothing to split).
- First codegen (2026-12-11): 101,089 functions, 811 files. Nine tail-jump-only functions declared
  (config/renut_funcs.toml, with their evidence); setjmp 0x8329F860 / longjmp 0x8329FB30 (renut_config.toml).
  `sub_8355BE70` writes 1.6 MB of C++ (over max_file_size_bytes; the generator splits it into its own file).
- The reference's 245 extra boundaries (XenonRecomp's fixbounds / ladders / vtable leaves): only 0x83353368 was one
  ReXGlue also missed; the others are found by ReXGlue's own analysis or wait for this port's pointer and gap tools.
- **First PC run (boot1, 2026-12-11, the emulated GPU)**: the game started its threads and stopped on "Call to
  invalid or unregistered function at guest address 0x83363978" (called through CTR from 0x83363924).
  `tools/built_ptr_scan.py`: 8 built code addresses no function started at, the crash's first; all registered in
  overrides.toml with their evidence (0 left after the codegen). `tools/pointer_fixpoint.py`: 130 data-stored
  candidates, none code. `tools/switch_check.py --code 82410000:83D0D434` (its default range is another game's):
  1,434 switches, 2 truncated (sub_835922F8 and sub_835B6388: 12 cases, 1 generated), 0 wrong, 0 missed; both fixed
  in overrides.toml. Three tables of function starts (sub_82D8D6E8, sub_82D8D700, sub_8392C790) are generated as
  indirect calls (right); two odd shapes (bctr 0x827E82B0, 0x83B83F10) are indirect jumps to look at if one stops a
  run.
- **The PC build** needed, on this fresh clone: the host glslangValidator (tools/build_glslang.bat), DXC's binaries
  (renderbag/dxc-bin, ignored by the tree), and the shader dump made first (`tools/renut_shader_dump.py`: 18 vertex
  and 20 pixel containers in default.xex, 32 distinct); and `RENUT=OFF` does not link any more (12 undefined
  symbols), so the build has Renut compiled in with its hooks unregistered and runs with `banjo_renderer =
  "emulated"` (katamari-nx's route). Handoff notes in out/handoff.
- The codegen writes `achievements/names.toml` into the game folder (the SDK's achievements list from the XEX's
  resources, 49 achievements) and a VFS index into `D:\switch\PES18-NX\cache`: neither is game data, neither is
  committed.

## The calling convention (step 4, 2026-12-11)

On the tree after post_codegen in full (one module):
- `tools/cc_entry_census.py`: pointer-reached functions reading v0 or v32-v63 on entry: **none**.
- `tools/cc_exit_census.py`: 27,499 indirect call sites, **2** read an EXIT_DEAD register after the call
  (`tools/cc_exit_reads.py`): 0x82C99D88 (`addi r5,r5,1` at 0x82C99F0C) and 0x836CC580 (`addi r11,r11,1`,
  `stw r6,4(rN)`, `clrlwi rN,r5,24`). Both are reached from the call only through the C++ runtime's throw helpers,
  which do not return: 0x82C99D88's vector bounds checks call 0x83298178 (`lis r11,0x8202; addi r3,r11,-11512; bl`,
  three in a row, then the loop body), 0x836CC580's length check (`cmplw` against 0x2AAAAA9) calls 0x825B4520 and
  0x83298140 (the throw). On every path that returns, each register is written before it is read: the reads are
  value-independent. **The base's liveness assumptions hold; SASRT_REG_LIVENESS_EXIT_ABI / HOOKS_ABI stay at their
  defaults.**
- setjmp / longjmp: one pair (0x8329F860 / 0x8329FB30); the codegen calls ppc_setjmp / ppc_longjmp at their 4+ sites.
  Whether the machine copies keep it working is checked when copies exist (none yet: no profile).

## Renut's hooks

Registration (`KATAMARI_RENUT_HOOKS`) is OFF until every hook is placed and its argument registers checked.

- **Render and sampler states (222 hooks): placed** by table index (tools/pes18_state_hooks.py). The render table is
  at 0x83DA3118 (101 records), the sampler table at 0x83DA35D8 (20); the defaults agree with the states' names.
- **The other 101 hooks and 34 unhooked bodies: to place by hand.** The base's per-XDK signature tables give only
  leads at 2.0.21256 (xdk_sigmatch: 117 / 129 leads, all but nine of them state functions already placed):
  D3DArrayTexture_UnlockRect 0x82411C68, D3DBaseTexture_GetLevelCount 0x82411AB0, D3DLineTexture_LockRect 0x82411B98,
  D3DResource_GetType 0x8241AAC0, D3DSurface_LockRect 0x82412080, D3DSurface_UnlockRect 0x82412108,
  D3DVolume_LockBox 0x824120E8, D3D_BlockSizeOfGpuFormat 0x82410070, D3D_CDevice_BeginRingManual 0x82E0B1A0 (the last
  outside the library: suspect). The reference's leads: Present 0x824198E0 (the render thread's swap command
  0x83861FA0 calls it), BlockOnFence 0x824170F8, a fence poll 0x82417C38, two ring kicks 0x824164B8 / 0x8242CCF8.
- **Found by the kernel imports only Direct3D calls** (out/callers_of.py over the generated code, then
  tools/ppc_dis.py):
  - `sub_82418038` **Direct3D_CreateDevice**, the full six arguments (r4 DeviceType, r6 BehaviorFlags, r7
    pPresentationParameters, r8 ppDevice; `stw 0,0(r8)` first): it allocates 0x6100 bytes (`li r3,24832; lis
    r4,0x2480`), aligns to 128 and clears **0x6080**: the device allocation of rehatched-nx's 9407 and asura-nx's
    20871, so asura-nx's layout (xdk-notes.md) is the first guess to check field by field. Called by the game at
    0x83970518 and 0x8397BBA0.
  - `sub_824198E0` **D3DDevice_Swap** (it calls VdSwap and VdGetSystemCommandBuffer; the reference named it Present).
    Its callers: `sub_839719E8` (the game's swap, from 0x83972DC8) and `sub_82429868`'s neighbourhood. No separate
    Present was found calling it (a lead: the game swaps through Swap alone).
  - `sub_8242AD70` **D3D_XenonGpu_Initialize** (VdInitializeEngines, VdSetGraphicsInterruptCallback; called from
    CreateDevice); `sub_82417778` the ring buffer's set-up (VdInitializeRingBuffer, VdEnableRingBufferRPtrWriteBack;
    D3D_RingBufferDeviceAllocate's neighbourhood); `sub_8242B058` its other caller (the device's reset);
    `sub_8242AAC8` the display mode (VdSetDisplayMode, VdQueryVideoMode), called from Swap.
- **By the PM4 packets they build** (out/pm4_scan.py: `lis rX,0xC0nn` + `ori` with the opcode):
  - DRAW_INDX (0x22) with an event write: `sub_8241ED50` (n1: auto-indexed; called by the game from 0x83970FA0,
    0x83971728, 0x839719E8), `sub_8241F168`, `sub_8241FA80` (n3: indexed), `sub_8241F5E0` (n1), and `sub_8241E8B8`
    (n1; D3D-internal, from 0x824191F0); `sub_82417D10` (n3; from the GPU initialisation). Which is DrawVertices /
    DrawIndexedVertices / the tessellated forms is read from their arguments next.
  - DRAW_INDX_2 (0x36, inline data: the UP draws): `sub_8241AB50`, `sub_8241ACA8`, `sub_8241BA28`, `sub_8241CAD0`,
    `sub_824300E0`, `sub_82430EB8`, `sub_82431778`, all D3D-internal (clears, resolves' copies), so the game's
    DrawVerticesUP is a caller of one of them.
  - LOAD_ALU_CONSTANT (0x2F): `sub_82427148` (from 0x82427338): the GpuLoadShaderConstantF4Pointer form of the
    porting prompt's item p, if the game calls 0x82427338.
  - From the dispatcher's call sites (out/call_sites.py): `sub_8241ED50(device r3, type r4, start r5, count r6)`
    **D3DDevice_DrawVertices**; `sub_8241F168(device, type, base vertex r5, start index r6, count r7)`
    **D3DDevice_DrawIndexedVertices** (BaseVertexIndex kept: not reduced by LTCG); `sub_8241F5E0` and `sub_8241FA80`
    the same signatures with the count made from a primitive count at the call (D3D9's DrawPrimitive /
    DrawIndexedPrimitive inlined): LTCG copies of the two (shape 0.87 / 0.76), each a hook of the same body.
  - **The game calls the draws from one dispatcher**, `sub_839719E8` (its render thread's command list; it also calls
    Swap and `sub_824218D8` / `sub_824219B8`, packet 0x23), plus 0x83970FA0 and 0x83971728: hooks at the D3D entries
    see every draw.
- **The device layout is asura-nx's (2.0.20871), as far as checked.** The D3D entry points the game calls
  (out/d3d_callees.py: 311 of them, almost all from the render backend 0x83970000-0x8397C000 and the texture helpers
  0x83C03E08-0x83C2FF28; list in out/renut_map/d3d_entries.txt) store to asura's offsets (out/field_stores.py):
  `sub_82414CC0` the scissor 0x32FC-0x3308 (**SetScissorRect**; it reads the viewport 0x32E0), `sub_82414F78` 0x320C
  (**SetIndices**), `sub_824153A0` 0x3220 (**SetDepthStencilSurface**; reads the targets 0x3210-0x321C),
  `sub_8241BFD8` 0x330C (**SetPixelShader**), `sub_8241C3F8` 0x3310 (**SetVertexShader**), `sub_8241C600` 0x2FD0 in
  6 instructions (**SetVertexDeclaration**), `sub_82414E58` index + 0x3224/4 (**SetStreamSource**). `sub_824182F8`
  stores 0x2FD0 and builds 0x3210 (a reset of the device's state). Next: d3d.h's Device written to asura's offsets,
  each field confirmed by one of these stores; the snapshot end (asura 0x3320) and m_Constants read from the shader
  constant setters. More agreement (out/renut_map/d3d_fields.txt): SetStreamSource also stores 0x3268 (asura's
  strides); 0x8241DF20, 0x8241E090, 0x8241E408, 0x82421A88, 0x82421C30, 0x82424880 store 0x331C / 0x3320 (asura's
  predication and RunPredicationState) and read the targets 0x3210-0x3220 (the tiling and resolve family:
  0x8241E090 also stores 0x3328-0x3344, asura's tiling surfaces 0x3330 and count 0x3344); every draw stores 0x353C
  (a word asura's notes do not name).
- **The Direct3D library** starts at 0x82410000 (the state functions 0x824129B0-0x82414CA8).
- **The device layout differs widely from Katamari's.** Present reads the device at +11072, +13992, +14012, +14016,
  +15248 (a 52-byte copy), +16968 (a frame counter), +22032..+22040: the private part runs past +22000, where
  Katamari's ends near +0x3500. d3d.h's Device, the snapshot size, m_Constants and every private offset are this
  XDK's job (asura-nx's 2.0.20871 layout is the nearest written down, and it is not this one). No PES18 reference image
  of a game at 2.0.21256 is on this PC (Peggle 2's port was not fetched), so the layout is read from this game's own
  D3D functions (tools/device_offset_votes.py needs a reference image: not available).

## The Switch build's inputs (2026-12-12)

- The deko3d host tools (tools/deko3d_build_tools.sh's two builds) with this PC's llvm-mingw clang: SPIRV-Cross at
  MoltenVK's pinned revision adec7acb (KhronosGroup, fetched into out/deps; the SDK keeps only the revision file) and
  uam 1.1.0 from app/thirdparty/uam (out/build_deko3d_tools.bat, not committed).
- The shader package (tools/switch_shaders.ps1) from the 32 containers in default.xex only: 31 translate,
  **0xA70C4F70E8AE3F38 fails DXC** ("partial explicit stage input location assignment via vk::location(X)
  unsupported"). The translator named POSITION5-7 (`renut_vertex_input_without_location`), not port 609's colours.
- **The game's own shaders** (tools/pes18_cpk_shaders.py, tools/pes18_crilayla_shaders.py): 469 more containers stored
  in dt15_x36.cpk; its 9,973 CRILAYLA entries are DDS textures (0 shaders). out/renut_shader_dump: 501 containers.
- **Vertex inputs** (tools/pes18_vertex_usages.py over the 501; 194 vertex shaders): POSITION0 194, TEXCOORD0 176,
  NORMAL0 134, BLENDINDICES0 128, BINORMAL0 102, BLENDWEIGHT0 96, TANGENT0 92, TEXCOORD1 71, COLOR0 23, and
  POSITION1-7 in one shader. No COLOR2+, NORMAL1/2, BLENDWEIGHT1+ or TEXCOORD2+. So `RENUT_VERTEX_INPUTS_POSITION5_7`
  is 1 in this port's shader_common.h (asura-nx's rows at 29-31; no clash with the default 23-27 set) and
  RENUT_VERTEX_INPUTS_COLORS / RENUT_INTERPOLATOR_COLOR2_4 stay 0. Cost: every pipeline gets three zero-stream
  attributes more (render/vertex_format.cpp); the package, the DKSH cache and the host are made again with it.

## Media (step 8, measured 2026-12-12; nothing re-encoded)

The CPKs' contents by kind (the reference's tools/cpkls.py, read-only, 3,164 entries; nested CPKs not opened):
CRI AWB audio banks 3,014 MB in 41 files, CRI USM movies 406 MB in 25 files, nested CPKs 201 MB, ACB cue sheets
42 MB, the rest (models, DDS textures, animations, data) under 150 MB. The movie container is CRI USM (sasrt-nx's
tools/hevc_usm_pack.py and its hook are the base's match); the AWB banks' codec (HCA, ADX or XMA inside) is the next
thing to read before any Opus plan. A re-encode changes the picture and the sound: the user's option, never game data
in the tree.

## Fixes

(Each game-specific fix, its evidence and its test, as it lands.)
