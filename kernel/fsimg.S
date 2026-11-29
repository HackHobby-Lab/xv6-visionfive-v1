        # the file system image, linked into the kernel's data
        # so that ramdisk.c can use it as the disk.
.section .data
.global fsimg_start
.global fsimg_end
.balign 4096
fsimg_start:
.incbin "fs.img"
fsimg_end:
