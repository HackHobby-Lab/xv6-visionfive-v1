#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

//
// the riscv Platform Level Interrupt Controller (PLIC).
//

extern int boot_hartid; // start.c

void
plicinit(void)
{
  // set desired IRQ priorities non-zero (otherwise disabled).
  *(volatile uint32 *)(PLIC + UART0_IRQ * 4) = 1;

  printk("plic: running on hart %d\n", boot_hartid);
}

void
plicinithart(void)
{
  int hart = boot_hartid;
  volatile uint32 *enable = (volatile uint32 *)PLIC_SENABLE(hart);

  // the enable bits are an array of 32-bit words, one bit per
  // interrupt source. clear whatever the boot loader left enabled,
  // then enable only the uart for this hart's S-mode.
  for (int i = 0; i <= PLIC_NDEV / 32; i++)
    enable[i] = 0;
  enable[UART0_IRQ / 32] = 1 << (UART0_IRQ % 32);

  // set this hart's S-mode priority threshold to 0.
  *(volatile uint32 *)PLIC_SPRIORITY(hart) = 0;
}

// ask the PLIC what interrupt we should serve.
int
plic_claim(void)
{
  int hart = boot_hartid;
  int irq = *(volatile uint32 *)PLIC_SCLAIM(hart);
  return irq;
}

// tell the PLIC we've served this IRQ.
void
plic_complete(int irq)
{
  int hart = boot_hartid;
  *(volatile uint32 *)PLIC_SCLAIM(hart) = irq;
}
