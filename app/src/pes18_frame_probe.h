// PES18-NX (2026-12-25, pes18_diag_frame_probe; PC only): which guest functions run in the frames where the game's own
// threads work longest. The console's sampler takes ~14 samples a second a thread, too few for one frame of 60 ms; what
// the game computes is the same on the PC, so its heavy frames show here as a spike of the main thread's running time.
// About 1000 samples a second of the main thread, the JobGraph workers and the GD thread: the instruction and the return
// addresses on the stack. Nothing is allocated or locked while a thread is suspended. Included by pes18_players.cpp.
#pragma once
#include <dbghelp.h>
#include <timeapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#pragma comment(lib, "winmm.lib")
REXCVAR_DEFINE_INT32(pes18_diag_frame_probe, 0, "PES18", "Diagnostic, PC only: from this second on, the frames in which the "
                     "game's main thread worked longest, with the functions running (\"[pes18 probe]\", each 60 s). 0: off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
namespace pes18_probe {
struct Sample {
  uint8_t thread;  // 0 main, 1 a worker, 2 GD
  uint64_t ip[7];
};
struct Thread {
  HANDLE handle;
  DWORD id;
  uint8_t kind;
  uint64_t stack_end;
  std::string name;
};
inline uint64_t g_text = 0, g_text_end = 0, g_ntdll = 0, g_ntdll_end = 0, g_w32u = 0, g_w32u_end = 0;
inline void ModuleRange(const wchar_t* name, uint64_t& from, uint64_t& to) {
  const HMODULE m = GetModuleHandleW(name);
  if (!m)
    return;
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(m) + dos->e_lfanew);
  from = uint64_t(m);
  to = from + nt->OptionalHeader.SizeOfImage;
}
inline bool AfterCall(uint64_t a) {
  if (a < g_text + 0x1010 || a >= g_text_end - 16)
    return false;
  MEMORY_BASIC_INFORMATION mi;
  static thread_local uint64_t lo = 0, hi = 0;
  if (a < lo + 8 || a >= hi) {
    if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || !(mi.Protect & 0xF0))
      return false;
    lo = uint64_t(mi.BaseAddress);
    hi = lo + mi.RegionSize;
    if (a < lo + 8)
      return false;
  }
  const auto* p = reinterpret_cast<const uint8_t*>(a);
  return p[-5] == 0xE8 || (p[-2] == 0xFF && (p[-1] & 0xF8) == 0xD0) || (p[-3] == 0xFF && (p[-2] & 0xF8) == 0x50) ||
         (p[-6] == 0xFF && ((p[-5] & 0xF8) == 0x90 || p[-5] == 0x15));
}
inline std::string Name(uint64_t a) {
  static std::unordered_map<uint64_t, std::string> names;
  auto [it, fresh] = names.try_emplace(a);
  if (fresh) {
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256] = {};
    auto* i = reinterpret_cast<SYMBOL_INFO*>(buf);
    i->SizeOfStruct = sizeof(SYMBOL_INFO);
    i->MaxNameLen = 255;
    DWORD64 off = 0;
    it->second = SymFromAddr(GetCurrentProcess(), a, &off, i) ? std::string(i->Name).substr(0, 48) : std::string("?");
  }
  return it->second;
}
struct Frame {
  double at = 0, ms = 0;
  float busy[3] = {};
  std::vector<Sample> samples;
};
inline void Run(int from) {
  std::this_thread::sleep_for(std::chrono::seconds(from));
  timeBeginPeriod(1);
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
  ModuleRange(nullptr, g_text, g_text_end);
  ModuleRange(L"ntdll.dll", g_ntdll, g_ntdll_end);
  ModuleRange(L"win32u.dll", g_w32u, g_w32u_end);
  SymInitialize(GetCurrentProcess(), nullptr, TRUE);
  std::vector<Thread> threads;
  {
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 e{sizeof(e)};
    for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e)) {
      if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId())
        continue;
      const HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, e.th32ThreadID);
      PWSTR w = nullptr;
      if (!h || FAILED(GetThreadDescription(h, &w)) || !w)
        continue;
      std::string n;
      for (const wchar_t* c = w; *c; ++c)
        n += char(*c);
      LocalFree(w);
      const int kind = n.rfind("Main XThread", 0) == 0 ? 0 : n.rfind("JobGraph", 0) == 0 ? 1 : n.rfind("GD::CMD", 0) == 0 ? 2 : -1;
      if (kind >= 0)
        threads.push_back({h, e.th32ThreadID, uint8_t(kind), 0, n});
      else
        CloseHandle(h);
    }
    CloseHandle(snap);
  }
  for (const Thread& t : threads)
    REXLOG_INFO("[pes18 probe] thread {} \"{}\" kind {}", t.id, t.name, t.kind);
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  auto minute = start, last = start, frame_start = start;
  uint64_t frame_number = ::renut::frame_stats::GameFrames();
  Frame now;
  std::vector<Frame> top, longest;  // by the main thread's work; by the frame's length
  std::vector<float> busy_main, busy_gd;
  std::map<std::string, double> base;  // ms a function was on the main thread's stack, all frames
  double base_frames = 0;
  std::vector<uint64_t> stack(1024);
  for (;;) {
    Sleep(1);
    const auto t = Clock::now();
    const float dt = std::min(4.0f, float(std::chrono::duration<double, std::milli>(t - last).count()));
    last = t;
    for (Thread& th : threads) {
      CONTEXT c;
      c.ContextFlags = CONTEXT_CONTROL;
      if (SuspendThread(th.handle) == DWORD(-1))
        continue;
      size_t n = 0;
      const bool got = GetThreadContext(th.handle, &c) != 0;
      const bool waits = !got || (c.Rip >= g_ntdll && c.Rip < g_ntdll_end) || (c.Rip >= g_w32u && c.Rip < g_w32u_end);
      if (got && !waits) {
        if (c.Rsp >= th.stack_end || th.stack_end - c.Rsp > 0x1000000) {
          MEMORY_BASIC_INFORMATION mi;
          th.stack_end = VirtualQuery(reinterpret_cast<void*>(c.Rsp), &mi, sizeof(mi)) ? uint64_t(mi.BaseAddress) + mi.RegionSize : 0;
        }
        if (th.stack_end > c.Rsp) {
          n = std::min<size_t>(stack.size(), (th.stack_end - c.Rsp) / 8);
          memcpy(stack.data(), reinterpret_cast<void*>(c.Rsp), n * 8);
        }
      }
      ResumeThread(th.handle);
      if (waits)
        continue;
      now.busy[th.kind] += dt;
      Sample s{th.kind, {c.Rip}};
      for (size_t i = 0, k = 1; i < n && k < 7; ++i)
        if (AfterCall(stack[i]))
          s.ip[k++] = stack[i];
      now.samples.push_back(s);
    }
    const uint64_t f = ::renut::frame_stats::GameFrames();
    if (f == frame_number)
      continue;
    frame_number = f;
    now.ms = std::chrono::duration<double, std::milli>(t - frame_start).count();
    now.at = std::chrono::duration<double>(t - start).count() + from;
    frame_start = t;
    if (::g_pes18_game_interval.load(std::memory_order_relaxed) != 2) {
      busy_main.push_back(now.busy[0]);
      busy_gd.push_back(now.busy[2]);
      if (base_frames < 40000) {
        ++base_frames;
        for (const Sample& s : now.samples) {
          if (s.thread != 0)
            continue;
          std::string seen[7];
          for (int i = 0; i < 7 && s.ip[i]; ++i) {
            seen[i] = Name(s.ip[i] - (i ? 1 : 0));
            if (std::find(seen, seen + i, seen[i]) == seen + i)
              base[seen[i]] += 1.5;
          }
        }
      }
      if (top.size() < 4 || now.busy[0] > top.back().busy[0]) {
        top.push_back(now);
        std::sort(top.begin(), top.end(), [](const Frame& a, const Frame& b) { return a.busy[0] > b.busy[0]; });
        if (top.size() > 4)
          top.pop_back();
      }
      if (now.ms >= 25.0 && (longest.size() < 6 || now.ms > longest.back().ms)) {
        longest.push_back(now);
        std::sort(longest.begin(), longest.end(), [](const Frame& a, const Frame& b) { return a.ms > b.ms; });
        if (longest.size() > 6)
          longest.pop_back();
      }
    }
    now = Frame{};
    if (t - minute < std::chrono::seconds(60) || busy_main.size() < 60)
      continue;
    minute = t;
    auto pct = [](std::vector<float> v, double q) { std::sort(v.begin(), v.end()); return v[size_t(q * double(v.size() - 1))]; };
    REXLOG_INFO("[pes18 probe] {} play frames: the main thread's work ms 50/90/99/99.9th {:.1f} {:.1f} {:.1f} {:.1f}; the GD thread's {:.1f} {:.1f} {:.1f} {:.1f}",
                busy_main.size(), pct(busy_main, .5), pct(busy_main, .9), pct(busy_main, .99), pct(busy_main, .999),
                pct(busy_gd, .5), pct(busy_gd, .9), pct(busy_gd, .99), pct(busy_gd, .999));
    const size_t by_work = top.size();
    top.insert(top.end(), longest.begin(), longest.end());
    longest.clear();
    for (size_t at = 0; at < top.size(); ++at) {
      const Frame& fr = top[at];
      std::map<std::string, double> work;  // the workers', by function on the stack
      std::map<std::string, double> here;
      for (const Sample& s : fr.samples) {
        if (s.thread == 2)
          continue;
        std::string seen[7];
        for (int i = 0; i < 7 && s.ip[i]; ++i) {
          seen[i] = Name(s.ip[i] - (i ? 1 : 0));
          if (std::find(seen, seen + i, seen[i]) == seen + i)
            (s.thread ? work : here)[seen[i]] += 1.5;
        }
      }
      std::vector<std::pair<double, std::string>> over;
      for (const auto& [n, ms] : here)
        over.emplace_back(ms - base[n] / std::max(1.0, base_frames), n);
      std::sort(over.rbegin(), over.rend());
      std::string line;
      for (size_t i = 0; i < over.size() && i < 12; ++i)
        line += fmt::format(" {} +{:.1f}", over[i].second, over[i].first);
      line += "; workers:";
      over.clear();
      for (const auto& [n, ms] : work)
        over.emplace_back(ms, n);
      std::sort(over.rbegin(), over.rend());
      for (size_t i = 0; i < over.size() && i < 8; ++i)
        line += fmt::format(" {} {:.1f}", over[i].second, over[i].first);
      REXLOG_INFO("[pes18 probe] {} at {:.1f} s: frame {:.1f} ms, main {:.1f} workers {:.1f} GD {:.1f} ms; over the usual:{}", at < by_work ? "by work" : "long", fr.at,
                  fr.ms, fr.busy[0], fr.busy[1], fr.busy[2], line);
    }
    top.clear();
    busy_main.clear();
    busy_gd.clear();
    now = Frame{};
    last = frame_start = Clock::now();
  }
}
inline void Start() {
  if (const int from = REXCVAR_GET(pes18_diag_frame_probe); from > 0)
    std::thread(Run, from).detach();
}
}  // namespace pes18_probe
