# xv6 on the StarFive VisionFive V1 (JH7100)

[xv6](https://github.com/mit-pdos/xv6-riscv) is MIT's small Unix-like teaching
operating system for RISC-V. Upstream it runs only on QEMU's `virt` machine.
This fork runs it on real hardware: the StarFive VisionFive V1 single-board
computer (JH7100 SoC, two SiFive U74 cores, 8 GB of RAM).

It boots from the board's factory U-Boot to a shell on the serial console, runs
on both cores, keeps its file system on the SD card, and passes xv6's own test
suite on the board.

```
VisionFive #fatload mmc 0:f 0x80200000 xv6.bin
2084912 bytes read in 486 ms (4.1 MiB/s)
VisionFive #go 0x80200000
## Starting application at 0x80200000 ...

xv6 kernel is booting

disk: file system on the SD card, partition "xv6fs" at sector 217122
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

Need to get the board itself running first? See the
[VisionFive V1 revival kit](https://github.com/HackHobby-Lab/visionfive-v1-revival):
Ubuntu, serial console and SD card fixes, step by step.

## Status

| Works | Not yet |
|---|---|
| Boot from U-Boot in supervisor mode | More than 128 MB of the board's RAM |
| Both CPU cores | SD card initialization (the driver relies on U-Boot having set the card up) |
| File system on the SD card, surviving a reset | |
| Serial console, input and output, interrupt driven | |
| Timer interrupts through OpenSBI | |
| Processes, pipes, file system; `usertests -q` passes on two cores with the file system on the card | |
| Ctrl-R resets the board | |

## What differs from QEMU

| Area | Upstream (QEMU virt) | This port |
|---|---|---|
| Entry | Machine mode at `0x80000000` | Supervisor mode at `0x80200000`, started by U-Boot's `go`; clears its own `.bss` |
| Machine-mode setup | Done by xv6's `start()` | Already done by OpenSBI |
| Timer | `stimecmp` (sstc extension) | SBI `set_timer` call; the U74 has no sstc. 6.25 MHz timebase |
| Console | 8-bit 16550 at `0x10000000`, IRQ 10 | DesignWare APB UART at `0x12440000`, 32-bit registers 4 bytes apart, IRQ 73; baud rate left as U-Boot set it; busy-detect interrupt handled |
| PLIC | Sources below 32, hart = cpu id | 133 sources, enable bits cleared first; per-hart registers chosen by the hardware hart id |
| Hart id | Read from `mhartid` | Taken from `tp`, where U-Boot leaves it (U-Boot does not always run on hart 0) |
| Page tables | Hardware sets accessed/dirty bits | Kernel sets `PTE_A` and `PTE_D`; the U74 faults instead of setting them |
| Disk | virtio block device | SD card: a polling driver for the DesignWare MMC controller (`sd.c`), and a search of the card's GPT for a partition named `xv6fs` (`disk.c`). Without one, a RAM disk linked into the kernel (`ramdisk.c`, `fsimg.S`) |
| Reset | none | Ctrl-R on the console drives GPIO 63, the board's reset line |
| CPUs | Every hart starts at the entry point | U-Boot starts the kernel on one hart, which becomes cpu 0; the kernel starts the other with the SBI hart-start (HSM) call, and it joins as cpu 1 |

New files: `kernel/sbi.c`, `kernel/sd.c`, `kernel/disk.c`, `kernel/ramdisk.c`,
`kernel/fsimg.S`, `kernel/reset.c`.
Removed: `kernel/virtio_disk.c`, `kernel/virtio.h`.
To see every change: `git diff riscv visionfive-v1`.

Two of these cost the most time and may help anyone bringing up other code on
this board:

- **U-Boot does not always run on hart 0.** Which hart it runs on varies from
  boot to boot (hart 1 in the log above). The PLIC has separate enable and
  claim registers per hart, so enabling the UART interrupt for hart 0 can give a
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

## Booting in one step from Linux

Typing at the U-Boot prompt every time gets old. With two small additions,
`sudo xv6-boot` on the board reboots it straight into xv6, once; the next
reset boots Linux again.

1. Give the card an `xv6fs` partition (next section). The hook keeps a
   one-shot flag in that partition's last sector, past the file system.
2. Add the two lines of [`visionfive/uEnv-xv6.txt`](visionfive/uEnv-xv6.txt)
   to U-Boot's `boot/uEnv.txt` on the card's `uEnv` partition, replacing its
   `bootcmd` line. Keep a copy of the original file first. The hook reads
   the flag sector; if it is set, it clears it and starts `xv6.bin`,
   otherwise the normal boot carries on.
3. Install [`visionfive/xv6-boot`](visionfive/xv6-boot) as
   `/usr/local/bin/xv6-boot`.

`sudo xv6-boot kernel/kernel.bin` also installs a freshly built kernel
before rebooting. The flag is cleared before xv6 starts, so a kernel that
fails to boot cannot leave the board stuck: reset it and Linux comes back.
The snippet names partition 12; change the number if your `xv6fs` partition
is a different one.

## Keeping the file system on the SD card

As built, the kernel carries its file system in RAM and loses changes at
reset. To make it persistent, give the card a partition named `xv6fs` of at
least 2 MB and write `fs.img` into it. The kernel looks for that name in the
card's GPT at boot and uses the partition if it is there.

Ubuntu's VisionFive image has no free space, but its partition 12 (`CIDATA`,
4 MB) holds only sample cloud-init files. From Ubuntu on the board:

    sudo dd if=/dev/mmcblk0p12 of=cidata-backup.img bs=1M     # keep a copy
    sudo sgdisk -c 12:xv6fs /dev/mmcblk0
    sudo dd if=fs.img of=/dev/mmcblk0p12 bs=1M conv=fsync

xv6 then reports `disk: file system on the SD card` at boot. Writing `fs.img`
again resets the file system to its initial contents.

The driver does not initialize the card. It relies on U-Boot having done so
to load the kernel, and uses single-block transfers through the controller's
FIFO, polled, without DMA.

Tested with the board's factory firmware: OpenSBI 1.0 and
U-Boot 2022.04-rc2-VisionFive.

## Ideas for next steps

- Initialize the SD card in the driver, so it no longer depends on U-Boot.
- Multi-block transfers and DMA for the SD driver.
- Use more of the 8 GB.

## Credits and licence

xv6 is by Frans Kaashoek, Robert Morris, Russ Cox and contributors at MIT;
see [`README`](README) and [`LICENSE`](LICENSE). This port keeps the same MIT
licence.

The VisionFive V1 port was developed and tested on a real board, with AI
assistance.
