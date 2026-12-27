// SPDX-License-Identifier: BSD-3-Clause
// nxci: tiny persistent key=value settings (prompt style, first-launch flag, controller options).
//
// Plain C stdio, so it works on the PC and on the Switch (sdmc:/ via libnx's fsdev). Saving is crash-safe on FAT32 /
// exFAT SD cards: write <path>.tmp, then replace. Horizon's rename fails onto an existing file, so the old file is
// removed first; Load() falls back to <path>.tmp if a power cut happened between those two steps.
// Call Save() on change only (never per frame); it does a few small file operations.
#pragma once

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "input_map.h"

namespace nxci {

class SettingsStore {
 public:
  static constexpr int kMaxEntries = 32;
  static constexpr int kKeyLen = 48, kValueLen = 80;

  bool Load(const char* path) {
    count_ = 0;
    FILE* f = std::fopen(path, "r");
    if (!f) {
      std::snprintf(tmp_, sizeof tmp_, "%s.tmp", path);
      f = std::fopen(tmp_, "r");
    }
    if (!f) return false;
    char line[kKeyLen + kValueLen + 8];
    while (std::fgets(line, sizeof line, f)) {
      char* eq = std::strchr(line, '=');
      if (!eq || line[0] == '#') continue;
      *eq = 0;
      char* v = eq + 1;
      v[std::strcspn(v, "\r\n")] = 0;
      Set(line, v);
    }
    std::fclose(f);
    return true;
  }

  bool Save(const char* path) const {
    char tmp[512];
    std::snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = std::fopen(tmp, "w");
    if (!f) return false;
    bool ok = true;
    for (int i = 0; i < count_; ++i) ok &= std::fprintf(f, "%s=%s\n", e_[i].k, e_[i].v) > 0;
    ok &= std::fflush(f) == 0;
    ok &= std::fclose(f) == 0;
    if (!ok) return false;
    std::remove(path);  // Horizon: rename does not replace
    return std::rename(tmp, path) == 0;
  }

  const char* Get(const char* key, const char* fallback = nullptr) const {
    for (int i = 0; i < count_; ++i)
      if (!std::strcmp(e_[i].k, key)) return e_[i].v;
    return fallback;
  }
  int GetInt(const char* key, int fallback) const {
    const char* v = Get(key);
    return v ? std::atoi(v) : fallback;
  }
  bool Set(const char* key, const char* value) {
    for (int i = 0; i < count_; ++i)
      if (!std::strcmp(e_[i].k, key)) return Copy(e_[i].v, value, kValueLen);
    if (count_ == kMaxEntries) return false;
    Copy(e_[count_].k, key, kKeyLen);
    Copy(e_[count_].v, value, kValueLen);
    ++count_;
    return true;
  }

  // Prompt style: absent or unknown = kUnset, which the game treats as "first launch: ask".
  PromptStyle Style() const {
    const char* v = Get("prompt_style", "");
    if (!std::strcmp(v, "nintendo")) return PromptStyle::kNintendo;
    if (!std::strcmp(v, "original")) return PromptStyle::kOriginal;
    return PromptStyle::kUnset;
  }
  void SetStyle(PromptStyle s) { Set("prompt_style", PromptStyleName(s)); }

 private:
  static bool Copy(char* dst, const char* src, int cap) {
    std::snprintf(dst, cap, "%s", src);
    return std::strlen(src) < static_cast<size_t>(cap);
  }
  struct Entry {
    char k[kKeyLen];
    char v[kValueLen];
  };
  std::array<Entry, kMaxEntries> e_{};
  int count_ = 0;
  char tmp_[512] = {};
};

// The first-launch prompt choice as a tiny state machine the game's UI drives. It owns no drawing: the game draws its
// two previews (Nintendo / original style) with its own renderer and feeds menu input here.
// Navigation follows Switch conventions: left/right (D-pad or stick) choose, A confirms. B does nothing on this screen
// (there is nothing to go back to); + is not a shortcut.
class PromptChoiceScreen {
 public:
  explicit PromptChoiceScreen(PromptStyle initial = PromptStyle::kNintendo) : focus_(initial) {}
  // pressed: Switch buttons newly pressed this frame (after the NeutralGate). Returns true once a choice is confirmed.
  bool Update(uint64_t pressed) {
    if (pressed & (kSwLeft | kSwRight)) focus_ = focus_ == PromptStyle::kNintendo ? PromptStyle::kOriginal : PromptStyle::kNintendo;
    return (pressed & kSwA) != 0;
  }
  PromptStyle Focus() const { return focus_; }

 private:
  PromptStyle focus_;
};

}  // namespace nxci
