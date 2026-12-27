// Port 806 (tekken6-nx 24031519, 2026-12-12, input_handheld_player_one): the player number of a Switch pad slot (0: the
// console's own Joy-Cons, 1-8: wireless No1-No8; PES18-NX, 2026-12-22: No1-No4 before).
//   default:        the handheld and No1 are both player 1 (0), No2 is 1, ... No8 is 7;
//   handheld first: handheld 0, No1 1, ... No7 7, and No8 has no player number (eight guest users).
#pragma once

#include <cstddef>
#include <cstdint>

namespace rex::input::switchpad {

constexpr uint32_t kNoNumber = 0xFFFFFFFFu;  // rex::input::kNoPlayerNumber (checked in the driver)

constexpr uint32_t kNumberedPlayers = 8;  // rex::input::kMaxGuestUsers (checked in the driver)

#line 14  // pgo_keep_lines
constexpr uint32_t PlayerNumberOfSlot(size_t slot, bool handheld_first) {
  const uint32_t n = slot == 0 ? 0u : uint32_t(slot - (handheld_first ? 0 : 1));
  return n < kNumberedPlayers ? n : kNoNumber;
}

}  // namespace rex::input::switchpad
