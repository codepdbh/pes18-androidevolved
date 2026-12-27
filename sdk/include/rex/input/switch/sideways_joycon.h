// PES18-NX (2026-12-22): the buttons of a single Joy-Con held sideways (input_joycon_sideways), as a two-handed controller names the same
// places. No libnx here, so tools/tests/sideways_joycon_test.cpp checks it on the PC; the driver checks the bits against libnx's.
//
// Held sideways the rail is on top. The system names the rail's buttons for that grip on both Joy-Cons: SL is at the player's left hand,
// SR at the right one. The left Joy-Con's top (L, ZL) then points left, the right one's (R, ZR) right.
//
//   place                      left Joy-Con   right Joy-Con   reported as   Xbox 360 (the default map)
//   rail, left shoulder        SL             SL              L             LB
//   rail, right shoulder       SR             SR              R             RB
//   the end's bumper           L              R               ZL            LT
//   the end's trigger          ZL             ZR              ZR            RT
//   right / bottom face        Down / Left    X / A           A / B         A / B in the menus (confirm / back); B / A in a match
//   top / left face            Right / Up     Y / B           X / Y         X / Y in the menus; Y / X in a match
//   the small round button     -              +               +             Start
//   stick click                stick          stick           left stick    LS
//
// The faces, whatever input_xbox_layout says (PES18-NX, 2026-12-22, the user's choice): the game reads the menus' buttons and the match's
// face buttons as different logical buttons, so its mapping text turns the match's alone for the users in g_sideways_users.
//
// SL and SR also keep their own names, for the player's map (input_p1_* ... input_p8_*): see SidewaysForMap.
#pragma once

#include <atomic>
#include <cstdint>

namespace rex::input::switchpad {

// The guest users (bit n: user n) with a sideways Joy-Con and no face button in their own map; the driver writes it, the app reads it.
inline std::atomic<uint32_t> g_sideways_users{0};

// PES18-NX (2026-12-26, NXCI's two tables): the users with any other controller whose match buttons go by place (input_play_by_position):
// the driver gives the menus' letters, the app turns the match's four in the game's own mapping, as for a sideways Joy-Con.
inline std::atomic<uint32_t> g_position_users{0};

// PES18-NX (2026-12-26): the users that have a controller now (the game itself watches users 1-4 only).
inline std::atomic<uint32_t> g_present_users{0};

// Is a match being played (the app writes it: its last frame of match input, its last frame of a pause menu, steady ms)? In play no button
// combination opens a menu, and none holds buttons back from the game.
inline std::atomic<int64_t> g_match_beat_ms{0}, g_match_menu_ms{0};
constexpr int64_t kPlayWindowMs = 300;
inline bool PlayLive(int64_t now_ms) {
  const int64_t beat = g_match_beat_ms.load(std::memory_order_relaxed);
  return beat != 0 && now_ms - beat < kPlayWindowMs && now_ms - g_match_menu_ms.load(std::memory_order_relaxed) >= kPlayWindowMs;
}

#line 31  // pgo_keep_lines
constexpr uint64_t kPadA = 1ull << 0, kPadB = 1ull << 1, kPadX = 1ull << 2, kPadY = 1ull << 3;
constexpr uint64_t kPadStickL = 1ull << 4, kPadStickR = 1ull << 5;
constexpr uint64_t kPadL = 1ull << 6, kPadR = 1ull << 7, kPadZL = 1ull << 8, kPadZR = 1ull << 9;
constexpr uint64_t kPadPlus = 1ull << 10, kPadMinus = 1ull << 11;
constexpr uint64_t kPadLeft = 1ull << 12, kPadUp = 1ull << 13, kPadRight = 1ull << 14, kPadDown = 1ull << 15;
constexpr uint64_t kPadLeftSL = 1ull << 24, kPadLeftSR = 1ull << 25;    // on the left Joy-Con's rail
constexpr uint64_t kPadRightSL = 1ull << 26, kPadRightSR = 1ull << 27;  // on the right Joy-Con's rail
constexpr uint64_t kPadAnySL = kPadLeftSL | kPadRightSL, kPadAnySR = kPadLeftSR | kPadRightSR;

// The shoulders and triggers of a two-handed controller. A sideways Joy-Con's are left out of the menu chords (L+R+..., ZL+ZR+...): SL, SR and
// a trigger together are play (LB+RB+RT), not a request for a menu.
constexpr uint64_t kPadShoulders = kPadL | kPadR | kPadZL | kPadZR;

constexpr uint64_t SidewaysLeftJoyCon(uint64_t p) {
  uint64_t v = 0;
  if (p & kPadDown) v |= kPadA;
  if (p & kPadLeft) v |= kPadB;
  if (p & kPadRight) v |= kPadX;
  if (p & kPadUp) v |= kPadY;
  if (p & kPadLeftSL) v |= kPadL | kPadLeftSL;
  if (p & kPadLeftSR) v |= kPadR | kPadLeftSR;
  if (p & kPadL) v |= kPadZL;
  if (p & kPadZL) v |= kPadZR;
  if (p & kPadMinus) v |= kPadPlus;
  if (p & kPadStickL) v |= kPadStickL;
  return v;
}

constexpr uint64_t SidewaysRightJoyCon(uint64_t p) {
  uint64_t v = 0;
  if (p & kPadX) v |= kPadA;
  if (p & kPadA) v |= kPadB;
  if (p & kPadY) v |= kPadX;
  if (p & kPadB) v |= kPadY;
  if (p & kPadRightSL) v |= kPadL | kPadRightSL;
  if (p & kPadRightSR) v |= kPadR | kPadRightSR;
  if (p & kPadR) v |= kPadZL;
  if (p & kPadZR) v |= kPadZR;
  if (p & kPadPlus) v |= kPadPlus;
  if (p & kPadStickR) v |= kPadStickL;
  return v;
}

// A map that names SL (or SR) anywhere has taken that button over: it is then only SL, not the L it stands for as well, so one press never
// gives two Xbox buttons the player did not ask for (lt = "ZL, SL": SL is LT alone; lb = "L, SL": LB alone). named: every Switch button the
// player's map names.
constexpr uint64_t SidewaysForMap(uint64_t held, uint64_t named) {
  if (named & kPadAnySL) held &= ~kPadL;
  if (named & kPadAnySR) held &= ~kPadR;
  return held;
}

// Without the two on its end, L and ZL or R and ZR (input_joycon_sideways_end_buttons = false): a hand holding it there presses them.
constexpr uint64_t SidewaysWithoutEnds(uint64_t held) { return held & ~(kPadZL | kPadZR); }

// Can a sideways Joy-Con hold this whole set of buttons (a menu combo)? It has no minus, no D-pad and no right stick, and its shoulders are
// not taken for a combo.
constexpr bool SidewaysCanHold(uint64_t set) {
  return (set & ~(kPadA | kPadB | kPadX | kPadY | kPadPlus | kPadStickL)) == 0;
}

}  // namespace rex::input::switchpad
