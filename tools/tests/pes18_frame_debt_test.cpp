// PES18-NX (2026-12-25): renut_engine/frame_debt.h, and what it does to a match on a 60 Hz display that shows the images in
// order. Build: g++ -std=c++20 -O2 -I app/src tools/tests/pes18_frame_debt_test.cpp -o out/frame_debt_test
#include "renut_engine/frame_debt.h"

#include <algorithm>
#include <cstdio>
#include <random>

using namespace banjo::display_sync;
constexpr uint64_t kMs = 1'000'000, kP = 16'666'667;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { ++failed; std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Result { double fps, repeats, delay; };
// The game thread's work a frame (mean, sd ms), hitches a minute of 45-100 ms, and the time from release to a finished image;
// at most three images in the swapchain: the game waits when they are all taken, as Swap's frames-ahead limit does.
static Result Play(double mean, double sd, double hitches, double pipe_ms, double pipe_sd, uint64_t cap) {
  std::mt19937_64 r(5);
  std::normal_distribution<double> work(mean, sd), pipe(pipe_ms, pipe_sd);
  std::uniform_real_distribution<double> u(0, 1);
  FrameDebt debt;
  uint64_t previous = 0, ready = 0, shown = 0, repeats = 0, shown_before[3] = {};
  double delay = 0;
  constexpr int n = 216000;  // an hour
  for (int i = 0; i < n; ++i) {
    double w = std::max(1.0, work(r));
    if (u(r) < hitches / 3600) w += 45 + 55 * u(r);
    const uint64_t now = std::max(previous + uint64_t(w * kMs), shown_before[i % 3]), due = previous + kP;
    uint64_t at = now;
    if (now >= due) { if (cap) debt.Late(now - due, cap); }
    else at = debt.owed() ? debt.Release(now, due, kP) : due;
    CHECK(at >= now);
    CHECK(debt.owed() <= cap);
    previous = at;
    ready = std::max(ready, at + uint64_t(std::max(4.0, pipe(r)) * kMs));
    uint64_t refresh = shown + kP;  // the next refresh in the queue's order
    while (refresh < ready) { refresh += kP; ++repeats; }
    shown = refresh;
    shown_before[i % 3] = shown;
    delay += double(shown - at) / 1e6;
  }
  const double minutes = double(previous) / 60e9;
  return {n / minutes / 60, repeats / minutes, delay / n};
}

int main() {
  FrameDebt d;
  d.Late(4 * kMs, 16 * kMs);
  CHECK(d.owed() == 4 * kMs);
  CHECK(d.Release(1 * kMs, 3 * kMs, kP) == 1 * kMs && d.owed() == 2 * kMs);  // no sooner than now
  CHECK(d.Release(0, 10 * kMs, kP) == 8 * kMs && d.owed() == 0);             // the rest: back on time
  CHECK(d.Release(0, 10 * kMs, kP) == 10 * kMs);
  d.Late(900 * kMs, 16 * kMs);
  CHECK(d.owed() == 16 * kMs);                                               // a load
  CHECK(d.Release(0, kP, kP) == kP - kP / 2);                                // half a refresh a frame at most
  d.Clear();
  CHECK(d.owed() == 0);
  InOrderDisplay q;
  CHECK(!q.Refresh(1) && q.Refresh(0) && !q.Refresh(2) && !q.Refresh(0) && q.Refresh(0));  // two at once: one waits, both shown
  CHECK(q.TakeDeepest() == 2 && q.TakeDeepest() == 0);
  struct { const char *name; double mean, sd, hitches, pipe, pipe_sd; } cases[] = {
      {"light play (720)", 5, 2, 2, 14, 1.5}, {"play, GPU 13.5 ms", 6, 3, 2, 19, 2},
      {"game thread near its time", 14.5, 2.5, 2, 19, 2}, {"game thread over its time", 17.2, 2, 2, 19, 2}};
  for (const auto &c : cases) {
    const Result a = Play(c.mean, c.sd, c.hitches, c.pipe, c.pipe_sd, 0), b = Play(c.mean, c.sd, c.hitches, c.pipe, c.pipe_sd, 16 * kMs);
    std::printf("%-26s off: %.2f fps, %.1f repeats/min, release to display %.1f ms | on: %.2f fps, %.1f, %.1f ms\n", c.name, a.fps,
                a.repeats, a.delay, b.fps, b.repeats, b.delay);
    CHECK(b.repeats <= a.repeats + 0.5);
  }
  std::printf(failed ? "%d FAILED\n" : "pes18_frame_debt_test: PASS\n", failed);
  return failed != 0;
}
