// SPDX-License-Identifier: BSD-3-Clause
// nxci: physical controller sources -> game players. Platform independent, no allocation.
//
// Sources: index 0 = the Handheld npad (Joy-Cons on the rails), 1..8 = HidNpadIdType No1..No8.
// Numbering follows the system (the number lit on the controller's player LEDs, which the applet's Change Order sets):
//   docked / tabletop : player i <- No(i+1); the Handheld npad is ignored
//   handheld          : player 0 <- Handheld; player k <- No k (k >= 1)
// This is Street12-NX's rule (input_switch_player_numbers); connection-order numbering (the older rule) made a pad that
// woke late a different player than its LEDs said.
#pragma once

#include <array>
#include <cstdint>

#include "pairing.h"

namespace nxci {

constexpr int kMaxPlayers = 8;
constexpr int kSourceCount = 9;  // Handheld + No1..No8
constexpr int kNoSource = -1;

struct SourceState {
  bool connected = false;
  uint32_t style = 0;  // HidNpadStyleTag bits (informational here)
};

enum PlayerEvent : uint8_t {
  kEvConnected = 1,     // the player gained a controller (new or after grace ran out)
  kEvDisconnected = 2,  // the player's controller has been gone longer than the grace time
  kEvSourceChanged = 4, // the player now reads another physical source (dock/undock, applet reorder)
};

struct PlayerSlot {
  int8_t source = kNoSource;   // current source index, kNoSource when none
  bool present = false;        // a usable controller right now (false during grace: feed NEUTRAL input then)
  bool reserved = false;       // assigned but its controller is absent (grace, or locked during a match)
  bool lost_reported = false; // a locked seat's loss was already reported
  uint32_t lost_at_ms = 0;
};

class PlayerSlotTable {
 public:
  // max_players: the game's local player limit (1..8). grace_ms: Bluetooth hiccups shorter than this are hidden.
  void Configure(int max_players, uint32_t grace_ms) {
    max_players_ = max_players < 1 ? 1 : max_players > kMaxPlayers ? kMaxPlayers : max_players;
    grace_ms_ = grace_ms;
  }

  // During a match: no player is created or removed; a returning or replacement controller only refills its own player.
  void Lock(bool locked) { locked_ = locked; }
  bool Locked() const { return locked_; }

  // Natural player index of a source in a mode, -1 when the source plays no part in that mode.
  int NaturalPlayer(ConsoleMode mode, int source) const {
    int p = -1;
    if (mode == ConsoleMode::kHandheld) p = source;          // Handheld -> 0, No k -> k
    else if (source >= 1) p = source - 1;                    // No k -> k-1
    return p >= 0 && p < max_players_ ? p : -1;
  }

  // Call once per frame. Returns per-player PlayerEvent bits in `events` (cleared first).
  void Update(ConsoleMode mode, const std::array<SourceState, kSourceCount>& src, uint32_t now_ms,
              std::array<uint8_t, kMaxPlayers>& events) {
    events.fill(0);
    // 1. Wanted mapping from the system's numbering; never two players on one source, never two sources on one player.
    std::array<int8_t, kMaxPlayers> want;
    want.fill(kNoSource);
    for (int s = 0; s < kSourceCount; ++s) {
      if (!src[s].connected) continue;
      const int p = NaturalPlayer(mode, s);
      if (p >= 0 && want[p] == kNoSource) want[p] = static_cast<int8_t>(s);
    }
    for (int p = 0; p < max_players_; ++p) {
      PlayerSlot& slot = slots_[p];
      const int8_t w = want[p];
      if (w != kNoSource) {
        if (slot.source == kNoSource && !slot.reserved && locked_) continue;  // no new players mid-match
        const bool was_present = slot.present;
        if (slot.source != w && slot.source != kNoSource) events[p] |= kEvSourceChanged;
        // Back within the grace period on any source: invisible to the game. After a reported loss: a reconnect.
        if (!was_present && (!slot.reserved || slot.lost_reported)) events[p] |= kEvConnected;
        slot.source = w;
        slot.present = true;
        slot.reserved = false;
        continue;
      }
      // No source wants this player now.
      if (slot.present) {  // just lost it: start the grace period
        slot.present = false;
        slot.reserved = true;
        slot.lost_at_ms = now_ms;
      }
      if (slot.reserved && !locked_ && now_ms - slot.lost_at_ms >= grace_ms_) {
        slot.reserved = false;
        slot.source = kNoSource;
        events[p] |= kEvDisconnected;
      } else if (slot.reserved && locked_ && now_ms - slot.lost_at_ms >= grace_ms_ && !slot.lost_reported) {
        events[p] |= kEvDisconnected;  // tell the game (pause / "reconnect controller"), keep the seat
        slot.lost_reported = true;
      }
    }
    for (int p = 0; p < max_players_; ++p)
      if (slots_[p].present) slots_[p].lost_reported = false;
  }

  const PlayerSlot& Player(int p) const { return slots_[p]; }
  int MaxPlayers() const { return max_players_; }
  int PresentCount() const {
    int n = 0;
    for (int p = 0; p < max_players_; ++p) n += slots_[p].present;
    return n;
  }

 private:
  std::array<PlayerSlot, kMaxPlayers> slots_{};
  int max_players_ = 4;
  uint32_t grace_ms_ = 1000;
  bool locked_ = false;
};

}  // namespace nxci
