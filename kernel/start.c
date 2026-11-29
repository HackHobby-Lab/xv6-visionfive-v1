#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

void main();
void timerinit();

// entry.S needs one stack per CPU.
__attribute__((aligned(16))) char stack0[4096 * NCPU];

// the hardware hart id of each xv6 cpu. the JH7100 has harts 0 and 1,
// and U-Boot runs on hart 1, so cpu 0 is hart 1 and cpu 1 is hart 0.
// only the PLIC, which has per-hart registers, and the SBI
// hart-start call need the hardware ids.
int hartid[NCPU];

void _entry_secondary(); // entry.S

// entry.S jumps here in supervisor mode on stack0.
//
// On the VisionFive V1 the machine-mode setup that xv6 does under
// qemu (delegation, PMP, mret into supervisor mode) has already been
// done by OpenSBI, so all that is left is supervisor-level state.
void
start(uint64 hart)
{
  hartid[0] = (hart < NHART) ? hart : 0;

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

// _entry_secondary in entry.S jumps here, in supervisor mode,
// on a hart started by start_other_harts().
void
start_secondary(uint64 hart, uint64 cpu)
{
  w_satp(0);
  w_sie(r_sie() | SIE_SEIE | SIE_STIE);
  hartid[cpu] = hart;
  timerinit();
  main();
}

// ask OpenSBI to start every hart other than the one we booted on.
// they wait in main() until cpu 0 has finished initializing.
void
start_other_harts(void)
{
  int cpu = 1;

  for (int hart = 0; hart < NHART && cpu < NCPU; hart++) {
    if (hart == hartid[0])
      continue;
    long err = sbi_hart_start(hart, (uint64)_entry_secondary, cpu);
    if (err == 0)
      cpu++;
    else
      printk("hart %d did not start (sbi error %ld)\n", hart, err);
  }
}

// ask for the very first timer interrupt.
// the U74 core has no sstc extension (no stimecmp register),
// so timer interrupts are requested from OpenSBI instead.
void
timerinit()
{
  sbi_set_timer(r_time() + TIMER_INTERVAL);
}
