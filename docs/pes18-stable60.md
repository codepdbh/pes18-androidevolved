# 60 fps in play, clean sound, 1080 where it fits (2026-12-23 / 24; console, docked, stock clocks)

Matches of 8-10 minutes against 52621ac2 (720 lines). Scripts: out/hw/perf (sum, small, gaps, disp, modes, history, hstacks, sym).

| Run | Build, settings | Play fps | GPU ms | Small hitches a min | Sound gaps a min |
|---|---|---|---|---|---|
| s720 | 52621ac2, 720 | 59.9 | 8.3 | 0.6 | 6.6 |
| p720-n900 (11 runs) | all CRI threads at 0x39 | 59.6-60 | | 1.0-2.0 | 0-0.6 |
| w900 | mixer at 0x3B again | (GPU-bound) | 17.6 | 0.2 | 2.6 |
| x720 | main and GD threads at 0x39 too | 60.0 | 11.6 | 1.4 | 2.9 |
| autod | reader at 0x3B, mixer at 0x39 | 60.0 | 12.3 | 0.3 | 0.8 |
| auto2 | the same, night rain | 60.0 | 13.1 | 0.4 | 0.6 |
| **fd** | **47422783**, normal weather, 900 then 1080 | **60.0** | 12.7 | **0.1** | **0.1** |
| **fn** | **47422783**, night rain, 900 then 810 | **60.0** | 13.9 | **0.4** | **0.6** |
| fk | 47422783, 8 kit menu visits first | 60.0 | 12.6 | 0.1 | 0.0 |
| **fk2** | **7dc199de** (the final build: 47422783 + the memory guard), the same route | **60.0** | 14.2 | 0.4 | 0.3 |

fd and fn were run on 47422783; 7dc199de differs from it by the guard alone and was run on the kit route.

## Sound against hitches
- CRI ADX2 starts its mixer and its file reader at one address (83B94D88). At 0x3B the mixer waits behind the job workers (10 ms
  turns on cores 0-2) and hands over silence. Raised to 0x39 by address, the reader went up too: through each burst of reads
  (54 reads, 90 ms) the main thread stood still 50-110 ms with every thread idle (the watcher's "[pes18 hitch]" lines in
  rex_profile.log, run h720). So `pes18_reader_thread_priority`: a raised thread goes back to 0x3B at its first file read.
- The kernel refuses 0x3C for the job workers; core 3 for the mixer was measured worse on 2026-12-14.

## The large paired freezes (~130 + ~290 ms) are not PES
- The render thread waits in nwindowDequeueBuffer for the helper of banjo_async_present, whose queue call to the display service
  takes 120-300 ms ([audio-buffers] display_queue_max_ms, run dq1080). They come in spells of hours whatever the build (85+
  logs, perf/history.py): almost every run to 12-20 05:33, almost none in ~45 runs to 12-22, 12-23 15:30-18:55 and 21:10-23:20, then 2 in one match of 12-24 03:00.
  Cause outside the title unknown (card: SaltyNX, sys-clk, SysFanControl, emuiibo, MissionControl, sys-patch, ldn_mitm,
  sys-autopilot, nx-ovlloader, sys-con). An earlier note here ("the console takes the cores") was wrong: the sampler ran on.

## Resolution
- The game asks for 30 fps itself (presentation interval 2) in replays, celebrations and the cuts to set pieces: all GPU-bound windows
  are there (perf/modes.py). `pes18_replay_render_height_docked = 720` covers them; they are held at 30 when the GPU needs it.
- `pes18_play_height_auto_docked`: open play at 810, 900 or 1080 lines, up to the menu's height; up at a cut only, down after two seconds
  over 16.3 ms, no more than two falls from a height a match; not up with under 300 MB of heap free (the kit route's lowest: 149-153 MB,
  191 on 52621ac2; no failed allocation, all kits right). GPU at 900 lines in night rain: 12.7-18 ms by the match.
- Host mip classes (pes18_host_mips_off_classes) went by 1080's sizes: 900 lines built them all (1.9 ms a frame). Any height now.
- Dynamic resolution (menu, off): 720 / 900 / 1080. With one middle step no target is made again (36-59 ms a step up with four).
- One-pass crowd: tried on the PC, empty stands. Dropped. Upscalers at 720 (night-rain kick-off): FXAA +0.55 ms, SMAA +1.2, FSR Lite
  and MAKO +2.5, FSR Full +3.9: a higher play height costs no more and looks better.

## Open
- The heaviest goal replays: 34-43 ms at 720 lines (23-29 fps).
