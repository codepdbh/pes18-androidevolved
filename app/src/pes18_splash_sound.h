// PES18-NX (2026-12-23): the boot splash's two sounds, as the user's page makes them with Web Audio (tools/bootsplash/source.html:
// playPowerOnSound, playChannelFlipSound): stereo float frames at 48 kHz, both sides alike.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pes18 {

constexpr float kSplashRate = 48000.f;

// Web Audio's exponentialRampToValueAtTime from v0 at 0 to v1 at `end`, v1 from then on.
inline float ExpRamp(float t, float v0, float v1, float end) { return t >= end ? v1 : v0 * std::pow(v1 / v0, t / end); }

template <typename F>  // sample(t, dt) for `seconds`
std::vector<float> SplashClip(float seconds, float volume, F&& sample) {
  std::vector<float> out(size_t(seconds * kSplashRate) * 2);
  for (size_t i = 0; i < out.size(); i += 2)
    out[i] = out[i + 1] = std::clamp(sample(float(i / 2) / kSplashRate) * volume, -1.f, 1.f);
  return out;
}

// The tube's thump (a triangle falling from 125 to 38 Hz) and a low chime (220 Hz) under it.
inline std::vector<float> SplashPowerOn(float volume) {
  float phase = 0.f;
  return SplashClip(0.60f, volume, [&phase](float t) {
    float v = 0.f;
    if (t < 0.26f) {
      phase += ExpRamp(t, 125.f, 38.f, 0.22f) / kSplashRate;
      phase -= std::floor(phase);
      const float triangle = phase < 0.25f ? 4.f * phase : phase < 0.75f ? 2.f - 4.f * phase : 4.f * phase - 4.f;
      v += triangle * ExpRamp(t, 0.11f, 0.0001f, 0.24f);
    }
    if (const float c = t - 0.08f; c >= 0.f && c < 0.50f)
      v += std::sin(6.2831853f * 220.f * c) * (c < 0.06f ? 0.0001f + (0.032f - 0.0001f) * c / 0.06f : ExpRamp(c - 0.06f, 0.032f, 0.0001f, 0.41f));
    return v;
  });
}

// The tuner's click (a square falling from 1600 to 240 Hz) and 0.19 s of snow through a band-pass at 2200 Hz.
inline std::vector<float> SplashFlip(float volume) {
  constexpr float kDur = 0.19f;
  float phase = 0.f, x1 = 0.f, x2 = 0.f, y1 = 0.f, y2 = 0.f;
  uint32_t seed = 0x2545F491u;
  const float w0 = 6.2831853f * 2200.f / kSplashRate, alpha = std::sin(w0) / (2.f * 0.7f), a0 = 1.f + alpha;
  return SplashClip(0.20f, volume, [&](float t) {
    float v = 0.f;
    if (t < 0.028f) {
      phase += ExpRamp(t, 1600.f, 240.f, 0.02f) / kSplashRate;
      phase -= std::floor(phase);
      v += (phase < 0.5f ? 1.f : -1.f) * ExpRamp(t, 0.05f, 0.0001f, 0.024f);
    }
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    const float x = t < kDur ? (float(seed >> 8) / float(1u << 23) - 1.f) * std::sin(t / kDur * 3.14159265f) : 0.f;
    const float y = (alpha * (x - x2) + 2.f * std::cos(w0) * y1 - (1.f - alpha) * y2) / a0;
    x2 = x1, x1 = x, y2 = y1, y1 = y;
    return v + y * ExpRamp(t, 0.075f, 0.0001f, kDur);
  });
}

}  // namespace pes18
