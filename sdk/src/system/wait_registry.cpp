// blur-nx (2026-11-14): see rex/system/wait_registry.h.
#include <rex/platform.h>
#include <rex/system/wait_registry.h>

#include <algorithm>
#line 5  // pgo_keep_lines
#include <chrono>
#include <cstdio>
#include <mutex>
#line 6  // pgo_keep_lines

#include <rex/system/xthread.h>
#line 7  // pgo_keep_lines
#include <rex/thread.h>

#if REX_PLATFORM_SWITCH
#include <switch.h>
#endif

namespace {
// mua2-nx (2026-12-08): who the waiter or setter is: libnx's handle on the Switch (the stall dumps name threads by
// it), the OS thread id elsewhere (the log's [tNNN]).
uint32_t HostThreadId() {
#if REX_PLATFORM_SWITCH
  return threadGetCurHandle();
#else
  return rex::thread::current_thread_system_id();
#endif
}
}  // namespace

namespace rex::system::waitreg {

std::atomic<bool> g_on{false};
std::atomic<bool> g_reads_on{false};
std::atomic<bool> g_objects_on{false};  // port 592

void TurnOn(bool waits, bool reads) {
  if (waits) g_on.store(true, std::memory_order_relaxed);
  if (reads) g_reads_on.store(true, std::memory_order_relaxed);
}

namespace {

constexpr size_t kSlots = 256;
constexpr size_t kSignals = 4096;  // a power of two
constexpr int kProbes = 4;

// One per guest thread that has blocked; seq is a sequence lock (odd while the owner writes the fields).
struct Slot {
  std::atomic<uint32_t> owner{0};  // 1: a live thread has it
  std::atomic<uint32_t> seq{0};
  std::atomic<uint32_t> host_thread{0};
  std::atomic<uint32_t> handle{0};
  std::atomic<uint32_t> object_type{0};
  std::atomic<uint32_t> count{0};
  std::atomic<uint32_t> kind{0};
  std::atomic<int64_t> timeout_ms{0};
  std::atomic<uint64_t> since_ns{0};  // 0: not blocked
  std::atomic<uint32_t> guest[5] = {};  // port 167: WaitGuestCallers
  std::atomic<uint32_t> object_guest{0};  // port 592: NoteObject
  std::atomic<const void*> object_host{nullptr};
  std::atomic<uint32_t> kthread{0};  // port 592: the slot's thread's KTHREAD (while it owns the slot)
};
Slot g_slots[kSlots];

struct Signal {
  std::atomic<uint32_t> handle{0};
  std::atomic<uint32_t> sets{0};
  std::atomic<uint32_t> resets{0};
  std::atomic<uint64_t> last_set_ns{0};
  std::atomic<uint64_t> last_reset_ns{0};
  std::atomic<uint32_t> last_setter{0};  // mua2-nx (2026-12-08): HostThreadId() of the last set
  std::atomic<uint32_t> last_set_lr{0};      // Port 678 (prototype-nx, 2026-11-28): the guest LR of the last set / release
  std::atomic<uint32_t> last_set_thread{0};  // and its host thread (Switch: libnx's handle)
};
Signal g_signals[kSignals];

std::atomic<uint64_t> g_file_reads{0};
std::atomic<uint64_t> g_file_read_bytes{0};

// The thread's slot, given back when the thread exits.
struct ThreadSlot {
  int index = -1;  // -1: not claimed yet, -2: none free
  ~ThreadSlot() {
    if (index >= 0) {
      Slot& s = g_slots[index];
      const uint32_t q = s.seq.load(std::memory_order_relaxed);
      s.seq.store(q + 1, std::memory_order_relaxed);
      std::atomic_thread_fence(std::memory_order_release);
      s.since_ns.store(0, std::memory_order_relaxed);
      s.kthread.store(0, std::memory_order_relaxed);  // port 592
      s.seq.store(q + 2, std::memory_order_release);
      s.owner.store(0, std::memory_order_release);
    }
  }
};
thread_local ThreadSlot t_slot;

Slot* MySlot() {
  if (t_slot.index == -1) {
    t_slot.index = -2;
    for (size_t i = 0; i < kSlots; i++) {
      uint32_t expected = 0;
      if (g_slots[i].owner.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
        t_slot.index = int(i);
        g_slots[i].host_thread.store(HostThreadId(), std::memory_order_relaxed);
        break;
      }
    }
  }
  return t_slot.index >= 0 ? &g_slots[t_slot.index] : nullptr;
}

Signal& SignalOf(uint32_t handle) {
  const size_t home = size_t((handle * 0x9E3779B1u) >> 20) & (kSignals - 1);
  for (int i = 0; i < kProbes; i++) {
    Signal& e = g_signals[(home + size_t(i)) & (kSignals - 1)];
    uint32_t cur = e.handle.load(std::memory_order_relaxed);
    if (cur == handle) return e;
    if (cur == 0 && e.handle.compare_exchange_strong(cur, handle, std::memory_order_relaxed)) return e;
    if (cur == handle) return e;  // another thread claimed it for the same handle
  }
  // Every probe taken by other handles: the home entry starts over for this one (its history is lost).
  Signal& e = g_signals[home];
  e.handle.store(handle, std::memory_order_relaxed);
  e.sets.store(0, std::memory_order_relaxed);
  e.resets.store(0, std::memory_order_relaxed);
  e.last_set_ns.store(0, std::memory_order_relaxed);
  e.last_reset_ns.store(0, std::memory_order_relaxed);
  return e;
}

}  // namespace

uint64_t NowNs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

void BeginSlow(uint32_t handle, uint32_t object_type, uint32_t count, uint32_t kind, int64_t timeout_ms) {
  Slot* s = MySlot();
  if (s == nullptr) return;
  const uint32_t q = s->seq.load(std::memory_order_relaxed);
  s->seq.store(q + 1, std::memory_order_relaxed);
  std::atomic_thread_fence(std::memory_order_release);
  s->handle.store(handle, std::memory_order_relaxed);
  s->object_type.store(object_type, std::memory_order_relaxed);
  s->count.store(count, std::memory_order_relaxed);
  s->kind.store(kind, std::memory_order_relaxed);
  s->timeout_ms.store(timeout_ms, std::memory_order_relaxed);
  uint32_t guest[5] = {};
  WaitGuestCallers(guest);  // port 167
  for (int i = 0; i < 5; ++i)
    s->guest[i].store(guest[i], std::memory_order_relaxed);
  s->object_guest.store(0, std::memory_order_relaxed);  // port 592: NoteObject sets them after
  s->object_host.store(nullptr, std::memory_order_relaxed);
  const uint64_t now = NowNs();
  s->since_ns.store(now != 0 ? now : 1, std::memory_order_relaxed);
  s->seq.store(q + 2, std::memory_order_release);
}

// PES18-NX (2026-12-25): the long waits kept for DescribeLong (see the header).
namespace {
struct LongWait {
  char thread[20], what[56];
  uint32_t handle, type, guest[5], set_lr, setter;
  int64_t timeout_ms;
  uint64_t since, end;
};
LongWait g_long[128];
uint32_t g_long_count = 0;
std::mutex g_long_mutex;
std::atomic<uint64_t> g_long_ns{0};
struct NamedThread {
  std::atomic<uint32_t> host{0};
  char name[20];
};
NamedThread g_names[128];  // the threads that had a long wait, for the setters' names

void KeepLong(const Slot& s, const char* what, uint64_t since) {
  const uint64_t now = NowNs();
  if (now - since < g_long_ns.load(std::memory_order_relaxed)) return;
  LongWait w{};
  if (XThread* t = XThread::IsInThread() ? XThread::GetCurrentThread() : nullptr; t && t->thread()) std::snprintf(w.thread, sizeof(w.thread), "%s", t->thread()->name().c_str());
  else std::snprintf(w.thread, sizeof(w.thread), "host %u", HostThreadId());
  w.since = since;
  w.end = now;
  if (what) {
    std::snprintf(w.what, sizeof(w.what), "%s", what);
    WaitGuestCallers(w.guest);
  } else {
    w.handle = s.handle.load(std::memory_order_relaxed);
    w.type = s.object_type.load(std::memory_order_relaxed);
    w.timeout_ms = s.timeout_ms.load(std::memory_order_relaxed);
    for (int i = 0; i < 5; ++i) w.guest[i] = s.guest[i].load(std::memory_order_relaxed);
    const SignalView v = FindSignal(w.handle);
    if (v.seen && v.last_set_ns >= since) {
      w.set_lr = v.last_set_lr;
      w.setter = v.last_setter;
    }
  }
  const uint32_t host = HostThreadId();
  std::lock_guard lock(g_long_mutex);
  for (NamedThread& n : g_names) {
    if (n.host.load(std::memory_order_relaxed) == 0) {
      std::snprintf(n.name, sizeof(n.name), "%s", w.thread);
      n.host.store(host, std::memory_order_relaxed);
    }
    if (n.host.load(std::memory_order_relaxed) == host) break;
  }
  g_long[g_long_count++ % 128] = w;
}
}  // namespace

void SetLongWaits(uint32_t min_ms) { g_long_ns.store(uint64_t(min_ms) * 1000000ull, std::memory_order_relaxed); }

void NoteLong(const char* what, uint64_t since_ns) {
  if (g_long_ns.load(std::memory_order_relaxed) != 0) KeepLong(g_slots[0], what, since_ns);
}

std::string DescribeLong(uint64_t from_ns, uint64_t to_ns) {
  std::string out;
  char part[256];
  std::lock_guard lock(g_long_mutex);
  const uint32_t n = std::min<uint32_t>(g_long_count, 128);
  for (uint32_t i = g_long_count - n; i != g_long_count; ++i) {
    const LongWait& w = g_long[i % 128];
    if (w.end < from_ns || w.end > to_ns) continue;
    if (w.end - std::max(w.since, from_ns) < (to_ns - from_ns) / 3) continue;
    const char* setter = "?";
    for (const NamedThread& t : g_names)
      if (w.setter != 0 && t.host.load(std::memory_order_relaxed) == w.setter) setter = t.name;
    std::snprintf(part, sizeof(part), " | %s: %.0f ms to %.0f ms before the end, %s", w.thread, double(w.end - w.since) * 1e-6,
                  double(to_ns - w.end) * 1e-6, w.what[0] ? w.what : "");
    out += part;
    if (!w.what[0]) {
      std::snprintf(part, sizeof(part), "object %08X type %u%s, set by %s (%u) lr %08X", w.handle, w.type,
                    w.timeout_ms >= 0 ? " timed" : "", setter, w.setter, w.set_lr);
      out += part;
    }
    std::snprintf(part, sizeof(part), ", from %08X %08X %08X %08X %08X", w.guest[0], w.guest[1], w.guest[2], w.guest[3], w.guest[4]);
    out += part;
  }
  return out;
}

#line 157  // pgo_keep_lines
void EndSlow() {
  if (t_slot.index < 0) return;
  Slot& s = g_slots[t_slot.index];
  if (s.since_ns.load(std::memory_order_relaxed) == 0) return;
  if (g_long_ns.load(std::memory_order_relaxed) != 0) [[unlikely]] KeepLong(s, nullptr, s.since_ns.load(std::memory_order_relaxed));
#line 161  // pgo_keep_lines
  const uint32_t q = s.seq.load(std::memory_order_relaxed);
  s.seq.store(q + 1, std::memory_order_relaxed);
  std::atomic_thread_fence(std::memory_order_release);
  s.since_ns.store(0, std::memory_order_relaxed);
  s.seq.store(q + 2, std::memory_order_release);
}

void NoteSignalSlow(uint32_t handle, uint32_t kind) {
  Signal& e = SignalOf(handle);
  const uint64_t now = NowNs();
  if (kind == kReset) {
    e.last_reset_ns.store(now, std::memory_order_relaxed);
    e.resets.fetch_add(1, std::memory_order_relaxed);
  } else {
    e.last_set_ns.store(now, std::memory_order_relaxed);
    e.last_setter.store(HostThreadId(), std::memory_order_relaxed);
    e.sets.fetch_add(1, std::memory_order_relaxed);
    uint32_t callers[5] = {};
    WaitGuestCallers(callers);
    e.last_set_lr.store(callers[0], std::memory_order_relaxed);
#if defined(__SWITCH__)
    e.last_set_thread.store(threadGetCurHandle(), std::memory_order_relaxed);
#endif
  }
}

// Port 592 (Theft4-NX U45): after BeginSlow on the same thread; nothing when Begin found no slot.
void NoteObjectSlow(uint32_t object_guest, const void* object_host, uint32_t own_kthread) {
  if (t_slot.index < 0) return;
  Slot& s = g_slots[t_slot.index];
  const uint32_t q = s.seq.load(std::memory_order_relaxed);
  s.seq.store(q + 1, std::memory_order_relaxed);
  std::atomic_thread_fence(std::memory_order_release);
  s.object_guest.store(object_guest, std::memory_order_relaxed);
  s.object_host.store(object_host, std::memory_order_relaxed);
  if (own_kthread != 0) s.kthread.store(own_kthread, std::memory_order_relaxed);
  s.seq.store(q + 2, std::memory_order_release);
}

uint32_t HostThreadOfKthread(uint32_t kthread) {
  if (kthread == 0) return 0;
  for (Slot& s : g_slots)
    if (s.owner.load(std::memory_order_acquire) != 0 && s.kthread.load(std::memory_order_relaxed) == kthread)
      return s.host_thread.load(std::memory_order_relaxed);
  return 0;
}

CritSecView ReadCriticalSection(uint32_t object_guest, const void* object_host) {
  CritSecView v;
  // The words end 28 bytes past the header; the header's page is mapped (the wait read it), the next one may not be.
  if (object_guest == 0 || object_host == nullptr || (object_guest & 0xFFFu) > 0x1000u - 28u) return v;
  const auto* p = static_cast<const volatile uint8_t*>(object_host);
  const auto be32 = [p](size_t at) {
    return uint32_t(p[at]) << 24 | uint32_t(p[at + 1]) << 16 | uint32_t(p[at + 2]) << 8 | uint32_t(p[at + 3]);
  };
  v.read = true;
  v.lock_count = int32_t(be32(16));
  v.recursion = int32_t(be32(20));
  v.owner = be32(24);
  v.fits = v.lock_count >= 0 && v.recursion >= 1 && v.recursion < 0x10000 && v.owner != 0;
  return v;
}

void NoteFileReadSlow(uint64_t bytes) {
  g_file_reads.fetch_add(1, std::memory_order_relaxed);
  g_file_read_bytes.fetch_add(bytes, std::memory_order_relaxed);
}

size_t CopyWaits(WaitView* out, size_t max) {
  size_t n = 0;
  for (size_t i = 0; i < kSlots && n < max; i++) {
    Slot& s = g_slots[i];
    if (s.owner.load(std::memory_order_acquire) == 0) continue;
    for (int attempt = 0; attempt < 3; attempt++) {
      const uint32_t q1 = s.seq.load(std::memory_order_acquire);
      if (q1 & 1) continue;
      WaitView v;
      v.host_thread = s.host_thread.load(std::memory_order_relaxed);
      v.handle = s.handle.load(std::memory_order_relaxed);
      v.object_type = s.object_type.load(std::memory_order_relaxed);
      v.count = s.count.load(std::memory_order_relaxed);
      v.kind = s.kind.load(std::memory_order_relaxed);
      v.timeout_ms = s.timeout_ms.load(std::memory_order_relaxed);
      v.since_ns = s.since_ns.load(std::memory_order_relaxed);
      for (int k = 0; k < 5; ++k)
        v.guest[k] = s.guest[k].load(std::memory_order_relaxed);  // port 167
      v.object_guest = s.object_guest.load(std::memory_order_relaxed);  // port 592
      v.object_host = s.object_host.load(std::memory_order_relaxed);
      std::atomic_thread_fence(std::memory_order_acquire);
      if (s.seq.load(std::memory_order_relaxed) != q1) continue;
      if (v.since_ns != 0) out[n++] = v;
      break;
    }
  }
  return n;
}

SignalView FindSignal(uint32_t handle) {
  SignalView v;
  if (handle == 0) return v;
  const size_t home = size_t((handle * 0x9E3779B1u) >> 20) & (kSignals - 1);
  for (int i = 0; i < kProbes; i++) {
    Signal& e = g_signals[(home + size_t(i)) & (kSignals - 1)];
    if (e.handle.load(std::memory_order_relaxed) != handle) continue;
    v.seen = true;
    v.sets = e.sets.load(std::memory_order_relaxed);
    v.resets = e.resets.load(std::memory_order_relaxed);
    v.last_set_ns = e.last_set_ns.load(std::memory_order_relaxed);
    v.last_reset_ns = e.last_reset_ns.load(std::memory_order_relaxed);
    v.last_setter = e.last_setter.load(std::memory_order_relaxed);
    v.last_set_lr = e.last_set_lr.load(std::memory_order_relaxed);
    v.last_set_thread = e.last_set_thread.load(std::memory_order_relaxed);
    break;
  }
  return v;
}

uint64_t FileReads() { return g_file_reads.load(std::memory_order_relaxed); }
uint64_t FileReadBytes() { return g_file_read_bytes.load(std::memory_order_relaxed); }

}  // namespace rex::system::waitreg
