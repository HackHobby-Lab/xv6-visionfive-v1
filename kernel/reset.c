//
// reset the board. GPIO 63 is wired to the power controller's reset
// input (the device tree's "gpio-restart" node); driving it high
// restarts the whole board, which lands back in the boot loader.
//

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

// each GPIO has an output-value and an output-enable selector.
#define GPIO_DOUT_CFG(n) (GPIO + 0x50 + (n) * 8) // 0: drive low, 1: drive high
#define GPIO_DOEN_CFG(n) (GPIO + 0x54 + (n) * 8) // 0: output enabled
#define RESET_GPIO 63

void
board_reset(void)
{
  printk("\nresetting the board\n");
  *(volatile uint32 *)GPIO_DOUT_CFG(RESET_GPIO) = 1;
  *(volatile uint32 *)GPIO_DOEN_CFG(RESET_GPIO) = 0;
  for (;;)
    ;
}
