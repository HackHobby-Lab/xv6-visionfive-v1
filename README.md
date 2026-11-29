# xv6 on the StarFive VisionFive V1 (JH7100)

[xv6](https://github.com/mit-pdos/xv6-riscv) is MIT's small Unix-like teaching
operating system for RISC-V. Upstream it runs only on QEMU's `virt` machine.
This fork runs it on real hardware: the StarFive VisionFive V1 single-board
computer (JH7100 SoC, two SiFive U74 cores, 8 GB of RAM).

It boots from the board's factory U-Boot to a shell on the serial console, runs
on both cores, and passes xv6's own test suite on the board.

```
VisionFive #fatload mmc 0:f 0x80200000 xv6.bin
2084912 bytes read in 486 ms (4.1 MiB/s)
VisionFive #go 0x80200000
## Starting application at 0x80200000 ...

xv6 kernel is booting

ramdisk: 2000 blocks at 0x0000000080209000
cpu 0 is hart 1
cpu 1 is hart 0, starting
init: starting sh
$ echo hello from xv6 on VisionFive
hello from xv6 on VisionFive
$ cat README | wc
48 336 2441
$ usertests -q
usertests starting
test copyin: OK
...
test unlinkcwd: OK
ALL TESTS PASSED
```

The port lives on the `visionfive-v1` branch. The original xv6 README is
unchanged in [`README`](README).

## Status

| Works | Not yet |
|---|---|
| Boot from U-Boot in supervisor mode | Persistent storage (the file system is in RAM) |
| Both CPU cores | More than 128 MB of the board's RAM |
| Serial console, input and output, interrupt driven | |
| Timer interrupts through OpenSBI | |
| Processes, pipes, file system; `usertests -q` passes on two cores | |
| Ctrl-R resets the board | |

## What differs from QEMU

| Area | Upstream (QEMU virt) | This port |
|---|---|---|
| Entry | Machine mode at `0x80000000` | Supervisor mode at `0x80200000`, started by U-Boot's `go`; clears its own `.bss` |
| Machine-mode setup | Done by xv6's `start()` | Already done by OpenSBI |
| Timer | `stimecmp` (sstc extension) | SBI `set_timer` call; the U74 has no sstc. 6.25 MHz timebase |
| Console | 8-bit 16550 at `0x10000000`, IRQ 10 | DesignWare APB UART at `0x12440000`, 32-bit registers 4 bytes apart, IRQ 73; baud rate left as U-Boot set it; busy-detect interrupt handled |
| PLIC | Sources below 32, hart = cpu id | 133 sources, enable bits cleared first; per-hart registers chosen by the hardware hart id |
| Hart id | Read from `mhartid` | Taken from `tp`, where U-Boot leaves it (U-Boot runs on hart 1 on this board) |
| Page tables | Hardware sets accessed/dirty bits | Kernel sets `PTE_A` and `PTE_D`; the U74 faults instead of setting them |
| Disk | virtio block device | RAM disk: `fs.img` is linked into the kernel (`fsimg.S`, `ramdisk.c`) |
| Reset | none | Ctrl-R on the console drives GPIO 63, the board's reset line |
| CPUs | Every hart starts at the entry point | U-Boot starts the kernel on hart 1; the kernel starts hart 0 with the SBI hart-start (HSM) call, and it joins as cpu 1 |

New files: `kernel/sbi.c`, `kernel/ramdisk.c`, `kernel/fsimg.S`, `kernel/reset.c`.
Removed: `kernel/virtio_disk.c`, `kernel/virtio.h`.
To see every change: `git diff riscv visionfive-v1`.

Two of these cost the most time and may help anyone bringing up other code on
this board:

- **U-Boot runs on hart 1, not hart 0.** The PLIC has separate enable and
  claim registers per hart, so enabling the UART interrupt for hart 0 gives a
  kernel that prints with polling but hangs on its first interrupt-driven
  write. U-Boot leaves its hart id in `tp`.
- **The U74 does not set accessed/dirty bits.** A page-table entry without
  `PTE_A` (and `PTE_D` for writes) faults forever.

## Building

On the board itself (Ubuntu 22.04, `sudo apt install build-essential`), or
with any riscv64 cross toolchain:

    make kernel/kernel.bin

This builds the user programs, `fs.img`, and a raw kernel image that
contains the file system.

## Booting

1. Copy `kernel/kernel.bin` to a FAT partition on the SD card as `xv6.bin`.
   With Ubuntu's image that is the EFI partition, mounted at `/boot/efi`
   (partition 15, which U-Boot calls `0:f`).
2. Connect a 3.3 V serial adapter to the 40-pin header: GND to pin 6, the
   adapter's RX to pin 8, its TX to pin 10. 115200 baud, 8N1.
3. Get to the U-Boot prompt. The factory U-Boot's two-second autoboot does
   not stop on a key press; with Ubuntu on the card, press `c` at the GRUB
   menu and type `exit`, which drops back to `VisionFive #`.
4. Load and start the kernel:

       fatload mmc 0:f 0x80200000 xv6.bin
       go 0x80200000

Press Ctrl-R to reset the board; it then boots whatever is on the card.

Tested with the board's factory firmware: OpenSBI 1.0 and
U-Boot 2022.04-rc2-VisionFive.

## Ideas for next steps

- An SD card driver for the board's DesignWare MMC controller, so the file
  system survives a reset.
- Use more of the 8 GB.

## Credits and licence

xv6 is by Frans Kaashoek, Robert Morris, Russ Cox and contributors at MIT;
see [`README`](README) and [`LICENSE`](LICENSE). This port keeps the same MIT
licence.

The VisionFive V1 port was developed and tested on a real board, with AI
assistance.
