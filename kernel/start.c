#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

void main();
void timerinit();

// entry.S needs one stack per CPU.
__attribute__((aligned(16))) char stack0[4096 * NCPU];

// the hardware id of the hart the kernel runs on (the JH7100 has
// harts 0 and 1). xv6 itself always calls it cpu 0; only the PLIC,
// which has per-hart registers, needs the real id.
int boot_hartid;

// entry.S jumps here in supervisor mode on stack0.
//
// On the VisionFive V1 the machine-mode setup that xv6 does under
// qemu (delegation, PMP, mret into supervisor mode) has already been
// done by OpenSBI, so all that is left is supervisor-level state.
void
start(uint64 hartid)
{
  boot_hartid = (hartid < 2) ? hartid : 0;

  // disable paging for now.
  w_satp(0);

  // allow external and timer interrupts once sstatus.SIE is set.
  w_sie(r_sie() | SIE_SEIE | SIE_STIE);

  // keep the CPU's id in its tp register, for cpuid().
  w_tp(0);

  // ask for clock interrupts.
  timerinit();

  main();
}

// ask for the very first timer interrupt.
// the U74 core has no sstc extension (no stimecmp register),
// so timer interrupts are requested from OpenSBI instead.
void
timerinit()
{
  sbi_set_timer(r_time() + TIMER_INTERVAL);
}
