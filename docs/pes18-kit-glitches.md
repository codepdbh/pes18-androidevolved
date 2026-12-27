# Kit, number and crest glitches (v0.91.1, 2026-12-23)

The user's album (emuMMC, 2026-12-21 17:04 to 2026-12-23 07:07; copies in out/hw/album_1223, read-only, with the two logs
that cover most of it). Reviewed, newest first, down to the four-row Select Sides picture:

| Picture | What it shows | Fault |
|---|---|---|
| 12-23 07:07:47 | match menu, FC Twente v ER Black White | away shirt and shorts plain black, number right |
| 12-22 23:34:48 | match menu, Venezuela v Honduras | home shirt and shorts plain black, number right |
| 12-22 20:21:03 | half time, Harmanuci v Zenit | none seen |
| 12-22 01:33:07 | full time, player ratings | none seen |
| 12-21 18:46:02 | full time statistics | none seen |
| 12-21 18:37:52 | play, FEY 1-0 LIL | none (the score bar is fading in) |
| 12-21 18:37:35 | stadium screen after a goal | crests are a few loose slivers, the score is right |
| 12-21 18:37:32 | celebration | none seen |
| 12-21 18:35:09 | stadium | the stadium screen is block noise |
| 12-21 18:28:30 | play, FEY 0-0 LIL | none seen |
| 12-21 18:21:25, :24 | a Dortmund player beside an Arsenal one | the yellow shirt's number is another texture, block noise on top |
| 12-21 17:04:12 | stadium screen, 3-1 | both crests purple noise |
| 12-18 14:19:16 | four-row Select Sides | none (end of the list) |

## Cause: renderer code, not assets, shaders or the DKSH cache

PES composes kits, numbers, name bands and crests on the GPU (as compressed blocks), resolves them to memory, and its CPU
copies them on from there. Renut keeps resolves on the host and writes chosen ones back to memory. Three faults:

1. **Large kits stopped being written back** (black and wrong kits on the match menu). The rule for sizes above 512x512
   counted 12 resolves of a memory page over the whole session. Unlicensed teams' kits are made at 1024x1024 and 128x2048 in
   the same few pages, three a visit to the match menu. After the 12th, the shirt was copied from old memory: black, or
   other teams' kits. pes18_writeback_composed_rate: sizes of 128 and more in whole 64s are told by their rate, a per-frame effect
   only after 8 frames running or 24 in 60 frames.
2. **The first write-back after 5 quiet seconds was not waited for.** The game then read or reused the memory before the
   write-back had landed; that is the usual case in a match, where one number or crest is made alone.
   pes18_resolve_kick_wait: the game's thread notes a resolve that will be written back, and its next kick waits.
3. **Changed textures were compared by samples** (both ends and eight 64-byte probes), which are often equal in mostly empty
   pictures, so the old picture stayed. pes18_texture_whole_hash: tiled textures up to 1 MB are compared whole, only when
   their memory was written.

textures.cpp still does not match the old PGO profile. That costs optimisation only; no stale cache entry or binding was found.

## Checks

- PC, match menu entered 19 times with random unlicensed teams. Old rules (ge): the home kit goes grey, then into other teams' pieces
  and purple noise from the fourth visit, as page 11DC0000 passes 12 uses. New rules (gf; gk with the final source): all right.
- PC, match with each write-back made 30 ms late: memory written before its write-back 13 times with the old rules (gi), 0 with
  the new (gj). The old rules showed no visible fault in that run. Sampled comparison missed 5 changes in ge.
- The stadium screen's crests and the wrong number were **not reproduced on the PC**. Faults 2 and 3, and the smaller rate limit
  that also held for crests, are the likely causes; it is for the console to confirm.
- Switch: see the next section. (NRO 1a0f60d3 was the first build of these fixes.)
- Diagnostics: pes18_diag_writeback adds "LATE", "KEPT on the host" and "[pes18 hash]" lines; pes18_test_writeback_delay_ms.

## On the Switch (2026-12-23): two more faults

Remote runs: eight or nine visits to the match menu with new teams, then a match (out/hw/kit1 to kit5, logs renut_144 to 148).

4. **1a0f60d3: menus right, but two defenders black in the match** (renut_144). Memory ran out during the match's load: the target
   kits are drawn into (4012CF04, 1920x1248) could not be made, its draws were dropped (about 700 failures). Every menu visit left some 13
   resolve destinations that nothing released (37 to 143, 115 to 384 MB). pes18_release_written_back_frames (600): one whose
   content is in guest memory too, or whose page another destination has taken, goes after 600 unused frames, 16 at a time. The older
   sasrt_texture_long_idle_frames stays 0 (known to hang the GPU). The user's log renut_139 (12-22) has one such emergency.
5. **1a0f60d3 and 8a650790 were slow**: about 52 fps in play, 11 ms of render thread (3.4 before). GCC finds a function in the PGO
   profile by its line number; lines added above made 403 functions of draw.cpp and 133 of textures.cpp unknown to it.
   tools/pgo_keep_lines.py writes '#line' after each change so the numbers stay those of the profile's commit. **After any edit of the
   renderer: run it, then tools/pgo_profile_check.py.** Bases: 841de78c for textures.cpp, textures.h, surfaces.cpp; 33335907 for
   render/draw.cpp, draw.h, d3d/hooks/device.cpp, d3d/hooks/draw.cpp.

| Build | Menu visits | Match | Failed creations | Play, median | Render thread |
|---|---|---|---|---|---|
| 65361878 (stable) | 1 | first half | - | 59.98 fps | 3.4 ms |
| 1a0f60d3 | 9, right | two players black | ~700 | ~52 fps | ~11 ms |
| 8a650790 | 9, right | to 0-5, half time: right | 0 | ~52 fps | ~11 ms |
| **52621ac2** | 9, right | to 0-1; stadium screen's crests right after the goal | 0 | 59.99 fps | 2.8 ms |

The teams and stadiums differ between runs, so 2.8 against 3.4 ms is not a gain measured. The speeds of the two middle rows were taken
with diagnostics and screenshots on. Not seen: a full match to the final whistle in one run, a substitute's kit, several matches in a row.

NRO 52621ac2fcee183eb0c21ef402860993ac4ab12dd8707c06ae1f4a15b306cc89 (version string 0.91.1; 28.6 min, 0 errors; fixed_ctx_check 103,894
functions, 0 and 0; app/generated untouched) is on the card with the play settings, hashes checked; staged in
out/hw/staged_v0.91.1_52621ac2. The stable slot stays 65361878 (the user's rollback) until the user promotes it.
