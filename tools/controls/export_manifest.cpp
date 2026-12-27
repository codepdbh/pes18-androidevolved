// SPDX-License-Identifier: BSD-3-Clause
// Prints the bindings / actions / presets part of a controls manifest FROM THE C++ TABLES, so the CI check
// (tools/check_controls.py --generated) validates the screens against what the input code really does.
//   g++ -std=c++17 -I app/src -I app/src/nxci/.. tools/controls/export_manifest.cpp (tools/controls/check.py does it)
#include <cstdint>
#include <cstdio>

#include "pes18_controls_table.h"

namespace {

const char* OrigName(nxci::OrigButton b) {
  static const char* kNames[] = {"FaceBottom", "FaceRight", "FaceLeft", "FaceTop", "ShoulderL", "ShoulderR",
                                 "TriggerL", "TriggerR", "Start", "Back", "StickClickL", "StickClickR",
                                 "DpadUp", "DpadDown", "DpadLeft", "DpadRight"};
  return kNames[static_cast<int>(b)];
}

const char* SwitchName(uint64_t bit) {
  switch (bit) {
    case nxci::kSwPlus: return "PLUS";
    case nxci::kSwMinus: return "MINUS";
    case nxci::kSwStickL: return "LSTICK";
    case nxci::kSwStickR: return "RSTICK";
    case nxci::kSwUp: return "UP";
    case nxci::kSwDown: return "DOWN";
    case nxci::kSwLeft: return "LEFT";
    case nxci::kSwRight: return "RIGHT";
    default: return nxci::SwitchLabel(bit);
  }
}

void PrintTable(const char* name, const nxci::BindingTable& t, bool last) {
  std::printf("    \"%s\": {", name);
  for (int i = 0; i < nxci::kOrigButtonCount; ++i) {
    std::printf("%s\"%s\": \"", i ? ", " : "", OrigName(nxci::OrigButton(i)));
    bool first = true;
    for (int bit = 0; bit < 64; ++bit)  // every Switch button bound (an override may bind several)
      if (t.sw[i] & (1ull << bit)) {
        std::printf("%s%s", first ? "" : ",", SwitchName(1ull << bit));
        first = false;
      }
    std::printf("\"");
  }
  std::printf("}%s\n", last ? "" : ",");
}

}  // namespace

int main() {
  using namespace pes18::controls;
  std::printf("{\n  \"menu_confirm\": \"%s\", \"menu_cancel\": \"%s\",\n  \"bindings\": {\n", OrigName(kMenuConfirm),
              OrigName(kMenuCancel));
  PrintTable("menu", MenuTable(), false);
  PrintTable("gameplay", GameplayTable(), true);
  std::printf("  },\n  \"actions\": {");
  for (int a = 0; a < kActionCount; ++a)
    std::printf("%s\n    \"%s\": {\"label\": \"%s\", \"context\": \"%s\"}", a ? "," : "", kActions.actions[a].id,
                kActions.actions[a].label, kActions.actions[a].context == Context::kMenu ? "menu" : "gameplay");
  std::printf("\n  },\n  \"presets\": {");
  for (int p = 0; p < kPresetCount; ++p) {
    std::printf("%s\n    \"%s\": {", p ? "," : "", kActions.preset_names[p]);
    for (int a = 0; a < kActionCount; ++a)
      std::printf("%s\"%s\": \"%s\"", a ? ", " : "", kActions.actions[a].id, OrigName(kActions.presets[p][a]));
    std::printf("}");
  }
  std::printf("\n  }\n}\n");
  return 0;
}
