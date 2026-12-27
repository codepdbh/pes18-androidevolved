// PES18-NX (2026-12-25), from STREET12-NX v1.0.0 (a2439bd9, app/src/renut_engine/frame_debt.h, GPL-3.0): the time late frames
// took over theirs, made up for by the frames after them that end early (display_sync.cpp, NextRelease).
//
// The limiter timed each frame from the release before it, so a frame 4 ms late moved every later one 4 ms back, for good:
// each refresh lost that way is an image shown twice, while the limiter waits 740 ms a second (2,985 play windows of the
// console logs to 12-25: out/hw/perf/lost.py). The display shows the images in order, one a refresh.
#pragma once

#include <algorithm>
#include <cstdint>

namespace banjo::display_sync {

class FrameDebt {
 public:
  // A frame that ended late ns after its time. Never more than cap: a load or a freeze is not made up for.
  void Late(uint64_t late, uint64_t cap) { owed_ = std::min(owed_ + std::min(late, cap), cap); }
  // The release of a frame that ended at now, before its time (due): sooner by what is owed, at most half a refresh.
  uint64_t Release(uint64_t now, uint64_t due, uint64_t period) {
    const uint64_t back = std::min({owed_, due - now, period / 2});
    owed_ -= back;
    return due - back;
  }
  void Clear() { owed_ = 0; }
  uint64_t owed() const { return owed_; }

 private:
  uint64_t owed_ = 0;
};

// The images as the Switch's display takes them: in order, one a refresh. (display_sync's older counts take the newest one
// ready, so an image late by a moment and the next one on time read as "shown twice" and "never shown".)
class InOrderDisplay {
 public:
  // At a refresh: finished = the images that became ready since the last one. True: it had none to show (a repeat).
  bool Refresh(uint64_t finished) {
    waiting_ = std::min<uint64_t>(waiting_ + finished, 3);  // (the swapchain's images)
    deepest_ = std::max(deepest_, waiting_);
    if (!waiting_)
      return true;
    --waiting_;
    return false;
  }
  uint64_t TakeDeepest() {
    const uint64_t d = deepest_;
    deepest_ = 0;
    return d;
  }

 private:
  uint64_t waiting_ = 0, deepest_ = 0;
};

}  // namespace banjo::display_sync
