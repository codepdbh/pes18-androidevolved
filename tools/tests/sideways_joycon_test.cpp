// PES18-NX (2026-12-22): rex/input/switch/sideways_joycon.h, a single Joy-Con held sideways. Every check is a static_assert, so compiling is
// the test:
//
//   clang++ -std=c++20 -fsyntax-only -I sdk/include tools/tests/sideways_joycon_test.cpp
#include "rex/input/switch/sideways_joycon.h"

using namespace rex::input::switchpad;

// The default map of the shoulders and triggers (switch_input_driver.cpp BuildButtonTables): LB = L, RB = R, LT = ZL, RT = ZR.
constexpr uint64_t kLB = kPadL, kRB = kPadR, kLT = kPadZL, kRT = kPadZR, kAllShoulders = kLB | kRB | kLT | kRT;
constexpr uint64_t Left(uint64_t p) { return SidewaysForMap(SidewaysLeftJoyCon(p), kAllShoulders); }
constexpr uint64_t Right(uint64_t p) { return SidewaysForMap(SidewaysRightJoyCon(p), kAllShoulders); }

// Each of the four presses exactly one, and the left hand's rail button is LB on both Joy-Cons.
static_assert((Left(kPadLeftSL) & kAllShoulders) == kLB && (Right(kPadRightSL) & kAllShoulders) == kLB);
static_assert((Left(kPadLeftSR) & kAllShoulders) == kRB && (Right(kPadRightSR) & kAllShoulders) == kRB);
static_assert((Left(kPadL) & kAllShoulders) == kLT && (Right(kPadR) & kAllShoulders) == kLT);
static_assert((Left(kPadZL) & kAllShoulders) == kRT && (Right(kPadZR) & kAllShoulders) == kRT);
// All four at once are all four, nothing else.
static_assert((Left(kPadLeftSL | kPadLeftSR | kPadL | kPadZL) & ~(kPadAnySL | kPadAnySR)) == kAllShoulders);
static_assert((Right(kPadRightSL | kPadRightSR | kPadR | kPadZR) & ~(kPadAnySL | kPadAnySR)) == kAllShoulders);

// The names of the places, as a two-handed controller has them: right A, bottom B, top X, left Y.
static_assert(Left(kPadDown) == kPadA && Left(kPadLeft) == kPadB && Left(kPadRight) == kPadX && Left(kPadUp) == kPadY);
static_assert(Right(kPadX) == kPadA && Right(kPadA) == kPadB && Right(kPadY) == kPadX && Right(kPadB) == kPadY);
// The menus: the driver takes its by-letter table for a sideways Joy-Con (Xbox A = the place A, ...), so the right button confirms (A) and the
// bottom one goes back (B) on both.
static_assert(Left(kPadDown) == kPadA && Left(kPadLeft) == kPadB && Right(kPadX) == kPadA && Right(kPadA) == kPadB);
// A match: the game's mapping text (app/src/pes18_players.cpp kMapSideways, "B0B15B1B13B2B12B3B14") takes shoot from Xbox Y (15), low pass from B
// (13), lofted pass from A (12), through ball from X (14): the left, bottom, right and top buttons.
constexpr uint64_t kShoot = kPadY, kLowPass = kPadB, kLofted = kPadA, kThrough = kPadX;
static_assert(Left(kPadUp) == kShoot && Left(kPadLeft) == kLowPass && Left(kPadDown) == kLofted && Left(kPadRight) == kThrough);
static_assert(Right(kPadB) == kShoot && Right(kPadA) == kLowPass && Right(kPadX) == kLofted && Right(kPadY) == kThrough);
// Start and the stick click on both.
static_assert(Left(kPadMinus) == kPadPlus && Right(kPadPlus) == kPadPlus);
static_assert(Left(kPadStickL) == kPadStickL && Right(kPadStickR) == kPadStickL);

// A map that names SL has it alone: with lt = "ZL, SL", SL is LT and not LB; SR is still RB.
constexpr uint64_t kLtTakesSL = kPadZL | kPadAnySL;
constexpr uint64_t kNamed = kAllShoulders | kLtTakesSL;
static_assert((SidewaysForMap(SidewaysLeftJoyCon(kPadLeftSL), kNamed) & kLtTakesSL) != 0);
static_assert((SidewaysForMap(SidewaysLeftJoyCon(kPadLeftSL), kNamed) & kLB) == 0);
static_assert((SidewaysForMap(SidewaysRightJoyCon(kPadRightSL), kNamed) & kLB) == 0);
static_assert((SidewaysForMap(SidewaysLeftJoyCon(kPadLeftSR), kNamed) & kRB) != 0);

// The end's buttons off: L and ZL or R and ZR give nothing; the rail, the faces and the rest are as before.
constexpr uint64_t kLeftAll = kPadL | kPadZL | kPadLeftSL | kPadLeftSR | kPadDown | kPadLeft | kPadRight | kPadUp | kPadMinus | kPadStickL;
constexpr uint64_t kRightAll = kPadR | kPadZR | kPadRightSL | kPadRightSR | kPadA | kPadB | kPadX | kPadY | kPadPlus | kPadStickR;
static_assert(SidewaysWithoutEnds(SidewaysLeftJoyCon(kPadL | kPadZL)) == 0 && SidewaysWithoutEnds(SidewaysRightJoyCon(kPadR | kPadZR)) == 0);
static_assert(SidewaysWithoutEnds(SidewaysLeftJoyCon(kLeftAll)) == SidewaysLeftJoyCon(kLeftAll & ~(kPadL | kPadZL)));
static_assert(SidewaysWithoutEnds(SidewaysRightJoyCon(kRightAll)) == SidewaysRightJoyCon(kRightAll & ~(kPadR | kPadZR)));

// No sideways press gives a minus, and none of the menu chords fits on one.
static_assert(!SidewaysCanHold(kPadPlus | kPadMinus) && !SidewaysCanHold(kPadPlus | kPadL | kPadR));
static_assert((SidewaysLeftJoyCon(~0ull) & kPadMinus) == 0 && (SidewaysRightJoyCon(~0ull) & kPadMinus) == 0);

int main() { return 0; }
