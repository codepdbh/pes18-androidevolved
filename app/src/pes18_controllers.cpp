// PES18-NX (2026-12-26): see pes18_controllers.h.
//
// WHERE THE GAME IS, without hooks of its own:
//   - every menu component runs sub_82D9DDA0 each frame (slot 6 of its class's table), so the table's address says which screen is up:
//     Match/MatchPause's class has the table 0x820C9428 (its constructor, sub_82BFABA8);
//   - the match reads its controllers through sub_82A8EC70 each frame;
//   - Select Sides' constructor (sub_82BBD0D0) gets r6 = 1 from the front end's creator (sub_82BBD7A8) and 0 from the pause menu's Side
//     Settings (sub_82BBD830), which must never ask for controllers.
#include "pes18_controllers.h"

#include <rex/cvar.h>
#include <rex/input/switch/sideways_joycon.h>  // PlayLive (no libnx in it)
#include <rex/logging.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>

#include "nxci/pairing.h"

#if REX_PLATFORM_SWITCH
extern "C" void rex_input_show_controller_applet();
extern "C" void rex_input_show_controller_applet_for_several();
extern "C" uint64_t rex_input_controller_signature();
extern "C" uint64_t rex_input_controller_applet_end();
#endif

namespace blur {
extern std::atomic<bool> g_renut_game_menu_open;
}

REXCVAR_DEFINE_BOOL(pes18_pairing_at_sides, true, "PES18/Input",
                    "Select Sides opens the Switch's controller screen by itself, once a visit and only when the controllers changed since "
                    "it was last confirmed. false: only the settings menu's Controllers row (scripted runs)");
REXCVAR_DEFINE_BOOL(pes18_diag_screens, false, "PES18/Diagnostics", "Log which of the game's menu classes come and go")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace pes18 {
namespace {
namespace pad = rex::input::switchpad;

constexpr uint32_t kPauseMenu = 0x820C9428u;  // Match/MatchPause

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

#if REX_PLATFORM_SWITCH
uint64_t Signature() { return rex_input_controller_signature(); }
uint64_t AppletEnd() { return rex_input_controller_applet_end(); }
void ShowApplet(bool several) { several ? rex_input_show_controller_applet_for_several() : rex_input_show_controller_applet(); }
#else  // the PC has no applet: asked for and confirmed at once, so the rules can be seen in the log
uint64_t g_pc_end = 0;
uint64_t Signature() { return 1; }
uint64_t AppletEnd() { return g_pc_end; }
void ShowApplet(bool) { g_pc_end = ((g_pc_end >> 8) + 1) << 8; }
#endif

// The game's menu thread only.
struct Pairing {
  nxci::PairingTrigger trigger;
  uint32_t screen = 0;       // the front end's Select Sides, while it is there
  int64_t seen_ms = 0;       // its last frame
  bool waiting = false;      // the applet was asked for
  uint64_t end_before = 0;   // its count of ends then
  int64_t lost_since = 0;    // no controller at all since
  bool lost_offered = false;
} g_pair;

void Ask(const char* why, bool several) {
  if (g_pair.waiting)
    return;
  REXLOG_INFO("[pes18 controllers] the controller screen: {}", why);
  g_pair.waiting = true;
  g_pair.end_before = AppletEnd();
  ShowApplet(several);
}

void NoteAppletEnd() {
  if (!g_pair.waiting)
    return;
  const uint64_t end = AppletEnd();
  if (end == g_pair.end_before)
    return;
  g_pair.waiting = false;
  const auto result = (end & 0xFF) == 0   ? nxci::PairingResult::kConfirmed
                      : (end & 0xFF) == 1 ? nxci::PairingResult::kCancelled
                                          : nxci::PairingResult::kFailed;
  g_pair.trigger.OnAppletClosed(result, Signature());
  REXLOG_INFO("[pes18 controllers] the controller screen: {}", (end & 0xFF) == 0   ? "confirmed"
                                                               : (end & 0xFF) == 1 ? "closed by the player"
                                                                                   : "not shown");
}

void SidesFrame(int64_t now) {
  // The frames without the screen, as the trigger counts them (60 a second).
  for (int64_t gone = std::min<int64_t>((now - g_pair.seen_ms) / 16 - 2, 60); gone > 0; --gone)
    g_pair.trigger.Update(false, false, false, 0, 0);
  g_pair.seen_ms = now;
  const bool covered = blur::g_renut_game_menu_open.load(std::memory_order_relaxed) || g_pair.waiting;
  if (g_pair.trigger.Update(true, pad::PlayLive(now), covered, Signature(), 0) && REXCVAR_GET(pes18_pairing_at_sides))
    Ask("Select Sides", false);
}

// In a match, with its pause menu up and every controller gone for a second: the applet once, until one is back.
void LostFrame(int64_t now) {
  if (Signature() != 0) {
    g_pair.lost_since = 0;
    g_pair.lost_offered = false;
    return;
  }
  if (g_pair.lost_since == 0)
    g_pair.lost_since = now;
  if (!g_pair.lost_offered && now - g_pair.lost_since >= 1000 && REXCVAR_GET(pes18_pairing_at_sides)) {
    g_pair.lost_offered = true;
    Ask("no controller left, the match is paused", true);
  }
}

void LogScreens(uint32_t vtable, int64_t now) {
  struct Seen {
    uint32_t vtable = 0;
    int64_t ms = 0;
  };
  static std::array<Seen, 64> seen;
  static int64_t swept = 0;
  Seen* free = nullptr;
  bool known = false;
  for (Seen& s : seen) {
    if (s.vtable == vtable) {
      s.ms = now;
      known = true;
      break;
    }
    if (!s.vtable && !free)
      free = &s;
  }
  if (!known && free) {
    *free = {vtable, now};
    REXLOG_INFO("[pes18 screens] + {:08X} (play {})", vtable, pad::PlayLive(now));
  }
  if (now - swept < 100)
    return;
  swept = now;
  for (Seen& s : seen)
    if (s.vtable && now - s.ms > 500) {
      REXLOG_INFO("[pes18 screens] - {:08X} (play {})", s.vtable, pad::PlayLive(now));
      s = {};
    }
}
}  // namespace

void ControllersComponentFrame(uint32_t component, uint32_t vtable) {
  const bool pause = vtable == kPauseMenu, sides = component == g_pair.screen;
  static const bool diag = REXCVAR_GET(pes18_diag_screens);
  if (!pause && !sides && !diag) [[likely]]
    return;
  const int64_t now = NowMs();
  if (diag)
    LogScreens(vtable, now);
  if (pause || sides)
    NoteAppletEnd();
  if (pause) {
    pad::g_match_menu_ms.store(now, std::memory_order_relaxed);
    LostFrame(now);
  }
  if (sides && component)
    SidesFrame(now);
}

void ControllersMatchBeat() { pad::g_match_beat_ms.store(NowMs(), std::memory_order_relaxed); }

void ControllersSidesMade(uint32_t screen, bool front) { g_pair.screen = front ? screen : 0; }
void ControllersSidesClosed(uint32_t screen) {
  if (screen == g_pair.screen)
    g_pair.screen = 0;
}

void ControllersOpenApplet() {
  REXLOG_INFO("[pes18 controllers] the controller screen: the settings menu");
  ShowApplet(true);
}

}  // namespace pes18
