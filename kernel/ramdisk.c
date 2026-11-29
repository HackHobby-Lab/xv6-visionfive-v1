//
// RAM disk: the file system image built by mkfs is linked into the
// kernel (see fsimg.S) and used as the disk. it replaces the virtio
// disk that xv6 uses under qemu. writes last until the next reboot.
//

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"

extern uchar fsimg_start[]; // fsimg.S
extern uchar fsimg_end[];

void
ramdisk_init(void)
{
  printk("disk: file system in RAM (%d blocks), lost at reset\n", (int)((fsimg_end - fsimg_start) / BSIZE));
}

// read or write one block. the copy is immediate, so unlike a real
// disk driver there is nothing to sleep for and no interrupt.
void
ramdisk_rw(struct buf *b, int write)
{
  uint64 off = (uint64)b->blockno * BSIZE;

  if (off + BSIZE > (uint64)(fsimg_end - fsimg_start))
    panic("ramdisk_rw: blockno");

  if (write)
    memmove(fsimg_start + off, b->data, BSIZE);
  else
    memmove(b->data, fsimg_start + off, BSIZE);
}
