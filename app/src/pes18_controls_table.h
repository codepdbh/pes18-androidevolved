// PES18-NX (2026-12-26): the game's controls as one table (NXCI's form): what the menus and the match read, the game's two fixed presets
// and the Switch button each comes to. The code that turns the match's faces (pes18_players.cpp, pes18_prompts.cpp) is checked against it
// (tools/controls/check.py), and the list the guide's checker reads is printed from it (tools/controls/export_manifest.cpp).
#pragma once

#include "nxci/input_map.h"

namespace pes18::controls {

enum Action {
  kLowPass, kShoot, kLoftedPass, kThroughBall, kCursorChange, kDash, kManual, kSpecial,
  kPressure, kTeamPressure, kSlidingTackle, kKeeperOut, kCursorChangeDefence, kDashDefence, kSpecialDefence,
  kPause, kActionCount
};
enum Preset { kType1, kType2, kPresetCount };

using nxci::Context;
using B = nxci::OrigButton;

// Read from the game (0x820598E0: attack and defence of Type 1, then of Type 2; a byte is the function of X, A, B, Y, LT, RT, LB, RB) and
// seen on its Command Configuration screen. The third type is the player's own.
inline const nxci::ActionTable<kActionCount, kPresetCount> kActions = {
    {{{"low_pass", "Low Pass", Context::kGameplay},
      {"shoot", "Shoot", Context::kGameplay},
      {"lofted_pass", "Lofted Pass", Context::kGameplay},
      {"through_ball", "Through Ball", Context::kGameplay},
      {"cursor_change", "Cursor Change", Context::kGameplay},
      {"dash", "Dash", Context::kGameplay},
      {"manual_controls", "Manual Controls", Context::kGameplay},
      {"special_controls", "Special Controls", Context::kGameplay},
      {"pressure", "Pressure", Context::kGameplay},
      {"team_pressure", "COM Teammates Pressure", Context::kGameplay},
      {"sliding_tackle", "Sliding Tackle", Context::kGameplay},
      {"keeper_out", "GK runs towards the ball", Context::kGameplay},
      {"cursor_change_defence", "Cursor Change (defending)", Context::kGameplay},
      {"dash_defence", "Dash (defending)", Context::kGameplay},
      {"special_controls_defence", "Special Controls (defending)", Context::kGameplay},
      {"pause", "Pause", Context::kGameplay}}},
    {"Type 1", "Type 2"},
    {{{B::kFaceBottom, B::kFaceLeft, B::kFaceRight, B::kFaceTop, B::kShoulderL, B::kShoulderR, B::kTriggerL, B::kTriggerR, B::kFaceBottom,
       B::kFaceLeft, B::kFaceRight, B::kFaceTop, B::kShoulderL, B::kShoulderR, B::kTriggerR, B::kStart},
      {B::kFaceBottom, B::kFaceRight, B::kFaceLeft, B::kFaceTop, B::kShoulderL, B::kTriggerR, B::kTriggerL, B::kShoulderR, B::kFaceBottom,
       B::kFaceRight, B::kFaceLeft, B::kFaceTop, B::kShoulderL, B::kTriggerR, B::kShoulderR, B::kStart}}}};

inline nxci::BindingTable MenuTable() { return nxci::BindingTable::ByXboxLetter(); }     // A confirms, B goes back
inline nxci::BindingTable GameplayTable() { return nxci::BindingTable::Positional(); }  // the original places

constexpr B kMenuConfirm = B::kFaceBottom;
constexpr B kMenuCancel = B::kFaceRight;

}  // namespace pes18::controls
