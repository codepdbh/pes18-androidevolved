// PES18-NX (2026-12-25), PC diagnostic, environment variable PES18_DT_SCAN = seconds after the first camera frame (unset:
// off). Which values in the game's memory change every frame like a time step? One pass keeps every aligned word that reads
// as a float in 0.002..60 or as a tick count of 8..34 ms (timebase 49.875 MHz); 60 frames drop those that stop changing or
// leave a factor 4; the rest are written per frame to pes18_dt_scan.bin: u32 count, count x u32 address, then per frame
// u32 frame + count x u32 value (host order). out/hw/perf/dtscan.py sets them against the camera's steps.
#pragma once
#if REX_PLATFORM_WIN32
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
namespace pes18_dt_scan {
struct Cand {
  uint32_t at, first, last;
  uint8_t still, kind;
};
inline uint32_t Swap(uint32_t v) { return _byteswap_ulong(v); }
inline int Kind(uint32_t v) {
  if (v >= 0x3B000000u && v <= 0x42700000u) return 1;
  if (v >= 400000u && v <= 1700000u) return 2;
  return 0;
}
inline bool Near(const Cand &c, uint32_t v) {
  if (Kind(v) != c.kind) return false;
  if (c.kind == 1) {
    float a, b;
    std::memcpy(&a, &c.first, 4);
    std::memcpy(&b, &v, 4);
    return b < a * 4 && a < b * 4;
  }
  return true;
}
inline void Frame(const uint8_t *base, uint32_t frame) {
  static const double begin_s = [] { const char *e = std::getenv("PES18_DT_SCAN"); return e ? std::atof(e) : 0.0; }();
  if (begin_s <= 0) return;
  static const auto t0 = std::chrono::steady_clock::now();
  static int stage = 0, frames = 0;
  static std::vector<Cand> c;
  static std::FILE *f = nullptr;
  static std::vector<uint32_t> row;
  if (stage == 0) {
    if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < begin_s) return;
    c.reserve(size_t(48) << 20);
    for (uint64_t a = 0x10000; a < 0xC0000000ull;) {
      MEMORY_BASIC_INFORMATION m{};
      if (!VirtualQuery(base + a, &m, sizeof(m))) break;
      const uint64_t end = std::min<uint64_t>(0xC0000000ull, uint64_t(static_cast<const uint8_t *>(m.BaseAddress) - base) + m.RegionSize);
      if (m.State == MEM_COMMIT && (m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY)) && !(m.Protect & PAGE_GUARD))
        for (uint64_t p = a; p + 4 <= end && c.size() < (size_t(48) << 20); p += 4) {
          uint32_t v;
          std::memcpy(&v, base + p, 4);
          v = Swap(v);
          if (const int k = Kind(v)) c.push_back({uint32_t(p), v, v, 0, uint8_t(k)});
        }
      a = end;
    }
    std::fprintf(stderr, "[pes18 dt scan] %zu words at the start\n", c.size());
    stage = 1;
    return;
  }
  auto read = [&](uint32_t at) { uint32_t v; std::memcpy(&v, base + at, 4); return Swap(v); };
  if (stage == 1) {
    size_t n = 0;
    for (Cand &x : c) {
      const uint32_t v = read(x.at);
      if (!Near(x, v)) continue;
      x.still = v == x.last ? uint8_t(x.still + 1) : x.still;
      x.last = v;
      if (x.still > 6) continue;
      c[n++] = x;
    }
    c.resize(n);
    if (++frames < 60 && n > 0) return;
    if (c.size() > 30000) c.resize(30000);
    std::fprintf(stderr, "[pes18 dt scan] %zu words change every frame\n", c.size());
    f = std::fopen("pes18_dt_scan.bin", "wb");
    const uint32_t k = uint32_t(c.size());
    std::fwrite(&k, 4, 1, f);
    for (const Cand &x : c) std::fwrite(&x.at, 4, 1, f);
    stage = 2;
    frames = 0;
    return;
  }
  if (stage != 2) return;
  row.resize(c.size() + 1);
  row[0] = frame;
  for (size_t i = 0; i < c.size(); ++i) row[i + 1] = read(c[i].at);
  std::fwrite(row.data(), 4, row.size(), f);
  if (++frames >= 1800) {
    std::fclose(f);
    std::fprintf(stderr, "[pes18 dt scan] done\n");
    stage = 3;
  }
}
}  // namespace pes18_dt_scan
#endif
