//
// calls into the machine-mode firmware (OpenSBI) through the
// RISC-V Supervisor Binary Interface.
//

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

#define SBI_EXT_TIME 0x54494D45 // "TIME"
#define SBI_TIME_SET_TIMER 0

static long
sbi_ecall(long eid, long fid, long arg0)
{
  register long a0 asm("a0") = arg0;
  register long a1 asm("a1") = 0;
  register long a6 asm("a6") = fid;
  register long a7 asm("a7") = eid;
  asm volatile("ecall" : "+r"(a0), "+r"(a1) : "r"(a6), "r"(a7) : "memory");
  return a0;
}

// program the next supervisor timer interrupt for when the time
// counter reaches t. this also clears a pending timer interrupt.
void
sbi_set_timer(uint64 t)
{
  sbi_ecall(SBI_EXT_TIME, SBI_TIME_SET_TIMER, t);
}
