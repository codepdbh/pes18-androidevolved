// PES18-NX (2026-12-25, pes18_diag_screen_readers; PC only): who touches the guest memory of a full-screen resolve that
// pes18_writeback_screen_images = false left on the host. Its pages are made guard pages in every view of the 512 MB:
// the first touch of each trips a handler that notes read or write, the thread and the caller, and the access goes on.
// A read of a page before anything wrote it is a read of stale memory: what the write-back was for.
#pragma once
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace renut::gpu::pes18_screen {
struct Hit {
  std::atomic<uint32_t> n{0};  // 0: free
  uint64_t ip[4] = {};
  uint32_t guest = 0, thread = 0, w = 0, h = 0;
  bool write = false;
};
inline std::array<Hit, 256> g_hits;
inline std::atomic<uint64_t> g_reads{0}, g_writes{0}, g_armed{0};
constexpr uint32_t kPages = 0x20000;                 // 4 KB pages of the 512 MB
inline std::array<std::atomic<uint32_t>, kPages> g_size;  // an armed page: its image's width << 16 | height; 0: not armed
struct View {
  uint8_t *base = nullptr;
  uint32_t shift = 0;  // the 0xE0000000 view starts at physical 0x1000
};
inline std::array<View, 4> g_views;

inline uint32_t PageOf(uint64_t at, bool &ours) {
  for (const View &v : g_views)
    if (v.base && at >= uint64_t(v.base) && at < uint64_t(v.base) + 0x20000000ull - v.shift) {
      ours = true;
      return uint32_t((at - uint64_t(v.base) + v.shift) >> 12);
    }
  ours = false;
  return 0;
}
inline LONG CALLBACK Handler(EXCEPTION_POINTERS *ep) {
  if (ep->ExceptionRecord->ExceptionCode != STATUS_GUARD_PAGE_VIOLATION || ep->ExceptionRecord->NumberParameters < 2)
    return EXCEPTION_CONTINUE_SEARCH;
  bool ours = false;
  const uint64_t at = ep->ExceptionRecord->ExceptionInformation[1];
  const uint32_t page = PageOf(at, ours);
  if (!ours)
    return EXCEPTION_CONTINUE_SEARCH;
  const bool write = ep->ExceptionRecord->ExceptionInformation[0] != 0;
  const uint32_t size = page < kPages ? g_size[page].exchange(0, std::memory_order_relaxed) : 0;
  if (!size)  // read or written through another view already
    return EXCEPTION_CONTINUE_EXECUTION;
  (write ? g_writes : g_reads).fetch_add(1, std::memory_order_relaxed);
  CONTEXT c = *ep->ContextRecord;
  uint64_t ip[4] = {c.Rip};
  for (int i = 1; i < 4; ++i) {
    DWORD64 image = 0, frame = 0;
    void *data = nullptr;
    PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &image, nullptr);
    if (!fn)
      break;
    RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, fn, &c, &data, &frame, nullptr);
    ip[i] = c.Rip;
  }
  for (Hit &h : g_hits) {
    uint32_t n = h.n.load(std::memory_order_acquire);
    if (n && h.write == write && h.w == size >> 16 && !std::memcmp(h.ip, ip, sizeof(ip))) {
      h.n.fetch_add(1, std::memory_order_relaxed);
      break;
    }
    if (!n) {
      static std::atomic_flag lock = ATOMIC_FLAG_INIT;
      if (lock.test_and_set(std::memory_order_acquire))
        break;  // counted in the totals only
      std::memcpy(h.ip, ip, sizeof(ip));
      h.guest = page << 12;
      h.thread = GetCurrentThreadId();
      h.w = size >> 16;
      h.h = size & 0xFFFF;
      h.write = write;
      h.n.store(1, std::memory_order_release);
      lock.clear(std::memory_order_release);
      break;
    }
  }
  return EXCEPTION_CONTINUE_EXECUTION;  // the guard is off for this page now
}

// The image's memory: 'bytes' from the physical address, in the views at membase + 0xA/C/E0000000 and the renderer's own.
inline void Arm(uint8_t *membase, uint8_t *physical_base, uint32_t physical, uint32_t bytes, uint32_t w, uint32_t h) {
  if (!g_views[0].base) {
    g_views[1] = {membase + 0xC0000000ull, 0};
    g_views[2] = {membase + 0xE0000000ull, 0x1000};
    g_views[3] = {physical_base, 0};
    g_views[0] = {membase + 0xA0000000ull, 0};
    AddVectoredExceptionHandler(1, Handler);
  }
  g_armed.fetch_add(1, std::memory_order_relaxed);
  for (uint32_t p = physical >> 12; p < ((physical + bytes + 0xFFF) >> 12) && p < kPages; ++p) {
    // Still armed since an earlier image (nobody touched it): its guards are in place in every view. Without this test each
    // image cost ~3600 system calls and the game ran at 4 fps.
    if (g_size[p].exchange(w << 16 | h, std::memory_order_relaxed))
      continue;
    for (const View &v : g_views) {
      if ((uint64_t(p) << 12) < v.shift)
        continue;
      uint8_t *at = v.base + (uint64_t(p) << 12) - v.shift;
      MEMORY_BASIC_INFORMATION mbi{};
      DWORD old = 0;
      if (VirtualQuery(at, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT && (mbi.Protect & 0xFF) != PAGE_NOACCESS &&
          !(mbi.Protect & PAGE_GUARD))
        VirtualProtect(at, 0x1000, mbi.Protect | PAGE_GUARD, &old);
    }
  }
}
// Proves that a touch is seen: reads one armed page through each view, armed again before each. Returns the reads counted.
inline uint32_t SelfTest(uint8_t *membase, uint8_t *physical_base, uint32_t physical, uint32_t w, uint32_t h) {
  uint32_t seen = 0;
  for (const View &v : g_views) {
    const uint64_t before = g_reads.load();
    (void)*reinterpret_cast<volatile uint8_t *>(v.base + (physical & ~0xFFFu) - v.shift);
    seen += uint32_t(g_reads.load() - before);
    Arm(membase, physical_base, physical & ~0xFFFu, 1, w, h);
  }
  for (Hit &hit : g_hits)
    hit.n.store(0);
  g_reads.store(0);
  return seen;
}
// The pages are about to be reused by a write-back of our own, or are not wanted any more.
inline void Disarm(uint32_t physical, uint32_t bytes) {
  for (uint32_t p = physical >> 12; p < ((physical + bytes + 0xFFF) >> 12) && p < kPages; ++p)
    g_size[p].store(0, std::memory_order_relaxed);
}

template <typename Log>
void Report(Log &&log) {
  static size_t shown[256] = {};
  for (size_t i = 0; i < g_hits.size(); ++i) {
    const Hit &h = g_hits[i];
    const uint32_t n = h.n.load(std::memory_order_acquire);
    if (!n || n == shown[i])
      continue;
    shown[i] = n;
    log(h, n);
  }
}
}  // namespace renut::gpu::pes18_screen
#endif
