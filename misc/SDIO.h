/*
 * SDIO.h - SD card in 4-bit SD mode on PIO1 (RP2350 builds).
 * See misc/SDIO.c and docs/SDIO_4bit_Design_Review.md.
 */
#ifndef SDIO_H
#define SDIO_H
#ifdef SDIOCARD
#include "diskio.h"

/* What the driver settled on at mount, for OPTION LIST / diagnostics. */
struct sdio_info_s
{
    uint32_t clk_sys;    /* Hz the timing was built for */
    uint32_t sd_hz;      /* data clock in Hz */
    uint8_t T, H;        /* data clock period and high time, in PIO cycles */
    uint8_t div;         /* PIO clock divider of the data state machine */
    uint8_t phase;       /* sample point chosen, 0..T-1 */
    uint16_t phase_ok;   /* bit n set: sample point n passed calibration */
    uint8_t run;         /* how many sample points in a row passed, around the one chosen */
    uint8_t highspeed;   /* 1 = card switched to High Speed */
    uint8_t type;        /* CT_xxx card type flags */
    uint32_t crc_errors; /* data CRC errors since mount */
    uint32_t timeouts;   /* command and data timeouts since mount */
    uint32_t retries;    /* reads or writes that needed a second attempt */
    uint32_t recal;      /* recalibrations after errors */
};
extern struct sdio_info_s sdio_info;

void sdio_init_pins(void);
DSTATUS sdio_disk_initialize(void);
DRESULT sdio_disk_read(BYTE *buff, LBA_t sector, UINT count);
DRESULT sdio_disk_write(const BYTE *buff, LBA_t sector, UINT count);
DRESULT sdio_disk_ioctl(BYTE cmd, void *buff);
void sdio_debug(unsigned char *p);
#endif
#endif
