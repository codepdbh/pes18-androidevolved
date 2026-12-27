// Port 694 (Street12-NX v0.91.0): rex/input/switch/switch_pairing_plan.h, the controller applet's parameters and the
// guest player numbers per console mode.
//  - Docked / tabletop: no handheld player (UINT32_MAX), the wireless No1..No8 are players 0..7 (PES18-NX, 2026-12-22: four before).
//  - Handheld: the handheld is player 0, No1..No7 are players 1..7, No8 has no number.
//  - A slot past the driver's nine has no number in any mode.
//  - Alone in handheld mode: single mode, min = max = 1; with company: min 0, max the wireless slots left (1-7).
//  - A slot count or human count outside the range is clamped, never negative or past eight.
//
// Build: clang++ -std=c++20 -O2 -static -I sdk/include tools/tests/switch_pairing_plan_test.cpp -o spp && ./spp (exit 0: all pass)
#include "rex/input/switch/switch_pairing_plan.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace rex::input::nx;

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

}  // namespace

int main() {
  Check(DetectConsoleMode(true, true, true) == ConsoleMode::kDocked, "docked wins");
  Check(DetectConsoleMode(false, true, true) == ConsoleMode::kHandheld, "handheld pad attached");
  Check(DetectConsoleMode(false, false, true) == ConsoleMode::kTabletop, "no handheld pad: tabletop");
  Check(DetectConsoleMode(false, true, false) == ConsoleMode::kTabletop, "handheld pad of another style: tabletop");
  Check(std::strcmp(ConsoleModeName(ConsoleMode::kDocked), "docked") == 0, "name");

  for (ConsoleMode m : {ConsoleMode::kDocked, ConsoleMode::kTabletop}) {
    Check(AssignPlayerNumber(m, 0) == UINT32_MAX, "no handheld player off the handheld");
    for (size_t i = 1; i <= 8; ++i) Check(AssignPlayerNumber(m, i) == i - 1, "wireless No1..No8 are players 0..7");
    Check(AssignPlayerNumber(m, 9) == UINT32_MAX, "slot 9");
    Check(AssignPlayerNumber(m, SIZE_MAX) == UINT32_MAX, "slot past every range");
  }
  Check(AssignPlayerNumber(ConsoleMode::kHandheld, 0) == 0, "the handheld is player 0");
  for (size_t i = 1; i <= 7; ++i) Check(AssignPlayerNumber(ConsoleMode::kHandheld, i) == i, "No1..No7 are players 1..7");
  Check(AssignPlayerNumber(ConsoleMode::kHandheld, 8) == UINT32_MAX, "No8 has no number beside the handheld");
  Check(AssignPlayerNumber(ConsoleMode::kHandheld, 9) == UINT32_MAX, "slot 9 in handheld mode");

  PairingPlan p = PlanControllerSupport(ConsoleMode::kHandheld, 4, 1);
  Check(p.single_mode && p.min_players == 1 && p.max_players == 1, "alone in handheld mode: single mode");
  p = PlanControllerSupport(ConsoleMode::kHandheld, 4, 0);
  Check(p.single_mode && p.min_players == 1 && p.max_players == 1, "no humans known: single mode");
  p = PlanControllerSupport(ConsoleMode::kHandheld, 4, 2);
  Check(!p.single_mode && p.min_players == 0 && p.max_players == 3, "handheld with company: min 0, max 3");
  p = PlanControllerSupport(ConsoleMode::kHandheld, 2, 2);
  Check(!p.single_mode && p.min_players == 0 && p.max_players == 1, "a two player game: max 1 wireless");
  p = PlanControllerSupport(ConsoleMode::kDocked, 4, 2);
  Check(!p.single_mode && p.min_players == 1 && p.max_players == 4, "docked: 1 to 4");
  p = PlanControllerSupport(ConsoleMode::kDocked, 8, 8);
  Check(!p.single_mode && p.min_players == 1 && p.max_players == 8, "docked, eight: 1 to 8");
  p = PlanControllerSupport(ConsoleMode::kHandheld, 8, 2);
  Check(!p.single_mode && p.min_players == 0 && p.max_players == 7, "handheld, eight: seven wireless");
  p = PlanControllerSupport(ConsoleMode::kTabletop, 12, 2);
  Check(p.max_players == 8, "playable slots past eight clamp to eight");
  p = PlanControllerSupport(ConsoleMode::kDocked, -3, 2);
  Check(p.max_players == 1 && p.min_players == 1, "playable slots below one clamp to one");
  p = PlanControllerSupport(ConsoleMode::kHandheld, 0, 5);
  Check(p.min_players == 0 && p.max_players == 1, "handheld, zero slots: max stays at least one");

  if (failures == 0) std::printf("all pass\n");
  return failures ? 1 : 0;
}
