// PES18-NX (2026-12-13, four-core mode; the user is making a Sphaira forwarder): PES 2018's busiest thread outside its
// own game work is CRI ADX2's (CRI Atom 2.12 / ASR / HCA, the image's strings), started at 0x83B94D88: about half a
// core at stock clocks whatever the frame rate (out/hw/prof_stock: 50 % in play at 38 fps, 37 % in replays at 11 fps),
// its hot spots the HCA decoder's transform stages (sub_83BA02D0, sub_83BA0148). With four cores granted (the base's
// banjo_system_core, docs/four-core-mode.md: a forwarder whose NPDM gives cores 0-3), it moves to the system core as it
// starts, at the mixer's priority there (banjo_system_core_mixer_priority), as the base does for XAudio's mixer. On
// three cores (hbmenu, title takeover) the move is refused and nothing changes.
// The thread's entry is reached through the function table (no direct call in the generated code), so this hook
// takes it without a regeneration.
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

// PES18-NX (2026-12-14, tls_hw1): off by default. In the match the CRI thread took 29-42 % of core 3 (above the
// command stage's 2-7 %), and core 3 is where Horizon's file-system services and the sysmodules run: the base's porting
// notes measured SD reads at 4-7 ms with an audio mixer there against 0.96 ms without, and a streaming game (PES reads
// its CPKs all the time) keeps its heaviest threads off that core. Four-core mode stays: core 3 keeps the command stage
// and the Audio Worker; the CRI thread runs with the game's threads on cores 0-2. On by a console comparison only.
REXCVAR_DEFINE_BOOL(pes18_cri_system_core, false, "PES18/Threads",
                    "With four cores (a forwarder's NPDM), CRI ADX2's sound thread runs on the system core (core 3) "
                    "at the mixer's priority there. No effect on three cores. false (default since 2026-12-14): it "
                    "stays with the game's threads on cores 0-2, leaving core 3 to the system's services")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
// PES18-NX (2026-12-24): handheld, the official apm configuration GPU 460.8 + RAM 1600 (0x92220007) instead of RAM 1331.2
// (renut_app.h, sdk/src/ui/switch_apm.cpp). A heavy night-rain match at 720p: GPU 16.5 -> 14.8 ms a frame (out/hw/hk2).
REXCVAR_DEFINE_BOOL(pes18_handheld_ram_1600, true, "PES18/Threads",
                    "Handheld: the official GPU 460.8 MHz + memory 1600 MHz profile (more speed, more power). false: "
                    "memory 1331.2 MHz")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// PES18-NX (2026-12-24, the judder at CPU 1020): an in-run A/B of the same move. The CRI thread takes about 30 % of a game
// core at priority 0x39, above the game's 0x3B threads (out/hw/mA). With this on, every other minute its threads go to the
// system core at the mixer's priority and back (Pes18CriAbTick, from the display thread each refresh; logged).
REXCVAR_DEFINE_BOOL(pes18_cri_system_core_ab, false, "PES18/Threads",
                    "A test: the CRI ADX2 sound threads alternate a minute at a time between the game's cores and the "
                    "system core (four cores only). false: off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#include <algorithm>
#include <atomic>
#include <chrono>
#line 24  // pgo_keep_lines

#if REX_PLATFORM_SWITCH
extern "C" bool RexSwitchMoveCurrentThreadToSystemCore(int priority);
extern "C" int RexSwitchSystemCoreMixerPriority(void);
#else
inline bool RexSwitchMoveCurrentThreadToSystemCore(int) { return false; }
inline int RexSwitchSystemCoreMixerPriority() { return -1; }
#endif

#if REX_PLATFORM_SWITCH
#include <switch.h>
extern "C" int RexSwitchSystemCore(void);
extern "C" unsigned RexSwitchAppCoreMask(void);
namespace {
std::atomic<int> g_cri_count{0};
Handle g_cri_handle[4] = {};
s32 g_cri_priority[4] = {};
void NoteCriThread() {
  Thread* self = threadGetSelf();
  if (!self) return;
  const int i = g_cri_count.load(std::memory_order_relaxed);
  if (i >= 4) return;
  g_cri_handle[i] = self->handle;
  if (R_FAILED(svcGetThreadPriority(&g_cri_priority[i], self->handle))) g_cri_priority[i] = 0x39;
  g_cri_count.store(i + 1, std::memory_order_release);
}
}  // namespace
void Pes18CriAbTick() {
  static const bool on = REXCVAR_GET(pes18_cri_system_core_ab);
  if (!on) return;
  static const auto start = std::chrono::steady_clock::now();
  static int state = 0, moved = 0;
  const int want = int(std::chrono::duration_cast<std::chrono::minutes>(std::chrono::steady_clock::now() - start).count() & 1);
  const int n = std::min(g_cri_count.load(std::memory_order_acquire), 4);
  if (want == state && n == moved) return;
  const int sys = RexSwitchSystemCore();
  const unsigned app = RexSwitchAppCoreMask();
  if (sys < 0 || !app) return;
  for (int i = 0; i < n; ++i) {
    if (want) {
      svcSetThreadCoreMask(g_cri_handle[i], sys, u64(1) << sys);
      svcSetThreadPriority(g_cri_handle[i], u32(RexSwitchSystemCoreMixerPriority()));
    } else {
      svcSetThreadCoreMask(g_cri_handle[i], -1, app);
      svcSetThreadPriority(g_cri_handle[i], u32(g_cri_priority[i]));
    }
  }
  if (want != state) REXLOG_INFO("[pes18 cores] CRI threads ({}) on {}", n, want ? "the system core" : "the game's cores");
  state = want;
  moved = n;
}
#else
void Pes18CriAbTick() {}
#endif

#line 33  // pgo_keep_lines
REX_EXTERN(__imp__sub_83B94D88);
REX_HOOK_RAW(sub_83B94D88) {
  if (REXCVAR_GET(pes18_cri_system_core) &&
      RexSwitchMoveCurrentThreadToSystemCore(RexSwitchSystemCoreMixerPriority()))
    REXLOG_INFO("[pes18 cores] CRI ADX2 sound thread on the system core at priority 0x{:X} (pes18_cri_system_core)",
                RexSwitchSystemCoreMixerPriority());
#if REX_PLATFORM_SWITCH
  if (REXCVAR_GET(pes18_cri_system_core_ab)) NoteCriThread();
#endif
#line 39  // pgo_keep_lines
  __imp__sub_83B94D88(ctx, base);
}
