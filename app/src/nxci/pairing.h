// SPDX-License-Identifier: BSD-3-Clause
// nxci: console-mode detection, controller-applet planning and the game-state pairing trigger. Platform independent.
//
// Derived from the rules proven in WOTW-NX (PlanControllerSupport) and Street12-NX (switch_pairing_plan.h, BSD-3-Clause),
// generalised to 1-8 players and rewritten; see references/implementation-review.md for what changed and why.
#pragma once

#include <algorithm>
#include <cstdint>

namespace nxci {

enum class ConsoleMode : uint8_t {
  kHandheld,  // undocked, Joy-Cons attached to the console and active
  kTabletop,  // undocked, nothing attached (detached Joy-Cons, Pro Controllers, ...)
  kDocked,    // TV mode
};

constexpr const char* ConsoleModeName(ConsoleMode m) {
  return m == ConsoleMode::kHandheld ? "handheld" : m == ConsoleMode::kTabletop ? "tabletop" : "docked";
}

// Handheld and tabletop share AppletOperationMode_Handheld. They differ only in whether the Handheld npad
// (HidNpadIdType_Handheld) is connected with the NpadHandheld style, i.e. whether Joy-Cons sit on the rails.
// Docked always wins: the rails are not readable while docked.
constexpr ConsoleMode DetectConsoleMode(bool docked, bool handheld_attached) {
  return docked ? ConsoleMode::kDocked : handheld_attached ? ConsoleMode::kHandheld : ConsoleMode::kTabletop;
}

// What to ask the system controller applet for (HidLaControllerSupportArgHeader).
struct PairingPlan {
  int8_t min_players = 1;
  int8_t max_players = 4;
  bool single_mode = false;  // enable_single_mode: lets the attached Joy-Cons (Handheld) be the one player
};

// Highest player count the applet accepts: 8 on HOS 8.0.0+, else 4 (libnx clamps larger values to 4 pre-8.0.0).
constexpr int AppletPlayerCap(bool hos_8_or_later) { return hos_8_or_later ? 8 : 4; }

// game_max_players: what the game supports locally (1-8). humans_wanted: players the game is about to set up (0 = unknown).
// * Handheld with one (or an unknown number of) human: single mode, so the attached Joy-Cons are accepted as player 1.
// * Handheld multiplayer: the applet's multi-player mode cannot select the Handheld npad, so the attached Joy-Cons stay
//   player 1 outside the applet and the applet configures the remaining wireless players (min 0 = keep P1 alone).
// * Tabletop / docked: 1..cap wireless players.
constexpr PairingPlan PlanPairing(ConsoleMode mode, int game_max_players, int humans_wanted, bool hos_8_or_later) {
  const int cap = std::clamp(game_max_players, 1, AppletPlayerCap(hos_8_or_later));
  if (mode == ConsoleMode::kHandheld && humans_wanted <= 1) return {1, 1, true};
  if (mode == ConsoleMode::kHandheld) return {0, static_cast<int8_t>(std::max(1, cap - 1)), false};
  return {1, static_cast<int8_t>(cap), false};
}

// How the applet ended. libnx maps every non-zero applet exit (the player pressed B / closed it) to
// MAKERESULT(Module_Libnx, LibnxError_LibAppletBadExit); the backend turns that into kCancelled.
enum class PairingResult : uint8_t { kConfirmed, kCancelled, kFailed, kSkipped };

// ---------------------------------------------------------------------------------------------------------------------
// PairingTrigger: decides WHEN to open the applet from game state, once per entry into the game's pairing screen.
//
// The game integration calls Update() once per frame with what it observes. It never fires:
//  * during gameplay (gameplay_active), whatever screen id is reported;
//  * twice for one visit: the screen must be absent for `reentry_gap_frames` frames before it counts as a new entry
//    (an overlay, a fade or a one-frame flicker is not a new visit);
//  * while `suppressed` (a pause/settings overlay, a keyboard or another applet is up);
//  * from a button combination: there is deliberately no input parameter.
// Policy decides whether a new visit re-opens it when nothing changed.
// ---------------------------------------------------------------------------------------------------------------------
enum class PairingPolicy : uint8_t {
  kEveryEntry,      // every visit (Street12-NX's behaviour)
  kWhenChanged,     // only if the wanted player count or the connected controller set changed since the last confirm
  kOncePerSession,  // the first visit only; later changes go through an explicit menu entry
};

struct PairingTriggerConfig {
  PairingPolicy policy = PairingPolicy::kWhenChanged;
  uint32_t reentry_gap_frames = 60;  // 2 s at 30 fps, 1 s at 60 fps
  uint32_t settle_frames = 2;        // the screen must be visible this many consecutive frames (skips transitions)
};

class PairingTrigger {
 public:
  explicit PairingTrigger(PairingTriggerConfig cfg = {}) : cfg_(cfg) {}

  // on_pairing_screen: the game is showing its pairing point (Select Side, character select, ...).
  // controller_signature: any value that changes when controllers connect/disconnect/change style (the backend's
  // ConnectionSignature()). humans_wanted: players the screen is set up for (0 = unknown).
  // Returns true on the frame the applet should be opened.
  bool Update(bool on_pairing_screen, bool gameplay_active, bool suppressed, uint64_t controller_signature,
              int humans_wanted) {
    if (gameplay_active) {  // gameplay ends any visit; never fire
      visible_ = 0;
      in_visit_ = false;
      absent_ = cfg_.reentry_gap_frames;  // returning from a match is a new visit
      return false;
    }
    if (!on_pairing_screen) {
      visible_ = 0;
      if (absent_ < cfg_.reentry_gap_frames) ++absent_;
      if (absent_ >= cfg_.reentry_gap_frames) in_visit_ = false;
      return false;
    }
    absent_ = 0;
    if (in_visit_ || suppressed) return false;
    if (++visible_ < cfg_.settle_frames) return false;
    in_visit_ = true;  // from here this visit is spent, whether or not we open
    switch (cfg_.policy) {
      case PairingPolicy::kOncePerSession:
        if (ever_shown_) return false;
        break;
      case PairingPolicy::kWhenChanged:
        if (ever_confirmed_ && controller_signature == confirmed_signature_ && humans_wanted == confirmed_humans_)
          return false;
        break;
      case PairingPolicy::kEveryEntry:
        break;
    }
    ever_shown_ = true;
    pending_humans_ = humans_wanted;
    return true;
  }

  // Report how the applet ended, with the signature read AFTER it closed.
  void OnAppletClosed(PairingResult r, uint64_t controller_signature_after) {
    if (r == PairingResult::kConfirmed) {
      ever_confirmed_ = true;
      confirmed_signature_ = controller_signature_after;
      confirmed_humans_ = pending_humans_;
    }
    // Cancelled / failed: the visit stays spent (no re-open loop on the same screen); the next visit may ask again.
  }

  // An explicit "Controllers" menu item: forget the last confirmation so the next visit asks again.
  void Invalidate() { ever_confirmed_ = false; }

 private:
  PairingTriggerConfig cfg_;
  uint32_t visible_ = 0, absent_ = UINT32_MAX / 2;
  bool in_visit_ = false, ever_shown_ = false, ever_confirmed_ = false;
  uint64_t confirmed_signature_ = 0;
  int confirmed_humans_ = 0, pending_humans_ = 0;
};

}  // namespace nxci
