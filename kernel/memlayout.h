// Physical memory layout

// the StarFive VisionFive V1 (JH7100 SoC) is set up like this,
// according to its device tree:
//
// 02000000 -- CLINT (used by OpenSBI, not by xv6)
// 0C000000 -- PLIC
// 10000000 -- SD card host controller
// 11910000 -- GPIO
// 12440000 -- uart3, the debug console on the 40-pin header
// 80000000 -- start of RAM; OpenSBI lives in the first 512 KB
// 80200000 -- U-Boot loads the kernel here, then jumps here.
// unused RAM after 80200000 (the board has 8 GB).

// the kernel uses physical memory thus:
// 80200000 -- entry.S, then kernel text and data, then the RAM disk
// end -- start of kernel page allocation area
// PHYSTOP -- end RAM used by the kernel

// the console UART (a Synopsys DesignWare 16550 clone) is here
// in physical memory. its registers are 32 bits wide, 4 bytes apart.
#define UART0     0x12440000L
#define UART0_IRQ 73

// number of harts (cores) on the JH7100.
#define NHART 2

// SD card host controller.
#define SDHOST 0x10000000L

// GPIO and pin controller.
#define GPIO 0x11910000L

// the time counter runs at 6.25 MHz (timebase-frequency),
// so this many ticks is a tenth of a second.
#define TIMER_INTERVAL 625000

// core-local interrupt controller (CLINT)
#define CLINT_BASE  0x02000000L
#define CLINT(hart) (CLINT_BASE + (hart) * 4)

// the platform-level interrupt controller (PLIC) is here.
#define PLIC                 0x0c000000L
#define PLIC_NDEV            133 // number of interrupt sources
#define PLIC_PRIORITY        (PLIC + 0x0)
#define PLIC_PENDING         (PLIC + 0x1000)
#define PLIC_SENABLE(hart)   (PLIC + 0x2080 + (hart) * 0x100)
#define PLIC_SPRIORITY(hart) (PLIC + 0x201000 + (hart) * 0x2000)
#define PLIC_SCLAIM(hart)    (PLIC + 0x201004 + (hart) * 0x2000)

// the kernel expects there to be RAM
// for use by the kernel and user pages
// from physical address 0x80200000 to PHYSTOP.
#define KERNBASE 0x80200000L
#define PHYSTOP  (KERNBASE + 128 * 1024 * 1024)

// map the trampoline page to the highest address,
// in both user and kernel space.
#define TRAMPOLINE (MAXVA - PGSIZE)

// map kernel stacks beneath the trampoline,
// each surrounded by invalid guard pages.
#define KSTACK(p) (TRAMPOLINE - ((p) + 1) * 2 * PGSIZE)

// User memory layout.
// Address zero first:
//   text
//   original data and bss
//   fixed-size stack
//   expandable heap
//   ...
//   TRAPFRAME (p->trapframe, used by the trampoline)
//   TRAMPOLINE (the same page as in the kernel)
#define TRAPFRAME (TRAMPOLINE - PGSIZE)
