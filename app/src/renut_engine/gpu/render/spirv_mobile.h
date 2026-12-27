// The guest shaders' SPIR-V (XenosRecomp's, eight descriptor sets) for a phone's GPU, patched in place when a shader is
// loaded: the sets packed into three (kPackedSets, render/pipeline.h) and, where the GPU has no shaderClipDistance (Mali,
// PowerVR), the clip distances written to an output nobody reads: the user clip plane then clips nothing.
#pragma once

#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace renut::gpu {

inline void AdaptGuestSpirv(std::vector<uint8_t> &spirv, bool clip_distance) {
  constexpr uint32_t kOpCapability = 17, kOpDecorate = 71, kOpFunction = 54;
  constexpr uint32_t kBuiltIn = 11, kLocation = 30, kBinding = 33, kDescriptorSet = 34;
  constexpr uint32_t kBuiltInClipDistance = 3, kCapabilityShader = 1, kCapabilityClipDistance = 32;
  constexpr uint32_t kFreeLocation = 28;  // XenosRecomp's vertex outputs end at location 26
  const size_t count = spirv.size() / 4;
  if (count < 5)
    return;
  auto *words = reinterpret_cast<uint32_t *>(spirv.data());
  const auto each = [&](auto &&visit) {
    for (size_t i = 5; i < count;) {
      const uint32_t length = words[i] >> 16, opcode = words[i] & 0xFFFF;
      if (length == 0 || i + length > count || opcode == kOpFunction)
        return;
      visit(opcode, length, words + i);
      i += length;
    }
  };
  std::unordered_map<uint32_t, uint32_t> sets;
  each([&](uint32_t opcode, uint32_t length, const uint32_t *op) {
    if (opcode == kOpDecorate && length == 4 && op[2] == kDescriptorSet)
      sets[op[1]] = op[3];
  });
  each([&](uint32_t opcode, uint32_t length, uint32_t *op) {
    if (opcode == kOpCapability && !clip_distance && op[1] == kCapabilityClipDistance) {
      op[1] = kCapabilityShader;
    } else if (opcode == kOpDecorate && length == 4) {
      if (op[2] == kDescriptorSet) {
        op[3] = op[3] >= 5 ? 2u : op[3] == 3 ? 1u : 0u;
      } else if (op[2] == kBinding) {
        const auto set = sets.find(op[1]);
        if (set != sets.end() && set->second >= 5)
          op[3] = set->second - 5;
      } else if (!clip_distance && op[2] == kBuiltIn && op[3] == kBuiltInClipDistance) {
        op[2] = kLocation;
        op[3] = kFreeLocation;
      }
    }
  });
}

}  // namespace renut::gpu
