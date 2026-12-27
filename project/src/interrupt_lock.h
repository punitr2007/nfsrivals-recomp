// Follows the generated header in the precompiled header of the modules (CMakeLists.txt).
//
// The engine turns interrupts off while it changes a list of jobs, so that nothing else on the console's core comes in between.
// Here every guest thread has a thread of the host, and turning interrupts off stops none of them. A compare-and-swap alone
// does not notice an entry that was taken out and put back in the meantime, and jobs get lost. So only one thread at a
// time can have its interrupts off. RivalsiOS (github.com/ibuhs/RivalsiOS) found this out first.
#pragma once

#include <mutex>

namespace rivals {
inline std::mutex interrupt_mutex;
inline thread_local bool are_interrupts_off = false;

inline void SwitchInterrupts(bool off) {
  if (off == are_interrupts_off) {
    return;
  }
  if (off) {
    interrupt_mutex.lock();
  }
  are_interrupts_off = off;
  if (!off) {
    interrupt_mutex.unlock();
  }
}
}  // namespace rivals

#undef REX_ENTER_GLOBAL_LOCK
#define REX_ENTER_GLOBAL_LOCK() (ctx.msr &= ~static_cast<u32>(0x8000), ::rivals::SwitchInterrupts(true))
#undef REX_LEAVE_GLOBAL_LOCK
#define REX_LEAVE_GLOBAL_LOCK() ::rivals::SwitchInterrupts(false)
