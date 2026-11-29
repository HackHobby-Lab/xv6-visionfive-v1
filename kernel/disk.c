//
// the disk that holds the file system.
//
// if the SD card has a partition named "xv6fs" (in its GUID partition
// table) that is big enough, the file system lives there and survives
// a reset. otherwise xv6 falls back to the RAM disk linked into the
// kernel, whose contents are lost at reset.
//

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "defs.h"

#define PARTITION "xv6fs"
#define SECTORS_PER_BLOCK (BSIZE / 512)

static uint32 sd_start; // first sector of the partition, or 0 for the RAM disk

void
disk_init(void)
{
  uint32 nsectors = 0;

  if (sd_init()) {
    uint32 first = sd_find_partition(PARTITION, &nsectors);
    if (first != 0 && nsectors >= FSSIZE * SECTORS_PER_BLOCK)
      sd_start = first;
  }

  if (sd_start)
    printk("disk: file system on the SD card, partition \"%s\" at sector %d\n", PARTITION,
           (int)sd_start);
  else
    ramdisk_init();
}

void
disk_rw(struct buf *b, int write)
{
  if (sd_start)
    sd_rw(sd_start + b->blockno * SECTORS_PER_BLOCK, b->data, SECTORS_PER_BLOCK, write);
  else
    ramdisk_rw(b, write);
}
