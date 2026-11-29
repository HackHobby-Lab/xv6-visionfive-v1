//
// SD card driver for the JH7100's Synopsys DesignWare mobile storage
// host controller (the "snps,dw-mshc" node at 0x10000000).
//
// U-Boot has already powered the card, identified it and switched it
// to its fast transfer mode in order to load the kernel, so this
// driver does not initialize the card. it only sends single-block
// read and write commands and moves the data through the controller's
// FIFO by polling, with no DMA and no interrupts.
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

#define Reg(off) ((volatile uint32 *)(SDHOST + (off)))

// controller registers.
#define CTRL    0x00
#define CTRL_FIFO_RESET (1 << 1)
#define CTRL_DMA_RESET  (1 << 2)
#define CTRL_INT_ENABLE (1 << 4)
#define CTRL_DMA_ENABLE (1 << 5)
#define CTRL_USE_IDMAC  (1 << 25)
#define BLKSIZ  0x1c
#define BYTCNT  0x20
#define INTMASK 0x24
#define CMDARG  0x28
#define CMD     0x2c
#define CMD_START        (1U << 31)
#define CMD_USE_HOLD_REG (1 << 29)
#define CMD_PRV_DAT_WAIT (1 << 13) // wait for the previous data transfer
#define CMD_DAT_WRITE    (1 << 10)
#define CMD_DAT_EXPECTED (1 << 9)
#define CMD_RESP_CRC     (1 << 8)
#define CMD_RESP_EXPECTED (1 << 6)
#define RESP0   0x30
#define RINTSTS 0x44 // raw interrupt status; write 1 to clear
#define INT_RESP_ERR  (1 << 1)
#define INT_CMD_DONE  (1 << 2)
#define INT_DATA_OVER (1 << 3)
#define INT_RXDR      (1 << 5)
#define INT_RESP_CRC  (1 << 6)
#define INT_DATA_CRC  (1 << 7)
#define INT_RESP_TMO  (1 << 8)
#define INT_DATA_TMO  (1 << 9)
#define INT_HOST_TMO  (1 << 10)
#define INT_FIFO_RUN  (1 << 11) // under- or overrun
#define INT_START_BIT (1 << 13)
#define INT_END_BIT   (1 << 15)
#define INT_CMD_ERRORS (INT_RESP_ERR | INT_RESP_CRC | INT_RESP_TMO)
#define INT_DATA_ERRORS \
  (INT_DATA_CRC | INT_DATA_TMO | INT_HOST_TMO | INT_FIFO_RUN | INT_START_BIT | INT_END_BIT)
#define STATUS  0x48
#define STATUS_FIFO_EMPTY (1 << 2)
#define STATUS_FIFO_FULL  (1 << 3)
#define STATUS_DATA_BUSY  (1 << 9)
#define STATUS_FIFO_COUNT(s) (((s) >> 17) & 0x1fff)
#define FIFOTH  0x4c
#define VERID   0x6c
#define BMOD    0x80 // internal DMA controller mode

// SD commands.
#define READ_SINGLE_BLOCK 17
#define WRITE_BLOCK       24

#define SECTOR 512
#define SPINS 20000000 // how long to poll before giving up

static struct sleeplock sdlock;
static uint64 fifo; // address of the data FIFO
static int present;

static int
wait_clear(int reg, uint32 bits)
{
  for (int i = 0; i < SPINS; i++)
    if ((*Reg(reg) & bits) == 0)
      return 0;
  return -1;
}

// send a command that transfers one sector, and wait for the card's response.
static int
command(int index, uint32 arg, int write)
{
  if (wait_clear(STATUS, STATUS_DATA_BUSY) < 0)
    return -1;

  *Reg(RINTSTS) = 0xffffffff;
  *Reg(BLKSIZ) = SECTOR;
  *Reg(BYTCNT) = SECTOR;
  *Reg(CMDARG) = arg;
  *Reg(CMD) = CMD_START | CMD_USE_HOLD_REG | CMD_PRV_DAT_WAIT | CMD_DAT_EXPECTED |
              CMD_RESP_CRC | CMD_RESP_EXPECTED | (write ? CMD_DAT_WRITE : 0) | index;

  for (int i = 0; i < SPINS; i++) {
    uint32 st = *Reg(RINTSTS);
    if (st & INT_CMD_ERRORS)
      return -1;
    if (st & INT_CMD_DONE) {
      *Reg(RINTSTS) = INT_CMD_DONE;
      return 0;
    }
  }
  return -1;
}

// read or write one 512-byte sector. returns 0 on success.
static int
sector_rw(uint32 lba, uchar *data, int write)
{
  uint32 *words = (uint32 *)data; // buffers are 4-byte aligned
  int n = 0;                      // words moved so far

  if (command(write ? WRITE_BLOCK : READ_SINGLE_BLOCK, lba, write) < 0)
    return -1;

  for (int i = 0; i < SPINS; i++) {
    uint32 st = *Reg(RINTSTS);
    if (st & INT_DATA_ERRORS)
      return -1;

    if (write) {
      while (n < SECTOR / 4 && (*Reg(STATUS) & STATUS_FIFO_FULL) == 0)
        *(volatile uint32 *)fifo = words[n++];
    } else {
      while (n < SECTOR / 4 && (*Reg(STATUS) & STATUS_FIFO_EMPTY) == 0)
        words[n++] = *(volatile uint32 *)fifo;
      *Reg(RINTSTS) = INT_RXDR;
    }

    if (n == SECTOR / 4 && (st & INT_DATA_OVER)) {
      *Reg(RINTSTS) = INT_DATA_OVER;
      // after a write the card holds the data line busy while it programs.
      return wait_clear(STATUS, STATUS_DATA_BUSY);
    }
  }
  return -1;
}

int
sd_read(uint32 lba, uchar *data)
{
  return sector_rw(lba, data, 0);
}

// read or write n consecutive sectors for the block layer.
// one request at a time; called from process context only.
void
sd_rw(uint32 lba, uchar *data, int n, int write)
{
  acquiresleep(&sdlock);
  for (int i = 0; i < n; i++) {
    // a sector moves through a 32-word FIFO in about a millisecond.
    // keep interrupts off meanwhile so that a timer interrupt cannot
    // take the CPU away half way through.
    push_off();
    int r = sector_rw(lba + i, data + i * SECTOR, write);
    pop_off();
    if (r < 0) {
      printk("sd: %s of sector %d failed, status %x\n", write ? "write" : "read", (int)(lba + i),
             *Reg(RINTSTS));
      panic("sd_rw");
    }
  }
  releasesleep(&sdlock);
}

// take the controller over from U-Boot: no DMA, no interrupts, empty FIFO.
// returns 1 if a card answers a read.
int
sd_init(void)
{
  static uchar sector[SECTOR] __attribute__((aligned(8)));

  initsleeplock(&sdlock, "sd");

  // the FIFO moved in version 2.40a of the controller.
  fifo = SDHOST + (((*Reg(VERID) & 0xffff) >= 0x240a) ? 0x200 : 0x100);

  *Reg(INTMASK) = 0;
  *Reg(BMOD) = 0;
  *Reg(CTRL) = (*Reg(CTRL) & ~(CTRL_INT_ENABLE | CTRL_DMA_ENABLE | CTRL_USE_IDMAC)) |
               CTRL_FIFO_RESET | CTRL_DMA_RESET;
  if (wait_clear(CTRL, CTRL_FIFO_RESET | CTRL_DMA_RESET) < 0) {
    printk("sd: controller did not reset\n");
    return 0;
  }
  *Reg(RINTSTS) = 0xffffffff;

  // sector 0 of a partitioned card ends with the bytes 55 aa.
  if (sd_read(0, sector) < 0 || sector[510] != 0x55 || sector[511] != 0xaa) {
    printk("sd: no readable card\n");
    return 0;
  }
  present = 1;
  return 1;
}

// look through the card's GUID partition table for a partition with
// the given name. returns its first sector and stores its length in
// sectors, or returns 0 if there is none.
uint32
sd_find_partition(char *name, uint32 *nsectors)
{
  static uchar sector[SECTOR] __attribute__((aligned(8)));

  if (!present || sd_read(1, sector) < 0 || memcmp(sector, "EFI PART", 8) != 0)
    return 0;

  uint32 table = *(uint32 *)(sector + 72);   // first sector of the entries
  uint32 count = *(uint32 *)(sector + 80);   // number of entries
  uint32 size = *(uint32 *)(sector + 84);    // bytes per entry, normally 128
  if (size != 128)
    return 0;

  for (uint32 i = 0; i < count && i < 128; i++) {
    if (i % 4 == 0 && sd_read(table + i / 4, sector) < 0)
      return 0;
    uchar *e = sector + (i % 4) * 128;
    uint64 first = *(uint64 *)(e + 32), last = *(uint64 *)(e + 40);
    if (first == 0)
      continue;

    // the name is UTF-16: one character in every other byte.
    char label[37];
    int n;
    for (n = 0; n < 36 && e[56 + 2 * n] != 0; n++)
      label[n] = e[56 + 2 * n];
    label[n] = 0;
    if (strncmp(label, name, 36) == 0) {
      *nsectors = last - first + 1;
      return first;
    }
  }
  return 0;
}
