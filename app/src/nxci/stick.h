// SPDX-License-Identifier: BSD-3-Clause
// nxci: optional stick-range normalisation and tap / flick latching. Platform independent. ALL OFF BY DEFAULT.
//
// Two problems a port may have, seen in Street12-NX on a Switch OLED (references/Street12-NX.md, v1.0.0):
//  * Stick range. The Switch sticks' circular rim reads about 80-90 % of full scale. A game made for another pad,
//    with a large dead zone and a rescale after it (FIFA Street: 26.5 %, quadratic), then never sees full tilt.
//    NormalizeOuterRing scales the radius only (the angle is kept) so that `outer_ring_pct` % reads as full tilt.
//  * Input between frames. A game that reads input at 30 fps can miss a tap made and released between two reads, and
//    a right-stick flick (a skill move) that goes out and back between them. HID keeps a ring of recent samples
//    (libnx hidGetNpadStates*, newest first, up to 17); InputLatch looks at the samples since the last frame.
//
// Nothing here allocates. The design is described in docs/performance.md; it was written for nxci (BSD-3-Clause).
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "joycon.h"

namespace nxci {

constexpr int32_t kStickMax = 32767;

struct StickOptions {
  // Radius that reads as full tilt, in % of 32767 (both sticks). 0 = off (the default); 50..99 are used as given,
  // 1..49 as 50, 100 and above as off. Street12-NX uses 88.
  int outer_ring_pct = 0;
  // A button pressed and released between two Update()s is reported held for one frame (so `pressed` fires once).
  bool latch_taps = false;
  // A flick of the stick out and back between two Update()s is reported at its peak for one frame.
  bool latch_flicks_left = false;
  bool latch_flicks_right = false;
  // Flick thresholds (% of full tilt): the peak must reach `flick_far_pct`, starting from at most `flick_near_pct`.
  int flick_far_pct = 55;
  int flick_near_pct = 30;

  constexpr bool AnyLatch() const { return latch_taps || latch_flicks_left || latch_flicks_right; }
  constexpr bool Any() const { return AnyLatch() || (outer_ring_pct > 0 && outer_ring_pct < 100); }
};

constexpr int64_t StickRadius2(Stick s) { return int64_t(s.x) * s.x + int64_t(s.y) * s.y; }

// The stick with its radius scaled by 100 / pct (capped at full tilt), its direction unchanged.
inline Stick NormalizeOuterRing(Stick s, int outer_ring_pct) {
  if (outer_ring_pct <= 0 || outer_ring_pct >= 100 || (s.x == 0 && s.y == 0)) return s;
  const double pct = outer_ring_pct < 50 ? 50.0 : double(outer_ring_pct);
  const double r = std::sqrt(double(StickRadius2(s)));
  const double k = std::fmin(double(kStickMax), r * 100.0 / pct) / r;
  auto axis = [k](int32_t v) {
    const long out = std::lround(double(v) * k);
    return int32_t(out > kStickMax ? kStickMax : out < -kStickMax ? -kStickMax : out);
  };
  return Stick{axis(s.x), axis(s.y)};
}

// One stick's flick between frames. Observe() every sample since the last frame (oldest first), then Resolve() once.
// A flick is only taken when the stick was near neutral at the previous frame, so a held stick or a circle never
// latches a stale peak; it is reported when, at this frame, the stick is back near neutral or well on its way back
// (the peak at least 1.2x the current radius).
class FlickLatch {
 public:
  void Reset() { *this = FlickLatch{}; }
  void Observe(Stick s, int far_pct) {
    if (!from_neutral_) return;
    const int64_t r2 = StickRadius2(s), far = Scaled(far_pct);
    if (r2 >= far * far && r2 > peak_r2_) {
      peak_ = s;
      peak_r2_ = r2;
    }
  }
  Stick Resolve(Stick current, int near_pct) {
    const int64_t r2 = StickRadius2(current), near = Scaled(near_pct);
    Stick out = current;
    if (from_neutral_ && peak_r2_ > 0 && (r2 <= near * near || peak_r2_ * 100 >= r2 * 144)) out = peak_;
    peak_r2_ = 0;
    from_neutral_ = r2 <= near * near;
    return out;
  }
  bool Pending() const { return peak_r2_ > 0; }

 private:
  static constexpr int64_t Scaled(int pct) { return int64_t(kStickMax) * pct / 100; }
  bool from_neutral_ = true;
  Stick peak_;
  int64_t peak_r2_ = 0;
};

// One HID sample, already turned as the player holds the controller (OrientSideways).
struct RingSample {
  uint64_t sampling_number = 0;
  uint64_t buttons = 0;
  Stick left, right;
};

// Per input source: the samples since the last frame, folded into this frame's state.
class InputLatch {
 public:
  void Reset() { *this = InputLatch{}; }

  // `s[0..n)` in any order. The first call after Reset() only notes where the ring is (no stale input is latched).
  void ObserveRing(RingSample* s, size_t n, const StickOptions& o) {
    if (n == 0) return;
    for (size_t i = 1; i < n; ++i)  // oldest first (n <= 17: insertion sort)
      for (size_t j = i; j > 0 && s[j - 1].sampling_number > s[j].sampling_number; --j) {
        const RingSample t = s[j];
        s[j] = s[j - 1];
        s[j - 1] = t;
      }
    if (!primed_) {
      primed_ = true;
      last_sampling_ = s[n - 1].sampling_number;
      return;
    }
    for (size_t i = 0; i < n; ++i) {
      if (s[i].sampling_number <= last_sampling_) continue;
      last_sampling_ = s[i].sampling_number;
      if (o.latch_taps) seen_ |= s[i].buttons;
      if (o.latch_flicks_left) flick_[0].Observe(NormalizeOuterRing(s[i].left, o.outer_ring_pct), o.flick_far_pct);
      if (o.latch_flicks_right) flick_[1].Observe(NormalizeOuterRing(s[i].right, o.outer_ring_pct), o.flick_far_pct);
    }
  }

  // This frame's state (`held`, sticks as read now) -> what the game sees. Call once per frame per source.
  void Resolve(uint64_t& held, Stick& left, Stick& right, const StickOptions& o) {
    left = NormalizeOuterRing(left, o.outer_ring_pct);
    right = NormalizeOuterRing(right, o.outer_ring_pct);
    if (o.latch_taps) {
      // Seen since the last frame, not held then and not held now: a tap that would be lost. (A button held at the
      // last frame, released and pressed again before this one, stays held: that second press is not recovered.)
      const uint64_t tapped = seen_ & ~last_held_ & ~held;
      last_held_ = held;
      held |= tapped;
    }
    seen_ = 0;
    if (o.latch_flicks_left) left = flick_[0].Resolve(left, o.flick_near_pct);
    if (o.latch_flicks_right) right = flick_[1].Resolve(right, o.flick_near_pct);
  }

  bool Primed() const { return primed_; }

 private:
  bool primed_ = false;
  uint64_t last_sampling_ = 0;
  uint64_t seen_ = 0;
  uint64_t last_held_ = 0;
  FlickLatch flick_[2];
};

}  // namespace nxci
