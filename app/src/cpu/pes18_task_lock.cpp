// PES18-NX (2026-12-12) - the title screen's rare stop "Call to invalid or unregistered function" (lr 831BDD10): a race
// in the game's online task manager, made reachable by the PC/Switch timing (about 1 run in 12 on PC, more under
// RenderDoc). The banjo-nx pool lock's form (src/cpu/banjo_pool_lock.cpp).
//
// THE GAME
//   A singleton manager ([0x83E1E640], vtable 0x82226EAC; made by sub_831BE4A0, ended by sub_831BE400) holds one task
//   at +8:
//     vf1 sub_831BE358 (the network code's thread, sub_831C33F0): create a task (sub_831BE278: one of three classes,
//                      vtables 0x82226E8C / 0x82226E78 / 0x82226EB8), start it, count++ , lwsync, this[8] = task.
//                      The caller keeps the task at its own +116 too.
//     vf0 sub_831BDCE0 (the main thread, every frame: sub_825BA1F0 -> sub_825BF370):
//                      p = this[8]; if (p && p->vf2()) { if (count-- == 0) p->vf0(); this[8] = 0; }
//   The network code, once it sees the task done, deletes it itself (sub_831C33F0 at 831C385C / 831C39B8:
//   task->vf1(1), the deleting destructor: sub_831BDC80 / sub_831BDAF8 / sub_831BE150), with no lock (the guard around
//   it, sub_825B43B8 / 43D8, swaps a thread-local slot) and without clearing the manager's +8.
//
// WHAT HAPPENS
//   main reads this[8] while the network thread deletes the task: the main thread calls vf2 through a vtable being
//   torn down (the base class's 0x82274970, slot 2 empty: "target 00000000") or already freed (a heap address as the
//   vtable). Caller chain logged (the SDK's bad-call back chain): 825BF3A8 825BA20C 82436278 82436868; r31 = the
//   manager, r9 = its vtable.
//
// THE FIX
//   vf0 and the three deleting destructors run under one host recursive mutex (vf0 may delete the task itself: the
//   same thread re-enters). A destructor that finds the manager still holding its task clears the manager's +8 first,
//   as the main thread's release would have: main then sees no task instead of a dead one. Same guest code and order
//   otherwise. Off with pes18_task_lock = false (A/B).

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <atomic>
#include <cstring>
#include <mutex>

REXCVAR_DEFINE_BOOL(pes18_task_lock, true, "PES18/Fixes",
                    "Serialize the online task manager's per-frame check (sub_831BDCE0) with the network code's delete "
                    "of the task (its deleting destructors): fixes the rare title-screen stop at lr 831BDD10")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
constexpr uint32_t kManagerGlobal = 0x83E1E640;

std::recursive_mutex& TaskMutex() {
  static std::recursive_mutex m;
  return m;
}

uint32_t LoadBE(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  return __builtin_bswap32(v);
}

void StoreBE(uint8_t* base, uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(base + a, &v, 4);
}

// The network thread deletes a task the manager still holds: the manager lets go of it first.
void ForgetIfHeld(uint8_t* base, uint32_t task) {
  const uint32_t manager = LoadBE(base, kManagerGlobal);
  if (!manager || LoadBE(base, manager + 8) != task) return;
  StoreBE(base, manager + 8, 0);
  static std::atomic<uint32_t> logged{0};
  if (logged.fetch_add(1) < 8)
    REXLOG_INFO("[pes18_task_lock] task {:08X} deleted while the manager {:08X} held it: the manager's +8 cleared "
                "(the title screen's stop at lr 831BDD10 before)", task, manager);
}
}  // namespace

REX_EXTERN(__imp__sub_831BDCE0);
REX_HOOK_RAW(sub_831BDCE0) {
  if (!REXCVAR_GET(pes18_task_lock)) {
    __imp__sub_831BDCE0(ctx, base);
    return;
  }
  std::lock_guard<std::recursive_mutex> lock(TaskMutex());
  __imp__sub_831BDCE0(ctx, base);
}

#define PES18_TASK_DELETE_HOOK(sub)                     \
  REX_EXTERN(__imp__##sub);                             \
  REX_HOOK_RAW(sub) {                                   \
    if (!REXCVAR_GET(pes18_task_lock)) {                \
      __imp__##sub(ctx, base);                          \
      return;                                           \
    }                                                   \
    std::lock_guard<std::recursive_mutex> lock(TaskMutex()); \
    if (ctx.r4.u32 & 1) ForgetIfHeld(base, ctx.r3.u32); \
    __imp__##sub(ctx, base);                            \
  }

PES18_TASK_DELETE_HOOK(sub_831BDC80)
PES18_TASK_DELETE_HOOK(sub_831BDAF8)
PES18_TASK_DELETE_HOOK(sub_831BE150)
