// PES18-NX (2026-12-13, the eight-player work, branch eight-players): the number of local controllers PES 2018 takes.
//
// What the game does (traced on the PC, docs/pes18-progress.md "Eight local players"):
//   the input middleware enumerates its users in sub_83618A20: a count from the provider's vtable slot 1
//   (sub_83614E00: the halfword at +2 of the static descriptor sub_83618D60 returns, 0x83D754E0), then sub_836189B0
//   asks each user 0 .. count-1 (sub_83618078 -> XamInputGetCapabilities). The descriptor's count is 4: with eight
//   pads connected (input_test_connected_users = 8) the game asked users 0-3 only.
// What this does: before the game starts, the descriptor's count becomes pes18_local_players (when it holds the 4 the
// game was built with: another build of the game is left alone). The SDK feeds guest users 0-7 since kMaxGuestUsers
// became 8. 4: the game as it was.
//
// THE PAD TABLE (2026-12-13). The middleware keeps its pads in a static table at 0x83E85340 (its pointer at
// 0x83E85358): pad objects of users 0-3 at +0..+15 and a keyboard-type device at +16 (sub_83618F70 opens it, user 0
// only). Five functions know that shape: init sub_83618CD0 (clears 16 + 4 bytes), teardown sub_83618D78 and the
// per-frame update sub_836190A0 (4 slots, then +16), the pad lookup sub_83618E40 (`cmplwi r5,4`: user 4+ answers 2,
// "no such user"; else table[user], made by sub_83619C88 when empty) and the keyboard's sub_83618F70 (untouched).
// With more than 4 players a second table of the same 20-byte shape holds users 4-7 (its +16 stays 0, so the
// keyboard part of teardown and update finds nothing): init makes it once (system heap), teardown and update run
// their guest code over it after the game's own table, and the lookup of user 4-7 runs the guest lookup's statements
// with table[user] at second[user - 4]. Users 0-3 and the keyboard take the game's code unchanged.
#include "renut_pch.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/system/kernel_state.h>

#include <rex/hook.h>
#include <rex/input/input_system.h>
#include <rex/input/switch/sideways_joycon.h>  // g_sideways_users (no libnx in it)
#include "pes18_controllers.h"
#include "pes18_prompts.h"
#line 32  // pgo_keep_lines

#include <algorithm>
#include <atomic>
#include <bit>
#line 37  // pgo_keep_lines
#include <chrono>
#include <cstdint>
#include <cstdlib>
#line 41  // pgo_keep_lines
#include <cstdio>
#include <cmath>
#line 44  // pgo_keep_lines
#include <cstring>
#include <memory>
#line 47  // pgo_keep_lines
#include <mutex>
#include <vector>
#include <string>
#include <thread>
void Pes18StartTickSites();  // PES18-NX (2026-12-25): the end of this file
#line 53  // pgo_keep_lines
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

// PES18-NX (2026-12-21, eight players): the match engine's side table (0x36545 in its object: 24 entries, 0 unassigned,
// 1 HOME, 2 AWAY; a colour byte at +0x24 and the controller at +0x48 from each entry) has room for 24 users; the game's
// match setup (sub_8327FE60) fills users 0-3 from the active pads. Users 5-8 (4-7) take their side from this list when
// their controller is connected: four values (1 HOME, 2 AWAY, 0 none), e.g. "1,2,1,2". Empty: none (the game's own).
REXCVAR_DEFINE_STRING(pes18_extra_players_sides, "", "PES18/Input",
                      "Eight players: the sides of users 5-8 at each match's setup when their controllers are connected "
                      "(comma list of 1 HOME, 2 AWAY, 0 none; with pes18_local_players 8). Empty: off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
#line 70  // pgo_keep_lines
REXCVAR_DEFINE_INT32(pes18_local_players, 4, "PES18/Input",
                     "How many local controllers the game's input layer enumerates (the Xbox 360's 4; up to 8). Its "
                     "static descriptor's count, set before the game starts")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Diagnostic (PC, the eight-player work: where the side-select screen keeps each controller's side): guest memory
// dumped at given seconds after start, to diff (a dump is blocks of: u32 guest address, u32 length, the bytes).
REXCVAR_DEFINE_STRING(pes18_diag_mem_dump, "", "PES18/Input",
                      "Diagnostic (PC): a file prefix; the committed guest memory is written to <prefix>_<s>.bin at each "
                      "second of pes18_diag_mem_dump_at")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pes18_diag_mem_dump_at, "", "PES18/Input",
                      "Diagnostic (PC): the seconds after start of pes18_diag_mem_dump's dumps, comma-separated")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pes18_diag_read_watch, "", "PES18/Input",
                      "Diagnostic (PC): ADDR,LEN,FROM,TO (the guest range ADDR (hex) +LEN, one page, watched from second FROM "
                      "to TO) or diff,T1,T2,T3,T4,TO[,V1,V2[,SIZE]] (the values reading V1, V2, V1, V2 at those seconds, watched "
                      "from T4 to TO; default 1, 2, 4 bytes); what "
                      "reads and writes them, by host instruction and caller, goes to the log at TO")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#if REX_PLATFORM_SWITCH
namespace rex::memory {
void StartGuestFaultWatch();  // sdk/src/core/memory_switch.cpp (PES18-NX diagnostics, mem_fault_watch)
}
#endif

void Pes18StartTestPads();  // pes18_select_sides.inc

#line 100  // pgo_keep_lines
namespace pes18 {

namespace {
void StartMemDumps() {
#ifdef _WIN32
  const std::string prefix = REXCVAR_GET(pes18_diag_mem_dump);
  const std::string at = REXCVAR_GET(pes18_diag_mem_dump_at);
  if (prefix.empty() || at.empty())
    return;
  uint8_t* membase = REX_KERNEL_MEMORY()->virtual_membase();
  REXLOG_INFO("[pes18 players] guest memory dumps to {}_<s>.bin at {} s", prefix, at);  // PES18-NX (2026-12-18)
  std::thread([prefix, at, membase] {
    const auto t0 = std::chrono::steady_clock::now();
    size_t pos = 0;
    while (pos < at.size()) {
      const size_t comma = at.find(',', pos);
      const int s = std::atoi(at.substr(pos, comma - pos).c_str());
      pos = comma == std::string::npos ? at.size() : comma + 1;
      std::this_thread::sleep_until(t0 + std::chrono::seconds(s));
      const std::string path = prefix + "_" + std::to_string(s) + ".bin";
      FILE* f = std::fopen(path.c_str(), "wb");
      if (!f) {
        REXLOG_WARN("[pes18 players] guest memory dump {}: could not open the file", path);
        continue;
      }
      uint64_t total = 0;
      // Virtual heaps and the image only (below 0xA0000000): reading the physical heaps hung the third dump.
      for (uint64_t a = 0; a < 0xA0000000ull;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(membase + a, &mbi, sizeof(mbi)))
          break;
        const uint64_t start = uint64_t(static_cast<uint8_t*>(mbi.BaseAddress) - membase);
        uint64_t end = start + mbi.RegionSize;
        if (end > 0xA0000000ull)
          end = 0xA0000000ull;
        const DWORD prot = mbi.Protect & 0xFF;
        if (mbi.State == MEM_COMMIT && prot != PAGE_NOACCESS &&
            !(mbi.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) && end > a) {
          for (uint64_t c = a; c < end; c += 0x1000000) {  // 16 MB blocks
            const uint32_t len = uint32_t(std::min<uint64_t>(0x1000000, end - c));
            const uint32_t hdr[2] = {uint32_t(c), len};
            std::fwrite(hdr, 4, 2, f);
            std::fwrite(membase + c, 1, len, f);
            total += len;
          }
        }
        a = end > a ? end : a + 0x1000;
      }
      std::fclose(f);
      REXLOG_INFO("[pes18 players] guest memory dump {} ({} MB)", path, total >> 20);
    }
  }).detach();
#endif
}
#ifdef _WIN32
// PES18-NX (2026-12-19, the eight-player work: what reads Select Sides' icon list when the screen closes): a guest
// read/write watch. PAGE_GUARD on the pages of the watched words; every access to a watched word is counted by host
// instruction and its two callers (the recompiled functions are host functions, so the unwind names the guest call
// chain), the guard re-armed after one single step. Accesses on other threads while a step is pending are missed: a
// sample. The words are a range given, or found: those that read 1, 2, 1, 2 at four seconds (the controller moved
// HOME, AWAY, HOME, AWAY). At the stop the table goes to the log, symbolised from renut.pdb.
struct WatchHit {
  uint64_t ip[5];
  uint32_t count;
  uint32_t guest;    // the word's guest address, bit 0: a write
  uint32_t first_ms, last_ms;  // since the watch began
  uint32_t value;    // a write's last value written
};
std::chrono::steady_clock::time_point g_watch_t0;
thread_local int t_watch_hit = -1;  // the hit whose write the pending step completes
struct WatchRange {
  uint64_t lo, hi;
  uint32_t guest;
};
std::vector<WatchRange> g_watch_ranges;
std::vector<uint8_t*> g_watch_pages;
std::atomic<bool> g_watch_on{false};
thread_local uint8_t* t_watch_step = nullptr;
std::mutex g_watch_mutex;
std::vector<WatchHit> g_watch_hits;
uint64_t g_watch_total = 0;

void WatchProtect(uint8_t* page, bool on) {
  MEMORY_BASIC_INFORMATION mbi{};
  DWORD old = 0;
  if (!VirtualQuery(page, &mbi, sizeof(mbi)) || bool(mbi.Protect & PAGE_GUARD) == on)
    return;
  VirtualProtect(page, 0x1000, on ? (mbi.Protect | PAGE_GUARD) : (mbi.Protect & ~PAGE_GUARD), &old);
}
void WatchAll(bool on) {
  g_watch_on = on;
  for (uint8_t* p : g_watch_pages)
    WatchProtect(p, on);
}

LONG CALLBACK WatchHandler(EXCEPTION_POINTERS* ep) {
  const DWORD code = ep->ExceptionRecord->ExceptionCode;
  if (code == STATUS_SINGLE_STEP && t_watch_step) {
    uint8_t* page = t_watch_step;
    t_watch_step = nullptr;
    if (t_watch_hit >= 0) {
      std::lock_guard<std::mutex> lock(g_watch_mutex);
      WatchHit& h = g_watch_hits[t_watch_hit];
      uint32_t v;
      std::memcpy(&v, reinterpret_cast<void*>(page + (h.guest & 0xFFC)), 4);
      h.value = _byteswap_ulong(v);
      t_watch_hit = -1;
    }
    if (g_watch_on.load(std::memory_order_relaxed))
      WatchProtect(page, true);
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  if (code != STATUS_GUARD_PAGE_VIOLATION || ep->ExceptionRecord->NumberParameters < 2)
    return EXCEPTION_CONTINUE_SEARCH;
  const uint64_t at = ep->ExceptionRecord->ExceptionInformation[1];
  uint8_t* page = reinterpret_cast<uint8_t*>(at & ~uint64_t(0xFFF));
  if (std::find(g_watch_pages.begin(), g_watch_pages.end(), page) == g_watch_pages.end())
    return EXCEPTION_CONTINUE_SEARCH;
  for (const WatchRange& r : g_watch_ranges) {
    if (at < r.lo || at >= r.hi)
      continue;
    CONTEXT c = *ep->ContextRecord;
    const uint32_t ms = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now() - g_watch_t0).count());
    const bool write = ep->ExceptionRecord->ExceptionInformation[0] != 0;
    WatchHit h{{c.Rip, 0, 0, 0, 0}, 1, ((r.guest + uint32_t(at - r.lo)) & ~3u) | (write ? 1u : 0u), ms, ms, 0};
    for (int i = 1; i < 5; ++i) {  // four callers
      DWORD64 image = 0;
      PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &image, nullptr);
      if (!fn)
        break;
      void* data = nullptr;
      DWORD64 frame = 0;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, fn, &c, &data, &frame, nullptr);
      h.ip[i] = c.Rip;
    }
    std::lock_guard<std::mutex> lock(g_watch_mutex);
    ++g_watch_total;
    auto it = std::find_if(g_watch_hits.begin(), g_watch_hits.end(), [&](const WatchHit& o) {
      return !std::memcmp(o.ip, h.ip, sizeof(h.ip)) && o.guest == h.guest;
    });
    if (it != g_watch_hits.end()) {
      ++it->count;
      it->last_ms = ms;
    } else if (g_watch_hits.size() < 4096) {
      g_watch_hits.push_back(h);
      it = g_watch_hits.end() - 1;
    }
    if (write && it != g_watch_hits.end())
      t_watch_hit = int(it - g_watch_hits.begin());
    break;
  }
  ep->ContextRecord->EFlags |= 0x100;  // one step, then re-arm
  t_watch_step = page;
  return EXCEPTION_CONTINUE_EXECUTION;
}

std::string WatchName(uint64_t ip) {
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256] = {};
  auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
  s->SizeOfStruct = sizeof(SYMBOL_INFO);
  s->MaxNameLen = 255;
  DWORD64 off = 0;
  if (ip && SymFromAddr(GetCurrentProcess(), ip, &off, s))
    return std::string(s->Name) + "+" + std::to_string(off);
  return ip ? "?" : "-";
}

uint32_t GuestWord(uint8_t* membase, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, membase + a, 4);
  return _byteswap_ulong(v);
}

// The committed, readable, unguarded regions of the guest's virtual heaps (0x40000000-0x80000000).
template <typename F>
void ForGuestHeap(uint8_t* membase, F&& f) {
  for (uint64_t a = 0x40000000; a < 0x80000000ull;) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(membase + a, &mbi, sizeof(mbi)))
      break;
    const uint64_t start = uint64_t(static_cast<uint8_t*>(mbi.BaseAddress) - membase);
    uint64_t end = std::min<uint64_t>(start + mbi.RegionSize, 0x80000000ull);
    const DWORD prot = mbi.Protect & 0xFF;
    if (mbi.State == MEM_COMMIT && prot != PAGE_NOACCESS && !(mbi.Protect & (PAGE_GUARD | PAGE_NOCACHE)) && end > a)
      f(uint32_t(a), uint32_t(end - a));
    a = end > a ? end : a + 0x1000;
  }
}
#endif

// ADDR,LEN,FROM,TO (hex address, decimal rest; the range within one page), or diff,T1,T2,T3,T4,TO[,V1,V2[,SIZE]]: the
// values (SIZE 1, 2 or 4 bytes, default 4; V1 / V2 default 1 / 2) that read V1, V2, V1, V2 at those four seconds,
// watched from T4 to TO.
void StartReadWatch() {
#ifdef _WIN32
  const std::string spec = REXCVAR_GET(pes18_diag_read_watch);
  if (spec.empty())
    return;
  uint32_t addr = 0, len = 0, from = 0, to = 0, seq[4] = {}, v1 = 1, v2 = 2, vsize = 4;
  // PES18-NX (2026-12-19): seq,SIZE,TO,T1:V1,T2:V2,... (2-8 points; V1 != V2): any sequence of values, e.g. a close of
  // the screen with no change between two that change it (a side, not the parity of the closes).
  std::vector<uint32_t> times, vals;
  if (spec.rfind("seq,", 0) == 0) {
    const char *p = spec.c_str() + 4;
    int used = 0;
    if (std::sscanf(p, "%u,%u%n", &vsize, &to, &used) == 2) {
      p += used;
      uint32_t t = 0, v = 0;
      while (times.size() < 8 && std::sscanf(p, ",%u:%u%n", &t, &v, &used) == 2) {
        times.push_back(t);
        vals.push_back(v);
        p += used;
      }
    }
    bool ok = times.size() >= 2 && vals[0] != vals[1] && times.back() < to;
    for (size_t i = 1; ok && i < times.size(); ++i)
      ok = times[i - 1] < times[i];
    if (!ok || (vsize != 1 && vsize != 2 && vsize != 4)) {
      REXLOG_WARN("[pes18 watch] pes18_diag_read_watch '{}': want seq,SIZE,TO,T1:V1,T2:V2,... (V1 != V2)", spec);
      return;
    }
  }
  const bool diff = spec.rfind("diff,", 0) == 0 || !times.empty();
  if (!times.empty()) {
    from = times.back();
  } else if (diff && std::sscanf(spec.c_str() + 5, "%u,%u,%u,%u,%u,%u,%u,%u", &seq[0], &seq[1], &seq[2], &seq[3], &to,
                                 &v1, &v2, &vsize) >= 5) {
    from = seq[3];
    times = {seq[0], seq[1], seq[2], seq[3]};
    vals = {v1, v2, v1, v2};
  }
  if (vsize != 1 && vsize != 2 && vsize != 4)
    vsize = 4;
  if (diff ? times.size() < 2
           : std::sscanf(spec.c_str(), "%x,%u,%u,%u", &addr, &len, &from, &to) != 4 || !len || to <= from ||
                 ((addr & 0xFFF) + len) > 0x1000) {
    REXLOG_WARN("[pes18 watch] pes18_diag_read_watch '{}': want ADDR,LEN,FROM,TO within one page or diff,T1,T2,T3,T4,TO[,V1,V2[,SIZE]]", spec);
    return;
  }
  uint8_t* membase = REX_KERNEL_MEMORY()->virtual_membase();
  REXLOG_INFO("[pes18 watch] {}", spec);
  std::thread([membase, diff, addr, len, times, vals, from, to, vsize] {
    const uint32_t v1 = vals.empty() ? 0 : vals[0], v2 = vals.size() > 1 ? vals[1] : 0;
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<WatchRange> ranges;
    if (diff) {
      // The values that read v1, v2, v1, v2 at the four seconds (the controller HOME, AWAY, HOME, AWAY): the heap as it
      // was at T1 kept, the places that went v1 -> v2 by T2 taken from it, then kept while they follow the pattern.
      auto value = [&](uint32_t g) -> uint32_t {
        if (vsize == 1)
          return membase[g];
        if (vsize == 2) {
          uint16_t v;
          std::memcpy(&v, membase + g, 2);
          return _byteswap_ushort(v);
        }
        return GuestWord(membase, g);
      };
      auto readable_page = [&](uint32_t page) {
        MEMORY_BASIC_INFORMATION mbi{};
        return VirtualQuery(membase + page, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
               (mbi.Protect & 0xFF) != PAGE_NOACCESS && !(mbi.Protect & PAGE_GUARD);
      };
      std::vector<uint32_t> cand;
      {
        std::this_thread::sleep_until(t0 + std::chrono::seconds(times[0]));
        std::vector<std::pair<uint32_t, std::vector<uint8_t>>> snap;
        size_t bytes = 0;
        ForGuestHeap(membase, [&](uint32_t a, uint32_t n) {
          snap.push_back({a, std::vector<uint8_t>(membase + a, membase + a + n)});
          bytes += n;
        });
        REXLOG_INFO("[pes18 watch] the heap at {} s kept ({} MB); values {} -> {}, {} bytes each", times[0], bytes >> 20, v1,
                    v2, vsize);
        std::this_thread::sleep_until(t0 + std::chrono::seconds(times[1]));
        for (const auto& [a, old] : snap) {
          uint32_t page = ~0u;
          bool readable = false;
          for (uint32_t i = 0; i + vsize <= old.size(); i += vsize) {
            uint32_t o = old[i];
            if (vsize == 2)
              o = (uint32_t(old[i]) << 8) | old[i + 1];
            else if (vsize == 4)
              o = (uint32_t(old[i]) << 24) | (uint32_t(old[i + 1]) << 16) | (uint32_t(old[i + 2]) << 8) | old[i + 3];
            if (o != v1)
              continue;
            if (((a + i) & ~0xFFFu) != page) {
              page = (a + i) & ~0xFFFu;
              readable = readable_page(page);
            }
            if (readable && value(a + i) == v2)
              cand.push_back(a + i);
          }
        }
      }
      REXLOG_INFO("[pes18 watch] {} places went {} -> {} by {} s", cand.size(), v1, v2, times[1]);
      for (size_t k = 2; k < times.size(); ++k) {
        std::this_thread::sleep_until(t0 + std::chrono::seconds(times[k]));
        const uint32_t want = vals[k];
        std::vector<uint32_t> keep;
        uint32_t page = ~0u;
        bool readable = false;
        for (uint32_t g : cand) {
          if ((g & ~0xFFFu) != page) {
            page = g & ~0xFFFu;
            readable = readable_page(page);
          }
          if (readable && value(g) == want)
            keep.push_back(g);
        }
        cand.swap(keep);
        REXLOG_INFO("[pes18 watch] {} places still follow the pattern at {} s ({})", cand.size(), times[k], want);
      }
      std::string list;
      for (uint32_t g : cand) {
        if (ranges.size() < 64)
          ranges.push_back({uint64_t(membase + g), uint64_t(membase + g + vsize), g});
        list += fmt::format("{:08X} ", g);
      }
      std::string pattern;
      for (uint32_t v : vals)
        pattern += fmt::format("{} ", v);
      REXLOG_INFO("[pes18 watch] the places that read {}at those seconds: {}", pattern, list);
      for (size_t i = 0; i < cand.size() && i < 16; ++i) {  // the neighbourhood: a table's other entries
        std::string around;
        const uint32_t lo = (cand[i] & ~3u) - 32;
        for (uint32_t g = lo; g < lo + 80; g += 4)
          around += fmt::format("{}{:08X}", g == (cand[i] & ~3u) ? " [" : " ", GuestWord(membase, g));
        REXLOG_INFO("[pes18 watch] around {:08X} (from {:08X}):{}", cand[i], lo, around);
      }
    } else {
      std::this_thread::sleep_until(t0 + std::chrono::seconds(from));
      ranges.push_back({uint64_t(membase + addr), uint64_t(membase + addr + len), addr});
    }
    if (ranges.empty())
      return;
    g_watch_ranges = ranges;
    for (const WatchRange& r : ranges) {
      uint8_t* p = reinterpret_cast<uint8_t*>(r.lo & ~uint64_t(0xFFF));
      if (std::find(g_watch_pages.begin(), g_watch_pages.end(), p) == g_watch_pages.end())
        g_watch_pages.push_back(p);
    }
    auto words = [&] {
      std::string s;
      for (const WatchRange& r : g_watch_ranges)
        for (uint32_t g = r.guest; g < r.guest + uint32_t(r.hi - r.lo); g += 4)
          s += fmt::format("{:X} ", GuestWord(membase, g));
      return s;
    };
    std::string last = words();
    REXLOG_INFO("[pes18 watch] at {} s ({} pages): {}", from, g_watch_pages.size(), last);
    g_watch_t0 = std::chrono::steady_clock::now();
    AddVectoredExceptionHandler(1, WatchHandler);
    WatchAll(true);
    for (auto t = t0 + std::chrono::seconds(from); t < t0 + std::chrono::seconds(to);) {
      t += std::chrono::milliseconds(250);
      std::this_thread::sleep_until(t);
      WatchAll(false);  // read without tripping it
      const std::string now = words();
      if (now != last) {
        REXLOG_INFO("[pes18 watch] {:.2f} s: {}",
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), now);
        last = now;
      }
      WatchAll(true);
    }
    WatchAll(false);
    std::vector<WatchHit> hits;
    uint64_t total;
    {
      std::lock_guard<std::mutex> lock(g_watch_mutex);
      hits = g_watch_hits;
      total = g_watch_total;
    }
    std::sort(hits.begin(), hits.end(), [](const WatchHit& a, const WatchHit& b) { return a.first_ms < b.first_ms; });
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    REXLOG_INFO("[pes18 watch] {} accesses sampled, {} distinct (word, instruction, callers)", total, hits.size());
    for (size_t i = 0; i < hits.size() && i < 300; ++i) {
      const WatchHit& h = hits[i];
      REXLOG_INFO("[pes18 watch] {} {:08X} x{} {:.2f}-{:.2f} s{}: {} <- {} <- {} <- {} <- {}",
                  (h.guest & 1) ? "write" : "read ", h.guest & ~1u, h.count, from + h.first_ms / 1000.0,
                  from + h.last_ms / 1000.0, (h.guest & 1) ? fmt::format(" (last {:X})", h.value) : std::string(),
                  WatchName(h.ip[0]), WatchName(h.ip[1]), WatchName(h.ip[2]), WatchName(h.ip[3]), WatchName(h.ip[4]));
    }
  }).detach();
#endif
}
}  // namespace

constexpr uint32_t kInputDescriptor = 0x83D754E0;  // sub_83618D60's descriptor; the user count at +2
constexpr uint32_t kPadTable = 0x83E85340;         // users 0-3 at +0..+15, the keyboard at +16

// The table of users 4-7 (guest address; 0: none, the game's 4).
std::atomic<uint32_t> g_second_table{0};

uint32_t SecondTableFor(uint32_t table) {
  return table == kPadTable ? g_second_table.load(std::memory_order_acquire) : 0;
}

void PatchLocalPlayers() {
  StartMemDumps();
  Pes18StartTestPads();
  StartReadWatch(); ::Pes18StartTickSites();
#line 506  // pgo_keep_lines
#if REX_PLATFORM_SWITCH
  rex::memory::StartGuestFaultWatch();  // PES18-NX (2026-12-13): the guest memory fault watch, once the runtime is up
#endif
  const int32_t want = REXCVAR_GET(pes18_local_players);
  if (want == 4)
    return;
  if (want < 1 || want > 8) {
    REXLOG_WARN("[pes18 players] pes18_local_players {} is outside 1-8: the game's 4 kept", want);
    return;
  }
  uint8_t* p = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(kInputDescriptor);
  if (!p) {
    REXLOG_WARN("[pes18 players] the input descriptor at {:08X} is not mapped: the game's 4 kept", kInputDescriptor);
    return;
  }
  const uint16_t head = rex::memory::load_and_swap<uint16_t>(p);
  const uint16_t count = rex::memory::load_and_swap<uint16_t>(p + 2);
  if (head != 0x0700 || count != 4) {
    REXLOG_WARN("[pes18 players] the input descriptor holds {:04X} {:04X}, not this build's 0700 0004: left alone", head,
                count);
    return;
  }
  rex::memory::store_and_swap<uint16_t>(p + 2, uint16_t(want));
  REXLOG_INFO("[pes18 players] the game's input layer enumerates {} local controllers (its descriptor at {:08X})", want,
              kInputDescriptor);
}

}  // namespace pes18

// ---- the pad table's hooks ----

REX_EXTERN(__imp__sub_83618CD0);
REX_EXTERN(__imp__sub_83618D78);
REX_EXTERN(__imp__sub_836190A0);
REX_EXTERN(__imp__sub_83618E40);
REX_EXTERN(__imp__sub_83600640);
REX_EXTERN(__imp__sub_8339EFA8);
REX_EXTERN(__imp__sub_83619C88);

// init: the game's own, then the second table once (zeroed; kept for the run, as the game's static one is).
REX_HOOK_RAW(sub_83618CD0) {
  __imp__sub_83618CD0(ctx, base);
  const int32_t want = REXCVAR_GET(pes18_local_players);
  if (want <= 4 || want > 8 || pes18::g_second_table.load())
    return;
  const uint32_t second = REX_KERNEL_MEMORY()->SystemHeapAlloc(32);
  if (!second) {
    REXLOG_WARN("[pes18 players] no guest memory for the pad table of users 4-7: 4 local controllers");
    return;
  }
  std::memset(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(second), 0, 32);
  pes18::g_second_table.store(second, std::memory_order_release);
  REXLOG_INFO("[pes18 players] the pad table of users 4-7 at {:08X}", second);
}

namespace {
void UpdateSidewaysMaps(PPCContext& ctx, uint8_t* base);  // below, with the button mapping
}

#line 566  // pgo_keep_lines
// teardown and the per-frame update: the guest code over the game's table, then over the second (r3 is the table).
REX_HOOK_RAW(sub_83618D78) {
  const uint32_t second = pes18::SecondTableFor(ctx.r3.u32);
  __imp__sub_83618D78(ctx, base);
  if (!second)
    return;
  ctx.r3.u64 = second;
  __imp__sub_83618D78(ctx, base);
}

REX_HOOK_RAW(sub_836190A0) {
  const uint32_t second = pes18::SecondTableFor(ctx.r3.u32);
  __imp__sub_836190A0(ctx, base);
  if (second) {
    ctx.r3.u64 = second;
    __imp__sub_836190A0(ctx, base);
  }
  UpdateSidewaysMaps(ctx, base);
#line 585  // pgo_keep_lines
}

// The pad lookup (r3 table, r4 out, r5 user; r3 out: 0 found, 4 not connected, else sub_83619C88's): users 4-7 run
// the guest statements of sub_83618E40 (83618E74 on) with their slot in the second table. The registers it keeps
// (r27-r31) are not used here; the frame (176 bytes, the same stack offsets 80 and 96) is made and freed by hand.
REX_HOOK_RAW(sub_83618E40) {
  const uint32_t user = ctx.r5.u32;
  const uint32_t second = pes18::SecondTableFor(ctx.r3.u32);
  if (user < 4 || user >= 8 || !second) {
    __imp__sub_83618E40(ctx, base);
    return;
  }
  const uint32_t out = ctx.r4.u32;
  const uint32_t slot = second + (user - 4) * 4;
  const uint32_t old_sp = ctx.r1.u32;
  const uint32_t sp = old_sp - 176;
  REX_STORE_U32(sp, old_sp);
  ctx.r1.u64 = sp;
  auto add_ref = [&](uint32_t obj) {
    uint32_t* w = reinterpret_cast<uint32_t*>(REX_RAW_ADDR(obj + 4));
    for (;;) {
      const uint32_t was = *w;
      if (REX_GUEST_CAS_C(obj + 4, w, was, __builtin_bswap32(__builtin_bswap32(was) + 1)))
        break;
    }
    REX_GUEST_LWSYNC();
  };
  REX_STORE_U32_C(out, 0);
  uint32_t obj = REX_LOAD_U32(slot);
  REX_STORE_U32(sp + 80, obj);
  if (obj) {
    ctx.r3.u64 = obj;
    {
      const uint32_t fn = REX_LOAD_U32(REX_LOAD_U32(obj) + 20);  // vf5: still connected (1)
      REX_CALL_INDIRECT_FUNC(fn);
    }
    if (ctx.r3.u32 == 1) {
      obj = REX_LOAD_U32(sp + 80);
      add_ref(obj);
      REX_STORE_U32_C(out, obj);
      ctx.r3.u64 = 0;
      ctx.r1.u64 = old_sp;
      return;
    }
    ctx.r3.u64 = REX_LOAD_U32(sp + 80);
    __imp__sub_83600640(ctx, base);  // release
    REX_STORE_U32_C(slot, 0);
  }
  ctx.r5.u64 = sp + 96;
  ctx.r4.u64 = 1;
  ctx.r3.u64 = user;
  __imp__sub_8339EFA8(ctx, base);  // the capabilities of the user (pad type 1)
  if (ctx.r3.u32 != 0) {
    ctx.r3.u64 = 4;
    ctx.r1.u64 = old_sp;
    return;
  }
  ctx.r6.u64 = second - 16;  // the game passes its table (r31); the callee does not read it
  ctx.r5.u64 = sp + 96;
  ctx.r4.u64 = user;
  ctx.r3.u64 = sp + 80;
  __imp__sub_83619C88(ctx, base);  // make the pad of the user
  obj = REX_LOAD_U32(sp + 80);
  if (obj) {
    REX_STORE_U32_C(out, obj);
    add_ref(obj);
    REX_STORE_U32_C(slot, REX_LOAD_U32(sp + 80));
  }
  ctx.r1.u64 = old_sp;
}

// ---- eight players: the button mapping of users 4-7 ----

// The input layer's setup (sub_825BBE58) gives each user's logical pad its mapping text (0x82016070: the 52 logical
// buttons the menus and the match ask for, from the pad's own) in a loop over users 0-3. A user without one keeps the raw
// 18-button pad and no logical button of theirs is ever pressed, in the menus or in the match. The same call, the same
// text, for users 4-7: the manager ([0x83DDDC04]) has as many pads as the descriptor's count.

// PES18-NX (2026-12-22, the user): a sideways Joy-Con's face buttons differ in the menus (right confirms, bottom goes back) and in a
// match (bottom passes, left shoots, top a through ball, right a lofted pass). The game reads them apart: the menus logical
// buttons 35 / 36 (back, confirm) and 19 / 22, the match, through each player's Command Configuration, the raw set, 0 shoot, 1 low
// pass, 2 lofted pass, 3 through ball. The driver gives the menus' (right A, bottom B, top X, left Y); for these users the
// text's first four entries take the match's places. The setter (sub_836125E0) locks, and the pad takes the text up on its next
// update, so it can change while the game runs (a Joy-Con taken, put back or swapped for another controller).
REXCVAR_DEFINE_INT32(pes18_test_sideways_users, 0, "PES18/Input",
                     "Test: these users (bits 0-7: users 1-8) have the match face buttons of a sideways Joy-Con (0: only real "
                     "ones); the bits above, a number: only from that many seconds after start");
REXCVAR_DEFINE_INT32(pes18_test_position_users, 0, "PES18/Input",
                     "Test: these users (bits 0-7: users 1-8) have the match face buttons by place, as input_play_by_position gives "
                     "a full controller on the Switch");
REXCVAR_DEFINE_INT32(pes18_test_lose_user_at, 0, "PES18/Input",
                     "Test: user 5's controller is there, and gone for five seconds from this many seconds after the start");
#line 672  // pgo_keep_lines

namespace {
constexpr uint32_t kMapText = 0x82016070u, kMapLength = 396;
constexpr char kMapFaces[] = "B0B14B1B12B2B13B3B15";      // X, A, B, Y
constexpr char kMapSideways[] = "B0B15B1B13B2B12B3B14";   // left, bottom, right, top
static_assert(sizeof(kMapFaces) == sizeof(kMapSideways));
uint32_t g_sideways_text = 0;                 // guest memory: the game's text with the four turned
std::atomic<uint32_t> g_sideways_applied{0};  // the users that have it

void SetPadMap(PPCContext& ctx, uint8_t* base, uint32_t user, uint32_t text) {
  const uint32_t manager = REX_LOAD_U32(0x83DDDC04u);
  const PPCContext saved = ctx;
  const uint32_t sp = saved.r1.u32 - 160;
  REX_STORE_U32(sp, saved.r1.u32);
  REX_STORE_U32(sp + 96, user);
  REX_STORE_U32(sp + 104, text);
  REX_STORE_U32(sp + 108, kMapLength);
  ctx.r1.u64 = sp;
  ctx.r3.u64 = manager;
  ctx.r4.u64 = sp + 96;
  ctx.r5.u64 = sp + 104;
  const uint32_t fn = REX_LOAD_U32(REX_LOAD_U32(manager) + 116);  // sub_836125E0
  REX_CALL_INDIRECT_FUNC(fn);
  ctx = saved;
}

// PES18-NX (2026-12-26, the user's yes): the game pauses when a controller of users 1-4 goes; for 5-8 nothing happened. It also pauses when a
// user's mapping is set anew in play (as for a pad that came back), so user 1 gets the text they have, once, when one of 5-8 is lost.
void PauseForLostController(PPCContext& ctx, uint8_t* base) {
  static uint32_t had = 0;
  uint32_t now = rex::input::switchpad::g_present_users.load(std::memory_order_relaxed);
  if (const int32_t t = REXCVAR_GET(pes18_test_lose_user_at)) [[unlikely]] {  // user 5 has a controller but for five seconds from t
    static const auto t0 = std::chrono::steady_clock::now();
    const auto s = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count();
    now |= s >= t && s < t + 5 ? 0u : 16u;
  }
  const uint32_t lost = had & ~now & 0xF0u;
  had = now;
  if (!lost) [[likely]]
    return;
  const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  const bool live = rex::input::switchpad::PlayLive(ms);
  REXLOG_INFO("[pes18 players] the controllers of users {:08b} are gone (bit 0: user 1){}", lost, live ? ": the match is paused" : "");
  if (live && REX_LOAD_U32(0x83DDDC04u))
    SetPadMap(ctx, base, 0, (g_sideways_applied.load(std::memory_order_relaxed) & 1) ? g_sideways_text : kMapText);
}

#line 698  // pgo_keep_lines
// Each frame, on the game's own thread: a user who took or left a sideways Joy-Con gets the other text.
void UpdateSidewaysMaps(PPCContext& ctx, uint8_t* base) {
  PauseForLostController(ctx, base);
  pes18::PromptsTextsFrame(ctx, base);
#line 700  // pgo_keep_lines
  uint32_t test = uint32_t(REXCVAR_GET(pes18_test_sideways_users));
  if (test >> 8) [[unlikely]] {
    static const auto t0 = std::chrono::steady_clock::now();
    if (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(test >> 8))
      test = 0;
  }
  const uint32_t want = (rex::input::switchpad::g_sideways_users.load(std::memory_order_relaxed) |
                         rex::input::switchpad::g_position_users.load(std::memory_order_relaxed) |
                         uint32_t(REXCVAR_GET(pes18_test_position_users)) | test) &
                        0xFFu;
#line 707  // pgo_keep_lines
  const uint32_t have = g_sideways_applied.load(std::memory_order_relaxed);
  if (want == have) [[likely]]
    return;
  if (!g_sideways_text) {
    const char* text = reinterpret_cast<const char*>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(kMapText));
    static bool refused = false;
    if (refused || !REX_LOAD_U32(0x83DDDC04u))
      return;
    if (std::memcmp(text, kMapFaces, sizeof(kMapFaces) - 1) != 0 || text[kMapLength - 1] == 0 || text[kMapLength] != 0) {
      refused = true;
      REXLOG_WARN("[pes18 players] the button mapping's text is not this build's: sideways Joy-Cons keep the menus' face buttons");
      return;
    }
    const uint32_t copy = REX_KERNEL_MEMORY()->SystemHeapAlloc(kMapLength + 4);
    if (!copy)
      return;
    char* to = reinterpret_cast<char*>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(copy));
    std::memcpy(to, text, kMapLength + 1);
    std::memcpy(to, kMapSideways, sizeof(kMapSideways) - 1);
    g_sideways_text = copy;
  }
  const int32_t players = std::clamp<int32_t>(REXCVAR_GET(pes18_local_players), 4, 8);
  for (uint32_t user = 0; user < uint32_t(players); ++user)
    if (((want ^ have) >> user) & 1)
      SetPadMap(ctx, base, user, ((want >> user) & 1) ? g_sideways_text : kMapText);
  g_sideways_applied.store(want, std::memory_order_relaxed);
  pes18::PromptsMatchByPlace(base, want & 1);  // the help texts are player 1's
  REXLOG_INFO("[pes18 players] match face buttons by place: users {:08b} (bit 0: user 1)", want);
#line 734  // pgo_keep_lines
}
}  // namespace

// The users whose match face buttons are turned now (bit n: user n + 1); pes18_select_sides.inc.
static uint32_t Pes18SidewaysMapped() { return g_sideways_applied.load(std::memory_order_relaxed); }
// Those of them with a sideways Joy-Con (the others are full controllers by place, input_play_by_position).
static uint32_t Pes18SinglesNow() {
  return rex::input::switchpad::g_sideways_users.load(std::memory_order_relaxed) | (uint32_t(REXCVAR_GET(pes18_test_sideways_users)) & 0xFFu);
}
#line 739  // pgo_keep_lines

REX_EXTERN(__imp__sub_825BBE58);
REX_HOOK_RAW(sub_825BBE58) {
  __imp__sub_825BBE58(ctx, base);
  g_sideways_applied.store(0, std::memory_order_relaxed);  // every user has the game's text again
  const int32_t players = REXCVAR_GET(pes18_local_players);
  const uint32_t manager = REX_LOAD_U32(0x83DDDC04u);
  if (players <= 4 || players > 8 || !manager)
    return;
  constexpr uint32_t kText = 0x82016070u, kLength = 396;
  if (REX_LOAD_U8(kText + kLength - 1) == 0 || REX_LOAD_U8(kText + kLength) != 0) {
    REXLOG_WARN("[pes18 players] the button mapping's text is not this build's: users 5-8 left without buttons");
    return;
  }
  const PPCContext saved = ctx;
  const uint32_t sp = saved.r1.u32 - 160;
  REX_STORE_U32(sp, saved.r1.u32);
  for (uint32_t user = 4; user < uint32_t(players); ++user) {
    REX_STORE_U32(sp + 96, user);
    REX_STORE_U32(sp + 104, kText);
    REX_STORE_U32(sp + 108, kLength);
    ctx.r1.u64 = sp;
    ctx.r3.u64 = manager;
    ctx.r4.u64 = sp + 96;
    ctx.r5.u64 = sp + 104;
    const uint32_t fn = REX_LOAD_U32(REX_LOAD_U32(manager) + 116);  // sub_836125E0
    REX_CALL_INDIRECT_FUNC(fn);
  }
  ctx = saved;
  REXLOG_INFO("[pes18 players] users 5-{} have the button mapping", players);
}

// ---- eight players: users 4-7 in the match setup's side table ----

REX_EXTERN(__imp__sub_8327FE60);
REX_EXTERN(__imp__sub_82BBE068);
REX_EXTERN(__imp__sub_82FDDD88);
REX_EXTERN(__imp__sub_831CB940);

namespace {
// Users 4-7 into the match engine's side table (0x36545 in its object: 24 entries, 0 unassigned, 1 HOME, 2 AWAY; a
// colour byte at +0x24 and the controller at +0x48 from each entry), after each guest function that fills users 0-3:
// sub_8327FE60 (the match setup's default), sub_82BBE068 (the side-select screen's rows applied) and sub_82FDDD88. Each
// user 4-7 with a side in pes18_extra_players_sides and a connected controller (sub_8339EFA8, as the pad lookup asks)
// gets that side, the colour byte of a user already on that side (else the table's 32) and itself as the controller.
// The table: [sub_831CB940() + 52] + 0x36545 / 0x36569 / 0x36595 (r19 + 0x36518 + 45 / 69 / 117 in sub_8327FE60).
void Pes18AssignExtraUsers(PPCContext& ctx, uint8_t* base, const char* after) {
  static int logged = 0;
  const bool log = logged++ < 24;
  static const std::vector<int> sides = [] {
    std::vector<int> v;
    const std::string list = REXCVAR_GET(pes18_extra_players_sides);
    size_t at = 0;
    while (at < list.size() && v.size() < 4) {
      const size_t comma = list.find(',', at);
      v.push_back(std::atoi(list.substr(at, comma == std::string::npos ? std::string::npos : comma - at).c_str()));
      at = comma == std::string::npos ? list.size() : comma + 1;
    }
    return v;
  }();
  if (sides.empty() || REXCVAR_GET(pes18_local_players) <= 4) {
    if (log)
      REXLOG_INFO("[pes18 players] after {}: no extra sides", after);
    return;
  }
  const PPCContext saved = ctx;
  __imp__sub_831CB940(ctx, base);
  const uint32_t holder = ctx.r3.u32;
  const uint32_t obj = holder ? REX_LOAD_U32(holder + 52) : 0;
  if (!obj) {
    ctx = saved;
    if (log)
      REXLOG_INFO("[pes18 players] after {}: no match object", after);
    return;
  }
  const uint32_t side_at = obj + 0x36545, colour_at = obj + 0x36569, ctrl_at = obj + 0x36595;
  const uint32_t old_sp = ctx.r1.u32;
  const uint32_t sp = old_sp - 128;
  REX_STORE_U32(sp, old_sp);
  int given = 0;
  uint32_t caps[4] = {9, 9, 9, 9};
  for (uint32_t user = 4; user < 8 && user - 4 < sides.size(); ++user) {
    const int side = sides[user - 4];
    if (side != 1 && side != 2)
      continue;
    ctx.r1.u64 = sp;
    ctx.r5.u64 = sp + 96;
    ctx.r4.u64 = 1;
    ctx.r3.u64 = user;
    __imp__sub_8339EFA8(ctx, base);  // the user's capabilities (pad type 1): 0 when connected
    caps[user - 4] = ctx.r3.u32;
    if (ctx.r3.u32 != 0)
      continue;
    uint8_t colour = 32;
    for (uint32_t u = 0; u < 4; ++u)
      if (REX_LOAD_U8(side_at + u) == side) {
        colour = REX_LOAD_U8(colour_at + u);
        break;
      }
    REX_STORE_U8_C(side_at + user, uint8_t(side));
    REX_STORE_U8_C(colour_at + user, colour);
    REX_STORE_U8_C(ctrl_at + user, uint8_t(user));
    ++given;
  }
  if (log)
    REXLOG_INFO("[pes18 players] after {}: {} of users 5-8 given sides ({}); capabilities {} {} {} {}; sides 1-8 now "
                "{} {} {} {} {} {} {} {}", after, given, REXCVAR_GET(pes18_extra_players_sides), caps[0], caps[1],
                caps[2], caps[3], REX_LOAD_U8(side_at), REX_LOAD_U8(side_at + 1), REX_LOAD_U8(side_at + 2),
                REX_LOAD_U8(side_at + 3), REX_LOAD_U8(side_at + 4), REX_LOAD_U8(side_at + 5), REX_LOAD_U8(side_at + 6),
                REX_LOAD_U8(side_at + 7));
  ctx = saved;
}
}  // namespace

REX_HOOK_RAW(sub_8327FE60) {
  __imp__sub_8327FE60(ctx, base);
  Pes18AssignExtraUsers(ctx, base, "sub_8327FE60");
}
REX_HOOK_RAW(sub_82FDDD88) {
  __imp__sub_82FDDD88(ctx, base);
  Pes18AssignExtraUsers(ctx, base, "sub_82FDDD88");
}

// Eight players: the Select Sides screen's rows 5-8, their sides into the match, and the eight-pad test driver.
#include "pes18_select_sides.inc"

#ifdef _WIN32
// PES18-NX (2026-12-25, pes18_diag_screen_readers; render/draw.cpp): the detector's PC side and its report.
#include "renut_engine/gpu/render/pes18_screen_readers.h"
namespace renut::gpu {
void Pes18ArmScreenReaders(uint32_t physical, uint32_t bytes, uint32_t width, uint32_t height, bool kept) {
  static bool started = false;
  if (!started) {
    started = true;
    std::thread([] {
      SymInitialize(GetCurrentProcess(), nullptr, TRUE);
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        REXLOG_INFO("[pes18 screen] images armed {}, pages first read {}, first written {}",
                    pes18_screen::g_armed.load(), pes18_screen::g_reads.load(), pes18_screen::g_writes.load());
        pes18_screen::Report([](const pes18_screen::Hit& h, uint32_t n) {
          auto name = [](uint64_t ip) {
            alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256] = {};
            auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
            s->SizeOfStruct = sizeof(SYMBOL_INFO);
            s->MaxNameLen = 255;
            DWORD64 off = 0;
            return ip && SymFromAddr(GetCurrentProcess(), ip, &off, s) ? std::string(s->Name) : std::string(ip ? "?" : "-");
          };
          REXLOG_INFO("[pes18 screen] {} {} pages of {}x{} images (first {:08X}, thread {}): {} < {} < {} < {}",
                      h.write ? "WRITE" : "READ", n, h.w, h.h, h.guest, h.thread, name(h.ip[0]), name(h.ip[1]),
                      name(h.ip[2]), name(h.ip[3]));
        });
      }
    }).detach();
  }
  if (!kept) {
    pes18_screen::Disarm(physical, bytes);
    return;
  }
  pes18_screen::Arm(REX_KERNEL_MEMORY()->virtual_membase(), REX_KERNEL_MEMORY()->physical_membase(), physical, bytes, width,
                    height);
  static bool tested = false;
  if (!tested) {
    tested = true;
    REXLOG_INFO("[pes18 screen] self-test: {} of 4 views' reads seen",
                pes18_screen::SelfTest(REX_KERNEL_MEMORY()->virtual_membase(), REX_KERNEL_MEMORY()->physical_membase(), physical,
                                       width, height));
  }
}
}  // namespace renut::gpu
#endif

#ifdef _WIN32
// PES18-NX (2026-12-25, pes18_diag_tick_sites; PC only): where the game reads its time base, how often, and how even the
// steps between two reads at one place are. PES 2018 moves by elapsed time: a place read once a frame whose steps jitter
// while the pictures are shown evenly moves the players unevenly though no frame is lost.
#include <cmath>
#include <map>
REXCVAR_DEFINE_INT32(pes18_diag_tick_sites, 0, "PES18", "Diagnostic, PC only: from this second on, 60 s of the guest's "
                     "time base reads by caller, those read once a frame with their steps (\"[pes18 ticks]\"). 0: off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
namespace rex::chrono {
extern __declspec(dllimport) std::atomic<void (*)(uint64_t)> g_pes18_tick_probe;
}
namespace {
struct TickSite {
  uint64_t n = 0, last = 0;
  std::vector<float> steps;  // ms
};
struct TickKey {
  uint32_t thread;
  std::array<void*, 6> ip;
  bool operator<(const TickKey& o) const { return std::tie(thread, ip) < std::tie(o.thread, o.ip); }
};
std::mutex g_tick_mutex;
std::map<TickKey, TickSite> g_tick_sites;
void TickProbe(uint64_t ticks) {
  static thread_local bool inside = false;
  if (inside)
    return;
  inside = true;
  TickKey k{GetCurrentThreadId(), {}};
  void* ip[10] = {};
  RtlCaptureStackBackTrace(2, 6, ip, nullptr);
  std::copy(ip, ip + 6, k.ip.begin());
  {
    std::lock_guard<std::mutex> lock(g_tick_mutex);
    TickSite& s = g_tick_sites[k];
    // The first read of each frame at this place: 5 ms or more after the last such one.
    const double ms = double(ticks - s.last) * 1000.0 / double(rex::chrono::Clock::guest_tick_frequency());
    if (!s.last || ms >= 5.0) {
      if (s.last && s.steps.size() < 20000)
        s.steps.push_back(float(ms));
      s.last = ticks;
    }
    ++s.n;
  }
  inside = false;
}
}  // namespace
#else
void Pes18StartTickSites() {}
#endif
#ifdef _WIN32
extern std::atomic<uint32_t> g_pes18_game_interval;  // (d3d/hooks/state.cpp)
#include "renut_engine/perf/frame_stats.h"
#include "pes18_frame_probe.h"
void Pes18StartTickSites() {
  pes18_probe::Start();
  const int from = REXCVAR_GET(pes18_diag_tick_sites);
  if (from <= 0)
    return;
  std::thread([from] {
    std::this_thread::sleep_for(std::chrono::seconds(from));
    SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    rex::chrono::g_pes18_tick_probe.store(&TickProbe);
    std::this_thread::sleep_for(std::chrono::seconds(60));
    rex::chrono::g_pes18_tick_probe.store(nullptr);
    std::this_thread::sleep_for(std::chrono::seconds(1));
    std::lock_guard<std::mutex> lock(g_tick_mutex);
    REXLOG_INFO("[pes18 ticks] {} places in 60 s; those read in 20-130 frames a second:", g_tick_sites.size());
    for (auto& [k, s] : g_tick_sites) {
      if (s.steps.size() < 1200 || s.steps.size() > 7800)
        continue;
      std::vector<float> v = s.steps;
      std::sort(v.begin(), v.end());
      auto at = [&](double q) { return v[size_t(q * double(v.size() - 1))]; };
      std::string names;
      for (void* ip : k.ip) {
        alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256] = {};
        auto* i = reinterpret_cast<SYMBOL_INFO*>(buf);
        i->SizeOfStruct = sizeof(SYMBOL_INFO);
        i->MaxNameLen = 255;
        DWORD64 off = 0;
        names += ip && SymFromAddr(GetCurrentProcess(), DWORD64(ip), &off, i) ? std::string(i->Name).substr(0, 40) + " < "
                                                                              : std::string("? < ");
      }
      std::string thread = std::to_string(k.thread);
      if (const HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, k.thread)) {
        PWSTR w = nullptr;
        if (SUCCEEDED(GetThreadDescription(h, &w)) && w) {
          thread += ' ';
          for (const wchar_t* c = w; *c && thread.size() < 26; ++c)
            thread += char(*c);
          LocalFree(w);
        }
        CloseHandle(h);
      }
      REXLOG_INFO("[pes18 ticks] thread {} {:.1f}/s step ms 1/10/50/90/99th {:.2f} {:.2f} {:.2f} {:.2f} {:.2f}: {}", thread,
                  double(s.n) / 60.0, at(0.01), at(0.1), at(0.5), at(0.9), at(0.99), names);
    }
  }).detach();
}
#endif
#line 1015  // pgo_keep_lines
