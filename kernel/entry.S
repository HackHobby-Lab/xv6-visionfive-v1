        # VisionFive V1 (JH7100) port.
        #
        # OpenSBI runs in machine mode and U-Boot in supervisor mode.
        # U-Boot loads this image at 0x80200000 and jumps here with
        # "go 0x80200000": supervisor mode, paging off, on the boot hart.
        # kernel.ld places this code at 0x80200000.
.section .text
.global _entry
_entry:
        # U-Boot keeps the id of the hart it is running on in tp.
        # remember it: the PLIC has separate registers for each hart.
        mv s1, tp

        # no interrupts until the kernel installs its own handlers.
        csrw sie, zero
        csrci sstatus, 2

        # the image is a raw binary, so nothing has zeroed .bss for us.
        la a0, _bss_start
        la a1, _bss_end
1:
        bgeu a0, a1, 2f
        sd zero, 0(a0)
        addi a0, a0, 8
        j 1b
2:
        # the hart U-Boot started us on is xv6's cpu 0,
        # whatever its hardware id is.
        li tp, 0

        # set up a stack for C: the first 4096-byte slot of stack0.
        la sp, stack0
        li a0, 4096
        add sp, sp, a0

        # jump to start() in start.c, passing the hardware hart id.
        mv a0, s1
        call start
spin:
        j spin

        # a hart started later with the SBI hart-start call (see
        # start_other_harts() in start.c) begins here: supervisor mode,
        # paging off, a0 = its hardware hart id, a1 = the cpu number
        # xv6 has given it.
.global _entry_secondary
_entry_secondary:
        csrw sie, zero
        csrci sstatus, 2

        # cpuid() reads tp.
        mv tp, a1

        # sp = stack0 + ((cpu + 1) * 4096)
        la sp, stack0
        li t0, 4096
        addi t1, a1, 1
        mul t0, t0, t1
        add sp, sp, t0

        call start_secondary
spin2:
        j spin2
