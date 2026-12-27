// SPDX-License-Identifier: BSD-3-Clause
// nxci: single Joy-Con held sideways, and the post-applet neutral gate. Platform independent.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "buttons.h"

namespace nxci {

struct Stick {
  int32_t x = 0, y = 0;  // -32767..32767, up = +y (HID convention)
};

// Which single Joy-Con a source is: from HidNpadStyleTag (JoyLeft = bit 3, JoyRight = bit 4) when no two-handed style
// (FullKey = bit 0, Handheld = bit 1, JoyDual = bit 2) is present.
enum class SingleJoyCon : uint8_t { kNone, kLeft, kRight };
constexpr SingleJoyCon ClassifySingleJoyCon(uint32_t style) {
  constexpr uint32_t kWhole = (1u << 0) | (1u << 1) | (1u << 2);
  if (style & kWhole) return SingleJoyCon::kNone;
  if (style & (1u << 3)) return SingleJoyCon::kLeft;
  if (style & (1u << 4)) return SingleJoyCon::kRight;
  return SingleJoyCon::kNone;
}

// A sideways single Joy-Con reported as a small two-handed controller: its four buttons under the right thumb become
// A (right) B (bottom) X (top) Y (left) by PLACE, its stick becomes the left stick turned a quarter, SL / SR become
// `sl_as` / `sr_as`, and its - or + becomes + (pause). Same tables as devkitPro SDL, Street12-NX and WOTW-NX.
// The second stick and the D-pad do not exist: a game that needs them cannot claim single Joy-Con support.
struct SidewaysResult {
  uint64_t buttons = 0;
  Stick left, right;
};
inline SidewaysResult OrientSideways(SingleJoyCon which, uint64_t raw, Stick raw_left, Stick raw_right,
                                     uint64_t sl_as = kSwZL, uint64_t sr_as = kSwZR) {
  SidewaysResult r;
  auto map = [&](uint64_t from, uint64_t to) {
    if (raw & from) r.buttons |= to;
  };
  if (which == SingleJoyCon::kLeft) {
    map(kSwDown, kSwA); map(kSwLeft, kSwB); map(kSwRight, kSwX); map(kSwUp, kSwY);
    map(kSwLeftSL, sl_as); map(kSwLeftSR, sr_as);
    map(kSwMinus, kSwPlus); map(kSwStickL, kSwStickL);
    r.left = Stick{-raw_left.y, raw_left.x};  // the Joy-Con's top (L button) points left
  } else if (which == SingleJoyCon::kRight) {
    map(kSwX, kSwA); map(kSwA, kSwB); map(kSwY, kSwX); map(kSwB, kSwY);
    map(kSwRightSL, sl_as); map(kSwRightSR, sr_as);
    map(kSwPlus, kSwPlus); map(kSwStickR, kSwStickL);
    r.left = Stick{raw_right.y, -raw_right.x};  // the Joy-Con's top (R button) points right
  } else {
    r.buttons = raw;
    r.left = raw_left;
    r.right = raw_right;
  }
  return r;
}

// After the controller applet (or any screen that consumed presses) the button that closed it is often still down.
// The gate hides every button held at Arm() until that button is released, and the sticks until they return near
// centre once, for at least min_ms. WOTW-NX and Street12-NX both needed this; this combines their rules.
class NeutralGate {
 public:
  void Arm(uint64_t held_now, uint32_t now_ms, uint32_t min_ms = 120) {
    blocked_ = held_now | kArmedAll;
    until_ms_ = now_ms + min_ms;
    sticks_blocked_ = true;
  }
  // Filters one frame of input in place. Cheap when not armed.
  void Filter(uint64_t& held, Stick& l, Stick& r, uint32_t now_ms) {
    if (!blocked_ && !sticks_blocked_) return;
    const bool time_ok = static_cast<int32_t>(now_ms - until_ms_) >= 0;
    if (blocked_ & kArmedAll) {  // minimum time: everything pressed meanwhile stays blocked until released
      if (time_ok) blocked_ &= ~kArmedAll;
      else blocked_ |= held;
    }
    blocked_ &= held | kArmedAll;  // a released button is free from now on
    held &= ~blocked_;
    if (sticks_blocked_) {
      if (time_ok && Near(l) && Near(r)) sticks_blocked_ = false;
      else l = r = Stick{};
    }
    if (!time_ok) held = 0;
  }
  bool Active() const { return blocked_ || sticks_blocked_; }

 private:
  static bool Near(const Stick& s) { return std::abs(s.x) < 9830 && std::abs(s.y) < 9830; }  // 30 %
  static constexpr uint64_t kArmedAll = 1ull << 63;
  uint64_t blocked_ = 0;
  uint32_t until_ms_ = 0;
  bool sticks_blocked_ = false;
};

}  // namespace nxci
