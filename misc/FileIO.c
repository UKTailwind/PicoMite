/***********************************************************************************************************************
PicoMite MMBasic

FileIO.c

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1.	Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2.	Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
    in the documentation and/or other materials provided with the distribution.
3.	The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
    on the console at startup (additional copyright messages may be added).
4.	All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
    by the <copyright holder>.
5.	Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
    without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/
/**
 * @file FileIO.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for file handling MMBasic commands and functions
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "ff.h"
#include "diskio.h"
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/irq.h"
#include "hardware/gpio.h"
#include "pico/binary_info.h"
#include "hardware/structs/watchdog.h"
#include "hardware/watchdog.h"
#include "hardware/pll.h"
#include "hardware/clocks.h"
#include "core/pm_api.h"
#include "hardware/structs/pll.h"
#include "hardware/structs/clocks.h"
#include "sys/stat.h"
#include "picojpeg.h"
#include "hardware/sync.h"
#include "core/elf/elf_picomite.h"
#ifdef rp2350
#include "core/tcc/tcc_picomite.h" /* C CSUBs */
#include "core/elf/elf_picomite.h" /* shared ELF loader for RAM CSUBs */
#endif
#ifdef PICOMITE
#include "pico/multicore.h"
#endif
#ifdef rp2350
#include "hardware/structs/qmi.h"
#include "hardware/xip_cache.h"
#endif
#if !defined(USBKEYBOARD) && !defined(PICOMITEBT)
#include "class/cdc/cdc_device.h"
#endif

extern const uint8_t *SavedVarsFlash;
extern const uint8_t *flash_progmemory;
// LIBRARY
extern const uint8_t *flash_libgmemory;
extern void routinechecks(void);
extern int TraceOn;
struct option_s __attribute__((aligned(256))) Option;
bool SuppressOptionFlash = false; // when set, ResetOptions skips its flash-read/SaveOptions tail (see BuildDefaultOptions)
int dirflags;
int GPSfnbr = 0;
int lfs_FileFnbr = 0;
int FatFSFileSystem = 0; // Assume we are using flash file system
#ifdef rp2350
static uint32_t m1_rfmt;
static uint32_t m1_timing;
static uint32_t m0_rfmt;
static uint32_t m0_timing;
static void RamFileLoad(unsigned char *fname, unsigned char *ram);
#endif
/* A file name argument, evaluated now and kept in buf (STRINGSIZE + 2 bytes) as a string literal, for a
   loader that clears the variables, and the temporary memory the name was evaluated into, before it reads
   the name: a name in a variable gave "Could not find the file".  RUN and CHAIN keep theirs the same way
   (Commands.c). */
static unsigned char *FileNameLiteral(unsigned char *arg, unsigned char *buf)
{
    sprintf((char *)buf, "\"%s\"", (char *)getFstring(arg));
    return buf;
}
int BMPfnbr;
// 8*8*4 bytes * 3 = 768
int16_t *gCoeffBuf;

// 8*8*4 bytes * 3 = 768
uint8_t *gMCUBufR;
uint8_t *gMCUBufG;
uint8_t *gMCUBufB;

// 256 bytes
int16_t *gQuant0;
int16_t *gQuant1;
uint8_t *gHuffVal2;
uint8_t *gHuffVal3;
uint8_t *gInBuf;
#define BLOCK_SIZE 4096
// littlefs takes these three as its static read / prog / lookahead buffers.
// littlefs up to 2.8 read the lookahead one as a uint32_t* (buffer[off/32]), so it
// had to be 32-bit aligned: GCC's arm DATA_ALIGNMENT macro raises a plain char
// array to word alignment only when !optimize_size, so at -Os these landed on
// whatever byte the linker picked, and the RP2040's M0+ HardFaulted on the
// unaligned access - a reset loop at boot. From 2.9 the lookahead buffer is a
// uint8_t* and any alignment works; the explicit alignment is kept as cheap
// insurance for the M0+.
char __attribute__((aligned(4))) FlashReadBuffer[256];
char __attribute__((aligned(4))) FlashProgBuffer[256];
char __attribute__((aligned(4))) FlashLookBuffer[256];
int fs_flash_read(const struct lfs_config *cfg, lfs_block_t block,
                  lfs_off_t off, void *buffer, lfs_size_t size);
int fs_flash_prog(const struct lfs_config *cfg, lfs_block_t block,
                  lfs_off_t off, const void *buffer, lfs_size_t size);
int fs_flash_erase(const struct lfs_config *cfg, lfs_block_t block);
int fs_flash_sync(const struct lfs_config *c);
void chdir(char *p);

struct lfs_config pico_lfs_cfg = {
    // block device operations
    .read = fs_flash_read,
    .prog = fs_flash_prog,
    .erase = fs_flash_erase,
    .sync = fs_flash_sync,
    // block device configuration
    .read_size = 1,
    .prog_size = 256,
    .block_size = BLOCK_SIZE,
    .block_count = 0,
    .block_cycles = 500,
    .cache_size = 256,
    .lookahead_size = 256,
    .read_buffer = (void *)FlashReadBuffer,
    .prog_buffer = (void *)FlashProgBuffer,
    .lookahead_buffer = (void *)FlashLookBuffer,
};

volatile union u_flash
{
    uint64_t i64[32];
    uint8_t i8[256];
    uint32_t i32[64];
} MemWord;
volatile int mi8p = 0;
volatile uint32_t realflashpointer;
int FlashLoad = 0;
unsigned char *CFunctionFlash = NULL;
unsigned char *CFunctionLibrary = NULL;
#define SDbufferSize 512
static char *SDbuffer[MAXOPENFILES + 1] = {NULL};
int buffpointer[MAXOPENFILES + 1] = {0};
static uint32_t lastfptr[MAXOPENFILES + 1] = {[0 ... MAXOPENFILES] = -1};
uint8_t fmode[MAXOPENFILES + 1] = {0};
static unsigned int bw[MAXOPENFILES + 1] = {[0 ... MAXOPENFILES] = -1};
unsigned char filesource[MAXOPENFILES + 1] = {0};
/* True while the read buffer, and not FatFS's own offset, holds this file's
   logical read position: positionfile and FileGetChar both fill the buffer by
   reading bw bytes ahead, so the position is buffpointer bytes into it rather
   than where FatFS has got to.  Anything that needs to know where the file is,
   or that reads past the buffer, must ask this rather than work it out again. */
#define BUFFERLIVE(f) (filesource[f] == FATFSFILE                        \
                    && !(fmode[f] & FA_WRITE)                            \
                    && lastfptr[f] == (uint32_t)FileTable[f].fptr        \
                    && buffpointer[f] < SDbufferSize)
char filepath[HAS_USB_MSC ? 3 : 2][FF_MAX_LFN] = {
    "A:/",
    "B:/"
#if HAS_USB_MSC
    ,
    "C:/"
#endif
};
char fullpathname[HAS_USB_MSC ? 3 : 2][FF_MAX_LFN];
char fullfilepathname[FF_MAX_LFN];
extern BYTE BMP_bDecode(int x, int y, int fnbr);
#ifdef rp2350
extern void PngBegin(int fnbr, int width, int height); // SAVE PNG (graphics/PngEncoder.c)
extern void PngRow(const uint8_t *bgr);
extern void PngEnd(void);
#endif
bool (*linecallback)(int *imagewidth, int *imageheight, uint32_t *linedata, int *linenumber) = NULL;
#define RoundUp(a) (((a) + (sizeof(int) - 1)) & (~(sizeof(int) - 1))) // round up to the nearest integer size      [position 27:9]
int resolve_path(char *path, char *result, char *pos);
void getfullpath(char *p, char *q);
void getfullfilepath(char *p, char *q);
void fullpath(char *q);
static int splitfilepath(char *p, char *q, char *pp);

static char *filesystem_drive_prefix(int filesystem)
{
    if (filesystem == 0)
        return "A:";
    if (filesystem == 1)
        return "B:";
#if HAS_USB_MSC
    if (filesystem == 2)
        return "C:";
#endif
    return "B:";
}

static int is_root_filesystem_path(const char *path)
{
    return strcmp(path, "A:") == 0 || strcmp(path, "B:") == 0
#if HAS_USB_MSC
           || strcmp(path, "C:") == 0
#endif
        ;
}

static int is_root_volume_path(const char *path)
{
    return strcmp(path, "A:") == 0 || strcmp(path, "0:") == 0 || strcmp(path, "B:") == 0 || strcmp(path, "1:") == 0
#if HAS_USB_MSC
           || strcmp(path, "C:") == 0
#endif
        ;
}

// True if `fname` has an extension on its last path component. Scans backward
// from the end of the string and stops at a path separator so that dots inside
// directory names (e.g. "C:/my.dir/prog") are not mistaken for an extension.
bool HasExtension(const char *fname)
{
    const char *p = fname + strlen(fname);
    while (p > fname)
    {
        p--;
        if (*p == '/' || *p == '\\')
            return false;
        if (*p == '.')
            return true;
    }
    return false;
}

// Append `ext` to `fname` if the filename does not already carry an extension.
void AppendDefaultExtension(char *fname, const char *ext)
{
    if (!HasExtension(fname))
        strcat(fname, ext);
}

int FatFSFileSystemSave = 0;
#define overlap (VRes % (FontTable[gui_font >> 4][1] * (gui_font & 0b1111)) ? 0 : 1)
#ifdef rp2350
typedef struct sa_dlist
{
    char from[32];
    char to[32];
} a_dlist;
a_dlist *dlist;
int nDefines;
int LineCount = 0;
#endif
/******************************************************************************************
Text for the file related error messages reported by MMBasic
******************************************************************************************/
const char *const FErrorMsg[] = {"",
                                 "A hard error occurred in the low level disk I/O layer",
                                 "Assertion failed",
                                 "SD Card not found",
                                 "Could not find the file",
                                 "Could not find the path",
                                 "The path name format is invalid",
                                 "FAccess denied due to prohibited access or directory full",
                                 "Access denied due to prohibited access",
                                 "The file/directory object is invalid",
                                 "The physical drive is write protected",
                                 "The logical drive number is invalid",
                                 "The volume has no work area",
                                 "There is no valid FAT volume",
                                 "The f_mkfs() aborted due to any problem",
                                 "Could not get a grant to access the volume within defined period",
                                 "The operation is rejected according to the file sharing policy",
                                 "LFN working buffer could not be allocated",
                                 "Number of open files > FF_FS_LOCK",
                                 "Given parameter is invalid",
                                 "SD card not present"};
const char *const LFSErrorMsg[] = {
    "",
    "",
    "Could not find the file",
    "Could not find the path",
    "",
    "Error during device operation",
    "",
    "",
    "",
    "Bad file number",
    "",
    "",
    "No more memory available",
    "",
    "",
    "",
    "",
    "Entry already exists",
    "",
    "",
    "Entry is not a dir",
    "Entry is a dir",
    "Invalid parameter",
    "",
    "",
    "",
    "",
    "File too large",
    "No space left on device",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "File name too long",
    "",
    "",
    "Dir is not empty",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "No data/attr available",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "Corrupted"};
extern BYTE MDD_SDSPI_CardDetectState(void);
extern void InitReservedIO(void);
int ForceFileClose(int fnbr);
int FSerror;
FATFS FatFs;
#if HAS_USB_MSC
FATFS FatFs_USB;
#endif
union uFileTable FileTable[MAXOPENFILES + 1];
int FileCharPos[MAXOPENFILES + 1]; // PRINT's column for each file or COM port (#38): 1 when it is opened
volatile BYTE SDCardStat = STA_NOINIT | STA_NODISK;
#if HAS_USB_MSC
volatile BYTE USBDriveStat = STA_NOINIT | STA_NODISK;
#endif
int OptionFileErrorAbort = true;
volatile uint32_t irqs;
volatile bool irqs_off_pico = false; // interrupts are off for a flash write (error() turns them back on)
#ifdef rp2350
static void __not_in_flash_func(save_psram_settings)(void)
{
    // No XIP cache clean here: the flash writers below invalidate only the flash lines they
    // change (by address), and the other callers (WS2812, BITSTREAM, serial, Onewire) never
    // touch the cache.  The
    // clean that was here used offsets 0..16K, which E11 turns into dirty PSRAM lines
    // reading back as flash 0x10000000-0x10003FFF.
    m1_timing = qmi_hw->m[1].timing;
    m1_rfmt = qmi_hw->m[1].rfmt;
    m0_timing = qmi_hw->m[0].timing;
    m0_rfmt = qmi_hw->m[0].rfmt;
}

static void __not_in_flash_func(restore_psram_settings)(void)
{
    if (qmi_hw->m[1].timing != m1_timing)
        qmi_hw->m[1].timing = m1_timing;
    if (qmi_hw->m[1].rfmt != m1_rfmt)
        qmi_hw->m[1].rfmt = m1_rfmt;
    if (qmi_hw->m[0].timing != m0_timing)
        qmi_hw->m[0].timing = m0_timing;
    if (qmi_hw->m[0].rfmt != m0_rfmt)
        qmi_hw->m[0].rfmt = m0_rfmt;
}

#if defined(MURMULATOR_RP2350_VGA222)
static inline bool m2_flash_lockout_begin(void)
{
    if (!multicore_lockout_ready()) return false;
    multicore_lockout_start_blocking();
    return true;
}
static inline void m2_flash_lockout_end(bool locked)
{
    if (locked) multicore_lockout_end_blocking();
}
#endif

/* The flash written in the QMI's direct mode at a clock of our own (RP2350).

   The SDK's flash_range_erase, flash_range_program and flash_do_cmd go through the boot ROM, which knows nothing of
   clk_sys: flash_exit_xip puts direct mode at a fixed divider with no sample delay (RXDELAY 0), and the erase or
   program runs its commands and its busy polls (status register 05h) there; then the ROM's XIP setup, left in boot RAM
   at boot, puts the flash's (and the PSRAM's) read timing back to its own boot-time CLKDIV 3, RXDELAY 2. Read with
   RXDELAY 0, the flash's answers are good only while half an SCK period covers its output delay and the pads' (about
   6.3 ns on a PC3's W25Q128, measured with tools/sdk/examples/flashprobe.c at 252, 315 and 378 MHz): an SCK of about
   78 MHz at most. So a write to A: (or SaveOptions, SAVE, the library...) was the first thing to fail as the clock went
   up, and at a cold start the erase and its address were clocked in at that speed while the supply settled.

   Here every command is sent at FLASH_CMD_HZ or less (FLASH_CMD_RXDELAY half cycles of sample delay, inside the window
   at any divider that slow), whatever clk_sys is: write enable (06h), 64 KB block erase (D8h) where the range allows,
   else 4 KB sector erase (20h), page program (02h), and the busy polls (05h). The flash's read mode leaves it taking
   commands between reads (EBh with mode bits 00: no continuous read), so nothing has to take it out of XIP or put it
   back: the read timing (M0) is never touched. After an erase or program only the lines of the range written are
   invalidated in the XIP cache, by address (the PSRAM's lines, dirty ones included, are left alone).

   While direct mode is on the QMI serves no memory-mapped access, the PSRAM's included: everything these use then is
   in the SRAM (the code, the stack, the page buffer), as before. Interrupts are off around them (the callers'
   disable_interrupts_pico) and core 1 runs from the SRAM: the VGA and HDMI builds' always does, and the PICOMITE
   builds' is made to (Core1Hold, PicoMite.c). */
#define FLASH_CMD_HZ 50000000u                       // the commands' SCK at most: any flash takes every command at this
#define FLASH_CMD_RXDELAY 1u                         // half system clock cycles of sample delay
#define QSPI_PAGE 256u
static uint8_t flash_page_buf[QSPI_PAGE];            // a page to program, copied here while the flash is readable

static uint32_t __not_in_flash_func(qspi_csr)(void) // (called before direct mode: clock_get_hz may be in the flash)
{
    uint32_t div = (clock_get_hz(clk_sys) + FLASH_CMD_HZ - 1) / FLASH_CMD_HZ;
    if (div < 2)
        div = 2;
    if (div > 255)
        div = 255;
    return (FLASH_CMD_RXDELAY << QMI_DIRECT_CSR_RXDELAY_LSB) | (div << QMI_DIRECT_CSR_CLKDIV_LSB);
}

static void __not_in_flash_func(qspi_begin)(uint32_t csr) // direct mode on, once the last read's cooldown is over
{
    qmi_hw->direct_csr = csr | QMI_DIRECT_CSR_EN_BITS;
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS)
        ;
}

static void __not_in_flash_func(qspi_end)(uint32_t csr) // direct mode off: reads from the flash again
{
    qmi_hw->direct_csr = csr;
}

static void __not_in_flash_func(qspi_deselect)(void) // the chip select up at least 50 ns (a W25Q's tSHSL2) before the next
{
    for (volatile int i = 0; i < 24; i++) // (a few system clocks each: above 100 ns at 600 MHz)
        ;
}

// one command: ntx bytes of tx, then nrx more clocked in to rx (either may be NULL with its count 0)
static void __not_in_flash_func(qspi_xfer)(uint32_t csr, const uint8_t *tx, uint32_t ntx, uint8_t *rx, uint32_t nrx)
{
    uint32_t total = ntx + nrx, ti = 0, ri = 0;
    qmi_hw->direct_csr = csr | QMI_DIRECT_CSR_EN_BITS | QMI_DIRECT_CSR_ASSERT_CS0N_BITS;
    while (ti < total || ri < total)
    {
        uint32_t f = qmi_hw->direct_csr;
        if (!(f & QMI_DIRECT_CSR_TXFULL_BITS) && ti < total)
        {
            qmi_hw->direct_tx = ti < ntx ? tx[ti] : 0;
            ti++;
        }
        if (!(f & QMI_DIRECT_CSR_RXEMPTY_BITS) && ri < total)
        {
            uint8_t b = (uint8_t)qmi_hw->direct_rx;
            if (ri >= ntx)
                rx[ri - ntx] = b;
            ri++;
        }
    }
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS)
        ;
    qmi_hw->direct_csr = csr | QMI_DIRECT_CSR_EN_BITS; // (chip select up)
    qspi_deselect();
}

static void __not_in_flash_func(qspi_wren)(uint32_t csr)
{
    uint8_t c = 0x06; // (on the stack: a constant would be in the flash, unreadable now)
    qspi_xfer(csr, &c, 1, NULL, 0);
}

static void __not_in_flash_func(qspi_wait)(uint32_t csr) // until the flash's erase or program is done
{
    uint8_t c = 0x05;
    uint8_t s;
    do
        qspi_xfer(csr, &c, 1, &s, 1);
    while (s & 1);
}

static void __not_in_flash_func(qspi_cmd_addr)(uint32_t csr, uint8_t cmd, uint32_t addr, const uint8_t *data, uint32_t n)
{
    uint8_t h[4] = {cmd, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr};
    uint32_t ti = 0, total = 4 + n, ri = 0;
    qmi_hw->direct_csr = csr | QMI_DIRECT_CSR_EN_BITS | QMI_DIRECT_CSR_ASSERT_CS0N_BITS;
    while (ti < total || ri < total)
    {
        uint32_t f = qmi_hw->direct_csr;
        if (!(f & QMI_DIRECT_CSR_TXFULL_BITS) && ti < total)
        {
            qmi_hw->direct_tx = ti < 4 ? h[ti] : data[ti - 4];
            ti++;
        }
        if (!(f & QMI_DIRECT_CSR_RXEMPTY_BITS) && ri < total)
        {
            (void)qmi_hw->direct_rx;
            ri++;
        }
    }
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS)
        ;
    qmi_hw->direct_csr = csr | QMI_DIRECT_CSR_EN_BITS;
    qspi_deselect();
}

// The flash from flash_offs (a multiple of 4 KB) for count bytes (one too) erased
static void __not_in_flash_func(qspi_range_erase)(uint32_t flash_offs, size_t count)
{
#if defined(MURMULATOR_RP2350_VGA222)
    bool locked = m2_flash_lockout_begin();
#endif
    uint32_t csr = qspi_csr(), offs = flash_offs, end = flash_offs + count;
    qspi_begin(csr);
    while (offs < end)
    {
        bool block = !(offs & 0xFFFF) && end - offs >= 0x10000;
        qspi_wren(csr);
        qspi_cmd_addr(csr, block ? 0xD8 : 0x20, offs, NULL, 0);
        qspi_wait(csr);
        offs += block ? 0x10000 : 0x1000;
    }
    qspi_end(csr);
    xip_cache_invalidate_range(flash_offs, count);
#if defined(MURMULATOR_RP2350_VGA222)
    m2_flash_lockout_end(locked);
#endif
}

// count bytes (a multiple of 256) of data programmed at flash_offs (a multiple of 256), a page at a time: each copied
// to the SRAM first, while the flash and the PSRAM (data may be in either) can be read
static void __not_in_flash_func(qspi_range_program)(uint32_t flash_offs, const uint8_t *data, size_t count)
{
#if defined(MURMULATOR_RP2350_VGA222)
    bool locked = m2_flash_lockout_begin();
#endif
    uint32_t csr = qspi_csr();
    for (uint32_t done = 0; done < count; done += QSPI_PAGE)
    {
        for (uint32_t k = 0; k < QSPI_PAGE; k++)
            flash_page_buf[k] = data[done + k];
        qspi_begin(csr);
        qspi_wren(csr);
        qspi_cmd_addr(csr, 0x02, flash_offs + done, flash_page_buf, QSPI_PAGE);
        qspi_wait(csr);
        qspi_end(csr);
    }
    xip_cache_invalidate_range(flash_offs, count);
#if defined(MURMULATOR_RP2350_VGA222)
    m2_flash_lockout_end(locked);
#endif
}

// a command of count bytes, its answer in rxbuf as it is clocked in (txbuf and rxbuf in the SRAM, as the stack is)
static void __not_in_flash_func(qspi_do_cmd)(const uint8_t *txbuf, uint8_t *rxbuf, size_t count)
{
#if defined(MURMULATOR_RP2350_VGA222)
    bool locked = m2_flash_lockout_begin();
#endif
    uint32_t csr = qspi_csr(), ti = 0, ri = 0;
    qspi_begin(csr);
    qmi_hw->direct_csr = csr | QMI_DIRECT_CSR_EN_BITS | QMI_DIRECT_CSR_ASSERT_CS0N_BITS;
    while (ti < count || ri < count)
    {
        uint32_t f = qmi_hw->direct_csr;
        if (!(f & QMI_DIRECT_CSR_TXFULL_BITS) && ti < count)
            qmi_hw->direct_tx = txbuf[ti++];
        if (!(f & QMI_DIRECT_CSR_RXEMPTY_BITS) && ri < count)
            rxbuf[ri++] = (uint8_t)qmi_hw->direct_rx;
    }
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS)
        ;
    qspi_end(csr);
#if defined(MURMULATOR_RP2350_VGA222)
    m2_flash_lockout_end(locked);
#endif
}

/* The three as the rest of the firmware calls them. While one runs the QMI serves no memory-mapped access, the PSRAM's
   included, and a thread's stack may be in the PSRAM (Thread.c: when the SRAM has no room for it). So from a thread
   they run on the main stack, which is in the SRAM (ThreadOnMainStack3, as the Loader's ld_veneer does for a program's
   services). The pages to program are copied to the SRAM before each page's command, so their data may be anywhere; a
   command's bytes, which the QMI reads and writes while it runs, go through buffers in the SRAM. */
#ifdef USE_THREADS
static void erase3(uint32_t offs, uint32_t count, uint32_t unused) { qspi_range_erase(offs, count); }
static void program3(uint32_t offs, uint32_t data, uint32_t count) { qspi_range_program(offs, (const uint8_t *)data, count); }
static void cmd3(uint32_t tx, uint32_t rx, uint32_t count) { qspi_do_cmd((const uint8_t *)tx, (uint8_t *)rx, count); }
#endif
void safe_flash_range_erase(uint32_t flash_offs, size_t count)
{
    Core1Hold();
#ifdef USE_THREADS
    if (!ThreadOnMainStack3(erase3, flash_offs, count, 0))
#endif
        qspi_range_erase(flash_offs, count);
    Core1Release();
}
void safe_flash_range_program(uint32_t flash_offs, const uint8_t *data, size_t count)
{
    Core1Hold();
#ifdef USE_THREADS
    if (!ThreadOnMainStack3(program3, flash_offs, (uint32_t)data, count))
#endif
        qspi_range_program(flash_offs, data, count);
    Core1Release();
}
void safe_flash_do_cmd(const uint8_t *txbuf, uint8_t *rxbuf, size_t count)
{
#ifdef USE_THREADS
    uint32_t control;
    __asm volatile("mrs %0, control" : "=r"(control));
    if (control & 2)
    { // a thread: its stack, and so the caller's buffers, may be in the PSRAM
        static uint8_t tx[16], rx[16];
        if (count > sizeof(tx))
            error("Internal error");
        memcpy(tx, txbuf, count);
        Core1Hold();
        ThreadOnMainStack3(cmd3, (uint32_t)tx, (uint32_t)rx, count);
        Core1Release();
        memcpy(rxbuf, rx, count);
        return;
    }
#endif
    Core1Hold();
    qspi_do_cmd(txbuf, rxbuf, count);
    Core1Release();
}
#elif defined(PICOMITE)
/* The RP2040's: the SDK's, with core 1 kept out of the flash (PicoMite.c) */
void safe_flash_range_erase(uint32_t flash_offs, size_t count)
{
    Core1Hold();
    flash_range_erase(flash_offs, count);
    Core1Release();
}
void safe_flash_range_program(uint32_t flash_offs, const uint8_t *data, size_t count)
{
    Core1Hold();
    flash_range_program(flash_offs, data, count);
    Core1Release();
}
void safe_flash_do_cmd(const uint8_t *txbuf, uint8_t *rxbuf, size_t count)
{
    Core1Hold();
    flash_do_cmd(txbuf, rxbuf, count);
    Core1Release();
}
#endif

/* The size of the flash chip.  The JEDEC ID's capacity byte is the first answer,
   but its encoding is the maker's (most use log2 of the size, not all), so it is
   proved by address wrap-around, as psram_init() does for the PSRAM: a read past
   the end of the chip comes back from its start.  The start of flash is the
   firmware's vector table, never blank, and the option sector is compared too, so
   a stray copy of the firmware at a power of two cannot pass for the wrap.  Reads
   go through the uncached XIP alias.  Chip select 0 maps 16 MB, so a larger chip
   reports 16 MB. */
static bool flash_wraps_at(uint32_t size)
{
    const uint8_t *f = (const uint8_t *)XIP_NOCACHE_NOALLOC_BASE;
    return memcmp(f, f + size, 64) == 0 &&
           memcmp(f + FLASH_TARGET_OFFSET, f + FLASH_TARGET_OFFSET + size, 64) == 0;
}

uint32_t FlashSizeDetect(void)
{
    uint8_t txbuf[4] = {0x9f};
    uint8_t rxbuf[4] = {0};
    uint32_t size;
    disable_interrupts_pico();
    safe_flash_do_cmd(txbuf, rxbuf, 4);
    enable_interrupts_pico();
    if (rxbuf[3] >= 20 && rxbuf[3] <= 23)
    { // 1 MB to 8 MB: it must wrap there, and not at half of it
        size = 1u << rxbuf[3];
        if (flash_wraps_at(size) && (rxbuf[3] == 20 || !flash_wraps_at(size >> 1)))
            return size;
    }
    else if (rxbuf[3] >= 24 && !flash_wraps_at(8u << 20))
        return 16u << 20;
    // the capacity byte does not fit this chip: find where it wraps
    for (size = 1u << 20; size < (16u << 20); size <<= 1)
        if (flash_wraps_at(size))
            return size;
    return 16u << 20;
}

/* Where the MOD buffer and the A: drive sit, as offsets into the flash, and
   their sizes, set once at boot by SetFlashMap().  On an RP2350 with 16 MB of
   flash the map is fixed and the same on every build: the firmware and its
   system areas below 3 MB, a 1 MB MOD buffer, and the A: drive from 4 MB to the
   end, so nothing an option or a change of build does moves A:.  Otherwise the
   map is the build's own: the MOD buffer (OPTION MODBUFF) straight after the
   system areas and the A: drive after it. */
uint32_t ModBuffStart, ModBuffSize, FlashStoreStart;
bool FixedFlashMap = false;
#ifdef rp2350
_Static_assert(TOP_OF_SYSTEM_FLASH <= FIXED_MAP_SYSTEM_TOP, "the system areas must end below the 16 MB flash map's MOD buffer");
#endif
void SetFlashMap(void)
{
#ifdef rp2350
    if (Option.FlashSize >= FIXED_MAP_FLASH_SIZE)
    {
        FixedFlashMap = true;
        ModBuffStart = FIXED_MAP_SYSTEM_TOP;
        ModBuffSize = FIXED_MAP_MODBUFF_SIZE;
        FlashStoreStart = FIXED_MAP_FLASH_STORE;
        return;
    }
#endif
    FixedFlashMap = false;
    ModBuffStart = RoundUpK4(TOP_OF_SYSTEM_FLASH);
    ModBuffSize = Option.modbuff ? 1024 * Option.modbuffsize : 0;
    FlashStoreStart = ModBuffStart + ModBuffSize;
}

void __not_in_flash_func(disable_interrupts_pico)(void)
{
#ifdef rp2350
    save_psram_settings();
#endif
    irqs = save_and_disable_interrupts();
    irqs_off_pico = true;
}
void __not_in_flash_func(enable_interrupts_pico)(void)
{
#ifdef rp2350
    restore_psram_settings();
#endif
    restore_interrupts(irqs);
    SecondsTimer += (time_us_64() / 1000 - mSecTimer);
    mSecTimer = time_us_64() / 1000;
    irqs = 0;
    irqs_off_pico = false;
}
/* FLASH_TARGET_OFFSET as a link-time symbol: cmake/flash_layout_check.ld
   stops the link when the firmware grows into the flash storage that starts
   there (options, saved variables, program, A:) instead of the firmware
   overwriting it - or being overwritten - at run time. */
#define FLASHCHK_STR2(x) #x
#define FLASHCHK_STR(x) FLASHCHK_STR2(x)
__asm__(".global __pm_flash_target_offset\n\t.set __pm_flash_target_offset, " FLASHCHK_STR(FLASH_TARGET_OFFSET));

void ErrorThrow(int e, int type)
{
    FatFSFileSystem = FatFSFileSystemSave;
    MMerrno = e;
    FSerror = e;
    if (type == FATFSFILE || type == USBFILE) // C: is FatFs too: without this its error was a bare "Error"
        strcpy(MMErrMsg, (type == USBFILE && e == FR_NOT_READY) ? "USB drive not found" : (char *)FErrorMsg[e]);
    if (type == FLASHFILE)
        strcpy(MMErrMsg, (char *)LFSErrorMsg[-e]);
    if (e == 1)
    { // a disk error: the drive that had it is mounted again at its next use
#if HAS_USB_MSC
        if (type == USBFILE) // C: - this reset the SD card's state, and an open B: file with it
        {
            BYTE s = USBDriveStat;
            s |= (STA_NODISK | STA_NOINIT);
            USBDriveStat = s;
            memset(&FatFs_USB, 0, sizeof(FatFs_USB));
        }
        else
#endif
        {
            BYTE s;
            s = SDCardStat;
            s |= (STA_NODISK | STA_NOINIT);
            SDCardStat = s;
            memset(&FatFs, 0, sizeof(FatFs));
        }
    }
    if (e && OptionFileErrorAbort)
        error(MMErrMsg);
    return;
}
void ResetFlashStorage(int umount)
{
    int boot_count = 0;
    if (umount)
        lfs_unmount(&lfs);
    FSerror = lfs_format(&lfs, &pico_lfs_cfg);
    ErrorCheck(0);
    FSerror = lfs_mount(&lfs, &pico_lfs_cfg);
    ErrorCheck(0);
    int fnbr = FindFreeFileNbr();
    BasicFileOpen("bootcount", fnbr, FA_WRITE | FA_OPEN_APPEND | FA_READ);
    FSerror = lfs_file_read(&lfs, FileTable[fnbr].lfsptr, &boot_count, sizeof(boot_count));
    if (FSerror > 0)
        FSerror = 0;
    ErrorCheck(fnbr);
    boot_count += 1;
    FSerror = lfs_file_rewind(&lfs, FileTable[fnbr].lfsptr);
    ErrorCheck(fnbr);
    FSerror = lfs_file_write(&lfs, FileTable[fnbr].lfsptr, &boot_count, sizeof(boot_count));
    if (FSerror > 0)
        FSerror = 0;
    ErrorCheck(fnbr);
    FileClose(fnbr);
}

int __not_in_flash_func(fs_flash_read)(const struct lfs_config *cfg, lfs_block_t block,
                                       lfs_off_t off, void *buffer, lfs_size_t size)
{
    assert(off % cfg->read_size == 0);
    assert(size % cfg->read_size == 0);
    assert(block < cfg->block_count);
    uint32_t addr = XIP_BASE + FlashStoreStart + block * 4096 + off;
    memcpy(buffer, (char *)addr, size);
    return 0;
}
int __not_in_flash_func(fs_flash_prog)(const struct lfs_config *cfg, lfs_block_t block,
                                       lfs_off_t off, const void *buffer, lfs_size_t size)
{
    assert(off % cfg->prog_size == 0);
    assert(size % cfg->prog_size == 0);
    /* littlefs asserts this, and NDEBUG compiles the assert out, so at
       runtime nothing bounds the block number at all.  The address below
       is computed from it and handed straight to the flash eraser, so a
       block out of range erases whatever lies at the answer - and past the
       end of the part the XIP window aliases back over the firmware, which
       is a board that boots once more and then never again.  Refuse, and
       let littlefs report the failure. */
    if (block >= cfg->block_count)
        return LFS_ERR_INVAL;
    if (off + size > BLOCK_SIZE)
        return LFS_ERR_INVAL;

    uint32_t addr = FlashStoreStart + block * 4096 + off;
    Core1Hold(); // (here as well as in safe_flash_range_program: the wait for core 1 is made with interrupts on)
    disable_interrupts_pico();
    safe_flash_range_program(addr, buffer, size);
    enable_interrupts_pico();
    Core1Release();
    return 0;
}
int __not_in_flash_func(fs_flash_erase)(const struct lfs_config *cfg, lfs_block_t block)
{
    /* See fs_flash_prog. */
    if (block >= cfg->block_count)
        return LFS_ERR_INVAL;

    uint32_t block_addr = FlashStoreStart + block * 4096;
    Core1Hold(); // (as fs_flash_prog)
    disable_interrupts_pico();
    safe_flash_range_erase(block_addr, BLOCK_SIZE);
    enable_interrupts_pico();
    Core1Release();
    return 0;
}
int __not_in_flash_func(fs_flash_sync)(const struct lfs_config *c)
{
#ifndef rp2350
    flash_flush_cache();
#endif
    // not on the RP2350: the ROM flush invalidates the XIP cache without cleaning it, so
    // PSRAM writes still in the cache would be lost, and the SDK's flash_range_erase and
    // flash_range_program have already cleaned and flushed it after each operation
    return 0;
}
/*  @endcond */
int FileSize(char *p)
{
    char q[FF_MAX_LFN] = {0};
    int retval = 0;
    int waste = 0, t = FatFSFileSystem + 1;
    int localfilesystemsave = FatFSFileSystem;
    t = drivecheck(p, &waste);
    p += waste;
    getfullfilename(p, q);
    FatFSFileSystem = t - 1;
    if (FatFSFileSystem == 0)
    {
        struct lfs_info lfsinfo;
        memset(&lfsinfo, 0, sizeof(struct lfs_info));
        FSerror = lfs_stat(&lfs, q, &lfsinfo);
        if (lfsinfo.type == LFS_TYPE_REG)
            retval = lfsinfo.size;
    }
    else
    {
        DIR djd;
        FILINFO fnod;
        memset(&djd, 0, sizeof(DIR));
        memset(&fnod, 0, sizeof(FILINFO));
        if (!InitSDCard())
        {
            FatFSFileSystem = localfilesystemsave;
            return -1;
        }
        FSerror = f_stat(q, &fnod);
        if (FSerror != FR_OK)
            iret = 0;
        else if (!(fnod.fattrib & AM_DIR))
            retval = fnod.fsize;
    }
    FatFSFileSystem = localfilesystemsave;
    return retval;
}
int ExistsFile(char *p)
{
    char q[FF_MAX_LFN] = {0};
    int retval = 0;
    int waste = 0, t = FatFSFileSystem + 1;
    int localfilesystemsave = FatFSFileSystem;
    t = drivecheck(p, &waste);
    p += waste;
    getfullfilename(p, q);
    FatFSFileSystem = t - 1;
    if (FatFSFileSystem == 0)
    {
        struct lfs_info lfsinfo;
        memset(&lfsinfo, 0, sizeof(struct lfs_info));
        FSerror = lfs_stat(&lfs, q, &lfsinfo);
        if (lfsinfo.type == LFS_TYPE_REG)
            retval = 1;
    }
    else
    {
        DIR djd;
        FILINFO fnod;
        memset(&djd, 0, sizeof(DIR));
        memset(&fnod, 0, sizeof(FILINFO));
        if (!InitSDCard())
        {
            FatFSFileSystem = localfilesystemsave;
            return -1;
        }
        FSerror = f_stat(q, &fnod);
        if (FSerror != FR_OK)
            iret = 0;
        else if (!(fnod.fattrib & AM_DIR))
            retval = 1;
    }
    FatFSFileSystem = localfilesystemsave;
    return retval;
}
int ExistsDir(char *p, char *q, int *filesystem)
{
    int ireturn = 0;
    ireturn = 0;
    int localfilesystemsave = FatFSFileSystem;
    int waste = 0, t = FatFSFileSystem + 1;
    t = drivecheck(p, &waste);
    p += waste;
    getfullfilename(p, q);
    FatFSFileSystem = t - 1;
    *filesystem = FatFSFileSystem;
    if (strcmp(q, "/") == 0 || strcmp(q, "/.") == 0 || strcmp(q, "/..") == 0)
    {
        // A:'s root is always there; B:'s and C:'s only when the drive mounts, checked as for any
        // other path (InitSDCard errors when there is no card or USB drive): it answered 1 regardless
        if (FatFSFileSystem != 0 && !InitSDCard())
            ireturn = -1;
        else
            ireturn = 1;
        FatFSFileSystem = localfilesystemsave;
        return ireturn;
    }
    if (FatFSFileSystem == 0)
    {
        struct lfs_info lfsinfo;
        memset(&lfsinfo, 0, sizeof(struct lfs_info));
        FSerror = lfs_stat(&lfs, q, &lfsinfo);
        if (lfsinfo.type == LFS_TYPE_DIR)
            ireturn = 1;
    }
    else
    {
        DIR djd;
        FILINFO fnod;
        memset(&djd, 0, sizeof(DIR));
        memset(&fnod, 0, sizeof(FILINFO));
        if (q[strlen(q) - 1] == '/')
            strcat(q, ".");
        if (!InitSDCard())
        {
            FatFSFileSystem = localfilesystemsave;
            ireturn = -1;
            return ireturn;
        }
        FSerror = f_stat(q, &fnod);
        if (FSerror != FR_OK)
            ireturn = 0;
        else if ((fnod.fattrib & AM_DIR))
            ireturn = 1;
    }
    FatFSFileSystem = localfilesystemsave;
    return ireturn;
}
void MIPS16 cmd_drive(void)
{
    char *p = (char *)getCstring(cmdline);
    char *b = GetTempStrMemory();
    for (int i = 0; i < strlen(p); i++)
        b[i] = mytoupper(p[i]);
    if (strcmp(b, "A:/FORMAT") == 0)
    {
        FatFSFileSystem = FatFSFileSystemSave = 0;
        chdir("A:/");
        ResetFlashStorage(1);
        return;
    }
    if (strcmp(b, "A:") == 0)
    {
        FatFSFileSystem = FatFSFileSystemSave = 0;
        return;
    }
    if (strcmp(b, "B:") == 0)
    {
        if (!(Option.SD_CS || Option.CombinedCS))
            error("B: drive not enabled");
        FatFSFileSystem = FatFSFileSystemSave = 1;
        return;
    }
#if HAS_USB_MSC
    if (strcmp(b, "C:") == 0)
    {
        FatFSFileSystem = FatFSFileSystemSave = 2;
        return;
    }
#endif
    SyntaxError();
}
#if defined(rp2350)
extern unsigned int mmap[HEAP_MEMORY_SIZE / PAGESIZE / PAGESPERWORD];
extern unsigned int psmap[PSMAPWORDS];
static void PrintImageSlotHeader(int *pp); /* defined with cmd_flash below */
/* The slots and the 384 KB context-save area below them share a fixed reserve
   (PSRAM_RESERVE: 2 MB, or the PC3's 2.5 MB) off the top of the PSRAM, so a future heap increase could push the
   last slot past the end of the part.  Fail the build rather than the board. */
_Static_assert(0x60000 + MAXRAMSLOTS * MAX_PROG_SIZE <= PSRAM_RESERVE,
               "the RAM slots no longer fit the PSRAM reserve (PSRAM_RESERVE)");
/* and above them Route B's compiled program, RB_STREAM_SLOTS program sizes at least */
_Static_assert(0x60000 + (MAXRAMSLOTS + RB_STREAM_SLOTS) * MAX_PROG_SIZE <= PSRAM_RESERVE,
               "the RAM slots and the compiled program no longer fit the PSRAM reserve: lower MAX_PROG_SIZE or raise PSRAM_RESERVE");
void MIPS16 cmd_psram(void)
{
    if (!PSRAMsize)
        error("PSRAM not enabled");
    unsigned char *p;
    if ((p = checkstring(cmdline, (unsigned char *)"ERASE ALL")))
    {
        RamLibRelease();
        memset((void *)PSRAMblock, 0, PSRAMblocksize);
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"ERASE")))
    {
        int i = getint(p, 1, MAXRAMSLOTS);
        uint8_t *j = (uint8_t *)PSRAMblock + ((i - 1) * MAX_PROG_SIZE);
        if (i == MAXRAMSLOTS)
            RamLibRelease(); /* erasing the library's slot lets it go */
        memset(j, 0, MAX_PROG_SIZE);
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"OVERWRITE")))
    {
        int i = getint(p, 1, MAXRAMSLOTS);
        if (i == MAXRAMSLOTS && RamLibMemory)
            error("RAM slot % holds the library", MAXRAMSLOTS);
        uint8_t *j = (uint8_t *)PSRAMblock + ((i - 1) * MAX_PROG_SIZE);
        memset(j, 0, MAX_PROG_SIZE);
        uint8_t *q = ProgMemory;
        memcpy(j, q, MAX_PROG_SIZE);
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LIST")))
    {
        int j, i, k;
        int *pp;
        getcsargs(&p, 3);
        if (argc)
        {
            int i = getint(argv[0], 1, MAXRAMSLOTS);
            if (!(argc == 1 || (argc == 3 && checkstring(argv[2], (unsigned char *)"ALL"))))
                SyntaxError(); // (before the switch: the program in memory stays)
            if (argc == 1 && CurrentLinePtr)
                StandardError(10); // a paged listing is the prompt's: ALL in a program (Peter)
            ProgMemory = (uint8_t *)PSRAMblock + ((i - 1) * MAX_PROG_SIZE);
            SymSetProgram(ProgMemory); // list the slot's names from its own symbol table
            SymSetLibrary(ProgMemory); // (a library's names are library symbols)
            if (Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
            {
                ClearScreen(gui_bcolour);
                CurrentX = 0;
                CurrentY = 0;
            }
            if (argc == 1)
                ListProgram(ProgMemory, false);
            else if (argc == 3 && checkstring(argv[2], (unsigned char *)"ALL"))
            {
                ListProgram(ProgMemory, true);
            }
            else
                SyntaxError();
            ;
            ProgMemory = (unsigned char *)flash_progmemory;
            SymSetLibrary(LibPresent() ? LibMemory : NULL);
            SymSetProgram(ProgMemory);
        }
        else
        {
            int n = MAXRAMSLOTS;
            for (i = 1; i <= n; i++)
            {
                k = 0;
                j = MAX_PROG_SIZE >> 2;
                pp = (int *)(PSRAMblock + ((i - 1) * MAX_PROG_SIZE));
                while (j--)
                    if (*pp++ != 0x0)
                    {
                        char buff[STRINGSIZE] = {0};
                        MMPrintString(" RAM Slot ");
                        PInt(i);
                        MMPrintString(" in use");
                        pp--;
                        if (i == MAXRAMSLOTS && RamLibMemory)
                            MMPrintString(": the RAM library\r\n");
                        else if ((unsigned char)*pp == T_NEWLINE)
                        {
                            char *p = (char *)pp;
                            MMPrintString(": \"");
                            SymSetProgram((unsigned char *)PSRAMblock + (i - 1) * MAX_PROG_SIZE); // the slot's own names
                            SymSetLibrary((unsigned char *)PSRAMblock + (i - 1) * MAX_PROG_SIZE); // (a library's are library symbols)
                            buff[0] = '\'';
                            buff[1] = '#';
                            while (buff[0] == '\'' && buff[1] == '#')
                                p = (char *)llist((unsigned char *)buff, (unsigned char *)p);
                            SymSetLibrary(LibPresent() ? LibMemory : NULL);
                            SymSetProgram(ProgMemory);
                            MMPrintString(buff);
                            MMPrintString("\"\r\n");
                        }
                        else
                            PrintImageSlotHeader(pp);
                        k = 1;
                        break;
                    }
                if (k == 0)
                {
                    MMPrintString(" RAM Slot ");
                    PInt(i);
                    MMPrintString(" available\r\n");
                }
            }
        }
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"FILE LOAD")))
    {
        THREADS_NONE(); // (not while threads run, as from V8.00.00b5, when its loader still cleared the runtime)
        int overwrite = 0;
        getcsargs(&p, 5);
        if (!(argc == 3 || argc == 5))
            SyntaxError();
        ;
        int i = getint(argv[0], 1, MAXRAMSLOTS);
        if (argc == 5)
        {
            if (checkstring(argv[4], (unsigned char *)"O") || checkstring(argv[4], (unsigned char *)"OVERWRITE"))
                overwrite = 1;
            else
                SyntaxError();
            ;
        }
        if (i == MAXRAMSLOTS && RamLibMemory)
            error("RAM slot % holds the library", MAXRAMSLOTS);
        uint8_t *c = (uint8_t *)(PSRAMblock + ((i - 1) * MAX_PROG_SIZE));
        if (c == ProgMemory)
            error("RAM slot % holds the running program", i); // (RAM RUN n, then a load into n)
        if (*(uint32_t *)c != 0 && overwrite == 0)
            error("Already programmed");
        unsigned char fname[STRINGSIZE + 2];
        FileNameLiteral(argv[2], fname);
        RamFileLoad(fname, c); // (the running program goes on as it was: RamFileLoad)
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"SAVE")))
    {
        int i = getint(p, 1, MAXRAMSLOTS);
        if (i == MAXRAMSLOTS && RamLibMemory)
            error("RAM slot % holds the library", MAXRAMSLOTS);
        uint8_t *c = (uint8_t *)(PSRAMblock + ((i - 1) * MAX_PROG_SIZE));
        if (*(uint32_t *)c != 0)
            error("Already programmed");
        uint8_t *q = ProgMemory;
        memcpy(c, q, MAX_PROG_SIZE);
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LOAD")))
    {
        if (ProgramRunning())
            StandardError(10);
        int j = (Option.PROG_FLASH_SIZE >> 2), i = getint(p, 1, MAXRAMSLOTS);
        uint8_t *q = (uint8_t *)(PSRAMblock + ((i - 1) * MAX_PROG_SIZE));
        if (!(*q == T_NEWLINE))
            error("RAM slot empty");
        disable_interrupts_pico();
        safe_flash_range_erase(PROGSTART, MAX_PROG_SIZE);
        enable_interrupts_pico();
        j = (MAX_PROG_SIZE >> 2);
        // busy_wait_us, not uSec: on the WiFi and Bluetooth builds uSec polls the network, and an error raised there,
        // between the erase and the program, left it erased (as the options sector, issue #172).
        busy_wait_us(250000);
        int *pp = (int *)flash_progmemory;
        while (j--)
            if (*pp++ != 0xFFFFFFFF)
            {
                error("Erase error");
            }
        disable_interrupts_pico();
        uint8_t *writebuff = GetTempMemory(4096);
        if (*q == 0xFF)
        {
            enable_interrupts_pico();
            FlashWriteInit(PROGRAM_FLASH);
            safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
            FlashWriteByte(0);
            FlashWriteByte(0);
            FlashWriteByte(0); // terminate the program in flash
            FlashWriteClose();
            error("Flash slot empty");
        }
        for (int k = 0; k < MAX_PROG_SIZE; k += 4096)
        {
            for (int j = 0; j < 4096; j++)
                writebuff[j] = *q++;
            safe_flash_range_program((PROGSTART + k), writebuff, 4096);
        }
        enable_interrupts_pico();
        FlashLoad = 0;
        SymSetProgram(ProgMemory); // the new program's table (EDIT or LIST may follow on this line)
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"CHAIN")))
    {
        THREAD_MAIN_ONLY(); // (a thread cannot replace the program: Thread.c)
        if (!CurrentLinePtr)
            error("Invalid at command prompt");
        int i = getint(p, 0, MAXRAMSLOTS);
        unsigned char *slotmem = i ? (unsigned char *)(PSRAMblock + ((i - 1) * MAX_PROG_SIZE))
                                   : (unsigned char *)(flash_target_contents + MAXFLASHSLOTS * MAX_PROG_SIZE);
        if (!(*slotmem == T_NEWLINE))
            error("RAM slot empty"); // (before the switch: the program in memory stays)
        ProgMemory = slotmem;
        THREADS_END(); // (its threads end with the program it replaces, as CHAIN's do)
        FlashLoad = i;
        if (PrepareProgram(true))
        {
            PrintPreprogramError();
            return;
        }
        ChainedProgram = true; /* LIBRARY LOAD refuses to run in it (Commands.c) */
        nextstmt = (unsigned char *)ProgMemory;
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"RUN")))
    {
        THREAD_MAIN_ONLY(); // (a thread cannot replace the program: Thread.c)
        int i = getint(p, 0, MAXRAMSLOTS);
        unsigned char *slotmem = i ? (unsigned char *)(uint8_t *)PSRAMblock + ((i - 1) * MAX_PROG_SIZE)
                                   : (unsigned char *)(flash_target_contents + MAXFLASHSLOTS * MAX_PROG_SIZE);
        if (!(*slotmem == T_NEWLINE))
            error("RAM slot empty"); // (before the switch: the program in memory stays)
        ProgMemory = slotmem;
        ClearRuntime(true);
        FlashLoad = i;
        if (PrepareProgram(true))
        {
            PrintPreprogramError();
            return;
        }
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
        OSK_OnRunStart(); // as RUN: gone until the program uses KEYBOARD ON
#endif
        // Create a global constant MM.CMDLINE$ containing the empty string.
        //        (void) findvar((unsigned char *)"MM.CMDLINE$", V_FIND | V_DIM_VAR | T_CONST);
        if (LibPresent())
            ExecuteProgram(LibMemory); // run anything that might be in the library
        nextstmt = (unsigned char *)ProgMemory;
    }
    else
        SyntaxError();
    ;
}
#endif
void flashpackline(uint32_t *data, int width, int linenum)
{
    uint8_t *s = (uint8_t *)data;
    uint8_t *d = s;
    for (int i = 0; i < width; i += 2)
    {
        uint32_t r888 = (*s++);
        r888 |= (*s++) << 8;
        r888 |= (*s++) << 16;
        s++;
        *d = RGB121(r888);
        r888 = (*s++);
        r888 |= (*s++) << 8;
        r888 |= (*s++) << 16;
        s++;
        *d++ |= (RGB121(r888)) << 4;
    }
}
uint32_t flashwritepointer;

// External flash write function
void writetoflash(uint8_t *buffer, int length)
{
    safe_flash_range_program(flashwritepointer, buffer, RoundUptoPage(length));
    flashwritepointer += length;
}

// External line callback function
// FLASH LOAD IMAGE's first pass: every line decoded, none kept
static bool checkBMPlinecallback(int *imagewidth, int *imageheight, uint32_t *linedata, int *linenumber)
{
    return true;
}

bool writetoflashcallback(int *imagewidth, int *imageheight, uint32_t *linedata, int *linenumber)
{
    static uint8_t *writebuf = NULL;
    static int bufpointer = 0;

    // Initialize on first line
    if (*linenumber == 0)
    {
        writebuf = GetMemory(1024);
        bufpointer = 8;
        uint32_t *p = (uint32_t *)writebuf;
        p[0] = *imagewidth;
        p[1] = *imageheight;
    }

    // Check if image fits in flash
    if (((*imagewidth + 1) / 2) * (*imageheight) > MAX_PROG_SIZE - 8)
    {
        MMPrintString("Error: Image too large for flash region\r\n");
        if (writebuf)
        {
            FreeMemorySafe((void **)&writebuf);
        }
        return false;
    }

    // Convert RGB888 to packed RGB121 (2 pixels per byte)
    flashpackline(linedata, *imagewidth, *linenumber);

    // Calculate number of valid bytes in linedata after packing (blit121 reads rows of (w+1)/2 bytes)
    int packedBytes = (*imagewidth + 1) / 2;
    uint8_t *packedData = (uint8_t *)linedata;

    // Copy packed data to write buffer, flushing when full
    int bytesToCopy = packedBytes;
    int sourceOffset = 0;

    while (bytesToCopy > 0)
    {
        // Calculate space remaining in buffer
        int spaceAvailable = 1024 - bufpointer;

        // Determine how many bytes to copy in this iteration
        int copySize = (bytesToCopy < spaceAvailable) ? bytesToCopy : spaceAvailable;

        // Copy data to write buffer
        memcpy(writebuf + bufpointer, packedData + sourceOffset, copySize);
        bufpointer += copySize;
        sourceOffset += copySize;
        bytesToCopy -= copySize;

        // If buffer is full, write to flash
        if (bufpointer == 1024)
        {
            writetoflash(writebuf, 1024);
            bufpointer = 0;
        }
    }

    // On last line, flush any remaining data and cleanup
    if (*linenumber == *imageheight - 1)
    {
        if (bufpointer > 0)
        {
            writetoflash(writebuf, bufpointer);
        }
        FreeMemorySafe((void **)&writebuf);
        bufpointer = 0;
    }

    return true;
}

/* Base address of image slot 'slot' for BLIT FLASH, TILEMAP and MM.INFO(FLASH
   ADDRESS).  Slots 1..MAXFLASHSLOTS are the flash slots.  On the RP2350 the
   slots above them are the RAM slots 1..MAXRAMSLOTS in PSRAM, laid out exactly
   like a flash slot (8-byte width/height header, then packed RGB121 rows), so
   every consumer reads either kind through this one pointer and a program moves
   an image between flash and PSRAM by changing a slot number.  RAM images are
   volatile: psram_init() wipes every slot that does not hold a program. */
uint8_t *ImageSlotAddress(int slot)
{
    if (slot < 1 || slot > MAXIMAGESLOTS)
        error("Invalid slot %", slot);
    if (slot <= MAXFLASHSLOTS)
        return (uint8_t *)(flash_target_contents + (slot - 1) * MAX_PROG_SIZE);
#ifdef rp2350
    if (!PSRAMsize)
        error("PSRAM not enabled");
    return (uint8_t *)(PSRAMblock + (slot - MAXFLASHSLOTS - 1) * MAX_PROG_SIZE);
#else
    return NULL;
#endif
}

/* Prints what a non-program slot holds - ": image w x h" when the slot starts
   with a plausible FLASH LOAD IMAGE header - and ends the line either way. */
static void PrintImageSlotHeader(int *pp)
{
    uint32_t *hdr = (uint32_t *)pp;
    if (hdr[0] >= 1 && hdr[0] <= 3840 && hdr[1] >= 1 && hdr[1] <= 2160)
    {
        MMPrintString(": image ");
        PInt(hdr[0]);
        MMPrintString(" x ");
        PInt(hdr[1]);
    }
    MMPrintString("\r\n");
}

#ifdef rp2350
/* FLASH LOAD IMAGE into a RAM slot: the same packed layout writetoflashcallback
   produces, written straight to PSRAM with no staging buffer. */
static uint8_t *ramwritepointer;
static bool writetoramcallback(int *imagewidth, int *imageheight, uint32_t *linedata, int *linenumber)
{
    if (*linenumber == 0)
    {
        uint32_t *hdr = (uint32_t *)ramwritepointer;
        hdr[0] = *imagewidth;
        hdr[1] = *imageheight;
        ramwritepointer += 8;
    }
    flashpackline(linedata, *imagewidth, *linenumber);
    int packedBytes = (*imagewidth + 1) / 2;
    memcpy(ramwritepointer, linedata, packedBytes);
    ramwritepointer += packedBytes;
    return true;
}
#endif

void MIPS16 cmd_flash(void)
{
    unsigned char *p;
    if ((p = checkstring(cmdline, (unsigned char *)"ERASE ALL")))
    {
        if (ProgramRunning())
            StandardError(10);
        //        uint32_t j = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE;
        int k = MAXFLASHSLOTS;
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE)
            k--;
        uSec(250000);
        disable_interrupts_pico();
        for (int i = 0; i < k; i++)
        {
            uint32_t j = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + (i * MAX_PROG_SIZE);
            safe_flash_range_erase(j, MAX_PROG_SIZE);
        }
        enable_interrupts_pico();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"ERASE")))
    {
        int i = getint(p, 1, MAXFLASHSLOTS);
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        uint32_t j = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + ((i - 1) * MAX_PROG_SIZE);
        uSec(250000);
        disable_interrupts_pico();
        safe_flash_range_erase(j, MAX_PROG_SIZE);
        enable_interrupts_pico();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LOAD IMAGE")))
    {
        getcsargs(&p, 5);
        bool overwrite = false;
        if (!(argc == 3 || argc == 5))
            SyntaxError();
        ;
        int i = getint(argv[0], 1, MAXIMAGESLOTS);
        if (argc == 5)
        {
            if (checkstring(argv[4], (unsigned char *)"O") || checkstring(argv[4], (unsigned char *)"OVERWRITE"))
                overwrite = true;
            else
                SyntaxError();
        }
        /* Slots above the flash ones are RAM slots in PSRAM (RP2350 only);
           ImageSlotAddress() errors if there is no PSRAM. */
        bool toram = (i > MAXFLASHSLOTS);
        uint32_t *c = (uint32_t *)ImageSlotAddress(i);
#ifdef rp2350
        if (i == MAXIMAGESLOTS && RamLibMemory)
            error("RAM slot % holds the library", MAXRAMSLOTS);
#endif
        if (!toram && Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        if ((toram ? *c != 0 : *c != 0xFFFFFFFF) && overwrite == false)
            error("Already programmed");
        if (!InitSDCard())
            return;
        // open the file
        char *pp = (char *)getFstring(argv[2]);
        AppendDefaultExtension((char *)pp, ".bmp");
        BMPfnbr = FindFreeFileNbr();
        if (!BasicFileOpen((char *)pp, BMPfnbr, FA_READ))
            return;
        int width, height;
        decodeBMPheader(&width, &height);
        /* Reject a bad or oversize file before anything is erased */
        if (width < 1 || width > 3840 || height < 1 || height > 2160)
        {
            FileClose(BMPfnbr);
            error("Invalid BMP file");
        }
        if (((width + 1) / 2) * height + 8 > MAX_PROG_SIZE)
        {
            FileClose(BMPfnbr);
            error("Image too large for slot");
        }
        // the whole file decoded once with nothing kept, so that one decodeBMP refuses (a header it does not
        // take, RLE data that ends early...) leaves the slot as it was: erased and written only after that
        linecallback = checkBMPlinecallback;
        decodeBMP(1);
        onBMPSeek(0, 0);
        if (!CurrentLinePtr)
        {
            MMPrintString("Saving ");
            MMPrintString(pp);
            MMPrintString(toram ? " to RAM slot " : " to flash slot ");
            PInt(toram ? i - MAXFLASHSLOTS : i);
            PRet();
            MMPrintString("Image is ");
            PInt(width);
            MMPrintString(" by ");
            PInt(height);
            MMPrintString(" RGB121 pixels\r\n");
        }
#ifdef rp2350
        if (toram)
        {
            memset(c, 0, MAX_PROG_SIZE);
            ramwritepointer = (uint8_t *)c;
            linecallback = writetoramcallback;
            decodeBMP(1);
            FileClose(BMPfnbr);
            linecallback = NULL;
            return;
        }
#endif
        uSec(100000);
        FlashWriteInit(i);
        safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
        int j = MAX_PROG_SIZE / 4;
        int *ppp = (int *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        while (j--)
            if (*ppp++ != 0xFFFFFFFF)
            {
                enable_interrupts_pico();
                error("Flash erase problem");
            }
        flashwritepointer = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + (i - 1) * MAX_PROG_SIZE;
        linecallback = writetoflashcallback;
        decodeBMP(1);
        FileClose(BMPfnbr);
        linecallback = NULL;
        enable_interrupts_pico();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"OVERWRITE")))
    {
        if (ProgramRunning())
            StandardError(10);
        int i = getint(p, 1, MAXFLASHSLOTS);
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        uint32_t j = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + ((i - 1) * MAX_PROG_SIZE);
        uSec(250000);
        disable_interrupts_pico();
        safe_flash_range_erase(j, MAX_PROG_SIZE);
        enable_interrupts_pico();
        j = (MAX_PROG_SIZE >> 2);
        // busy_wait_us, not uSec: on the WiFi and Bluetooth builds uSec polls the network, and an error raised there,
        // between the erase and the program, left it erased (as the options sector, issue #172).
        busy_wait_us(250000);
        int *pp = (int *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        while (j--)
            if (*pp++ != 0xFFFFFFFF)
            {
                error("Erase error");
            }
        disable_interrupts_pico();
        uint8_t *q = ProgMemory;
        uint8_t *writebuff = GetTempMemory(4096);
        for (int k = 0; k < MAX_PROG_SIZE; k += 4096)
        {
            for (int j = 0; j < 4096; j++)
                writebuff[j] = *q++;
            safe_flash_range_program(FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + ((i - 1) * MAX_PROG_SIZE + k), writebuff, 4096);
        }
        enable_interrupts_pico();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LIST")))
    {
        int j, i, k;
        int *pp;
        p = OutputRedirect(p); // FLASH LIST #n [, n, ALL]
        getcsargs(&p, 3);
        if (argc)
        {
            int i = getint(argv[0], 1, MAXFLASHSLOTS);
            if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
                StandardErrorParam(25, MAXFLASHSLOTS);
            if (ConsoleRedirect && argc == 1)
                error("ALL needed with #n"); // the paged listing would print PRESS ANY KEY to #n and wait
            unsigned char *slotmem = (unsigned char *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
            if (!(argc == 1 || (argc == 3 && checkstring(argv[2], (unsigned char *)"ALL"))))
                SyntaxError(); // (before the switch: the program in memory stays)
            if (argc == 1 && CurrentLinePtr)
                StandardError(10); // a paged listing is the prompt's: ALL in a program (Peter)
            if ((unsigned char)*slotmem != T_NEWLINE)
            {
                ConsoleRedirect = 0;
                return; // (an empty slot: nothing listed, and the program in memory stays)
            }
            ProgMemory = slotmem;
            SymSetProgram(ProgMemory); // list the slot's names from its own symbol table
            SymSetLibrary(ProgMemory); // (a library's names are library symbols)
            if (!ConsoleRedirect && Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
            {
                ClearScreen(gui_bcolour);
                CurrentX = 0;
                CurrentY = 0;
            }
            if (argc == 1)
                ListProgram(ProgMemory, false);
            else if (argc == 3 && checkstring(argv[2], (unsigned char *)"ALL"))
            {
                ListProgram(ProgMemory, true);
            }
            else
                SyntaxError();
            ;
            ProgMemory = (unsigned char *)flash_progmemory;
            SymSetLibrary(LibPresent() ? LibMemory : NULL);
            SymSetProgram(ProgMemory);
        }
        else
        {
            int n = MAXFLASHSLOTS;
            if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE)
                n--;
            for (i = 1; i <= n; i++)
            {
                k = 0;
                j = MAX_PROG_SIZE >> 2;
                pp = (int *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
                while (j--)
                    if (*pp++ != 0xFFFFFFFF)
                    {
                        char buff[STRINGSIZE] = {0};
                        MMPrintString(" Slot ");
                        PInt(i);
                        MMPrintString(" in use");
                        pp--;
                        if ((unsigned char)*pp == T_NEWLINE)
                        {
                            char *p = (char *)pp;
                            MMPrintString(": \"");
                            SymSetProgram((unsigned char *)flash_target_contents + (i - 1) * MAX_PROG_SIZE); // the slot's own names
                            SymSetLibrary((unsigned char *)flash_target_contents + (i - 1) * MAX_PROG_SIZE); // (a library's are library symbols)
                            buff[0] = '\'';
                            buff[1] = '#';
                            while (buff[0] == '\'' && buff[1] == '#')
                                p = (char *)llist((unsigned char *)buff, (unsigned char *)p);
                            SymSetLibrary(LibPresent() ? LibMemory : NULL);
                            SymSetProgram(ProgMemory);
                            MMPrintString(buff);
                            MMPrintString("\"\r\n");
                        }
                        else
                            PrintImageSlotHeader(pp);
                        k = 1;
                        break;
                    }
                if (k == 0)
                {
                    MMPrintString(" Slot ");
                    PInt(i);
                    MMPrintString(" available\r\n");
                }
            }
            if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE)
            {
                MMPrintString(" Slot ");
                PInt(MAXFLASHSLOTS);
                MMPrintString(" in use: Library\r\n");
            }
        }
        ConsoleRedirect = 0;
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"MODBUFF LOAD")))
    {
        int fsize;
        getcsargs(&p, 1);
        if (!(argc == 1))
            SyntaxError();
        ;
        int fnbr = FindFreeFileNbr();
        if (!InitSDCard())
            return;
        char *pp = (char *)getFstring(argv[0]);
        fsize = FileSize((char *)pp);
        if (!BasicFileOpen((char *)pp, fnbr, FA_READ))
            return;
        if (RoundUpK4(fsize) > ModBuffSize)
            error("File too large for modbuffer");
        char *r = GetTempMainMemory(256);
        uint32_t j = ModBuffStart;
        disable_interrupts_pico();
        safe_flash_range_erase(j, RoundUpK4(fsize));
        enable_interrupts_pico();
        while (!FileEOF(fnbr))
        {
            memset(r, 0, 256);
            for (int i = 0; i < 256; i++)
            {
                if (FileEOF(fnbr))
                    break;
                r[i] = FileGetChar(fnbr);
            }
            disable_interrupts_pico();
            safe_flash_range_program(j, (uint8_t *)r, 256);
            enable_interrupts_pico();
            routinechecks();
            j += 256;
        }
        FileClose(fnbr);
        FlashWriteClose();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"DISK LOAD")))
    {
        int fsize, overwrite = 0;
        getcsargs(&p, 5);
        if (!(argc == 3 || argc == 5))
            SyntaxError();
        ;
        int i = getint(argv[0], 1, MAXFLASHSLOTS);
        if (argc == 5)
        {
            if (checkstring(argv[4], (unsigned char *)"O") || checkstring(argv[4], (unsigned char *)"OVERWRITE"))
                overwrite = 1;
            else
                SyntaxError();
            ;
        }
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        uint32_t *c = (uint32_t *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        if (*c != 0xFFFFFFFF && overwrite == 0)
            error("Already programmed");
        int fnbr = FindFreeFileNbr();
        if (!InitSDCard())
            return;
        char *pp = (char *)getFstring(argv[2]);
        fsize = FileSize((char *)pp);
        if (!BasicFileOpen((char *)pp, fnbr, FA_READ))
            return;
        if (fsize > MAX_PROG_SIZE)
            error("File size % cannot exceed %", fsize, MAX_PROG_SIZE);
        FlashWriteInit(i);
        safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
        int j = MAX_PROG_SIZE / 4;
        int *ppp = (int *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        while (j--)
            if (*ppp++ != 0xFFFFFFFF)
            {
                enable_interrupts_pico();
                error("Flash erase problem");
            }
        for (int k = 0; k < fsize; k++)
        { // write to the flash byte by byte
            FlashWriteByte(FileGetChar(fnbr));
        }
        FileClose(fnbr);
        FlashWriteClose();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"SAVE")))
    {
        if (ProgramRunning())
            StandardError(10);
        int i = getint(p, 1, MAXFLASHSLOTS);
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        uint32_t *c = (uint32_t *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        if (*c != 0xFFFFFFFF)
            error("Already programmed");
        ;
        uint32_t j = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + ((i - 1) * MAX_PROG_SIZE);
        uSec(250000);
        disable_interrupts_pico();
        safe_flash_range_erase(j, MAX_PROG_SIZE);
        enable_interrupts_pico();
        j = (MAX_PROG_SIZE >> 2);
        // busy_wait_us, not uSec: on the WiFi and Bluetooth builds uSec polls the network, and an error raised there,
        // between the erase and the program, left it erased (as the options sector, issue #172).
        busy_wait_us(250000);
        int *pp = (int *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        while (j--)
            if (*pp++ != 0xFFFFFFFF)
            {
                error("Erase error");
            }
        disable_interrupts_pico();
        uint8_t *q = (uint8_t *)ProgMemory;
        uint8_t *writebuff = (uint8_t *)GetTempMemory(4096);
        for (int k = 0; k < MAX_PROG_SIZE; k += 4096)
        {
            for (int j = 0; j < 4096; j++)
                writebuff[j] = *q++;
            safe_flash_range_program(FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + ((i - 1) * MAX_PROG_SIZE + k), (uint8_t *)writebuff, 4096);
        }
        enable_interrupts_pico();
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"LOAD")))
    {
        if (ProgramRunning())
            StandardError(10);
        int j = (Option.PROG_FLASH_SIZE >> 2), i = getint(p, 1, MAXFLASHSLOTS);
        uint8_t *q = (uint8_t *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE);
        if (!(*q == T_NEWLINE))
            error("Flash slot empty");
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        disable_interrupts_pico();
        safe_flash_range_erase(PROGSTART, MAX_PROG_SIZE);
        enable_interrupts_pico();
        j = (MAX_PROG_SIZE >> 2);
        // busy_wait_us, not uSec: on the WiFi and Bluetooth builds uSec polls the network, and an error raised there,
        // between the erase and the program, left it erased (as the options sector, issue #172).
        busy_wait_us(250000);
        int *pp = (int *)flash_progmemory;
        while (j--)
            if (*pp++ != 0xFFFFFFFF)
            {
                error("Erase error");
            }
        disable_interrupts_pico();
        uint8_t *writebuff = GetTempMemory(4096);
        if (*q == 0xFF)
        {
            enable_interrupts_pico();
            FlashWriteInit(PROGRAM_FLASH);
            safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
            FlashWriteByte(0);
            FlashWriteByte(0);
            FlashWriteByte(0); // terminate the program in flash
            FlashWriteClose();
            error("Flash slot empty");
        }
        for (int k = 0; k < MAX_PROG_SIZE; k += 4096)
        {
            for (int j = 0; j < 4096; j++)
                writebuff[j] = *q++;
            safe_flash_range_program((PROGSTART + k), writebuff, 4096);
        }
        enable_interrupts_pico();
        FlashLoad = 0;
        SymSetProgram(ProgMemory); // the new program's table (EDIT or LIST may follow on this line)
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"CHAIN")))
    {
        THREAD_MAIN_ONLY(); // (a thread cannot replace the program: Thread.c)
        if (!CurrentLinePtr)
            error("Invalid at command prompt");
        int i = getint(p, 0, MAXFLASHSLOTS);
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        unsigned char *slotmem = i ? (unsigned char *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE)
                                   : (unsigned char *)(flash_target_contents + MAXFLASHSLOTS * MAX_PROG_SIZE);
        if (!(*slotmem == T_NEWLINE))
            error("Flash slot empty"); // (before the switch: the program in memory stays)
        ProgMemory = slotmem;
        THREADS_END(); // (its threads end with the program it replaces, as CHAIN's do)
        FlashLoad = i;
        if (PrepareProgram(true))
        {
            PrintPreprogramError();
            return;
        }
        ChainedProgram = true; /* LIBRARY LOAD refuses to run in it (Commands.c) */
        nextstmt = (unsigned char *)ProgMemory;
    }
    else if ((p = checkstring(cmdline, (unsigned char *)"RUN")))
    {
        THREAD_MAIN_ONLY(); // (a thread cannot replace the program: Thread.c)
        int i = getint(p, 0, MAXFLASHSLOTS);
        if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && i == MAXFLASHSLOTS)
            StandardErrorParam(25, MAXFLASHSLOTS);
        unsigned char *slotmem = i ? (unsigned char *)(flash_target_contents + (i - 1) * MAX_PROG_SIZE)
                                   : (unsigned char *)(flash_target_contents + MAXFLASHSLOTS * MAX_PROG_SIZE);
        if (!(*slotmem == T_NEWLINE))
            error("Flash slot empty"); // (before the switch: the program in memory stays)
        ProgMemory = slotmem;
        ClearRuntime(true);
        FlashLoad = i;
        if (PrepareProgram(true))
        {
            PrintPreprogramError();
            return;
        }
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
        OSK_OnRunStart(); // as RUN: gone until the program uses KEYBOARD ON
#endif
        // Create a global constant MM.CMDLINE$ containing the empty string.
        //        (void) findvar((unsigned char *)"MM.CMDLINE$", V_FIND | V_DIM_VAR | T_CONST);
        if (LibPresent())
            ExecuteProgram(LibMemory); // run anything that might be in the library
        nextstmt = (unsigned char *)ProgMemory;
    }
#if HAS_USB_MSC
    /* FLASH PICO filename
     * Write a UF2 file from A: or B: directly to a Pico in BOOTSEL mode on C:.
     * FatFS is bypassed on the write side: each 512-byte UF2 sector is sent via
     * disk_write(pdrv=1) to the data area of the bootrom virtual FAT disk.
     * This avoids the FAT-window issue that prevents files > 1 MB from being
     * written correctly through normal FatFS f_write on the bootrom's virtual disk. */
    else if ((p = checkstring(cmdline, (unsigned char *)"UF2")))
    {
        /* --- check USB drive is present ----------------------------------- */
        if (!usb_msc_is_mounted())
            error("No Pico in boot mode on USB");

        /* --- resolve UF2 filename ----------------------------------------- */
        char *fname = (char *)getFstring(p);
        int waste = 0;
        int srcfs_type = drivecheck(fname, &waste);
        if (srcfs_type == USBFILE)
            error("Source cannot be the USB (C:) drive");
        int srcfs_save = FatFSFileSystem;
        FatFSFileSystem = srcfs_type - 1; /* 0 = flash (A:), 1 = SD (B:) */

        /* add .uf2 extension if no extension given — check after any drive prefix */
        char *fn_resolved = (char *)GetTempStrMemory();
        strcpy(fn_resolved, fname); /* keep drive prefix intact */
        AppendDefaultExtension(fn_resolved, ".uf2");

        /* --- open source file for reading --------------------------------- */
        int fnbr = FindFreeFileNbr();
        if (!BasicFileOpen(fn_resolved, fnbr, FA_READ))
        {
            FatFSFileSystem = srcfs_save;
            return;
        }

        /* --- ensure USB diskio layer is initialised ----------------------- */
        /* disk_initialize is normally called via f_mount inside InitUSBDrive,
         * but that only runs when FatFSFileSystem==2.  When the source file is
         * on A: or B:, USBDriveStat may still have STA_NOINIT set even though
         * the device is enumerated.  Call it explicitly when needed.          */
        if (USBDriveStat & STA_NOINIT)
        {
            if (disk_initialize(1) & STA_NOINIT)
            {
                FileClose(fnbr);
                FatFSFileSystem = srcfs_save;
                error("Cannot initialise boot Pico USB drive");
            }
        }

        /* --- stream UF2 sectors to the bootrom virtual disk --------------- */
        /* The RP2040/RP2350 bootrom processes every written sector that
         * carries valid UF2 magic, regardless of LBA.  No BPB parsing is
         * needed; write the UF2 file sequentially from LBA 0.              */
        uint8_t sector[512];
        uint32_t lba = 0;
        uint32_t written = 0;
        unsigned int nbr = 0;

        if (!CurrentLinePtr)
        {
            MMPrintString("Flashing Pico...\r\n");
        }

        while (!FileEOF(fnbr))
        {
            FileGetData(fnbr, sector, 512, &nbr);
            if (FSerror || nbr == 0)
                break;
            if (nbr < 512)
                memset(sector + nbr, 0, 512 - nbr); /* pad final partial sector */
            if (disk_write(1, sector, lba, 1) != RES_OK)
            {
                FileClose(fnbr);
                FatFSFileSystem = srcfs_save;
                error("USB write failed at sector %", (int)lba);
            }
            lba++;
            written++;
        }

        FileClose(fnbr);
        FatFSFileSystem = srcfs_save;
        ErrorCheck(0);

        if (!CurrentLinePtr)
        {
            MMPrintString("Done - ");
            PInt((int)written);
            MMPrintString(" sectors written\r\n");
        }
    }
#endif /* HAS_USB_MSC */
    else
        SyntaxError();
    ;
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

// FATFSFILE, or USBFILE when a FatFs error belongs to C:: the open file's own drive, else the
// drive the command is working on. Every FatFs error was B:'s, so a disk error on C: reset B:
static int FatFsErrorType(int fnbr)
{
#if HAS_USB_MSC
    if (fnbr > 0 && fnbr <= MAXOPENFILES && filesource[fnbr] == FATFSFILE && FileTable[fnbr].fptr != NULL)
        return FileTable[fnbr].fptr->obj.fs == &FatFs_USB ? USBFILE : FATFSFILE;
    return FatFSFileSystem == 2 ? USBFILE : FATFSFILE;
#else
    return FATFSFILE;
#endif
}
void ErrorCheck(int fnbr)
{ // checks for an error, if fnbr is specified frees up the filehandle before sending error
    int e, type;
    e = (int)FSerror;
    type = FatFsErrorType(fnbr); // before the file is closed
    if (fnbr != 0 && e != 0)
        ForceFileClose(fnbr);
    if (e >= 1 && e <= 19)
        ErrorThrow(e, type);
    if (e < 0 && e >= -84)
        ErrorThrow(e, FLASHFILE);
    return;
}
char *GetCWD(void)
{
    char *b;
    b = GetTempStrMemory();
    if (FatFSFileSystem)
    {
        if (!InitSDCard())
            return b;
#if FF_VOLUMES >= 2
        FSerror = f_getcwd(b, STRINGSIZE);
        ErrorCheck(0);
        return b;
#else
        b[0] = 'B';
        b[1] = ':';
        FSerror = f_getcwd(b + 2, STRINGSIZE - 2);
        ErrorCheck(0);
        return b;
#endif
    }
    else
    {
        fullpath("");
        strcpy(b, "A:");
        strcat(b, fullpathname[FatFSFileSystem]);
        return b;
    }
}

void cmd_LoadImage(unsigned char *p)
{
    //    int fnbr;
    int xOrigin = 0, yOrigin = 0;
    int xRead = 0, yRead = 0;
    int mode = -1;
    // get the command line arguments
    getcsargs(&p, 11); // this MUST be the first executable line in the function
    if (argc == 0)
        StandardError(2);
    if (!InitSDCard())
        return;
    p = getFstring(argv[0]); // get the file name

    xOrigin = yOrigin = 0;
    if (argc >= 3 && *argv[2])
        xOrigin = getinteger(argv[2]); // get the x origin (optional) argument
    if (argc >= 5 && *argv[4])
        yOrigin = getinteger(argv[4]); // get the y origin (optional) argument
    if (argc >= 7 && *argv[6])
        mode = getint(argv[6], -1, 7); // get the y origin (optional) argument
    if (mode == 3 || mode == 7)
        error("RGB565 dithering not yet supported");
    if (argc >= 9 && *argv[8])
        xRead = getint(argv[8], 0, 1919); // get the y origin (optional) argument
    if (argc == 11)
        yRead = getint(argv[10], 0, 1079); // get the y origin (optional) argument
    // open the file
    AppendDefaultExtension((char *)p, ".bmp");
    BMPfnbr = FindFreeFileNbr();
    if (!BasicFileOpen((char *)p, BMPfnbr, FA_READ))
        return;
    ReadAndDisplayBMP(BMPfnbr, mode, xRead, yRead, xOrigin, yOrigin);
    FileClose(BMPfnbr);
    if (Option.Refresh)
        Display_Refresh();
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

static uint g_nInFileSize;
static uint g_nInFileOfs;
static int jpgfnbr;

// Dithering modes - bit layout: [method(bit2)][format(bits 1-0)]
// Bit 2: 0=Floyd-Steinberg, 1=Atkinson
// Bits 1-0: 00=RGB121, 01=RGB222, 10=RGB332, 11=reserved for RGB565
#define DITHER_NONE -1
#define DITHER_FS_RGB121 0       // 0b000
#define DITHER_FS_RGB222 1       // 0b001
#define DITHER_FS_RGB332 2       // 0b010
#define DITHER_ATKINSON_RGB121 4 // 0b100
#define DITHER_ATKINSON_RGB222 5 // 0b101
#define DITHER_ATKINSON_RGB332 6 // 0b110

// Extract mode components
#define DITHER_METHOD(mode) ((mode) >> 2)  // 0=Floyd-Steinberg, 1=Atkinson
#define DITHER_FORMAT(mode) ((mode) & 0x3) // 0=RGB121, 1=RGB222, 2=RGB332, 3=RGB565

// Format identifiers
#define FORMAT_RGB121 0
#define FORMAT_RGB222 1
#define FORMAT_RGB332 2
#define FORMAT_RGB565 3

// Convert RGB888 to RGB121 with dithering
uint8_t rgb888_to_rgb121_dither(int16_t r, int16_t g, int16_t b)
{
    r = (r < 0) ? 0 : (r > 255) ? 255
                                : r;
    g = (g < 0) ? 0 : (g > 255) ? 255
                                : g;
    b = (b < 0) ? 0 : (b > 255) ? 255
                                : b;
    uint8_t r1 = (r >= 128) ? 1 : 0;
    uint8_t g2 = (g * 3 + 127) / 255;
    uint8_t b1 = (b >= 128) ? 1 : 0;
    return (r1 << 3) | (g2 << 1) | b1;
}

// Convert RGB888 to RGB222 with dithering
uint8_t rgb888_to_rgb222_dither(int16_t r, int16_t g, int16_t b)
{
    r = (r < 0) ? 0 : (r > 255) ? 255
                                : r;
    g = (g < 0) ? 0 : (g > 255) ? 255
                                : g;
    b = (b < 0) ? 0 : (b > 255) ? 255
                                : b;
    uint8_t r2 = (r * 3 + 127) / 255;
    uint8_t g2 = (g * 3 + 127) / 255;
    uint8_t b2 = (b * 3 + 127) / 255;
    return (r2 << 4) | (g2 << 2) | b2;
}

// Convert RGB888 to RGB332 with dithering
uint8_t rgb888_to_rgb332_dither(int16_t r, int16_t g, int16_t b)
{
    r = (r < 0) ? 0 : (r > 255) ? 255
                                : r;
    g = (g < 0) ? 0 : (g > 255) ? 255
                                : g;
    b = (b < 0) ? 0 : (b > 255) ? 255
                                : b;
    uint8_t r3 = (r * 7 + 127) / 255;
    uint8_t g3 = (g * 7 + 127) / 255;
    uint8_t b2 = (b * 3 + 127) / 255;
    return (r3 << 5) | (g3 << 2) | b2;
}

// Convert quantized color back to RGB888
static inline void unpack_rgb121(uint8_t packed, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint8_t r1 = (packed >> 3) & 1;
    uint8_t g2 = (packed >> 1) & 3;
    uint8_t b1 = packed & 1;
    *r = r1 ? 255 : 0;
    *g = (g2 * 255) / 3;
    *b = b1 ? 255 : 0;
}

static inline void unpack_rgb222(uint8_t packed, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint8_t r2 = (packed >> 4) & 3;
    uint8_t g2 = (packed >> 2) & 3;
    uint8_t b2 = packed & 3;
    *r = (r2 * 255) / 3;
    *g = (g2 * 255) / 3;
    *b = (b2 * 255) / 3;
}

static inline void unpack_rgb332(uint8_t packed, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint8_t r3 = (packed >> 5) & 7;
    uint8_t g3 = (packed >> 2) & 7;
    uint8_t b2 = packed & 3;
    *r = (r3 * 255) / 7;
    *g = (g3 * 255) / 7;
    *b = (b2 * 255) / 3;
}

// Dither a complete image row (across all MCUs)
static void dither_image_row(uint8_t *row_buffer, int row_width,
                             int16_t *curr_error, int16_t *next_error, int mode)
{
    int method = DITHER_METHOD(mode); // 0=Floyd-Steinberg, 1=Atkinson
    int format = DITHER_FORMAT(mode); // 0=RGB121, 1=RGB222, 2=RGB332

    int is_fs = (method == 0);

    for (int x = 0; x < row_width; x++)
    {
        uint8_t *pDst = row_buffer + (x * 3);

        // Apply error
        int16_t old_r = pDst[2] + curr_error[x * 3 + 0];
        int16_t old_g = pDst[1] + curr_error[x * 3 + 1];
        int16_t old_b = pDst[0] + curr_error[x * 3 + 2];

        // Quantize based on format
        uint8_t packed, new_r, new_g, new_b;

        switch (format)
        {
        case FORMAT_RGB121:
            packed = rgb888_to_rgb121_dither(old_r, old_g, old_b);
            unpack_rgb121(packed, &new_r, &new_g, &new_b);
            break;
        case FORMAT_RGB222:
            packed = rgb888_to_rgb222_dither(old_r, old_g, old_b);
            unpack_rgb222(packed, &new_r, &new_g, &new_b);
            break;
        case FORMAT_RGB332:
            packed = rgb888_to_rgb332_dither(old_r, old_g, old_b);
            unpack_rgb332(packed, &new_r, &new_g, &new_b);
            break;
        default: // FORMAT_RGB565 - not yet implemented
            new_r = old_r;
            new_g = old_g;
            new_b = old_b;
            break;
        }

        // Clamp for error calculation
        if (old_r < 0)
            old_r = 0;
        if (old_r > 255)
            old_r = 255;
        if (old_g < 0)
            old_g = 0;
        if (old_g > 255)
            old_g = 255;
        if (old_b < 0)
            old_b = 0;
        if (old_b > 255)
            old_b = 255;

        // Calculate errors
        int16_t err_r = old_r - new_r;
        int16_t err_g = old_g - new_g;
        int16_t err_b = old_b - new_b;

        // Write result
        pDst[2] = new_r;
        pDst[1] = new_g;
        pDst[0] = new_b;

        // Distribute error
        if (is_fs)
        {
            // Floyd-Steinberg distribution
            if (x + 1 < row_width)
            {
                curr_error[(x + 1) * 3 + 0] += (err_r * 7) / 16;
                curr_error[(x + 1) * 3 + 1] += (err_g * 7) / 16;
                curr_error[(x + 1) * 3 + 2] += (err_b * 7) / 16;
            }

            if (x > 0)
            {
                next_error[(x - 1) * 3 + 0] += (err_r * 3) / 16;
                next_error[(x - 1) * 3 + 1] += (err_g * 3) / 16;
                next_error[(x - 1) * 3 + 2] += (err_b * 3) / 16;
            }

            next_error[x * 3 + 0] += (err_r * 5) / 16;
            next_error[x * 3 + 1] += (err_g * 5) / 16;
            next_error[x * 3 + 2] += (err_b * 5) / 16;

            if (x + 1 < row_width)
            {
                next_error[(x + 1) * 3 + 0] += (err_r * 1) / 16;
                next_error[(x + 1) * 3 + 1] += (err_g * 1) / 16;
                next_error[(x + 1) * 3 + 2] += (err_b * 1) / 16;
            }
        }
        else
        {
            // Atkinson distribution
            if (x + 1 < row_width)
            {
                curr_error[(x + 1) * 3 + 0] += err_r / 8;
                curr_error[(x + 1) * 3 + 1] += err_g / 8;
                curr_error[(x + 1) * 3 + 2] += err_b / 8;
            }

            if (x + 2 < row_width)
            {
                curr_error[(x + 2) * 3 + 0] += err_r / 8;
                curr_error[(x + 2) * 3 + 1] += err_g / 8;
                curr_error[(x + 2) * 3 + 2] += err_b / 8;
            }

            if (x > 0)
            {
                next_error[(x - 1) * 3 + 0] += err_r / 8;
                next_error[(x - 1) * 3 + 1] += err_g / 8;
                next_error[(x - 1) * 3 + 2] += err_b / 8;
            }

            next_error[x * 3 + 0] += err_r / 8;
            next_error[x * 3 + 1] += err_g / 8;
            next_error[x * 3 + 2] += err_b / 8;

            if (x + 1 < row_width)
            {
                next_error[(x + 1) * 3 + 0] += err_r / 8;
                next_error[(x + 1) * 3 + 1] += err_g / 8;
                next_error[(x + 1) * 3 + 2] += err_b / 8;
            }
        }
    }
}
unsigned char pjpeg_need_bytes_callback(unsigned char *pBuf, unsigned char buf_size, unsigned char *pBytes_actually_read, void *pCallback_data)
{
    uint n, n_read;
#ifdef rp2350
    CheckAudio(); // (the sound kept going while a progressive file's scans are all read, before the first MCU)
#endif
    n = min(g_nInFileSize - g_nInFileOfs, buf_size);
    FileGetData(jpgfnbr, pBuf, n, &n_read);
    if (n != n_read)
        return PJPG_STREAM_READ_ERROR;
    *pBytes_actually_read = (unsigned char)(n);
    g_nInFileOfs += n;
    return 0;
}
#ifdef rp2350
// a progressive JPEG's coefficient store (picojpeg.h): temporary, and NULL if there is no room for it, which is then
// reported with the file closed
static void *jpgstore(unsigned long size, void *data)
{
    (void)data;
    return GetTempMemoryNull((int)size);
}
#endif

// On the RP2350 builds a progressive file is read whole first, into a store of its coefficients (3 bytes a pixel for
// 4:2:0, 6 for 4:4:4: the PSRAM's, if there is one, for a large image), then shown as a baseline file is.
void MIPS16 cmd_LoadJPGImage(unsigned char *p)
{
    pjpeg_image_info_t image_info;
    int mcu_x = 0;
    int mcu_y = 0;
    uint8_t status;
    int dither_mode = -1;

    gCoeffBuf = (int16_t *)GetTempMainMemory(8 * 8 * sizeof(int16_t));
    gMCUBufR = (uint8_t *)GetTempMainMemory(256);
    gMCUBufG = (uint8_t *)GetTempMainMemory(256);
    gMCUBufB = (uint8_t *)GetTempMainMemory(256);
    gQuant0 = (int16_t *)GetTempMainMemory(8 * 8 * sizeof(int16_t));
    gQuant1 = (int16_t *)GetTempMainMemory(8 * 8 * sizeof(int16_t));
    gHuffVal2 = (uint8_t *)GetTempMainMemory(256);
    gHuffVal3 = (uint8_t *)GetTempMainMemory(256);
    gInBuf = (uint8_t *)GetTempMainMemory(PJPG_MAX_IN_BUF_SIZE);
    g_nInFileSize = g_nInFileOfs = 0;

    int xOrigin, yOrigin;
    int xOffset, yOffset;
    long long ximage = 0, yimage = 0; // as given: checked against the image's size once that is known
    int scale = 1; // pixel-binning factor: 1=full, 2=50%, 4=25%, 8=12.5%

    getcsargs(&p, 13);
    if (argc == 0)
        StandardError(2);
    if (!InitSDCard())
        return;

    p = getFstring(argv[0]);

    xOrigin = yOrigin = 0;
    xOffset = yOffset = 0;

    if (argc >= 3 && *argv[2])
        xOrigin = getint(argv[2], 0, HRes - 1);
    if (argc >= 5 && *argv[4])
        yOrigin = getint(argv[4], 0, VRes - 1);
    if (argc >= 7 && *argv[6])
        dither_mode = getint(argv[6], -1, 7);
    if (dither_mode == 3 || dither_mode == 7)
        error("RGB565 dithering not yet supported");
    /* ximage, yimage and scale are read before the file is opened, so an
       error here leaves no file open.  The image's size, which bounds the
       two offsets, is known only after pjpeg_decode_init: see below. */
    if (argc >= 9 && *argv[8])
        ximage = getinteger(argv[8]);
    if (argc >= 11 && *argv[10])
        yimage = getinteger(argv[10]);
    if (argc >= 13 && *argv[12])
    {
        scale = getint(argv[12], 1, 8);
        if (scale != 1 && scale != 2 && scale != 4 && scale != 8)
            error("Scale must be 1, 2, 4 or 8");
    }

    AppendDefaultExtension((char *)p, ".jpg");
    jpgfnbr = FindFreeFileNbr();
    g_nInFileSize = FileSize((char *)p);
    if (!BasicFileOpen((char *)p, jpgfnbr, FA_READ))
        return;
#ifdef rp2350
    pjpeg_alloc = jpgstore;
#endif
    status = pjpeg_decode_init(&image_info, pjpeg_need_bytes_callback, NULL, 0);

    if (status)
    {
        if (status == PJPG_UNSUPPORTED_MODE)
        {
            FileClose(jpgfnbr);
            error("Progressive JPEG files are not supported");
        }
#ifdef rp2350
        if (status == PJPG_NOTENOUGHMEM)
        {
            FileClose(jpgfnbr);
            error("Not enough memory for this progressive JPEG");
        }
#endif
        FileClose(jpgfnbr);
        error("pjpeg_decode_init() failed with status %", status);
    }

    if (ximage < 0 || ximage >= image_info.m_width)
    { // the same error getint gave, with the file closed first
        FileClose(jpgfnbr);
        error("% is invalid (valid is % to %)", (int)ximage, 0, image_info.m_width - 1);
    }
    if (yimage < 0 || yimage >= image_info.m_height)
    {
        FileClose(jpgfnbr);
        error("% is invalid (valid is % to %)", (int)yimage, 0, image_info.m_height - 1);
    }
    xOffset = ximage;
    yOffset = yimage;

    /* RGB triples whatever the file's components: picojpeg's copyY gives a grey pixel's three.  It was m_width *
       m_comps, a third of a row for a greyscale file, which every write below (x * 3) overran: the heap after the
       buffer was overwritten (a hard fault in littlefs as the file was closed) and the image garbled. */
    int mcu_row_width = image_info.m_width * 3;
    int mcu_row_height = image_info.m_MCUHeight;
    unsigned char *mcu_row_buffer = GetTempMainMemory(mcu_row_height * mcu_row_width);

    // When binning, decoded source lines are averaged into this one output line.
    // MCU height is always a multiple of 8, so it divides evenly by 2, 4 or 8 and
    // a bin never straddles an MCU-row boundary.
    unsigned char *scaled_line_buffer = NULL;
    if (scale > 1)
        scaled_line_buffer = GetTempMainMemory((image_info.m_width / scale + 1) * 3);

    // Allocate error buffers for full image width
    int16_t *error_buffer_0 = NULL;
    int16_t *error_buffer_1 = NULL;

    if (dither_mode >= 0)
    {
        int err_size = image_info.m_width * 3 * sizeof(int16_t);
        error_buffer_0 = (int16_t *)GetTempMainMemory(err_size);
        error_buffer_1 = (int16_t *)GetTempMainMemory(err_size);

        for (int i = 0; i < image_info.m_width * 3; i++)
        {
            error_buffer_0[i] = 0;
            error_buffer_1[i] = 0;
        }
    }

    int16_t *curr_error = error_buffer_0;
    int16_t *next_error = error_buffer_1;

    // Process MCU row by MCU row
    for (mcu_y = 0; mcu_y < image_info.m_MCUSPerCol; mcu_y++)
    {
        // Calculate the actual Y position in the image for this MCU row
        int image_y = mcu_y * image_info.m_MCUHeight;

        // We can stop decoding if we're past the visible region
        // but we must decode all previous MCU rows sequentially.
        // With binning each screen row consumes "scale" source rows, so the
        // visible source height grows by the same factor.
        int src_visible_limit = yOffset + scale * (VRes - yOrigin);
        bool should_display = (image_y + image_info.m_MCUHeight > yOffset) &&
                              (image_y < src_visible_limit);

        if (image_y >= src_visible_limit)
            break;

        // Decode all MCUs in this row into the buffer
        // (must decode sequentially even if we won't display this row)
        for (mcu_x = 0; mcu_x < image_info.m_MCUSPerRow; mcu_x++)
        {
            CheckAudio();
            status = pjpeg_decode_mcu();

            if (status)
            {
                if (status != PJPG_NO_MORE_BLOCKS)
                {
                    FileClose(jpgfnbr);
                    error("pjpeg_decode_mcu() failed with status %", status);
                }
                FileClose(jpgfnbr);
                if (Option.Refresh)
                    Display_Refresh();
                return;
            }

            // Copy this MCU into the row buffer
            int mcu_x_offset = mcu_x * image_info.m_MCUWidth;

            for (int y = 0; y < image_info.m_MCUHeight; y += 8)
            {
                const int by_limit = min(8, image_info.m_height - (mcu_y * image_info.m_MCUHeight + y));
                for (int x = 0; x < image_info.m_MCUWidth; x += 8)
                {
                    uint src_ofs = (x * 8U) + (y * 16U);
                    const uint8_t *pSrcR = image_info.m_pMCUBufR + src_ofs;
                    const uint8_t *pSrcG = image_info.m_pMCUBufG + src_ofs;
                    const uint8_t *pSrcB = image_info.m_pMCUBufB + src_ofs;

                    const int bx_limit = min(8, image_info.m_width - (mcu_x * image_info.m_MCUWidth + x));

                    for (int by = 0; by < by_limit; by++)
                    {
                        uint8_t *pDst = mcu_row_buffer + (y + by) * mcu_row_width + (mcu_x_offset + x) * 3;

                        for (int bx = 0; bx < bx_limit; bx++)
                        {
                            pDst[2] = *pSrcR++;
                            pDst[1] = *pSrcG++;
                            pDst[0] = *pSrcB++;
                            pDst += 3;
                        }

                        pSrcR += (8 - bx_limit);
                        pSrcG += (8 - bx_limit);
                        pSrcB += (8 - bx_limit);
                    }
                }
            }
        }

        // Now dither this entire MCU row, one image row at a time
        // We MUST process ALL rows to maintain correct error diffusion state
        if (dither_mode >= 0)
        {
            for (int y = 0; y < mcu_row_height; y++)
            {
                int img_y = mcu_y * mcu_row_height + y;
                if (img_y >= image_info.m_height)
                    break;

                uint8_t *row_ptr = mcu_row_buffer + (y * mcu_row_width);
                CheckAudio();
                dither_image_row(row_ptr, image_info.m_width, curr_error, next_error, dither_mode);

                // Swap buffers for next row
                int16_t *temp = curr_error;
                curr_error = next_error;
                next_error = temp;

                // Clear next buffer
                for (int i = 0; i < image_info.m_width * 3; i++)
                    next_error[i] = 0;
            }
        }

        // Display this MCU row line by line
        // Only display lines that are within the yOffset region
        if (should_display && scale == 1)
        {
            // Draw each line individually to prevent overflow
            for (int line = 0; line < image_info.m_MCUHeight; line++)
            {
                int image_line_y = image_y + line;

                // Check if this line is within the image bounds
                if (image_line_y >= image_info.m_height)
                    break;

                // Skip lines before yOffset
                if (image_line_y < yOffset)
                    continue;

                // Calculate screen Y position (relative to yOffset)
                int screen_y = yOrigin + (image_line_y - yOffset);

                // Check if this line is within vertical display bounds
                if (screen_y < 0 || screen_y >= VRes)
                    continue;

                // Calculate horizontal display parameters
                int screen_x = xOrigin;
                if (screen_x >= HRes)
                    continue;

                // Calculate how much of this line to display
                // We need to skip xOffset pixels from the start of the line
                int source_start_x = xOffset;
                int available_width = image_info.m_width - source_start_x;
                int display_width = min(available_width, HRes - screen_x);

                if (display_width <= 0)
                    continue;

                // Draw just this line from the buffer, starting at xOffset
                uint8_t *line_ptr = mcu_row_buffer + (line * mcu_row_width) + (source_start_x * 3);
                DrawBuffer(screen_x, screen_y, screen_x + display_width - 1, screen_y, line_ptr);
                CheckAudio();
            }
        }
        else if (should_display)
        {
            // Scaled output: bin each scale x scale block of source pixels into
            // a single averaged output pixel. Bins step "scale" source lines at
            // a time; MCU height is a multiple of scale so bins stay inside this
            // MCU row buffer.
            for (int line = 0; line < image_info.m_MCUHeight; line += scale)
            {
                int image_line_y = image_y + line; // top source row of this bin

                if (image_line_y >= image_info.m_height)
                    break;

                // Skip bins that start before yOffset
                if (image_line_y < yOffset)
                    continue;

                // Screen Y maps the cropped, binned source row
                int screen_y = yOrigin + (image_line_y - yOffset) / scale;
                if (screen_y < 0 || screen_y >= VRes)
                    continue;

                int screen_x = xOrigin;
                if (screen_x >= HRes)
                    continue;

                int source_start_x = xOffset;
                int available_out = (image_info.m_width - source_start_x) / scale;
                int display_width = min(available_out, HRes - screen_x);

                if (display_width <= 0)
                    continue;

                for (int ox = 0; ox < display_width; ox++)
                {
                    int sx0 = source_start_x + ox * scale;
                    uint32_t sumB = 0, sumG = 0, sumR = 0;
                    int count = 0;

                    for (int dy = 0; dy < scale; dy++)
                    {
                        if (image_y + line + dy >= image_info.m_height)
                            break;
                        uint8_t *sp = mcu_row_buffer + ((line + dy) * mcu_row_width) + sx0 * 3;
                        for (int dx = 0; dx < scale; dx++)
                        {
                            if (sx0 + dx >= image_info.m_width)
                                break;
                            sumB += sp[0];
                            sumG += sp[1];
                            sumR += sp[2];
                            sp += 3;
                            count++;
                        }
                    }

                    // Average the sub-area, rounding to nearest
                    uint8_t *op = scaled_line_buffer + ox * 3;
                    op[0] = (uint8_t)((sumB + count / 2) / count);
                    op[1] = (uint8_t)((sumG + count / 2) / count);
                    op[2] = (uint8_t)((sumR + count / 2) / count);
                }

                DrawBuffer(screen_x, screen_y, screen_x + display_width - 1, screen_y, scaled_line_buffer);
                CheckAudio();
            }
        }
    }

    FileClose(jpgfnbr);
    clearrepeat();
    if (Option.Refresh)
        Display_Refresh();
}

// littlefs links an open directory handle into lfs.mlist and lfs_dir_close()
// unlinks it. A command that error()s between the two leaves the handle linked,
// and opening it again then makes the list circular, which hangs littlefs the
// next time it walks the list (every commit). Unlinking first is always safe:
// lfs_dir_close() on a handle that is not in the list does nothing.
static int lfs_dir_reopen(lfs_dir_t *dir, const char *path)
{
    lfs_dir_close(&lfs, dir);
    return lfs_dir_open(&lfs, dir, path);
}

// search for a volume label, directory or file
// s$ = DIR$(fspec, DIR|FILE|ALL)       will return the first entry
// s$ = DIR$()                          will return the next
// If s$ is empty then no (more) files found
void fun_dir(void)
{
    static DIR djd;
    static FILINFO fnod;
    static char pp[FF_MAX_LFN];
    static char path[FF_MAX_LFN];
    static int FSsave;
    static lfs_dir_t lfs_dir_dir;
    struct lfs_info lfs_info_dir;
    unsigned char *p;
    getcsargs(&ep, 3);
    if (argc != 0)
        dirflags = -1;
    if (!(argc <= 3))
        SyntaxError();
    ;

    if (argc == 3)
    {
        if (checkstring(argv[2], (unsigned char *)"DIR"))
            dirflags = AM_DIR;
        else if (checkstring(argv[2], (unsigned char *)"FILE"))
            dirflags = -1;
        else if (checkstring(argv[2], (unsigned char *)"ALL"))
            dirflags = 0;
        else
            error("Invalid flag specification");
    }

    if (argc != 0)
    {
        memset(pp, 0, FF_MAX_LFN);
        memset(path, 0, FF_MAX_LFN);
        memset(&djd, 0, sizeof(DIR));
        memset(&fnod, 0, sizeof(FILINFO));
        // this must be the first call eg:  DIR$("*.*", FILE)
        p = getFstring(argv[0]);
        char fullfilename[FF_MAX_LFN] = {0};
        getfullfilename((char *)p, (char *)fullfilename);
        FSsave = FatFSFileSystem;
        int i = strlen(fullfilename) - 1;
        while (i > 1 && !(fullfilename[i] == '/'))
            i--;
        if (i > 1)
        {
            memcpy(path, fullfilename, i);
            strcpy(pp, &fullfilename[i + 1]);
        }
        else
        {
            strcpy(pp, &fullfilename[1]);
        }
        if (!(*pp))
            *pp = '*';
        if (!(*path))
            *path = '/';
        djd.pat = pp;
        if (!InitSDCard())
            return; // setup the SD card
        if (FSsave)
            FSerror = f_opendir(&djd, path);
        else
            FSerror = lfs_dir_reopen(&lfs_dir_dir, path);
        ErrorCheck(0);
    }
    if (FSsave == 1 && (SDCardStat & STA_NOINIT))
    {
        f_closedir(&djd);
        error("SD card not found");
    }
#if HAS_USB_MSC
    if (FSsave == 2 && (USBDriveStat & STA_NOINIT))
    {
        f_closedir(&djd);
        error("USB drive not found");
    }
#endif
    if (dirflags == AM_DIR)
    {
        for (;;)
        {
            if (FSsave)
            {
                FSerror = f_readdir(&djd, &fnod); // Get a directory item
                if (FSerror != FR_OK || !fnod.fname[0])
                    break; // Terminate if any error or end of directory
                if (pattern_matching(pp, fnod.fname, 0, 0) && (fnod.fattrib & AM_DIR) && !(fnod.fattrib & AM_SYS))
                    break; // Test for the file name
            }
            else
            {
                FSerror = lfs_dir_read(&lfs, &lfs_dir_dir, &lfs_info_dir);
                strcpy(fnod.fname, lfs_info_dir.name);
                if (FSerror <= 0)
                    break;
                if (lfs_info_dir.type == LFS_TYPE_DIR && pattern_matching(pp, lfs_info_dir.name, 0, 0) && !(strcmp(lfs_info_dir.name, ".") == 0 || strcmp(lfs_info_dir.name, "..") == 0))
                {
                    break;
                }
            }
        }
    }
    else if (dirflags == -1)
    {
        for (;;)
        {
            if (FSsave)
            {
                FSerror = f_readdir(&djd, &fnod); // Get a directory item
                if (FSerror != FR_OK || !fnod.fname[0])
                    break; // Terminate if any error or end of directory
                if (pattern_matching(pp, fnod.fname, 0, 0) && !(fnod.fattrib & AM_DIR) && !(fnod.fattrib & AM_SYS))
                    break; // Test for the file name
            }
            else
            {
                FSerror = lfs_dir_read(&lfs, &lfs_dir_dir, &lfs_info_dir);
                strcpy(fnod.fname, lfs_info_dir.name);
                if (FSerror <= 0)
                    break;
                if (lfs_info_dir.type == LFS_TYPE_REG && pattern_matching(pp, lfs_info_dir.name, 0, 0))
                {
                    break;
                }
            }
        }
    }
    else
    {
        for (;;)
        {
            if (FSsave)
            {
                FSerror = f_readdir(&djd, &fnod); // Get a directory item
                if (FSerror != FR_OK || !fnod.fname[0])
                    break; // Terminate if any error or end of directory
                if (pattern_matching(pp, fnod.fname, 0, 0) && !(fnod.fattrib & AM_SYS))
                    break; // Test for the file name
            }
            else
            {
                FSerror = lfs_dir_read(&lfs, &lfs_dir_dir, &lfs_info_dir);
                strcpy(fnod.fname, lfs_info_dir.name);
                if (FSerror <= 0)
                    break;
                if (lfs_info_dir.type & (LFS_TYPE_REG | LFS_TYPE_DIR) && pattern_matching(pp, lfs_info_dir.name, 0, 0) && !(strcmp(lfs_info_dir.name, ".") == 0 || strcmp(lfs_info_dir.name, "..") == 0))
                {
                    break;
                }
            }
        }
    }

    if (!FSsave)
    {
        // lfs_dir_read() returns 1 for an entry, 0 at the end and < 0 on an error.
        // The handle stays open (linked) between calls so that littlefs keeps it
        // valid while the program changes the directory, eg KILLs what it found.
        if (FSerror > 0)
            FSerror = FR_OK;
        else
            fnod.fname[0] = 0;
    }
    if (FSerror != FR_OK || !fnod.fname[0])
    {
        if (FSsave)
            f_closedir(&djd);
        else
            lfs_dir_close(&lfs, &lfs_dir_dir);
    }

    sret = GetTempStrMemory(); // this will last for the life of the command
    strcpy((char *)sret, fnod.fname);
    CtoM(sret); // convert to a MMBasic style string
    FatFSFileSystem = FatFSFileSystemSave;
    targ = T_STR;
}

void MIPS16 cmd_mkdir(void)
{
    char *p;
    int i;
    char q[FF_MAX_LFN] = {0};
    p = (char *)getFstring(cmdline); // get the directory name and convert to a standard C string
    if (drivecheck(p, &i) != FatFSFileSystem + 1)
        error("Only valid on current drive");
    getfullpath(p, q);
    if (FatFSFileSystem)
    {
        if (!InitSDCard())
            return;
        FSerror = f_mkdir(q);
        ErrorCheck(0);
    }
    else
    {
        FSerror = lfs_mkdir(&lfs, q);
        ErrorCheck(0);
    }
}

void MIPS16 cmd_rmdir(void)
{
    char *p;
    int i;
    char q[FF_MAX_LFN] = {0};
    p = (char *)getFstring(cmdline); // get the directory name and convert to a standard C string
    if (drivecheck(p, &i) != FatFSFileSystem + 1)
        error("Only valid on current drive");
    getfullpath(p, q);
    if (FatFSFileSystem)
    {
        if (!InitSDCard())
            return;
        FSerror = f_unlink(q);
        ErrorCheck(0);
    }
    else
    {
        FSerror = lfs_remove(&lfs, q);
        ErrorCheck(0);
    }
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void chdir(char *p)
{
    int i;
    char rp[STRINGSIZE], oldfilepath[FF_MAX_LFN], path[STRINGSIZE];
    if (drivecheck(p, &i) != FatFSFileSystem + 1)
        error("Only valid on current drive");
    if (strcmp(p, ".") == 0)
        return; // nothing to do
    if (strlen(p) == 0)
        return;                                     // nothing to do
    strcpy(oldfilepath, filepath[FatFSFileSystem]); // save the path in case the change of directory fails
    if (p[1] == ':')
    { // modify the requested path so that if the disk is specified the pathname is absolute and starts with /
        if (p[2] == '/')
            p += 2;
        else
        {
            p[1] = '/';
            p++;
        }
    }
    /* (Reported by Gerad, 7.00.00 review C3.) The new path is built in rp (STRINGSIZE), resolved (".." and ".") on
       a copy, and only then stored in filepath[], an FF_MAX_LFN entry: it was stored unresolved and unchecked, so a
       long CHDIR ran into the next drive's path and the globals after it, and the current path and the argument
       together could overrun rp itself. */
    int lead = (*p == '/') ? strlen(filesystem_drive_prefix(FatFSFileSystem)) : strlen(filepath[FatFSFileSystem]) + 1;
    if (lead + strlen(p) >= STRINGSIZE)
        error("Pathname > % characters", FF_MAX_LFN - 1);
    if (*p == '/')
    { // absolute path specified
        strcpy(rp, filesystem_drive_prefix(FatFSFileSystem));
        strcat(rp, p);
    }
    else
    {                                          // relative path specified
        strcpy(rp, filepath[FatFSFileSystem]); // copy the current pathname
        if (rp[strlen(rp) - 1] != '/')
            strcat(rp, "/"); // make sure the previous pathname ends in slash, will only be the case at root
        strcat(rp, p);       // append the new pathname
    }
    strcpy(path, rp);           // (resolve_path takes its argument apart)
    resolve_path(path, rp, rp); // resolve to single absolute path
    if (is_root_filesystem_path(rp))
        strcat(rp, "/"); // if root append the slash
    if (strlen(rp) >= FF_MAX_LFN)
        error("Pathname > % characters", FF_MAX_LFN - 1);
    strcpy(filepath[FatFSFileSystem], rp); // store this back to the filepath variable
    if (!InitSDCard())
    { // If no disk restore the old path and return
        strcpy(filepath[FatFSFileSystem], oldfilepath);
        return;
    }
    //    MMPrintString(filepath[FatFSFileSystem]);
    if (FatFSFileSystem)
        FSerror = f_chdir(&filepath[FatFSFileSystem][2]); // finally change directory always using an absolute pathname
    else
    {
        if (filepath[FatFSFileSystem][3] == 0)
            FSerror = lfs_dir_reopen(&lfs_dir, "/");
        else
            FSerror = lfs_dir_reopen(&lfs_dir, &filepath[FatFSFileSystem][3]);
        if (!FSerror)
            lfs_dir_close(&lfs, &lfs_dir);
    }
    if (FSerror == -2)
        FSerror = -3;
    if (FSerror)
        strcpy(filepath[FatFSFileSystem], oldfilepath); // if it didn't work restore the original path
    ErrorCheck(0);                                      // error if the pathname was invalid
}
/*  @endcond */
void cmd_chdir(void)
{
    char *p;
    p = (char *)getFstring(cmdline); // get the directory name and convert to a standard C string
    chdir(p);
}
void fun_cwd(void)
{
    sret = CtoM((unsigned char *)GetCWD());
    targ = T_STR;
}

void MIPS16 cmd_kill(void)
{
    char q[FF_MAX_LFN] = {0};
    getcsargs(&cmdline, 3);
    char *tp = (char *)getFstring(argv[0]);
    if (strchr(tp, '*') || strchr(tp, '?'))
    {
        //        char *fromfile;
        char fromdir[FF_MAX_LFN] = {0};
        int fromfilesystem;
        char *in = GetTempStrMemory();
        int localsave = FatFSFileSystem;
        int all = 0;
        int waste = 0, t = FatFSFileSystem + 1;
        t = drivecheck(tp, &waste);
        tp += waste;
        tp[0] = '"';
        FatFSFileSystem = t - 1;
        int i;
        //        int fcnt, sortorder = 0;
        char pp[FF_MAX_LFN] = {0};
        char q[FF_MAX_LFN] = {0};
        DIR djd;
        FILINFO fnod;
        memset((void *)&djd, 0, sizeof(DIR));
        memset((void *)&fnod, 0, sizeof(FILINFO));
        char *p = (char *)getFstring(argv[0]);
        i = splitfilepath(p, q, pp); // (checked: q and pp are FF_MAX_LFN buffers - Gerad, C1/C2)
        if (pp[0] == 0)
            strcpy(pp, "*");
        if (ProgramRunning())
            StandardError(10);
        FatFSFileSystem = t - 1;
        if (!InitSDCard())
            error((char *)FErrorMsg[20]); // setup the SD card
        FatFSFileSystem = t - 1;
        fullpath(q);
        if (!(ExistsDir(fullpathname[FatFSFileSystem], fromdir, &fromfilesystem)))
        {
            FatFSFileSystem = localsave;
            error("$ not a directory", fromdir);
        }
        if (argc == 3 && checkstring(argv[2], (unsigned char *)"ALL"))
        {
            all = 1;
            MMPrintString("Deleting ");
            MMPrintString(pp);
            MMPrintString(" from ");
            MMPrintString(filesystem_drive_prefix(fromfilesystem));
            MMPrintString(fromdir);
            MMPrintString("\r\nAre you sure ? (Y/N) ");
            while (1)
            {
                i = mytoupper(MMInkey());
                if (i == 'Y' || i == 'N')
                    putConsole(i, 1);
                if (i == 'Y')
                    break;
                if (i == 'N')
                {
                    PRet();
                    FatFSFileSystem = localsave;
                    return;
                }
            }
            PRet();
        }
        if (fromfilesystem == 0)
            FSerror = lfs_dir_reopen(&lfs_dir, fromdir);
        else
            FSerror = f_findfirst(&djd, &fnod, fromdir, pp);
        ErrorCheck(0);

        if (fromfilesystem)
        {
            while (FSerror == FR_OK && fnod.fname[0])
            {
                if (!(fnod.fattrib & (AM_SYS | AM_HID | AM_DIR)))
                {
                    // add a prefix to each line so that directories will sort ahead of files
                    // and concatenate the filename found
                    MMPrintString("Deleting ");
                    MMPrintString(fnod.fname);
                    if (!all)
                    {
                        MMPrintString(" ? (Y/N) ");
                        while (1)
                        {
                            i = mytoupper(MMInkey());
                            if (i == 'Y' || i == 'N')
                            {
                                putConsole(i, 1);
                                break;
                            }
                        }
                    }
                    PRet();
                    if (i == 'Y' || all)
                    {
                        strcpy(in, fromdir);
                        if (in[strlen(in) - 1] != '/')
                            strcat(in, "/");
                        strcat(in, fnod.fname);
                        FSerror = f_unlink(in);
                        ErrorCheck(0);
                    }
                }
                FSerror = f_findnext(&djd, &fnod);
            }
        }
        else
        {
            while (1)
            {
                int found = 0;
                FSerror = lfs_dir_read(&lfs, &lfs_dir, &lfs_info);
                if (FSerror == 0)
                    break;
                if (FSerror < 0)
                    ErrorCheck(0);
                if (lfs_info.type == LFS_TYPE_DIR && pattern_matching(pp, lfs_info.name, 0, 0))
                {
                    continue;
                }
                else if (lfs_info.type == LFS_TYPE_REG && pattern_matching(pp, lfs_info.name, 0, 0))
                {
                    found = 1;
                }
                if (found)
                {
                    // and concatenate the filename found
                    MMPrintString("Deleting ");
                    MMPrintString(lfs_info.name);
                    if (!all)
                    {
                        MMPrintString(" ? (Y/N) ");
                        while (1)
                        {
                            i = mytoupper(MMInkey());
                            if (i == 'Y' || i == 'N')
                            {
                                putConsole(i, 1);
                                break;
                            }
                        }
                    }
                    PRet();
                    if (i == 'Y' || all)
                    {
                        strcpy(in, fromdir);
                        if (in[strlen(in) - 1] != '/')
                            strcat(in, "/");
                        strcat(in, lfs_info.name);
                        FSerror = lfs_remove(&lfs, in);
                        ErrorCheck(0);
                    }
                }
            }
        }
        if (fromfilesystem)
            f_closedir(&djd);
        else
            lfs_dir_close(&lfs, &lfs_dir);
        FatFSFileSystem = FatFSFileSystemSave;
    }
    else
    {
        //        int localsave=FatFSFileSystem;
        int waste = 0, t = FatFSFileSystem + 1;
        t = drivecheck(tp, &waste);
        tp += waste;
        FatFSFileSystem = t - 1;
        getfullfilepath(tp, q);
        if (!FatFSFileSystem)
        {
            FSerror = lfs_remove(&lfs, q);
            ErrorCheck(0);
        }
        else
        {
            if (!InitSDCard())
                return;
            FSerror = f_unlink(q);
            ErrorCheck(0);
        }
        FatFSFileSystem = FatFSFileSystemSave;
    }
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void positionfile(int fnbr, int gidx, bool noread)
{
    volatile int idx = gidx;
    (void)noread; /* a seek is now always exact, so there is nothing to choose */
    if (filesource[fnbr] == FLASHFILE)
    {
        //        if(idx>FileTable[fnbr].lfsptr->ctz.size)idx=FileTable[fnbr].lfsptr->ctz.size;
        FSerror = lfs_file_seek(&lfs, FileTable[fnbr].lfsptr, idx, LFS_SEEK_SET);
        if (FSerror < 0)
            ErrorCheck(fnbr);
        return;
    }
    /* A seek is just a seek.  This used to align down to a 512 boundary and
       read a buffer, which left FatFS's own offset at the far end of that
       buffer - and a bulk read goes to FatFS, so it started up to 512 bytes
       late.  The buffer is now filled on demand by the first FileGetChar,
       which would have read it anyway, so nothing is lost; a seek followed by
       a bulk read does no wasted read at all.  FileGetChar is now the only
       thing that can make the buffer live. */
    FSerror = f_lseek(FileTable[fnbr].fptr, idx);
    ErrorCheck(fnbr);
    lastfptr[fnbr] = -1;
    buffpointer[fnbr] = 0;
}

int filegetpos(int fnbr)
{
    if (filesource[fnbr] == FLASHFILE)
        return (int)lfs_file_tell(&lfs, FileTable[fnbr].lfsptr);
    if (!BUFFERLIVE(fnbr))
        return (int)((*(FileTable[fnbr].fptr)).fptr);
    /* The buffer was filled by one read of bw bytes, so it begins bw bytes
       back from where FatFS now is.  Recovering that by rounding the pointer
       up to a 512 boundary comes out 512 low when the fill returned nothing,
       which is what a seek to or past the end of the file does. */
    return (int)((*(FileTable[fnbr].fptr)).fptr - bw[fnbr] + buffpointer[fnbr]);
}
/*  @endcond */
void cmd_seek(void)
{
    int fnbr, idx;
    getcsargs(&cmdline, 5);
    if (argc != 3)
        SyntaxError();
    ;
    if (*argv[0] == '#')
        argv[0]++;
    fnbr = getinteger(argv[0]);
    if (fnbr < 1 || fnbr > MAXOPENFILES || FileTable[fnbr].com <= MAXCOMPORTS)
        StandardError(18);
    if (FileTable[fnbr].com == 0)
        error("File number #% is not open", fnbr);
    if (!InitSDCard())
        return;
    idx = getint(argv[2], 1, 0x7FFFFFFF) - 1;
    if (idx < 0)
        idx = 0;
    positionfile(fnbr, idx, false);
}

void MIPS16 cmd_name(void)
{
    char *old, *new, ss[2];
    int i;
    ss[0] = tokenAS; // this will be used to split up the argument line
    ss[1] = 0;
    char qold[FF_MAX_LFN] = {0};
    char qnew[FF_MAX_LFN] = {0};
    getargs(&cmdline, 3, (unsigned char *)ss); // macro must be the first executable stmt in a block
    if (argc != 3)
        SyntaxError();
    ;
    old = (char *)getFstring(argv[0]); // get the old name
    if (drivecheck(old, &i) != FatFSFileSystem + 1)
        error("Only valid on current drive");
    getfullfilepath(old, qold);
    new = (char *)getFstring(argv[2]); // get the new name
    if (drivecheck(new, &i) != FatFSFileSystem + 1)
        error("Only valid on current drive");
    getfullfilepath(new, qnew);
    if (!FatFSFileSystem)
    {
        // start a new block
        FSerror = lfs_rename(&lfs, qold, qnew);
        ErrorCheck(0);
    }
    else
    { // start a new block
        if (!InitSDCard())
            return;
        FSerror = f_rename(qold, qnew);
        ErrorCheck(0);
    }
}
extern uint64_t __uninitialized_ram(_persistent);
/* SAVE IMAGE writes the picture a row at a time and calls routinechecks() before each row, where neither the file
   nor the display is part way through a transfer, so that USB (a USB touch controller was dropped during a long
   save), audio and the keyboards are serviced. The GUI cursor is held still while the rows are read: its refresh
   would draw it into the picture, and with the layer read with the frame (mergedread, VGA/HDMI) it would save
   those pixels as the ones under it and later put them back into the frame. error() releases both if a write
   error stops the save part way. */
static void SaveImageRows(bool start, bool merged)
{
    (void)start;
    (void)merged;
#ifdef PICOMITEVGA
    mergedread = start && merged;
#endif
#if defined(PICOMITEVGA) || defined(GUICONTROLS)
    CursorSuspend = start;
#endif
}
/* SAVE IMAGE, and SAVE COMPRESSED IMAGE, which is the same command now (as on the Colour Maximite 2, 26 Oct 2026):
   the area's colours are counted first, and 16 or fewer make a 4-bit BMP and up to 256 an 8-bit one, each with its
   palette and RLE compression (BI_RLE4, BI_RLE8: LOAD BMP reads both); an area of more colours is saved 24 bits a
   pixel, as it always was. The colours are the ones the screen shows (see SaveImageRow). */
#define SAVEPAL_SLOTS 512
typedef struct
{
    uint32_t pal[256];           // the colours, 0xRRGGBB
    int16_t slot[SAVEPAL_SLOTS]; // their hash table: an index into pal, -1 for none
    int n;
} savepal_t;

// colour c's index in the palette, added if it is new (add); -1 when it is not there and cannot be (256 already)
static int SavePalIndex(savepal_t *sp, uint32_t c, bool add)
{
    unsigned h = (c * 2654435761u) >> 23;
    while (sp->slot[h] >= 0)
    {
        if (sp->pal[sp->slot[h]] == c)
            return sp->slot[h];
        h = (h + 1) & (SAVEPAL_SLOTS - 1);
    }
    if (!add || sp->n == 256)
        return -1;
    sp->pal[sp->n] = c;
    sp->slot[h] = sp->n;
    return sp->n++;
}

// row i of the area as w colours, three bytes each (blue, green, red), as the screen shows them: a 16-colour display
// shows each colour through MAP (MapRGB), and ReadBuffer gives the colour before it (mapped)
static void SaveImageRow(int x, int i, int w, unsigned char *buf, bool mapped)
{
    ReadBuffer(x, i, x + w - 1, i, buf);
    if (mapped)
        for (int k = 0; k < w * 3; k += 3)
        {
            uint32_t c = MapRGB[RGB121(buf[k + 2] << 16 | buf[k + 1] << 8 | buf[k])];
            buf[k] = c;
            buf[k + 1] = c >> 8;
            buf[k + 2] = c >> 16;
        }
#ifdef HDMI
    else if (DISPLAY_TYPE == SCREENMODE5 && FullColour) // the colour shown through map256, as PIXEL() gives it
        for (int k = 0; k < w * 3; k += 3)
        {
            uint32_t c = Mode5Colour(buf[k + 2] << 16 | buf[k + 1] << 8 | buf[k]);
            buf[k] = c;
            buf[k + 1] = c >> 8;
            buf[k + 2] = c >> 16;
        }
#endif
}

/* a row of palette indices as BMP RLE: a run of one index as its count and the index (RLE4: the index in both
   nibbles), three or more that are not a run as 0, n and the indices (absolute mode, padded to a word), and 0, 0 at
   the end of the row */
static int SaveRleRow(const uint8_t *ix, int w, uint8_t *o, int bits)
{
    int i = 0, n = 0;
    while (i < w)
    {
        int run = 1, s = i, k = 0;
        while (i + run < w && run < 255 && ix[i + run] == ix[i])
            run++;
        if (run >= 2)
        {
            o[n++] = run;
            o[n++] = bits == 4 ? (ix[i] << 4 | ix[i]) : ix[i];
            i += run;
            continue;
        }
        while (i < w && k < 255 && !(i + 2 < w && ix[i] == ix[i + 1] && ix[i] == ix[i + 2])) // up to a run of 3
        {
            i++;
            k++;
        }
        if (bits == 4 && k >= 3 && (k & 1)) // RLE4: an even number, whole bytes (Pillow before 13.0 reads no
        {                                   // other), the last pixel then a run
            i--;
            k--;
        }
        if (k < 3) // too few for absolute mode: a run of one each
        {
            while (s < i)
            {
                o[n++] = 1;
                o[n++] = bits == 4 ? ix[s] << 4 : ix[s];
                s++;
            }
            continue;
        }
        o[n++] = 0;
        o[n++] = k;
        if (bits == 4)
        {
            for (int b = 0; b < k / 2; b++)
                o[n++] = ix[s + 2 * b] << 4 | ix[s + 2 * b + 1];
            if ((k / 2) & 1)
                o[n++] = 0;
        }
        else
        {
            while (s < i)
                o[n++] = ix[s++];
            if (k & 1)
                o[n++] = 0;
        }
    }
    o[n++] = 0;
    o[n++] = 0;
    return n;
}

static void SaveImagePut32(uint8_t *p, uint32_t v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

/* the area x, y, w, h as a BMP with a palette and RLE, when it has 256 colours or fewer; false, with nothing written,
   when it has more. The screen is read twice, for the colours and then for the rows (a colour drawn in between is
   saved as the first); the file's size and the pixels' are written last, when they are known */
static bool SaveImageRLE(int fnbr, int x, int y, int w, int h, unsigned char *line, bool mapped)
{
    savepal_t *sp = GetTempMainMemory(sizeof(savepal_t));
    uint8_t *ix, *o, hdr[54], q[4];
    int i, k, bits, size;
    memset(sp->slot, 0xFF, sizeof(sp->slot));
    sp->n = 0;
    for (i = y; i < y + h; i++) // the colours: given up at the 257th
    {
        routinechecks();
        SaveImageRow(x, i, w, line, mapped);
        for (k = 0; k < w * 3; k += 3)
            if (SavePalIndex(sp, line[k] | line[k + 1] << 8 | (uint32_t)line[k + 2] << 16, true) < 0)
                return false;
    }
    bits = sp->n <= 16 ? 4 : 8;
    ix = GetTempMainMemory(w);
    o = GetTempMainMemory(w * 2 + 16);
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    SaveImagePut32(hdr + 10, 54 + 4 * sp->n); // where the pixels start
    hdr[14] = 40;
    SaveImagePut32(hdr + 18, w);
    SaveImagePut32(hdr + 22, h);
    hdr[26] = 1; // planes
    hdr[28] = bits;
    hdr[30] = bits == 4 ? 2 : 1;                    // BI_RLE4, BI_RLE8
    hdr[38] = hdr[42] = 0x13;                       // 2835 pixels a metre (72 dpi), as before
    hdr[39] = hdr[43] = 0x0B;
    SaveImagePut32(hdr + 46, sp->n);                // the colours used
    FilePutData((char *)hdr, fnbr, 54);             // (the sizes are written at the end)
    for (i = 0; i < sp->n; i++)
    {
        SaveImagePut32(q, sp->pal[i]); // blue, green, red, 0
        FilePutData((char *)q, fnbr, 4);
    }
    size = 0;
    for (i = y + h - 1; i >= y; i--) // a BMP's rows from the bottom
    {
        int n, c;
        routinechecks();
        SaveImageRow(x, i, w, line, mapped);
        for (k = 0; k < w; k++)
        {
            c = SavePalIndex(sp, line[3 * k] | line[3 * k + 1] << 8 | (uint32_t)line[3 * k + 2] << 16, false);
            ix[k] = c < 0 ? 0 : c;
        }
        n = SaveRleRow(ix, w, o, bits);
        if (i == y) // the end of the picture
        {
            o[n++] = 0;
            o[n++] = 1;
        }
        FilePutData((char *)o, fnbr, n);
        size += n;
    }
    SaveImagePut32(q, 54 + 4 * sp->n + size); // the file's size
    positionfile(fnbr, 2, true);
    FilePutData((char *)q, fnbr, 4);
    SaveImagePut32(q, size); // the pixels'
    positionfile(fnbr, 34, true);
    FilePutData((char *)q, fnbr, 4);
    return true;
}
void MIPS16 cmd_save(void)
{
    int fnbr;
    unsigned char *pp, *flinebuf, *outbuf, *p; // get the file name and change to the directory
    int maxH = VRes;
    int maxW = HRes;
    if (!InitSDCard())
        return;
    fnbr = FindFreeFileNbr();
    if ((p = checkstring(cmdline, (unsigned char *)"PERSISTENT")))
    {
        _persistent = getinteger(p);
        return;
    }
    if ((p = checkstring(cmdline, (unsigned char *)"CONTEXT")) != NULL)
    {
        THREADS_NONE(); // (the main program's state alone is saved: Thread.c)
        SaveContext();
        if (checkstring(p, (unsigned char *)"CLEAR"))
            ClearVars(0, false);
        return;
    }
    if ((p = checkstring(cmdline, (unsigned char *)"DATA")) != NULL)
    {
        getcsargs(&p, 5);
        if (argc != 5)
            SyntaxError();
        pp = getFstring(argv[0]);
        if (!BasicFileOpen((char *)pp, fnbr, FA_WRITE | FA_CREATE_ALWAYS))
            return;
        outbuf = (unsigned char *)GetPeekAddr(argv[2]);
        FilePutData((char *)outbuf, fnbr, getint(argv[4], 1, 0x7FFFFFFF));
        FileClose(fnbr);
        return;
    }
#ifdef rp2350
    // SAVE PNG fname$ [, x, y, w, h]: as SAVE IMAGE, as an 8-bit RGB PNG whatever the display (PngEncoder.c)
    if ((p = checkstring(cmdline, (unsigned char *)"PNG")) != NULL)
    {
        int i, x, y, w, h;
        getcsargs(&p, 9);
        if ((void *)ReadBuffer == (void *)DisplayNotSet)
            error("SAVE PNG not available on this display");
        pp = getFstring(argv[0]);
        if (argc != 1 && argc != 9)
            SyntaxError();
        AppendDefaultExtension((char *)pp, ".png");
        if (argc == 1)
        {
            x = 0;
            y = 0;
            h = maxH;
            w = maxW;
        }
        else
        {
            x = getint(argv[2], 0, maxW - 1);
            y = getint(argv[4], 0, maxH - 1);
            w = getint(argv[6], 1, maxW - x);
            h = getint(argv[8], 1, maxH - y);
        }
        if (!BasicFileOpen((char *)pp, fnbr, FA_WRITE | FA_CREATE_ALWAYS))
            return;
        bool mapped = MapRGBValid && (ReadBuffer == ReadBuffer16 || ReadBuffer == ReadBuffer2); // (SaveImageRow)
        flinebuf = GetTempMainMemory(maxW * 4);
        PngBegin(fnbr, w, h);
        SaveImageRows(true, true);
        for (i = y; i < y + h; i++)
        {
            routinechecks();
            SaveImageRow(x, i, w, flinebuf, mapped);
            PngRow(flinebuf);
        }
        SaveImageRows(false, false);
        PngEnd();
        FileClose(fnbr);
        return;
    }
#endif
    // SAVE IMAGE fname$ [, x, y, w, h], and SAVE COMPRESSED IMAGE, the same command now (see SaveImageRLE)
    if ((p = checkstring(cmdline, (unsigned char *)"IMAGE")) != NULL ||
        (p = checkstring(cmdline, (unsigned char *)"COMPRESSED IMAGE")) != NULL)
    {
        int i, x, y, w, h;
        unsigned char bmpfileheader[14] = {'B', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0};
        unsigned char bmpinfoheader[40] = {40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 24, 0};
        unsigned char bmppad[3] = {0, 0, 0};
        getcsargs(&p, 9);
        if ((void *)ReadBuffer == (void *)DisplayNotSet)
            error("SAVE IMAGE not available on this display");
        pp = getFstring(argv[0]);
        if (argc != 1 && argc != 9)
            SyntaxError();
        AppendDefaultExtension((char *)pp, ".bmp");
        if (argc == 1)
        {
            x = 0;
            y = 0;
            h = maxH;
            w = maxW;
        }
        else
        {
            x = getint(argv[2], 0, maxW - 1);
            y = getint(argv[4], 0, maxH - 1);
            w = getint(argv[6], 1, maxW - x);
            h = getint(argv[8], 1, maxH - y);
        }
        if (!BasicFileOpen((char *)pp, fnbr, FA_WRITE | FA_CREATE_ALWAYS))
            return;
        bool mapped = MapRGBValid && (ReadBuffer == ReadBuffer16 || ReadBuffer == ReadBuffer2); // (SaveImageRow)
        flinebuf = GetTempMainMemory(maxW * 4);
        SaveImageRows(true, true);
        if (!SaveImageRLE(fnbr, x, y, w, h, flinebuf, mapped))
        { // more than 256 colours: 24 bits a pixel, each row padded to a whole number of words
            int row = (w * 3 + 3) & ~3;
            SaveImagePut32(bmpfileheader + 2, 54 + row * h);
            SaveImagePut32(bmpinfoheader + 4, w);
            SaveImagePut32(bmpinfoheader + 8, h);
            FilePutData((char *)bmpfileheader, fnbr, 14);
            FilePutData((char *)bmpinfoheader, fnbr, 40);
            for (i = y + h - 1; i >= y; i--)
            {
                routinechecks();
                SaveImageRow(x, i, w, flinebuf, mapped);
                FilePutData((char *)flinebuf, fnbr, w * 3);
                if (row != w * 3)
                    FilePutData((char *)bmppad, fnbr, row - w * 3);
            }
        }
        SaveImageRows(false, false);
        FileClose(fnbr);
        return;
    }
    else
    {
        unsigned char b[STRINGSIZE];
        p = getFstring(cmdline); // get the file name and change to the directory
        AppendDefaultExtension((char *)p, ".bas");
        if (!BasicFileOpen((char *)p, fnbr, FA_WRITE | FA_CREATE_ALWAYS))
            return;
        p = ProgMemory;
        int lineno = 0;
        while (!(*p == 0 || *p == 0xff))
        {                    // this is a safety precaution
            p = llist(b, p); // expand the line
            pp = b;
            if (!(b[0] == '\'' && b[1] == '#' && lineno == 0))
            {
                lineno++;
                int len = strlen((char *)pp);
                FilePutData((char *)pp, fnbr, len); // write the line
                FilePutChar('\r', fnbr);
                FilePutChar('\n', fnbr); // terminate the line
                if (p[0] == 0 && p[1] == 0)
                    break; // end of the listing ?
            }
        }
        FileClose(fnbr);
    }
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */
#ifdef rp2350
#define loadbuffsize EDIT_BUFFER_SIZE - sizeof(a_dlist) * MAXDEFINES - 4096
// "#COMMENT END" in any case: checked before the line's spaces are collapsed, so any number of them between the words
static bool IsCommentEnd(const char *s)
{
    if (*s++ != '#' || strncasecmp(s, "COMMENT", 7) != 0 || s[7] != ' ')
        return false;
    for (s += 7; *s == ' '; s++)
        ;
    return strncasecmp(s, "END", 3) == 0;
}

int cmpstr(char *s1, char *s2)
{
    unsigned char *p1 = (unsigned char *)s1;
    unsigned char *p2 = (unsigned char *)s2;
    unsigned char c1, c2;

    if (p1 == p2)
        return 0;

    do
    {
        c1 = tolower(*p1++);
        c2 = tolower(*p2++);
        if (c1 == '\0')
            return 0;
    } while (c1 == c2);

    return c1 - c2;
}

int massage(char *buff)
{
    int i = nDefines;
    str_replace_toolong = 0;
    while (i--)
    {
        char *p = dlist[i].from;
        while (*p)
        {
            *p = mytoupper(*p);
            p++;
        }
        p = dlist[i].to;
        while (*p)
        {
            *p = mytoupper(*p);
            p++;
        }
        STR_REPLACE(buff, dlist[i].from, dlist[i].to, 0);
    }
    STR_REPLACE(buff, "=<", "<=", 0);
    STR_REPLACE(buff, "=>", ">=", 0);
    STR_REPLACE(buff, " ,", ",", 0);
    STR_REPLACE(buff, ", ", ",", 0);
    STR_REPLACE(buff, " *", "*", 0);
    STR_REPLACE(buff, "* ", "*", 0);
    STR_REPLACE(buff, "- ", "-", 0);
    STR_REPLACE(buff, " /", "/", 0);
    STR_REPLACE(buff, "/ ", "/", 0);
    STR_REPLACE(buff, "= ", "=", 0);
    STR_REPLACE(buff, "+ ", "+", 0);
    STR_REPLACE(buff, " )", ")", 0);
    STR_REPLACE(buff, ") ", ")", 0);
    STR_REPLACE(buff, "( ", "(", 0);
    STR_REPLACE(buff, "> ", ">", 0);
    STR_REPLACE(buff, "< ", "<", 0);
    STR_REPLACE(buff, " '", "'", 0);
    if (str_replace_toolong)
        return -1; // a #DEFINE replacement would not fit the line
    return strlen(buff);
}
void importfile(char *pp, char *tp, char **p, uint32_t buf, int convertdebug, bool message)
{
    int fnbr;
    char buff[256];
    char qq[STRINGSIZE] = {0}; // (the #INCLUDE name, beside the program: BasicFileOpen tests the path's length)
    int importlines = 0;
    int ignore = 0;
    char *fname, *sbuff, *op, *ip;
    int c, slen, data;
    fnbr = FindFreeFileNbr();
    char *q;
    if ((q = strchr((char *)tp, 34)) == 0)
        SyntaxError();
    ;
    q++;
    if ((q = strchr(q, 34)) == 0)
        SyntaxError();
    ;
    fname = (char *)getFstring((unsigned char *)tp);
    fnbr = FindFreeFileNbr();
    AppendDefaultExtension((char *)fname, ".INC");
    q = &fname[strlen(fname) - 4];
    if (strcasecmp(q, ".inc") != 0)
        error("must be a .inc file");
    /* A drive, or a path from the root ('/' or '\', the current drive's), is used as it is, as on the CMM2;
       anything else is beside the program (pp, its directory) */
    if (!(fname[1] == ':' && (fname[0] == 'A' || fname[0] == 'a' || fname[0] == 'B' || fname[0] == 'b' || fname[0] == 'C' || fname[0] == 'c')) &&
        fname[0] != '/' && fname[0] != '\\')
    {
        if (strlen(pp) + strlen(fname) >= sizeof(qq)) // (qq was FF_MAX_LFN, and copied unchecked: Gerad's review C2)
            error("Pathname > % characters", FF_MAX_LFN - 1);
        strcpy(qq, pp);
        strcat(qq, fname);
    }
    else
        strcpy(qq, fname); // (a C string from getFstring: under STRINGSIZE)
    if (message)
    {
        MMPrintString("Importing ");
        MMPrintString(qq);
        PRet();
    }
    if (!BasicFileOpen(qq, fnbr, FA_READ))
        return;
    **p = '\'';
    *p += 1;
    **p = '#';
    *p += 1;
    strcpy(*p, qq);
    *p += strlen(qq);
    **p = '\r';
    *p += 1;
    **p = '\n';
    *p += 1;
    while (!FileEOF(fnbr))
    {
        int toggle = 0, len = 0; // while waiting for the end of file
        sbuff = buff;
        if (((uint32_t)*p - buf) >= loadbuffsize)
        {
            FreeMemorySafe((void **)&buf);
            FreeMemorySafe((void **)&dlist);
            StandardError(29);
        }
        memset(buff, 0, 256);
        MMgetline(fnbr, (char *)buff); // get the input line
        data = 0;
        importlines++;
        LineCount++;
        routinechecks();
        len = strlen(buff);
        toggle = 0;
        for (c = 0; c < strlen(buff); c++)
        {
            if (buff[c] == TAB)
                buff[c] = ' ';
        }
        while (*sbuff == ' ')
        {
            sbuff++;
            len--;
        }
        if (ignore && !IsCommentEnd(sbuff)) // inside a #COMMENT block # lines are comments too: no #DEFINE or #INCLUDE
            *sbuff = '\'';
        if (strncasecmp(sbuff, "rem ", 4) == 0 || (len == 3 && strncasecmp(sbuff, "rem", 3) == 0))
        {
            sbuff += 2;
            *sbuff = '\'';
            continue;
        }
        if (strncasecmp(sbuff, "data ", 5) == 0)
            data = 1;
        slen = len;
        op = sbuff;
        ip = sbuff;
        while (*ip)
        {
            if (*ip == 34)
            {
                if (toggle == 0)
                    toggle = 1;
                else
                    toggle = 0;
            }
            if (!toggle && (*ip == ' ' || *ip == ':'))
            {
                *op++ = *ip++; // copy the first space
                while (*ip == ' ')
                {
                    ip++;
                    len--;
                }
            }
            else
                *op++ = *ip++;
        }
        slen = len;
        if (!(mytoupper(sbuff[0]) == 'R' && mytoupper(sbuff[1]) == 'U' && mytoupper(sbuff[2]) == 'N' && (strlen(sbuff) == 3 || sbuff[3] == ' ')))
        {
            toggle = 0;
            for (c = 0; c < slen; c++)
            {
                if (!(toggle || data))
                    sbuff[c] = mytoupper(sbuff[c]);
                if (sbuff[c] == 34)
                {
                    if (toggle == 0)
                        toggle = 1;
                    else
                        toggle = 0;
                }
            }
        }
        toggle = 0;
        for (c = 0; c < slen; c++)
        {
            if (sbuff[c] == 34)
            {
                if (toggle == 0)
                    toggle = 1;
                else
                    toggle = 0;
            }
            if (!toggle && sbuff[c] == 39 && len == slen)
            {
                len = c; // get rid of comments
                break;
            }
        }
        if (sbuff[0] == '#')
        {
            unsigned char *tp = checkstring((unsigned char *)&sbuff[1], (unsigned char *)"DEFINE");
            if (tp)
            {
                getcsargs(&tp, 3);
                if (nDefines >= MAXDEFINES)
                {
                    FreeMemorySafe((void *)&buf);
                    FreeMemorySafe((void *)&dlist);
                    error("Too many #DEFINE statements");
                }
                if (strlen((char *)getCstring(argv[0])) >= sizeof(dlist[0].from) || strlen((char *)getCstring(argv[2])) >= sizeof(dlist[0].to))
                {
                    FreeMemorySafe((void **)&buf);
                    FreeMemorySafe((void **)&dlist);
                    error("#DEFINE string too long");
                }
                strcpy(dlist[nDefines].from, (char *)getCstring(argv[0]));
                strcpy(dlist[nDefines].to, (char *)getCstring(argv[2]));
                nDefines++;
                ClearTempMemory();
            }
            else
            {
                if (cmpstr("COMMENT END", &sbuff[1]) == 0)
                    ignore = 0;
                if (cmpstr("COMMENT START", &sbuff[1]) == 0)
                    ignore = 1;
                if (cmpstr("MMDEBUG ON", &sbuff[1]) == 0)
                    convertdebug = 0;
                if (cmpstr("MMDEBUG OFF", &sbuff[1]) == 0)
                    convertdebug = 1;
                if (cmpstr("INCLUDE ", &sbuff[1]) == 0)
                {
                    FreeMemorySafe((void **)&buf);
                    FreeMemorySafe((void **)&dlist);
                    error("Can't import from an import");
                }
            }
        }
        else
        {
            if ((sbuff - buff) + len + 2 > MAXSTRLEN)
            {
                FileClose(fnbr);
                FreeMemorySafe((void **)&buf);
                FreeMemorySafe((void **)&dlist);
                error("Line is too long");
            }
            if (toggle)
                sbuff[len++] = 34;
            sbuff[len++] = 39;
            sbuff[len] = 0;
            len = massage(sbuff); // can't risk crushing lines with a quote in them
            if (len < 0)
            {
                FileClose(fnbr);
                FreeMemorySafe((void **)&buf);
                FreeMemorySafe((void **)&dlist);
                error("Line is too long");
            }
            if ((sbuff[0] != 39) || (sbuff[0] == 39 && sbuff[1] == 39))
            {
                memcpy(*p, sbuff, len);
                *p += len;
                **p = '\n';
                *p += 1;
            }
        }
    }
    FileClose(fnbr);
    return;
}

// load a file into program memory
int FileLoadCMM2Program(char *fname, bool message)
{
    int fnbr;
    char *p, *op, *ip, *buf, *sbuff, buff[STRINGSIZE];
    char pp[FF_MAX_LFN + 4] = {0}; // the drive, the program's directory (up to FF_MAX_LFN - 1) and "/": 2 bytes over
    int c;
    int convertdebug = 1;
    int ignore = 0;
    nDefines = 0;
    LineCount = 0;
    int importlines = 0, data;
    if (!InitSDCard())
        return false;
    ClearProgram(true); // clear any leftovers from the previous program
    fnbr = FindFreeFileNbr();
    p = (char *)getFstring((unsigned char *)fname);
    AppendDefaultExtension((char *)p, ".bas");
    char q[FF_MAX_LFN] = {0};
    FatFSFileSystemSave = FatFSFileSystem;
    getfullfilename(p, q);
    int CurrentFileSystem = FatFSFileSystem;
    FatFSFileSystem = FatFSFileSystemSave;
    /* pp is the program's own directory, drive included: importfile() puts it in front of a
       relative #INCLUDE name, so an include is found beside the program wherever it is run from.
       fullpath() left that directory in the program's drive's entry, not the current drive's.
       The current directory is not changed: it used to be, to pp, and the program was then opened
       by its name as given, so CMM2 RUN "tmp/foo.bas" from the parent directory looked for
       tmp/tmp/foo.bas, a program on another drive gave "Only valid on current drive", and any
       CMM2 LOAD or RUN left the user in the program's directory. */
    strcpy(pp, filesystem_drive_prefix(CurrentFileSystem));
    strcat(pp, fullpathname[CurrentFileSystem]);
    strcat(pp, "/");
    if (!BasicFileOpen(p, fnbr, FA_READ))
        return false;
    p = buf = GetMemory(loadbuffsize);
    *p++ = '\'';
    *p++ = '#';
    strcpy(p, filesystem_drive_prefix(CurrentFileSystem));
    p += 2;
    strcpy(p, q);
    p += strlen(q);
    *p++ = '\r';
    *p++ = '\n';
    dlist = GetMemory(sizeof(a_dlist) * MAXDEFINES);

    while (!FileEOF(fnbr))
    {                                  // while waiting for the end of file
        int toggle = 0, len = 0, slen; // while waiting for the end of file
        sbuff = buff;
        if ((p - buf) >= loadbuffsize)
        {
            FreeMemorySafe((void **)&buf);
            FreeMemorySafe((void **)&dlist);
            StandardError(29);
        }
        memset(buff, 0, 256);
        MMgetline(fnbr, (char *)buff); // get the input line
        data = 0;
        importlines++;
        LineCount++;
        routinechecks();
        len = strlen(buff);
        toggle = 0;
        for (c = 0; c < strlen(buff); c++)
        {
            if (buff[c] == TAB)
                buff[c] = ' ';
        }
        while (sbuff[0] == ' ')
        { // strip leading spaces
            sbuff++;
            len--;
        }
        if (ignore && !IsCommentEnd(sbuff)) // inside a #COMMENT block # lines are comments too: no #DEFINE or #INCLUDE
            *sbuff = '\'';
        if (strncasecmp(sbuff, "rem ", 4) == 0 || (len == 3 && strncasecmp(sbuff, "rem", 3) == 0))
        {
            sbuff += 2;
            *sbuff = '\'';
            continue;
        }
        if (strncasecmp(sbuff, "mmdebug", 7) == 0 && !isnamechar(sbuff[7]) && convertdebug == 1) // the word, not MMDEBUGGER
        {
            sbuff += 6;
            *sbuff = '\'';
            continue;
        }
        if (strncasecmp(sbuff, "data ", 5) == 0)
            data = 1;
        slen = len;
        op = sbuff;
        ip = sbuff;
        while (*ip)
        {
            if (*ip == 34)
            {
                if (toggle == 0)
                    toggle = 1;
                else
                    toggle = 0;
            }
            if (!toggle && (*ip == ' ' || *ip == ':'))
            {
                *op++ = *ip++; // copy the first space
                while (*ip == ' ')
                {
                    ip++;
                    len--;
                }
            }
            else
                *op++ = *ip++;
        }
        slen = len;
        if (sbuff[0] == '#')
        {
            unsigned char *tp = checkstring((unsigned char *)&sbuff[1], (unsigned char *)"DEFINE");
            if (tp)
            {
                getcsargs(&tp, 3);
                if (nDefines >= MAXDEFINES)
                {
                    FreeMemorySafe((void *)&buf);
                    FreeMemorySafe((void *)&dlist);
                    error("Too many #DEFINE statements");
                }
                if (strlen((char *)getCstring(argv[0])) >= sizeof(dlist[0].from) || strlen((char *)getCstring(argv[2])) >= sizeof(dlist[0].to))
                {
                    FreeMemorySafe((void *)&buf);
                    FreeMemorySafe((void *)&dlist);
                    error("#DEFINE string too long");
                }
                strcpy(dlist[nDefines].from, (char *)getCstring(argv[0]));
                strcpy(dlist[nDefines].to, (char *)getCstring(argv[2]));
                nDefines++;
            }
            else
            {
                if (cmpstr("COMMENT END", &sbuff[1]) == 0)
                    ignore = 0;
                if (cmpstr("COMMENT START", &sbuff[1]) == 0)
                    ignore = 1;
                if (cmpstr("MMDEBUG ON", &sbuff[1]) == 0)
                    convertdebug = 0;
                if (cmpstr("MMDEBUG OFF", &sbuff[1]) == 0)
                    convertdebug = 1;
                if (cmpstr("INCLUDE", &sbuff[1]) == 0)
                {
                    importfile(pp, &sbuff[8], &p, (uint32_t)buf, convertdebug, message);
                    ClearTempMemory();
                }
            }
        }
        else
        {
            if (!(mytoupper(sbuff[0]) == 'R' && mytoupper(sbuff[1]) == 'U' && mytoupper(sbuff[2]) == 'N' && (strlen(sbuff) == 3 || sbuff[3] == ' ')))
            {
                toggle = 0;
                for (c = 0; c < slen; c++)
                {
                    if (!(toggle || data))
                        sbuff[c] = mytoupper(sbuff[c]);
                    if (sbuff[c] == 34)
                    {
                        if (toggle == 0)
                            toggle = 1;
                        else
                            toggle = 0;
                    }
                }
            }
            toggle = 0;
            for (c = 0; c < slen; c++)
            {
                if (sbuff[c] == 34)
                {
                    if (toggle == 0)
                        toggle = 1;
                    else
                        toggle = 0;
                }
                if (!toggle && sbuff[c] == 39 && len == slen)
                {
                    len = c; // get rid of comments
                    break;
                }
            }
            if ((sbuff - buff) + len + 2 > MAXSTRLEN)
            {
                FileClose(fnbr);
                FreeMemorySafe((void *)&buf);
                FreeMemorySafe((void *)&dlist);
                error("Line is too long");
            }
            if (toggle)
                sbuff[len++] = 34;
            sbuff[len++] = 39;
            sbuff[len] = 0;
            len = massage(sbuff); // can't risk crushing lines with a quote in them
            if (len < 0)
            {
                FileClose(fnbr);
                FreeMemorySafe((void *)&buf);
                FreeMemorySafe((void *)&dlist);
                error("Line is too long");
            }
            if ((sbuff[0] != 39) || (sbuff[0] == 39 && sbuff[1] == 39))
            {
                memcpy(p, sbuff, len);
                p += len;
                *p++ = '\n';
            }
        }
    }
    *p = 0; // terminate the string in RAM
    FileClose(fnbr);
    unsigned char continuation = Option.continuation;
    SaveProgramToFlash((unsigned char *)buf, false, PROGRAM_FLASH);
    Option.continuation = continuation;
    FreeMemorySafe((void **)&buf);
    FreeMemorySafe((void **)&dlist);
    return true;
}
#endif
// load a file into program memory
/* Load a BASIC file from disk straight into the library flash area.
 *
 * Modelled on FileLoadProgram below, with three differences.  It does not
 * clear the runtime, because it is meant to be called from inside a running
 * program - that is the whole point of LIBRARY LOAD.  It writes to
 * LIBRARY_FLASH rather than to program memory.  And it hashes the raw source
 * as it reads it, so the caller can tell "we already have this exact library"
 * (do nothing, touch no flash) from "this would replace a different one" (ask
 * first).
 *
 * The source is crunched on the way in, as LIBRARY SAVE does, so comments in
 * a library source cost nothing.
 *
 * Returns true on success, with *hashout set.  The caller decides, from the
 * hash, whether to go on and commit it.
 */
/***********************************************************************************************
 * LIBRARY LOAD "file.bas"
 *
 * The file is read ONCE and split as it streams past: the ordinary BASIC becomes a small source
 * image, and every CSUB's and font's hex becomes binary. The hex TEXT is never kept.
 *
 * That is what makes a large CSUB reach the library at all. Going through program memory - which
 * is what LIBRARY SAVE without a filename must do - a program holding a CSUB carries the hex
 * text AND the binary built from it, about 3.4x the blob, so a 37 KB CSUB wants 121 KB to reach
 * a library entry that is only 37 KB. Here the cost is the binary alone.
 *
 * Nothing is written to flash until the whole file has been read, so the hash can be compared
 * and an unchanged library left alone - a program that installs its own library must not erase
 * and rewrite flash on every RUN.
 ***********************************************************************************************/

/* One line of a CSUB or font body: hex words, optionally followed by a comment.  Returns 0 only
   if the line holds something that is not a hex word, which is how the end of a body is told
   from the middle of one. */
static int MIPS16 lib_hex_line(unsigned char *s, unsigned char *bin, uint32_t *len, uint32_t max)
{
    unsigned char *p = s;
    for (;;)
    {
        uint32_t n = 0;
        int i;
        while (*p == ' ')
            p++;
        if (*p == 0 || *p == '\'')
            return 1; /* end of line, or a comment - the line is consumed. A comment-only
                         line counts: armcfgen puts a name marker between the functions of
                         a merged blob, and anything but --lean leaves them in. */
        for (i = 0; i < 8; i++)
            if (!isxdigit((uint8_t)p[i]))
                return 0; /* not eight hex digits: not a body line */
        for (i = 0; i < 8; i++)
        {
            n <<= 4;
            n |= isdigit((uint8_t)p[i]) ? (uint32_t)(p[i] - '0')
                                        : (uint32_t)(mytoupper(p[i]) - 'A' + 10);
        }
        p += 8;
        if (*p && *p != ' ' && *p != '\'')
            return 0; /* a longer run than a word - not our format */
        if (*len + 4 > max)
            error("Library too big");
        if (bin) /* NULL on the measuring pass */
            memcpy(bin + *len, &n, 4);
        *len += 4;
    }
}

/* Is this line's first word WORD (case insensitive)?  Returns what follows it, or NULL. */
static unsigned char *MIPS16 lib_firstword(unsigned char *s, const char *word)
{
    int n = strlen(word);
    while (*s == ' ')
        s++;
    if (strncasecmp((char *)s, word, n))
        return NULL;
    if (isnamechar((uint8_t)s[n]))
        return NULL; /* a longer name that merely starts with it */
    s += n;
    while (*s == ' ')
        s++;
    return s;
}

/* Walk the file once: hash it, and either MEASURE what it will take or fill the buffers.
   text and bin may be NULL, which is the measuring pass - what comes out of a library file
   is wildly lopsided (sefunc.bas is 86 KB of which 752 bytes are BASIC), so guessing a size
   for either would mean reserving far more than the whole file to be safe. */
/* The hash covers the token tables' format too: LIB_TOKEN_FORMAT goes up whenever a token moves (a function folded, or
   a table entry added or removed before the end of its table).  LIBRARY LOAD skips its work when the hash it recorded
   (the option for the flash library, the tag of a RAM library, which PSRAM can keep across a restart) matches the
   files', so without it a library an earlier firmware tokenised from the same files would be kept and run with the
   wrong tokens.  1: EOF( LOC( LOF( one token, RAY( sprite('s (7384d21, 23 Nov 2026). */
#define LIB_TOKEN_FORMAT 1u
#define LIB_HASH_SEED (2166136261u ^ LIB_TOKEN_FORMAT) /* FNV-1a, folded across every file in order */
/* Scan one library source file.  'hash', 'nfixout' and 'nrecout' are RUNNING
   TOTALS, seeded by the caller and updated here, so several files can be fed
   through in turn and come out as one library: the hash then covers every file
   in order (adding, removing or reordering one changes it), and the embedded
   routine count spans the whole set rather than restarting per file - which
   matters, because MAXCFUNCTION also sizes fixed arrays elsewhere.  'textlen'
   and 'binlen' are this file's own contribution; the caller accumulates them
   and advances 'text' and 'bin' by them for the next file. */
static int MIPS16 lib_scan(int fnbr, uint32_t *hash, unsigned char *text, uint32_t *textlen,
                           unsigned char *bin, uint32_t *binlen, uint32_t binmax, int *nfixout,
                           int *nrecout, int *rawcsub)
{
    int c, prevchar = 0, incsub = 0, isfont, nrec = *nrecout, nfix = *nfixout;
    unsigned char *p, *t = text;
    uint32_t tl = 0, bl = 0, recstart = 0, h = *hash;

    while (!FileEOF(fnbr))
    {
        p = inpbuf;
        for (;;)
        {
            if (FileEOF(fnbr))
                break;
            c = FileGetChar(fnbr) & 0x7f;
            h ^= (uint32_t)(unsigned char)c;
            h *= 16777619u;
            if (c == '\r' || (c == '\n' && prevchar != '\r'))
            {
                prevchar = c;
                break;
            }
            prevchar = c;
            if (c == '\n')
                continue;
            if (c == TAB)
                c = ' ';
            if (isprint(c))
            {
                *p++ = c;
                if ((p - inpbuf) >= MAXSTRLEN)
                {
                    FileClose(fnbr);
                    error("Line is too long");
                }
            }
        }
        *p = 0;

        if (incsub)
        {
            if (lib_firstword(inpbuf, "end"))
            {
                if (bin)
                {
                    uint32_t len = bl - recstart - 8;
                    memcpy(bin + recstart + 4, &len, 4); /* size: all that follows this word */
                }
                incsub = 0;
                /* fall through: the END line itself is kept */
            }
            else
            {
                {
                    unsigned char *q = inpbuf;
                    skipspace(q);
                    if (*q == '"')
                    {
                        /* Measure/hash first. A quoted CSUB is compiled at
                           its final XIP address by SaveProgramToFlash. */
                        if (bin) error("Internal library CSUB mode");
                        *rawcsub = 1;
                        continue;
                    }
                }
                if (!lib_hex_line(inpbuf, bin, &bl, binmax))
                {
                    FileClose(fnbr);
                    error("Invalid hex word");
                }
                continue; /* the hex TEXT is dropped - this is the whole point */
            }
        }
        else
        {
            isfont = (lib_firstword(inpbuf, "definefont") != NULL);
            if (lib_firstword(inpbuf, "csub") || lib_firstword(inpbuf, "cfunction") || isfont)
            {
                uint32_t addr = 0xFFFFFFFF; /* a routine: filled in once the text is down */
                if (nrec >= MAXCFUNCTION)
                {
                    FileClose(fnbr);
                    error("Too many embedded routines");
                }
                if (isfont)
                {
                    /* A font's address word is its number - that is how the runtime tells a
                       font from a routine (see SaveProgramToFlash), so it is known now and
                       needs no looking up afterwards. */
                    unsigned char *q = lib_firstword(inpbuf, "definefont");
                    if (*q == '#')
                        q++;
                    addr = 0;
                    while (*q >= '0' && *q <= '9')
                        addr = addr * 10 + (uint32_t)(*q++ - '0');
                    if (addr < 1 || addr > FONT_TABLE_SIZE)
                    {
                        FileClose(fnbr);
                        error("Font number");
                    }
                    if (addr == 1 || addr == 6 || addr == 7)
                    {
                        FileClose(fnbr);
                        error("Cannot redefine fonts 1, 6, or 7");
                    }
                    /* bit 31 marks the entry as a font - that is how the runtime
                       tells one from a routine, whose address word is an offset
                       into the image. See SaveProgramToFlash. */
                    addr = (addr - 1) | 0x80000000u;
                }
                else
                    nfix++; /* its address is an offset into the text, known once that is down */
                recstart = bl;
                if (bin)
                    memcpy(bin + bl, &addr, 4);
                bl += 8; /* the address, and the size once the body has been read */
                nrec++;
                incsub = 1;
            }
            else
            {
                unsigned char *q = inpbuf;
                while (*q == ' ')
                    q++;
                if (*q == 0 || *q == '\'')
                    continue; /* blank or comment: it would only cost library space */
            }
        }

        {
            unsigned char *q = inpbuf;
            while (*q)
            {
                if (t)
                    *t++ = *q;
                q++;
                tl++;
            }
            if (t)
                *t++ = '\n';
            tl++;
        }
    }
    if (incsub)
    {
        FileClose(fnbr);
        error("Missing END declaration");
    }
    if (t)
        *t = 0; /* the next file's text overwrites this, so only the last one's survives */
    *hash = h;
    *textlen = tl;
    *binlen = bl;
    *nfixout = nfix;
    *nrecout = nrec;
    return true;
}

/* Read the file, and hand back the BASIC with every hex body removed, the binary those bodies
   became, and a hash of the file. Touches no flash: the caller decides whether to write. */
/* Read one library, assembled from 'nfiles' source files in the order given.
   Two passes over the whole set: the first measures and hashes and allocates
   nothing, so when the library already holds exactly this set that is the whole
   job and no flash is touched; the second fills the buffers, each file's text
   and binary records appended after the last.  Both the text and the records
   stay in file order, which is what lets SaveLibraryImage match each CSUB to
   its record without knowing there was more than one file.

   NOTHING is written anywhere until every file has been read, so a bad name in
   the last one fails before the library is disturbed. */
/* Is the library image structurally sound?  This is the library's equivalent
   of the Option.Magic check at boot, and it exists for the same reason: a
   corrupt library hangs PrepareProgram before any input is possible, and
   because a uf2 only writes BELOW FLASH_TARGET_OFFSET, reflashing the firmware
   leaves the library exactly where it was - so the board cannot be recovered
   by reflashing it.  Walk the image with a bound and refuse it if anything is
   out of place; the caller then clears the option and the board comes up.

   The walk deliberately mirrors PrepareProgramExt's: the tokenised text, then
   the zero padding, then the 0xff that marks the start of the binaries, then
   the chain of records, each of which must fit inside the slot. */
/* PrepareProgram met a symbol that its image's table cannot supply (see
   SymDamaged): the image cannot be prepared, and as PrepareProgram runs at
   boot and at every prompt it would stop each of them.  The program in flash
   is erased as NEW leaves it; a library in flash is discarded as the boot
   check above does.  A RAM image, or a flash slot being run, is left alone:
   the prompt does not prepare it again. */
void DiscardDamagedImage(int lib)
{
    if (lib)
    {
#ifdef rp2350
        if (RamLibMemory != NULL)
            return; // a RAM library: it goes at END (RamLibRelease)
#endif
        if (Option.LIBRARY_FLASH_SIZE != MAX_PROG_SIZE)
            return;
        FlashWriteInit(LIBRARY_FLASH);
        safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
        enable_interrupts_pico();
        Option.LIBRARY_FLASH_SIZE = 0;
        Option.LIBRARY_HASH = 0;
        SaveOptions();
        MMPrintString("Library was damaged and has been discarded\r\n");
        CurrentLinePtr = NULL; // (the error that follows shows no line: it has gone)
    }
    else if (ProgMemory == (unsigned char *)flash_progmemory)
    {
        FlashWriteInit(PROGRAM_FLASH);
        safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
        FlashWriteByte(0);
        FlashWriteByte(0);
        FlashWriteByte(0); // an empty program, as NEW leaves it
        FlashWriteClose();
        MMPrintString("Program was damaged and has been erased\r\n");
        CurrentLinePtr = NULL;
    }
}

int LibraryImageValid(const unsigned char *lib)
{
    const unsigned char *p = lib;
    const unsigned char *const limit = lib + MAX_PROG_SIZE;
    const unsigned int *cfp, *cfplimit;

    if (lib == NULL || *p != T_NEWLINE)
        return 0; /* every library starts with a tokenised line */
    while (p + 1 < limit && !(p[0] == 0 && p[1] == 0))
        p++;
    if (p + 1 >= limit)
        return 0; /* the text never ended inside the slot */
    p += 2;
    while (p < limit && *p == 0)
        p++; /* the padding to the next block */
    if (p >= limit || *p != 0xff)
        return 0; /* the marker that starts the binaries is missing */
    p++;
    cfp = (const unsigned int *)(((uintptr_t)p + 3) & ~(uintptr_t)3);
    cfplimit = (const unsigned int *)limit;
    if ((const unsigned char *)cfp + sizeof(symtab_t) <= limit && *cfp == SYM_MAGIC)
    { /* the library's symbol table comes first (see Symbols.h) */
        const symtab_t *st = (const symtab_t *)cfp;
        if (st->textlen != (uint32_t)((const unsigned char *)cfp - lib) || (st->size & 3) ||
            st->size > (uint32_t)(limit - (const unsigned char *)cfp))
            return 0;
        cfp += st->size / 4;
    }
    while (cfp < cfplimit && *cfp != 0xffffffffu)
    {
        unsigned int words;
        cfp++; /* over the address word, or the font number */
        if (cfp >= cfplimit)
            return 0;
        words = (*cfp + 4) / sizeof(unsigned int);
        if (words == 0 || words > (unsigned int)(cfplimit - cfp))
            return 0; /* a size that does not fit the slot */
        cfp += words;
    }
    return cfp < cfplimit; /* the chain has to end inside the slot */
}

int MIPS16 FileLoadLibrary(unsigned char *fnames[], int nfiles, uint32_t *hashout, unsigned char **image,
                           unsigned char **binout, uint32_t *binlenout, int *nfixout,
                           int *rawcsub, uint32_t skiphash)
{
    int fnbr, fsize, nfix = 0, nrec = 0, i;
    unsigned char *bin = NULL, *text, *t, *b;
    uint32_t textlen = 0, binlen = 0, tl, bl, used = 0, h = LIB_HASH_SEED;
    size_t rawsize = 1;
    char *fp;
    *rawcsub = 0;

    if (!InitSDCard())
        return false;

    for (i = 0; i < nfiles; i++)
    {
        fp = (char *)getFstring(fnames[i]);
        AppendDefaultExtension(fp, ".bas");
        fsize = FileSize(fp);
        /* FileSize answers 0 both for an empty file and for one that is
           not there, so ask which it was.  "File not found" for a file
           sitting in plain sight sends the reader looking for a typo in
           a path that is perfectly correct.  ExistsFile returns -1 when
           the card will not mount, which is not "empty" either. */
        if (fsize == 0 && ExistsFile(fp) == 1)
            error("$ is empty", fp);
        if (fsize <= 0)
            error("File not found");
        if (fsize > MAX_PROG_SIZE)
            error("File size % cannot exceed %", fsize, MAX_PROG_SIZE);
        fnbr = FindFreeFileNbr();
        if (!BasicFileOpen(fp, fnbr, FA_READ))
            return false;
        tl = bl = 0;
        /* Upper bound for each source plus its absolute origin header. */
        rawsize += (size_t)fsize + FF_MAX_LFN + 16u;
        lib_scan(fnbr, &h, NULL, &tl, NULL, &bl, 0xFFFFFFFF, &nfix, &nrec, rawcsub);
        FileClose(fnbr);
        textlen += tl;
        binlen += bl;
    }
    if (*rawcsub)
    {
        /* Rebind on firmware changes, even if the .bas is unchanged. */
        uint32_t id = elf_picomite_firmware_id();
        for (int k = 0; k < 4; ++k, id >>= 8)
            h = (h ^ (id & 255u)) * 16777619u;
    }
    *hashout = h;
    /* skiphash is the hash of what the target already holds - the option's
       record for flash, the tag in the slot for a RAM library - and zero when
       it was written by some route other than LIBRARY LOAD (LIBRARY SAVE, or a
       DELETE), so it cannot be claimed to hold these files and the work must be
       done. */
    if (skiphash && skiphash == h)
        return false; /* already exactly this - nothing to do, and nothing allocated */

    if (*rawcsub)
    {
        /* A CSUB built from .c/.elf must be linked AFTER the final library
           image position is known. Retain its quoted source lines rather
           than storing a copied (address-bound) CSUB image. */
        size_t pos = 0;
        if (rawsize > EDIT_BUFFER_SIZE - 2048u)
            error("Not enough memory for C/ELF library source");
        text = GetTempMemory(rawsize);
        for (i = 0; i < nfiles; i++)
        {
            char path[FF_MAX_LFN] = {0};
            int savedfs, sourcefs, headerlen;
            fp = (char *)getFstring(fnames[i]);
            AppendDefaultExtension(fp, ".bas");
            savedfs = FatFSFileSystem;
            getfullfilename(fp, path);
            sourcefs = FatFSFileSystem;
            FatFSFileSystem = savedfs;
            /* Record the origin of EACH CSUB, including a second part in a
               different directory. Linkers use the nearest earlier header. */
            headerlen = snprintf((char *)text + pos, rawsize - pos,
                                 "'#%s%s\r\n", filesystem_drive_prefix(sourcefs), path);
            if (headerlen < 0 || (size_t)headerlen >= rawsize - pos)
                error("Library filename too long");
            pos += (size_t)headerlen;
            fnbr = FindFreeFileNbr();
            if (!BasicFileOpen(fp, fnbr, FA_READ)) return false;
            while (!FileEOF(fnbr))
            {
                int ch = FileGetChar(fnbr) & 0x7f;
                if (isprint(ch) || ch == '\r' || ch == '\n' || ch == TAB)
                {
                    if (pos + 2 >= rawsize) error("Library source too large");
                    text[pos++] = ch == TAB ? ' ' : (unsigned char)ch;
                }
            }
            FileClose(fnbr);
            if (pos && text[pos - 1] != '\n') text[pos++] = '\n';
        }
        text[pos] = 0;
        *image = text;
        *binout = NULL;
        *binlenout = 0;
        *nfixout = 0;
        return true;
    }

    text = GetTempMemory(textlen + 4);
    if (binlen)
        bin = GetTempMemory(binlen);

    t = text;
    b = bin;
    h = LIB_HASH_SEED;
    nfix = nrec = 0;
    for (i = 0; i < nfiles; i++)
    {
        fp = (char *)getFstring(fnames[i]);
        AppendDefaultExtension(fp, ".bas");
        fnbr = FindFreeFileNbr();
        if (!BasicFileOpen(fp, fnbr, FA_READ))
            return false;
        tl = 0;
        bl = binlen - used;
        lib_scan(fnbr, &h, t, &tl, b, &bl, bl, &nfix, &nrec, rawcsub);
        FileClose(fnbr);
        t += tl;
        if (b)
        {
            b += bl;
            used += bl;
        }
    }

    *image = text;
    *binout = bin;
    *binlenout = binlen;
    *nfixout = nfix;
    return true;
}

/* Write what FileLoadLibrary produced: the BASIC, then the bodies' binary behind it. */
/* base == NULL writes the flash library (erase, block-buffered programming);
   otherwise (RP2350) the image goes into the RAM slot at base with the same
   layout - the text, zero padding to a 256-byte block, the 0xFFFFFFFF marker,
   the CSUB records, a 0xFFFFFFFF terminator - so PrepareProgramExt reads both
   alike.  The last 16 bytes of a RAM slot are kept for the hash tag. */
#define LIBPUT(c)              \
    do                         \
    {                          \
        if (w)                 \
            *w++ = (c);        \
        else                   \
            FlashWriteByte(c); \
    } while (0)
/* The next line of the library source at *pm, read into inpbuf the way the
   saver reads it (printable characters only); empty lines are skipped.  0 at
   the end of the source. */
static int LibSourceLine(unsigned char **pm, int *prevchar)
{
    unsigned char *p, *s = *pm;
    while (*s)
    {
        p = inpbuf;
        while (!(*s == 0 || *s == '\r' || (*s == '\n' && *prevchar != '\r')))
        {
            if (isprint((uint8_t)*s))
                *p++ = *s;
            *prevchar = *s++;
        }
        if (*s)
            *prevchar = *s++;
        *p = 0;
        if (*inpbuf)
        {
            *pm = s;
            return 1;
        }
    }
    *pm = s;
    return 0;
}

static unsigned char *LibTablePtr;
static void LibTablePut(unsigned char c)
{
    *LibTablePtr++ = c;
}

void MIPS16 SaveLibraryImage(unsigned char *pm, unsigned char *bin, uint32_t binlen, int nfix, unsigned char *base)
{
    unsigned char *p, *src, buf[STRINGSIZE];
    unsigned short tkn;
    int i, prevchar = 0;
    unsigned char *w = base;
    unsigned char *lib = base ? base : LibMemory;
    uint32_t libstart = 0; /* flash: realflashpointer (an offset in flash, not an address) at the slot's start */

    memcpy(buf, tknbuf, STRINGSIZE); /* tokenise() writes through tknbuf */
    initFonts();
    clearrepeat();
    /* The library's names are saved as library symbols with a table of their
       own (see Symbols.h), counted over exactly the lines written below.
       Without the memory to count them the library is saved as text. */
    if (SymBegin(pm))
    {
        SymLibSave = 1;
        do
        {
            multi = false;
            tokenise_insub = false;
            prevchar = 0;
            for (src = pm; LibSourceLine(&src, &prevchar);)
                tokenise(false); /* (a line too long is reported when it is written) */
        } while (SymRetry());
        multi = false;
        SymRank();
        prevchar = 0;
    }
    if (w)
        memset(base, 0, MAX_PROG_SIZE);
    else
    {
        FlashWriteInit(LIBRARY_FLASH);
        libstart = realflashpointer;
        safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
        int j = MAX_PROG_SIZE / 4;
        int *pp = (int *)LibMemory;
        while (j--)
            if (*pp++ != 0xFFFFFFFF)
            {
                enable_interrupts_pico();
                error("Flash erase problem");
            }
    }

    multi = false;
    tokenise_insub = false;
    SymRawBlock = 0;
    for (src = pm; LibSourceLine(&src, &prevchar);)
    {
        if (tokenise(false))
        {
            SymEnd();
            if (!w)
                FlashWriteClose(); /* turns interrupts back on */
            error(tokenise_refusal ? (char *)tokenise_refusal : "Line is too long");
        }
        p = tknbuf;
        while (!(p[0] == 0 && p[1] == 0))
        {
            LIBPUT(*p++);
            if (w ? (w - base) >= MAX_PROG_SIZE - 16 - 512 : (int)(realflashpointer - libstart) >= MAX_PROG_SIZE - 5)
            {
                SymEnd();
                error("Library too big");
            }
        }
        LIBPUT(0);
    }
    LIBPUT(0);
    for (int z = 0; z < 4; z++)
        LIBPUT(0); /* a word of zeros after the end marker, as SaveProgramToFlash writes */
    if (w)
    { /* pad the block and write the 0xffffffff that marks the binaries */
        while ((w - base) & 0xFF)
            *w++ = 0;
        memset(w, 0xFF, 4);
        w += 4;
        if ((w - base) + SymTableSize() + binlen > MAX_PROG_SIZE - 16)
        {
            SymEnd();
            error("Library too big");
        }
        LibTablePtr = w; /* the symbol table, ahead of the binaries */
        SymTableWrite(LibTablePut, (uint32_t)(w - base));
        w = LibTablePtr;
    }
    else
    {
        FlashWriteAlign(); /* pads the block AND writes the 0xffffffff that marks the binaries */
        if ((int)(realflashpointer - libstart) + SymTableSize() + (int)binlen >= MAX_PROG_SIZE - 5)
        {
            SymEnd();
            FlashWriteClose();
            error("Library too big");
        }
        SymTableWrite(FlashWriteByte, realflashpointer - libstart);
    }
    SymEnd();

    /* A routine's address is the offset of its token in the image, knowable only now the text
       is down. Fonts already carry their number and are skipped. */
    p = lib;
    i = 0;
    while (!(p[0] == 0 && p[1] == 0) && i < nfix)
    {
        if (*p == T_NEWLINE)
            p += T_NEWLINE_HDR;
        if (*p == T_LINENBR)
            p += 3;
        skipspace(p);
        if (*p == T_LABEL)
        {
            p += p[1] + 2;
            skipspace(p);
        }
        tkn = (unsigned short)(p[0] & 0x7f);
        tkn |= (unsigned short)((p[1] & 0x7f) << 7);
        if (tkn == cmdCSUB)
        {
            uint32_t addr = (uint32_t)(p - lib);
            /* the first record still waiting for one - fonts carry their number
               already, so they are never 0xffffffff and are stepped over */
            uint32_t k = 0;
            while (k < binlen)
            {
                uint32_t a;
                memcpy(&a, bin + k, 4);
                if (a == 0xFFFFFFFF)
                {
                    memcpy(bin + k, &addr, 4);
                    break;
                }
                k += (*(uint32_t *)(bin + k + 4)) + 8;
            }
            i++;
        }
        while (*p)
            p++;
        p++;
    }

    for (i = 0; i < (int)binlen; i++)
        LIBPUT(bin[i]);
    if (w)
        memset(w, 0xFF, 4); /* the terminator erased flash supplies for free */
    else
        FlashWriteClose();
    memcpy(tknbuf, buf, STRINGSIZE);
}
#undef LIBPUT

/* Put back the font that was in use before a program was loaded.  A program's
   own DefineFont fonts go with it, and it may have left one selected (it can
   stop on an error before it selects a built-in font again), so that font may
   no longer exist - fall back to the default rather than fail with "Invalid
   font number" and lose the LOAD. */
static void RestoreFontAfterLoad(int fnt)
{
    if (FontTable[fnt >> 4] == NULL)
        fnt = Option.DefaultFont;
    SetFont(fnt);
    PromptFont = fnt;
}

int FileLoadProgram(unsigned char *fname, bool chain, bool crunch)
{
    int fnbr;
    char *p, *buf;
    int c, oldfont = gui_font;
    if (!InitSDCard())
        return false;
    //    ClearProgram(true); // clear any leftovers from the previous program
    initFonts();
    m_alloc(chain ? M_LIMITED : M_PROG); // init the variables for program memory
    ClearRuntime(chain ? false : true);
    //    ProgMemory[0] = ProgMemory[1] = ProgMemory[3] = ProgMemory[4] = 0;
    PSize = 0;
    StartEditPoint = NULL;
    StartEditChar = 0;
    ProgramChanged = false;
    TraceOn = false;
    RestoreFontAfterLoad(oldfont);
    fnbr = FindFreeFileNbr();
    p = (char *)getFstring(fname);
    AppendDefaultExtension(p, ".bas");
    { // a loadable program (a name ending .APP, the loader's rule) is code: read as BASIC it was "Line is too long"
        size_t n = strlen(p);
        if (n > 4 && p[n - 4] == '.' && mytoupper(p[n - 3]) == 'A' && mytoupper(p[n - 2]) == 'P' &&
            mytoupper(p[n - 1]) == 'P')
#ifdef LOADER
            error("Start a loadable program with RUN"); // (RUN takes it to the loader before this)
#else
            error("This firmware cannot run loadable programs (.app)");
#endif
    }
    char q[FF_MAX_LFN] = {0};
    FatFSFileSystemSave = FatFSFileSystem;
    getfullfilename(p, q);
    int CurrentFileSystem = FatFSFileSystem;
    FatFSFileSystem = FatFSFileSystemSave;
    /* Release the records' chunks before the file is opened.  ClearRuntime
       seeded them at the top of the emptied heap, so a file opened first puts
       its descriptor and sector buffer below them, and freeing them afterwards
       leaves those blocks in the middle of the heap: the free run below them
       is then one page short of the buffer on an RP2350 with no PSRAM and no
       display (WebMite, LOAD from B:: 16 pages of records + 5 of FAT file). */
    HeapReleaseForBuffer(); // (after ClearRuntime: the variables are cleared and the interrupts stopped)
    if (!BasicFileOpen(p, fnbr, FA_READ))
        return false;
    /* The source buffer lives through SaveProgramToFlash(), including ELF
       CSUB linking.  Reserving almost the entire heap here leaves no room
       even for a tiny object on a board without PSRAM.  The raw file size is
       an upper bound for the stored source (also with CRUNCH), apart from the
       generated path header.  Keep the existing 512-byte safety margin. */
    size_t source_buf_size = EDIT_BUFFER_SIZE - 2048;
    int source_file_size = filesource[fnbr] == FATFSFILE
        ? (int)f_size(FileTable[fnbr].fptr)
        : (int)lfs_file_size(&lfs, FileTable[fnbr].lfsptr);
    if (source_file_size >= 0) {
        size_t required = (size_t)source_file_size + strlen(q) + 8u + 512u;
        if (required < source_buf_size)
            source_buf_size = required;
    }
    p = buf = GetTempMemory(source_buf_size);
    *p++ = '\'';
    *p++ = '#';
    strcpy(p, filesystem_drive_prefix(CurrentFileSystem));
    p += 2;
    strcpy(p, q);
    p += strlen(q);
    *p++ = '\r';
    *p++ = '\n';
    // The '#<drive><path> header above must always be written raw: CrunchData()
    // discards everything following a ' so crunching it would destroy the record of
    // where the program came from (MM.INFO(CURRENT), MM.INFO(PATH), the LIST/SAVE
    // suppression and the line count adjustment in CountLines() all depend on it).
    // Initialise the crunch state machine only now - the c==0 call resets its
    // statics (which persist from any earlier AUTOSAVE/XMODEM) and emits nothing.
    if (crunch)
        CrunchData((unsigned char **)&p, 0);
    while (!FileEOF(fnbr))
    { // while waiting for the end of file
        if ((size_t)(p - buf) >= source_buf_size - 512u)
            StandardError(29);
        c = FileGetChar(fnbr) & 0x7f;
        if (isprint(c) || c == '\r' || c == '\n' || c == TAB)
        {
            if (c == TAB)
                c = ' ';
            if (crunch)
                CrunchData((unsigned char **)&p, c); // discard comments, blank lines and redundant spaces
            else
                *p++ = c; // get the input into RAM
        }
    }
    *p = 0; // terminate the string in RAM
    FileClose(fnbr);
    ClearSavedVars(); // clear any saved variables
    SaveProgramToFlash((unsigned char *)buf, false, PROGRAM_FLASH);
    return true;
}
#ifdef rp2350
volatile uint32_t realmempointer;
void MemWriteBlock(void)
{
    int i;
    uint32_t address = realmempointer - 32;
    if (address % 32)
        error("Memory write address");
    memcpy((char *)address, (char *)&MemWord.i64[0], 32);
    for (i = 0; i < 8; i++)
        MemWord.i32[i] = 0xFFFFFFFF;
}
void MemWriteByte(unsigned char b)
{
    realmempointer++;
    MemWord.i8[mi8p] = b;
    mi8p++;
    mi8p %= 32;
    if (mi8p == 0)
    {
        MemWriteBlock();
    }
}
void MemWriteWord(unsigned int i)
{
    MemWriteByte(i & 0xFF);
    MemWriteByte((i >> 8) & 0xFF);
    MemWriteByte((i >> 16) & 0xFF);
    MemWriteByte((i >> 24) & 0xFF);
}

void MemWriteAlign(void)
{
    while (mi8p != 0)
    {
        MemWriteByte(0x0);
    }
    MemWriteWord(0xFFFFFFFF);
}
void MemWriteClose(void)
{
    while (mi8p != 0)
    {
        MemWriteByte(0xff);
    }
}

static void MIPS16 SaveProgramToRAMImage(unsigned char *pm, int msg, uint8_t *ram, bool library)
{
    unsigned char *p, fontnbr, prevchar = 0, buf[STRINGSIZE];
    unsigned short endtoken, tkn;
    int nbr, i, n, SaveSizeAddr, toolong = false;
    const uint32_t limit = MAX_PROG_SIZE - (library ? 32u : 5u);
    const char *refusal = NULL; // a line tokenise refused, and why
    multi = false;
    tokenise_insub = false;
    uint32_t storedupdates[MAXCFUNCTION], updatecount = 0, realmemsave;
#ifdef rp2350
    uint32_t *cimg[MAXCFUNCTION] = {NULL}; // C CSUBs: the images linked in the first pass
    int cwords[MAXCFUNCTION] = {0};
    char cerr[MAXERRMSG], *cline = NULL;
    unsigned char *csubdecl = NULL;
    const unsigned char *csub_origin = ram;
#endif
    // (no initFonts: the fonts are the running program's, which goes on - RamFileLoad)
    clearrepeat();
    memcpy(buf, tknbuf, STRINGSIZE); // save the token buffer because we are going to use it
    memset(ram, 0xFF, MAX_PROG_SIZE);
    realmempointer = (volatile uint32_t)ram;
    nbr = 0;
    // symbols: a first pass collects the program's names so that the save
    // below can write them as symbols (it stays text if they do not fit)
    if (ProgMemory == ram)
        SymTabProg = NULL; // the old program's table is gone
    if (SymBegin(pm))
    {
        if (library) SymLibSave = 1;
        SymCount(pm);
        if (SymRetry())
            SymCount(pm);
        SymRank();
    }
    multi = false;
    tokenise_insub = false;
    // this is used to count the number of bytes written to ram
    while (*pm)
    {
        p = inpbuf;
        while (!(*pm == 0 || *pm == '\r' || (*pm == '\n' && prevchar != '\r')))
        {
            if (*pm == TAB)
            {
                do
                {
                    *p++ = ' ';
                    if ((p - inpbuf) >= MAXSTRLEN)
                        { toolong = true; goto exiterror; } // (reported as "Line is too long")
                } while ((p - inpbuf) % 2);
            }
            else
            {
                if (isprint((uint8_t)*pm))
                {
                    *p++ = *pm;
                    if ((p - inpbuf) >= MAXSTRLEN)
                        { toolong = true; goto exiterror; } // (reported as "Line is too long")
                }
            }
            prevchar = *pm++;
        }
        if (*pm)
            prevchar = *pm++; // step over the end of line char but not the terminating zero
        *p = 0;               // terminate the string in inpbuf

        if (*inpbuf == 0 && (*pm == 0 || (!isprint((uint8_t)*pm) && pm[1] == 0)))
            break; // don't save a trailing newline

        if (tokenise(false)) // turn into executable code
        {
            toolong = true; // it does not fit in tknbuf, or breaks a rule
            refusal = tokenise_refusal;
            goto exiterror;
        }
        p = tknbuf;
        while (!(p[0] == 0 && p[1] == 0))
        {
            MemWriteByte(*p++);
            nbr++;

            if (((uint32_t)realmempointer - (uint32_t)ram) >= limit)
                goto exiterror;
        }
        MemWriteByte(0);
        nbr++; // terminate that line in flash
    }
    MemWriteByte(0);
    MemWriteWord(0); // a word of zeros after the end marker, as SaveProgramToFlash writes (the padding
                     // below gives none when the marker ends a 32-byte block)
    MemWriteAlign(); // this will flush the buffer and step the flash write pointer to the next word boundary
    // the symbol table follows the program text, ahead of the CFunction records
    if (SymTableSize())
    {
        if (((uint32_t)realmempointer - (uint32_t)ram) + SymTableSize() >= limit)
            goto exiterror;
        nbr += SymTableSize();
        SymTableWrite(MemWriteByte, (uint32_t)realmempointer - (uint32_t)ram);
    }
    SymEnd();
    // now we must scan the program looking for CFUNCTION/CSUB/DEFINEFONT statements, extract their data and program it into the flash used by  CFUNCTIONs
    // programs are terminated with two zero bytes and one or more bytes of 0xff.  The CFunction area starts immediately after that.
    // the format of a CFunction/CSub/Font in flash is:
    //   Unsigned Int - Address of the CFunction/CSub in program memory (points to the token representing the "CFunction" keyword) or NULL if it is a font
    //   Unsigned Int - The length of the CFunction/CSub/Font in bytes including the Offset (see below)
    //   Unsigned Int - The Offset (in words) to the main() function (ie, the entry point to the CFunction/CSub).  Omitted in a font.
    //   word1..wordN - The CFunction/CSub/Font code
    // The next CFunction/CSub/Font starts immediately following the last word of the previous CFunction/CSub/Font
    int firsthex = 1;
    realmemsave = realmempointer;
    p = (unsigned char *)ram; // start scanning program memory
    while (*p != 0xff)
    {
        nbr++;
        if (*p == 0)
            p++; // if it is at the end of an element skip the zero marker
        if (*p == 0)
            break; // end of the program
        if (*p == T_NEWLINE)
        {
            CurrentLinePtr = p;
            if (library && p[T_NEWLINE_HDR] == 39 && p[T_NEWLINE_HDR + 1] == '#')
                csub_origin = p;
            p += T_NEWLINE_HDR; // skip newline + skip byte
        }
        if (*p == T_LINENBR)
            p += 3; // step over the line number

        skipspace(p);
        if (*p == T_LABEL)
        {
            p += p[1] + 2; // skip over the label
            skipspace(p);  // and any following spaces
        }
        tkn = p[0] & 0x7f;
        tkn |= ((unsigned short)(p[1] & 0x7f) << 7);
        if (tkn == cmdCSUB || tkn == GetCommandValue((unsigned char *)"DefineFont"))
        { // found a CFUNCTION, CSUB or DEFINEFONT token
            if (tkn == GetCommandValue((unsigned char *)"DefineFont"))
            {
                endtoken = GetCommandValue((unsigned char *)"End DefineFont");
                p += 2; // step over the token
                skipspace(p);
                if (*p == '#')
                    p++;
                fontnbr = getint(p, 1, FONT_TABLE_SIZE);
                // font 6 has some special characters, some of which depend on font 1
                if (fontnbr == 1 || fontnbr == 6 || fontnbr == 7)
                {
                    error("Cannot redefine fonts 1, 6, or 7");
                }
                realmempointer += 4;
                skipelement(p); // go to the end of the command
                p--;
            }
            else
            {
                endtoken = GetCommandValue((unsigned char *)"End CSub");
#ifdef rp2350
                csubdecl = p;
#endif
                realmempointer += 4;
                fontnbr = 0;
                firsthex = 0;
                p++;
            }
            SaveSizeAddr = realmempointer; // save where we are so that we can write the CFun size in here
            realmempointer += 4;
            p++;
            skipspace(p);
            if (!fontnbr)
            { // process CSub
                if (!isnamestart((uint8_t)*p))
                {
                    error("Function name");
                }
                do
                {
                    p++;
                } while (isnamechar((uint8_t)*p));
                skipspace(p);
                if (!(isxdigit((uint8_t)p[0]) && isxdigit((uint8_t)p[1]) && isxdigit((uint8_t)p[2])))
                {
                    skipelement(p);
                    p++;
                    if (*p == T_NEWLINE)
                    {
                        CurrentLinePtr = p;
                        p += T_NEWLINE_HDR; // skip newline + skip byte
                    }
                    if (*p == T_LINENBR)
                        p += 3; // skip over a line number
                }
            }
#ifdef rp2350
            if (!fontnbr)
            { // same ELF/TinyCC dispatch as flash, linked for the RAM entry word
                unsigned char *endp;
                if (cline == NULL)
                    cline = GetTempMemory(STRINGSIZE * 4);
                if ((endp = elf_picomite_csub_source(p, endtoken, cline, STRINGSIZE * 4)) != NULL)
                {
                    if (elf_picomite_csub_single_object(cline, csub_origin))
                        cimg[updatecount] = elf_picomite_csub_compile(csubdecl, cline, realmempointer,
                                                                       csub_origin, &cwords[updatecount], cerr);
                    else
                        cimg[updatecount] = tcc_picomite_csub_compile(csubdecl, cline, realmempointer,
                                                                       csub_origin, &cwords[updatecount], cerr);
                    if (cimg[updatecount] == NULL)
                    {
                        refusal = cerr;
                        goto exiterror;
                    }
                    realmempointer += 4 * cwords[updatecount];
                    if (((uint32_t)realmempointer - (uint32_t)ram) >= limit)
                        goto exiterror;
                    p = endp;
                    goto csub_linked;
                }
            }
#endif
            do
            {
                while (*p && *p != '\'')
                {
                    skipspace(p);
                    n = 0;
                    for (i = 0; i < 8; i++)
                    {
                        if (!isxdigit((uint8_t)*p))
                        {
                            error("Invalid hex word");
                        }
                        if (((uint32_t)realmempointer - (uint32_t)ram) >= limit)
                            goto exiterror;
                        n = n << 4;
                        if (*p <= '9')
                            n |= (*p - '0');
                        else
                            n |= (mytoupper(*p) - 'A' + 10);
                        p++;
                    }
                    realmempointer += 4;
                    skipspace(p);
                    if (firsthex)
                    {
                        firsthex = 0;
                        if (((n >> 16) & 0xff) < 0x20)
                        {
                            error("Can't define non-printing characters");
                        }
                    }
                }
                // we are at the end of a embedded code line
                while (*p)
                    p++; // make sure that we move to the end of the line
                p++;     // step to the start of the next line
                if (*p == 0)
                {
                    error("Missing END declaration");
                }
                if (*p == T_NEWLINE)
                {
                    CurrentLinePtr = p;
                    p += T_NEWLINE_HDR; // skip newline + skip byte
                }
                if (*p == T_LINENBR)
                    p += 3; // skip over the line number
                skipspace(p);
                tkn = p[0] & 0x7f;
                tkn |= ((unsigned short)(p[1] & 0x7f) << 7);
            } while (tkn != endtoken);
#ifdef rp2350
        csub_linked:
#endif
            storedupdates[updatecount++] = realmempointer - SaveSizeAddr - 4;
        }
        while (*p)
            p++; // look for the zero marking the start of the next element
    }
    realmempointer = realmemsave;
    updatecount = 0;
    p = (unsigned char *)ram; // start scanning program memory
    while (*p != 0xff)
    {
        nbr++;
        if (*p == 0)
            p++; // if it is at the end of an element skip the zero marker
        if (*p == 0)
            break; // end of the program
        if (*p == T_NEWLINE)
        {
            CurrentLinePtr = p;
            p += T_NEWLINE_HDR; // skip newline + skip byte
        }
        if (*p == T_LINENBR)
            p += 3; // step over the line number

        skipspace(p);
        if (*p == T_LABEL)
        {
            p += p[1] + 2; // skip over the label
            skipspace(p);  // and any following spaces
        }
        tkn = p[0] & 0x7f;
        tkn |= ((unsigned short)(p[1] & 0x7f) << 7);
        if (tkn == cmdCSUB || tkn == GetCommandValue((unsigned char *)"DefineFont"))
        { // found a CFUNCTION, CSUB or DEFINEFONT token
            if (tkn == GetCommandValue((unsigned char *)"DefineFont"))
            { // found a CFUNCTION, CSUB or DEFINEFONT token
                endtoken = GetCommandValue((unsigned char *)"End DefineFont");
                p += 2; // step over the token
                skipspace(p);
                if (*p == '#')
                    p++;
                fontnbr = getint(p, 1, FONT_TABLE_SIZE);
                // font 6 has some special characters, some of which depend on font 1
                if (fontnbr == 1 || fontnbr == 6 || fontnbr == 7)
                {
                    error("Cannot redefine fonts 1, 6, or 7");
                }

                // FlashWriteWord(fontnbr - 1);                        // a low number (< FONT_TABLE_SIZE) marks the entry as a font
                //  B31 = 1 now marks entry as font.
                MemWriteByte(fontnbr - 1);
                MemWriteByte(0x00);
                MemWriteByte(0x00);
                MemWriteByte(0x80);

                skipelement(p); // go to the end of the command
                p--;
            }
            else
            {
                endtoken = GetCommandValue((unsigned char *)"End CSub");
                MemWriteWord((unsigned int)(p - ram)); // if a CFunction/CSub save a relative pointer to the declaration
                fontnbr = 0;
                p++;
            }
            SaveSizeAddr = realmempointer;              // save where we are so that we can write the CFun size in here
            MemWriteWord(storedupdates[updatecount++]); // leave this blank so that we can later do the write
            p++;
            skipspace(p);
            if (!fontnbr)
            {
                if (!isnamestart((uint8_t)*p))
                {
                    error("Function name");
                }
                do
                {
                    p++;
                } while (isnamechar(*p));
                skipspace(p);
                if (!(isxdigit(p[0]) && isxdigit(p[1]) && isxdigit(p[2])))
                {
                    skipelement(p);
                    p++;
                    if (*p == T_NEWLINE)
                    {
                        CurrentLinePtr = p;
                        p += T_NEWLINE_HDR; // skip newline + skip byte
                    }
                    if (*p == T_LINENBR)
                        p += 3; // skip over a line number
                }
            }
#ifdef rp2350
            if (!fontnbr && cimg[updatecount - 1] != NULL)
            { // the C CSUB linked in the first pass
                p = elf_picomite_csub_source(p, endtoken, cline, STRINGSIZE * 4);
                for (i = 0; i < cwords[updatecount - 1]; i++)
                    MemWriteWord(cimg[updatecount - 1][i]);
                FreeMemory(cimg[updatecount - 1]);
                cimg[updatecount - 1] = NULL;
                goto csub_written;
            }
#endif
            do
            {
                while (*p && *p != '\'')
                {
                    skipspace(p);
                    n = 0;
                    for (i = 0; i < 8; i++)
                    {
                        if (!isxdigit(*p))
                        {
                            error("Invalid hex word");
                        }
                        if (((uint32_t)realmempointer - (uint32_t)ram) >= limit)
                            goto exiterror;
                        n = n << 4;
                        if (*p <= '9')
                            n |= (*p - '0');
                        else
                            n |= (mytoupper(*p) - 'A' + 10);
                        p++;
                    }

                    MemWriteWord(n);
                    skipspace(p);
                }
                // we are at the end of a embedded code line
                while (*p)
                    p++; // make sure that we move to the end of the line
                p++;     // step to the start of the next line
                if (*p == 0)
                {
                    error("Missing END declaration");
                }
                if (*p == T_NEWLINE)
                {
                    CurrentLinePtr = p;
                    p += T_NEWLINE_HDR; // skip newline + skip byte
                }
                if (*p == T_LINENBR)
                    p += 3; // skip over a line number
                skipspace(p);
                tkn = p[0] & 0x7f;
                tkn |= ((unsigned short)(p[1] & 0x7f) << 7);
            } while (tkn != endtoken);
#ifdef rp2350
        csub_written:;
#endif
        }
        while (*p)
            p++; // look for the zero marking the start of the next element
    }
    if (library && (uint32_t)realmempointer - (uint32_t)ram + 4u > limit)
        goto exiterror; // terminator and 32-byte flush must not overwrite RAMLIB_MAGIC
    MemWriteWord(0xffffffff); // make sure that the end of the CFunctions is terminated with an erased word
    MemWriteClose();          // this will flush the buffer and step the flash write pointer to the next word boundary
    if (msg)
    { // if requested by the caller, print an informative message
        if (MMCharPos > 1)
            MMPrintString("\r\n"); // message should be on a new line
        MMPrintString("Saved ");
        IntToStr((char *)tknbuf, nbr + 3, 10);
        MMPrintString((char *)tknbuf);
        MMPrintString(" bytes\r\n");
    }
    memcpy(tknbuf, buf, STRINGSIZE); // restore the token buffer in case there are other commands in it
                                     //    initConsole();
    clearrepeat();
    if (library) SymSetLibrary(ram);
    else SymSetProgram(ProgMemory);
    return;

// we only get here in an error situation while writing the program to RAM
exiterror:
    SymEnd();
#ifdef rp2350
    for (i = 0; i < MAXCFUNCTION; i++)
        if (cimg[i] != NULL)
            FreeMemory(cimg[i]);
#endif
    MemWriteClose();
    /* An empty program, not the part written so far: that is in symbols
       with no table after it (see SaveProgramToFlash's exiterror). */
    memset(ram, 0xFF, MAX_PROG_SIZE);
    ram[0] = ram[1] = ram[2] = 0;
    if (refusal)
        error((char *)refusal);
    if (toolong)
        error("Line is too long");
    StandardError(29);
}
void MIPS16 SaveProgramToRAM(unsigned char *pm, int msg, uint8_t *ram)
{
    SaveProgramToRAMImage(pm, msg, ram, false);
}
void MIPS16 SaveLibrarySourceToRAM(unsigned char *pm, uint8_t *ram)
{
    SaveProgramToRAMImage(pm, false, ram, true);
}
/* RAM FILE LOAD: the BASIC file fname tokenised into the RAM slot at ram, the running program left exactly as it was,
   so that a program can load the next one while it runs (a launcher, overlays). The loader used to clear the runtime
   first, as LOAD does, inside SAVE CONTEXT's snapshot, which put back only the variables, the heap and the loops: the
   returns of the SUBs, FUNCTIONs, GOSUBs and interrupt routine running, the DATA pointer, ON ERROR, the OPTIONs, the
   RAM library, the interrupts (SETTICK, ON KEY, the web's), the open files and what else owned memory in the heap were
   lost (Gerad's C14-C17), and its saved variables (VAR SAVE) were erased. Now nothing
   of the program is touched: the text is read into temporary memory, SaveProgramToRAM collects its symbols in
   temporary memory of its own and writes only the slot, and the line being run is put back after its scan for CSUBs
   and fonts, which steps CurrentLinePtr through the slot. */
static void RamFileLoad(unsigned char *fname, unsigned char *ram)
{
    int fnbr, c, size;
    char *p, *buf;
    unsigned char *line = CurrentLinePtr;
    if (!InitSDCard())
        return;
    p = (char *)getFstring(fname);
    AppendDefaultExtension((char *)p, ".bas");
    char q[FF_MAX_LFN] = {0};
    FatFSFileSystemSave = FatFSFileSystem;
    getfullfilename(p, q);
    int CurrentFileSystem = FatFSFileSystem;
    FatFSFileSystem = FatFSFileSystemSave;
    fnbr = FindFreeFileNbr();
    if (!BasicFileOpen(p, fnbr, FA_READ))
        return;
    size = FileSize(p) + strlen(q) + 16; // the text, after its first line: '#, the drive, the path and CR LF
    if (size > EDIT_BUFFER_SIZE - 2048 - 512)
    {
        FileClose(fnbr);
        StandardError(29);
    }
    p = buf = GetTempMemory(size);
    *p++ = '\'';
    *p++ = '#';
    strcpy(p, filesystem_drive_prefix(CurrentFileSystem));
    p += 2;
    strcpy(p, q);
    p += strlen(q);
    *p++ = '\r';
    *p++ = '\n';
    while (!FileEOF(fnbr))
    {
        if ((p - buf) >= size - 1)
            break; // (the file has grown since its size was read)
        c = FileGetChar(fnbr) & 0x7f;
        if (isprint(c) || c == '\r' || c == '\n' || c == TAB)
        {
            if (c == TAB)
                c = ' ';
            *p++ = c;
        }
    }
    *p = 0;
    FileClose(fnbr);
    SaveProgramToRAM((unsigned char *)buf, false, ram);
    CurrentLinePtr = line;
    ClearSpecificTempMemory(buf);
}

void MIPS16 loadCMM2(unsigned char *p, bool autorun, bool message)
{
    getcsargs(&p, 1);
    if (!(argc & 1) || argc == 0)
        SyntaxError();
    ;
    if (ProgramRunning() && !autorun)
        StandardError(10);

    unsigned char fname[STRINGSIZE + 2];
    if (!FileLoadCMM2Program((char *)FileNameLiteral(argv[0], fname), message))
        return;
    FlashLoad = 0;
    if (autorun)
    {
        if (*ProgMemory != 0x01)
            return; // no program to run
        ClearRuntime(true);
        WatchdogSet = false;
        if (PrepareProgram(true))
        {
            PrintPreprogramError();
            return;
        }
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
        OSK_OnRunStart(); // as RUN: gone until the program uses KEYBOARD ON
#endif
        IgnorePIN = false;
        if (LibPresent())
            ExecuteProgram(LibMemory); // run anything that might be in the library
        nextstmt = ProgMemory;
    }
    return;
}
/*  @endcond */

void MIPS16 cmd_loadCMM2(void)
{
    bool autorun = false;
    getcsargs(&cmdline, 3);
    if (argc == 3)
    {
        if (mytoupper(*argv[2]) == 'R')
            autorun = true;
        else
            SyntaxError();
        ;
    }
    else if (ProgramRunning())
        StandardError(10);

    loadCMM2(argv[0], autorun, true);
}

#endif
#ifdef rp2350
/* LOAD PNG takes the decoded rows one at a time.  As with LOAD BMP and LOAD
   JPG, the image from column xOffset and row yOffset is placed at x,y and
   cropped to the screen: columns x0 to x1-1 of the rows that land on it are
   drawn (the drivers clamp coordinates, they do not clip them), and the
   decoder is stopped at the first row below it. */
typedef struct
{
    int ex, ey;          // where image pixel 0,0 would be on the screen
    int x0, x1, yOffset; // the image columns drawn, the first image row shown
    int transparent, cutoff;
    unsigned char *bg, *out; // the screen behind the row (transparent -1), the row as drawn
} s_pngdraw;
static int pngdrawrow(void *v, unsigned y, const unsigned char *rgba)
{
    s_pngdraw *c = (s_pngdraw *)v;
    int sy = c->ey + (int)y;
    if (sy >= VRes)
        return 0;
    if ((int)y < c->yOffset || sy < 0)
        return 1;
    const unsigned char *rr = rgba + c->x0 * 4;
    unsigned char *pp = c->out, *bg = c->bg;
    if (bg)
        ReadBuffer(c->ex + c->x0, sy, c->ex + c->x1 - 1, sy, bg);
    for (int x = c->x0; x < c->x1; x++)
    {
        if (rr[3] > c->cutoff)
        {
            pp[0] = rr[2];
            pp[1] = rr[1];
            pp[2] = rr[0];
        }
        else if (bg)
        {
            pp[0] = bg[0];
            pp[1] = bg[1];
            pp[2] = bg[2];
        }
        else
        {
            pp[0] = (c->transparent & 0xFF0000) >> 16;
            pp[1] = (c->transparent & 0xFF00) >> 8;
            pp[2] = (c->transparent & 0xFF);
        }
        pp += 3;
        rr += 4;
        if (bg)
            bg += 3;
    }
    DrawBuffer(c->ex + c->x0, sy, c->ex + c->x1 - 1, sy, c->out);
    return 1;
}

void LoadPNG(unsigned char *p)
{
    int xOrigin, yOrigin, w, h, transparent = 0, cutoff = 20;
    int xOffset = 0, yOffset = 0;
    upng_t *upng;
    s_pngdraw c;
    // get the command line arguments
    getcsargs(&p, 13); // this MUST be the first executable line in the function
    if (argc == 0)
        StandardError(2);
    if (!InitSDCard())
        return;

    unsigned char *q = getFstring(argv[0]); // get the file name

    xOrigin = yOrigin = 0;
    if (argc >= 3 && *argv[2])
        xOrigin = getinteger(argv[2]); // get the x origin (optional) argument
    if (argc >= 5 && *argv[4])
    {
        yOrigin = getinteger(argv[4]); // get the y origin (optional) argument
    }
    if (argc >= 7 && *argv[6])
        transparent = getint(argv[6], -1, 15);
    if (transparent != -1)
        transparent = RGB121map[transparent];
    if (argc >= 9 && *argv[8])
        cutoff = getint(argv[8], 1, 254);
    if (argc >= 11 && *argv[10])
        xOffset = getinteger(argv[10]); // first image column to show (optional)
    if (argc >= 13 && *argv[12])
        yOffset = getinteger(argv[12]); // first image row to show (optional)
    if (xOffset < 0 || yOffset < 0)
        StandardError(34);
    AppendDefaultExtension((char *)q, ".png");
    upng = upng_new_from_file((char *)q);
    if (upng == NULL)
        return;
    upng_header(upng);
    upng_error_check(upng);
    w = upng_get_width(upng);
    h = upng_get_height(upng);
    if (xOffset >= w || yOffset >= h)
    {
        upng_free(upng);
        StandardError(34);
    }
    c.ex = xOrigin - xOffset;
    c.ey = yOrigin - yOffset;
    c.x0 = (c.ex < 0) ? -c.ex : 0;
    if (c.x0 < xOffset)
        c.x0 = xOffset;
    c.x1 = (c.ex + w > HRes) ? HRes - c.ex : w;
    c.yOffset = yOffset;
    c.transparent = transparent;
    c.cutoff = cutoff;
    if (c.x1 > c.x0)
    {
        c.out = GetTempMainMemory((c.x1 - c.x0) * 3);
        c.bg = (transparent == -1) ? GetTempMainMemory((c.x1 - c.x0) * 3) : NULL;
        upng_decode_rows(upng, pngdrawrow, &c);
        upng_error_check(upng);
    }
    upng_free(upng);
    clearrepeat();
    if (Option.Refresh)
        Display_Refresh();
}
#endif
void MIPS16 cmd_load(void)
{
    int oldfont = PromptFont;
    int autorun = false, crunch = false;
    unsigned char *p;

    p = checkstring(cmdline, (unsigned char *)"CONTEXT");
    if (p)
    {
        THREADS_NONE(); // (it puts back the main program's stacks: Thread.c)
        if (checkstring(p, (unsigned char *)"KEEP"))
            RestoreContext(true);
        else
            RestoreContext(false);
        return;
    }
    p = checkstring(cmdline, (unsigned char *)"IMAGE");
    if (p)
    {
        CheckDisplay();
        cmd_LoadImage(p);
        return;
    }
    p = checkstring(cmdline, (unsigned char *)"DATA");
    if (p)
    {
        int fnbr;
        unsigned char *pp, *q;
        getcsargs(&p, 3);
        if (argc != 3)
            SyntaxError();
        pp = getFstring(argv[0]);
        fnbr = FindFreeFileNbr();
        if (!BasicFileOpen((char *)pp, fnbr, FA_READ))
            return;
        q = (unsigned char *)GetPokeAddr(argv[2]);
        while (!FileEOF(fnbr))
        {
            *q++ = FileGetChar(fnbr);
        }
        FileClose(fnbr);
        return;
    }
    p = checkstring(cmdline, (unsigned char *)"BMP");
    if (p)
    {
        CheckDisplay();
        cmd_LoadImage(p);
        return;
    }
    p = checkstring(cmdline, (unsigned char *)"JPG");
    if (p)
    {
        CheckDisplay();
        cmd_LoadJPGImage(p);
        return;
    }
#ifdef rp2350
    p = checkstring(cmdline, (unsigned char *)"PNG");
    if (p)
    {
        CheckDisplay();
        LoadPNG(p);
        return;
    }
#endif
    THREAD_MAIN_ONLY(); // (loading a program is the main program's only: Thread.c; LOAD IMAGE and the rest are any thread's)
    getcsargs(&cmdline, 5);
    CloseAudio(1);
    if (!(argc & 1) || argc == 0)
        SyntaxError();
    ;
    for (int i = 2; i < argc; i += 2)
    { // R (autorun) and C (crunch) are single letters and may appear in either order
        int opt = mytoupper(argv[i][0]);
        if ((opt != 'R' && opt != 'C') || argv[i][1] != 0)
            SyntaxError();
        ;
        if (opt == 'R')
            autorun = true;
        else
            crunch = true;
    }
    if (!autorun && ProgramRunning())
        StandardError(10);
    unsigned char fname[STRINGSIZE + 2];
    if (!FileLoadProgram(FileNameLiteral(argv[0], fname), false, crunch))
    {
        RestoreFontAfterLoad(oldfont);
        return;
    }
    FlashLoad = 0;
    if (autorun)
    {
        if (*ProgMemory != 0x01)
            return; // no program to run
        ClearRuntime(true);
        WatchdogSet = false;
        if (PrepareProgram(true))
        {
            PrintPreprogramError();
            SetFont(oldfont);
            PromptFont = oldfont;
            return;
        }
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
        OSK_OnRunStart(); // as RUN: gone until the program uses KEYBOARD ON
#endif
        IgnorePIN = false;
        if (LibPresent())
            ExecuteProgram(LibMemory); // run anything that might be in the library
        nextstmt = ProgMemory;
    }
    SetFont(oldfont);
    PromptFont = oldfont;
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */
char __not_in_flash_func(FileGetChar)(int fnbr)
{
    char ch;
    if (filesource[fnbr] == FLASHFILE)
    {
        FSerror = lfs_file_read(&lfs, FileTable[fnbr].lfsptr, &ch, 1);
        if (FSerror > 0)
            FSerror = 0;
        ErrorCheck(fnbr);
        return ch;
    }
    else
    {
        char *buff = SDbuffer[fnbr];
        /* InitSDCard is called only where the card is about to be used: here for a file open for writing, which
           has no read buffer, and below when the buffer needs filling. It used to be called for every character,
           and most of a character's cost was that call (it resets MM.ERRNO, checks the SD pins and does an
           f_chdrive): reading a 1.48 MB file with INPUT$(255) took 6.1 s on a card that delivers it in 0.1 s.
           A character that is already in the buffer needs nothing from the card. If the card has gone, that is
           found at the next fill, at most 511 characters later, exactly as before. */
        if (fmode[fnbr] & FA_WRITE)
        {
            if (!InitSDCard())
                return 0;
            FSerror = f_read(FileTable[fnbr].fptr, &ch, 1, &bw[fnbr]);
            ErrorCheck(fnbr);
        }
        else
        {
            if (!BUFFERLIVE(fnbr))
            {
                if (!InitSDCard())
                    return 0;
                FSerror = f_read(FileTable[fnbr].fptr, buff, SDbufferSize, &bw[fnbr]);
                ErrorCheck(fnbr);
                buffpointer[fnbr] = 0;
                lastfptr[fnbr] = (uint32_t)FileTable[fnbr].fptr;
            }
            ch = buff[buffpointer[fnbr]];
            buffpointer[fnbr]++;
        }
        diskchecktimer = DISKCHECKRATE;
        return ch;
    }
}
/* As many of the next count characters as are waiting in the read buffer, copied in one go; 0 if none are (the
   buffer is not live, or is used up, or the file is not one that has a buffer: LittleFS, or open for writing).
   INPUT$ takes what it can this way and goes to FileGetChar only to have the buffer filled, which leaves it the
   same characters in the same order as asking for them one at a time, at about a twentieth of the cost each. */
static int FileGetBuffered(int fnbr, char *dest, int count)
{
    int n;
    if (!BUFFERLIVE(fnbr) || (unsigned int)buffpointer[fnbr] >= bw[fnbr])
        return 0;
    n = (int)bw[fnbr] - buffpointer[fnbr];
    if (n > count)
        n = count;
    memcpy(dest, SDbuffer[fnbr] + buffpointer[fnbr], n);
    buffpointer[fnbr] += n;
    diskchecktimer = DISKCHECKRATE;
    return n;
}
/* Bring FatFS's own offset up to the logical position before a bulk read.
   f_read knows nothing about the 512-byte buffer, so a read through it after a
   SEEK or after any character read would start where the buffer ends rather
   than where the reader has got to - up to 512 bytes late.  A no-op unless the
   buffer is live, which it is not after an open or after a previous bulk
   read, so the readers that only ever go forwards pay two comparisons. */
static void filealign(int fnbr)
{
    if (!BUFFERLIVE(fnbr))
        return;
    FSerror = f_lseek(FileTable[fnbr].fptr, filegetpos(fnbr));
    ErrorCheck(fnbr);
    lastfptr[fnbr] = -1;
    buffpointer[fnbr] = 0;
}
// bulk read data
int __not_in_flash_func(FileGetData)(int fnbr, void *buff, int count, unsigned int *read)
{
    if (filesource[fnbr] == FATFSFILE)
    {
        filealign(fnbr);
        FSerror = f_read(FileTable[fnbr].fptr, buff, count, (UINT *)read);
        // Invalidate the read buffer so FileEOF falls through to f_eof()
        // and any subsequent FileGetChar refills the buffer from the new position
        lastfptr[fnbr] = -1;
        bw[fnbr] = 1;
        buffpointer[fnbr] = 1;
    }
    else
    {
        FSerror = lfs_file_read(&lfs, FileTable[fnbr].lfsptr, buff, count);
        *read = FSerror;
        if (FSerror > 0)
            FSerror = 0;
        ErrorCheck(fnbr);
    }
    return FSerror;
}
char __not_in_flash_func(FilePutChar)(char c, int fnbr)
{
    if (filesource[fnbr] == FLASHFILE)
    {
        FSerror = lfs_file_write(&lfs, FileTable[fnbr].lfsptr, &c, 1);
        if (FSerror != 1)
            FSerror = -5;
        if (FSerror > 0)
            FSerror = 0;
        ErrorCheck(fnbr);
        return c;
    }
    else
    {
        static char t;
        unsigned int bw;
        t = c;
        if (!InitSDCard())
            return 0;
        FSerror = f_write(FileTable[fnbr].fptr, &t, 1, &bw);
        lastfptr[fnbr] = -1; // invalidate the read file buffer
        ErrorCheck(fnbr);
        diskchecktimer = DISKCHECKRATE;
        return t;
    }
}
void __not_in_flash_func(FilePutData)(char *c, int fnbr, int n)
{
    if (filesource[fnbr] == FLASHFILE)
    {
        FSerror = lfs_file_write(&lfs, FileTable[fnbr].lfsptr, c, n);
        if (FSerror != n)
            FSerror = -5;
        if (FSerror > 0)
            FSerror = 0;
        ErrorCheck(fnbr);
        return;
    }
    else
    {
        unsigned int bw;
        if (!InitSDCard())
            return;
        FSerror = f_write(FileTable[fnbr].fptr, c, n, &bw);
        lastfptr[fnbr] = -1; // invalidate the read file buffer
        ErrorCheck(fnbr);
        diskchecktimer = DISKCHECKRATE;
        return;
    }
}

int FileEOF(int fnbr)
{
    int i = 1;
    if (filesource[fnbr] == FATFSFILE)
    {
        /* bw is unsigned, so the old "buffpointer <= bw - 1" said there was
           data whenever a fill had returned nothing - a seek to or past the
           end - and FileGetChar then handed back whatever was in the buffer. */
        /* Characters waiting in the read buffer answer the question without the card, so InitSDCard is left
           until they have run out (see FileGetChar): it was being called here for every character too. */
        if (BUFFERLIVE(fnbr) && (unsigned int)buffpointer[fnbr] < bw[fnbr])
            return 0;
        if (!InitSDCard())
            return 0;
        i = f_eof(FileTable[fnbr].fptr);
    }
    else
    {
        /* At the end OR past it.  LittleFS allows a seek beyond the end of a
           file, and an equality test then answers "not at the end" for a
           position there is nothing to read from - where FAT answers true. */
        i = (lfs_file_tell(&lfs, FileTable[fnbr].lfsptr) >= lfs_file_size(&lfs, FileTable[fnbr].lfsptr));
    }
    return i;
}
// send a character to a file or the console
// if fnbr == 0 then send the char to the console
// otherwise the COM port or file opened as #fnbr
unsigned char MMfputc(unsigned char c, int fnbr)
{
    if (fnbr == 0)
        return MMputchar(c, 1); // accessing the console
    if (fnbr < 1 || fnbr > MAXOPENFILES)
        StandardError(18);
    if (FileTable[fnbr].com == 0)
        StandardError(19);
    if (FileTable[fnbr].com > MAXCOMPORTS)
        return FilePutChar(c, fnbr);
    else
        return SerialPutchar(FileTable[fnbr].com, c); // send the char to the serial port
}
int MMfgetc(int fnbr)
{
    int ch;
    if (fnbr == 0)
        return MMgetchar(); // accessing the console
    if (fnbr < 1 || fnbr > MAXOPENFILES)
        StandardError(18);
    if (FileTable[fnbr].com == 0)
        StandardError(19);
    if (FileTable[fnbr].com > MAXCOMPORTS)
        ch = FileGetChar(fnbr);
    else
        ch = SerialGetchar(FileTable[fnbr].com); // get the char from the serial port
    return ch;
}

int MMfeof(int fnbr)
{
    if (fnbr == 0)
        return (kbhitConsole() == 0); // accessing the console
    if (fnbr < 1 || fnbr > MAXOPENFILES)
        StandardError(18);
    if (FileTable[fnbr].com == 0)
        StandardError(19);
    if (FileTable[fnbr].com > MAXCOMPORTS)
        return FileEOF(fnbr);
    else
        return SerialRxStatus(FileTable[fnbr].com) == 0;
}
// close the file and free up the file handle
//  it will generate an error if needed
void FileClose(int fnbr)
{
    int fattype = FatFsErrorType(fnbr); // before the file is closed
    int type = ForceFileClose(fnbr);
    ErrorThrow(FSerror, type == FATFSFILE ? fattype : type);
}

// close the file and free up the file handle
//  it will NOT generate an error
int ForceFileClose(int fnbr)
{
    FatFSFileSystem = FatFSFileSystemSave;
    int type = NONEFILE;
    if (fnbr && FileTable[fnbr].fptr != NULL && filesource[fnbr] == FATFSFILE)
    {

        FSerror = f_close(FileTable[fnbr].fptr);
        FreeMemory((void *)FileTable[fnbr].fptr);
        FreeMemory((void *)SDbuffer[fnbr]);
        FileTable[fnbr].fptr = NULL;
        type = FATFSFILE;
    }
    else
    {
        if (FileTable[fnbr].lfsptr != NULL)
        {
            FSerror = lfs_file_close(&lfs, FileTable[fnbr].lfsptr);
            FreeMemory((void *)FileTable[fnbr].lfsptr);
            FileTable[fnbr].lfsptr = NULL;
        }
        type = FLASHFILE;
    }
    buffpointer[fnbr] = 0;
    lastfptr[fnbr] = -1;
    bw[fnbr] = -1;
    fmode[fnbr] = 0;
    filesource[fnbr] = NONEFILE;
    return type;
}
// finds the first available free file number.  Throws an error if no free file numbers
int FindFreeFileNbr(void)
{
    int i;
    for (i = MAXOPENFILES; i >= 1; i--)
        if (FileTable[i].com == 0)
            return i;
    error("Too many files open");
    return 0;
}

void MIPS16 CloseAllFiles(void)
{
    int i;
    closeallsprites();
    closeallstobjects();
    tilemap_closeall(); /* (the PicoMiteRP2040MIN has TILEMAP too: skipping this left its maps pointing into the old heap) */
#if !defined(PICOMITEWEB) || defined(PICOMITEHDMIWEB) || defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
    closeall3d();
#ifdef RAYCASTER
    ray_close();
#endif
#endif
#ifdef rp2350
    closeframe();
#endif
    closeframebuffer('A');
    for (i = 1; i <= MAXOPENFILES; i++)
    {
        if (FileTable[i].com != 0)
        {
            if (FileTable[i].com > MAXCOMPORTS)
            {
                ForceFileClose(i);
            }
            else
                SerialClose(FileTable[i].com);
            FileTable[i].com = 0;
        }
    }
}

// output a string to a file
// the string must be a MMBasic string
void MMfputs(unsigned char *p, int filenbr)
{
    int i;
    i = *p++;
    if (FileTable[filenbr].com > MAXCOMPORTS)
    {
        FilePutData((char *)p, filenbr, i);
    }
    else if (filenbr == 0)
    {
        while (i--)
        {
            MMputchar(*p++, i == 0 ? 1 : 0);
        }
    }
    else
    {
        while (i--)
            MMfputc(*p++, filenbr);
    }
}

// this is invoked as a command (ie, date$ = "6/7/2010")
// search through the line looking for the equals sign and step over it,
// evaluate the rest of the command, split it up and save in the system counters
#if HAS_USB_MSC
int InitUSBDrive(void);
#endif
// the SD card has a chip select and a full set of SPI pins (InitSDCard errors if not)
int SDCardConfigured(void)
{
    return !((IsInvalidPin(Option.SD_CS) && !Option.CombinedCS) || (IsInvalidPin(Option.SYSTEM_MOSI) && IsInvalidPin(Option.SD_MOSI_PIN)) || (IsInvalidPin(Option.SYSTEM_MISO) && IsInvalidPin(Option.SD_MISO_PIN)) || (IsInvalidPin(Option.SYSTEM_CLK) && IsInvalidPin(Option.SD_CLK_PIN)));
}
int InitSDCard(void)
{
#if HAS_USB_MSC
    if (FatFSFileSystem == 2)
        return InitUSBDrive();
#endif
    if (FatFSFileSystem != 1)
        return 1;
    int i;
    ErrorThrow(0, NONEFILE); // reset mm.errno to zero
    if (!SDCardConfigured())
        error("SDcard not configured");
    if (!(SDCardStat & STA_NOINIT))
    {
        f_chdrive("B:");
        return 1; // if the card is present and has been initialised we have nothing to do
    }
    /* The card is mounted anew, so a file open on it is stale and is closed;
       a file on A: or C: is not touched.  This closed every open file, the
       A: drive's included, and skipped file number MAXOPENFILES. */
    for (i = 1; i <= MAXOPENFILES; i++)
        if (filesource[i] == FATFSFILE && FileTable[i].fptr->obj.fs == &FatFs)
            ForceFileClose(i);
    i = f_mount(&FatFs, "B:", 1);
    if (i)
    {
        FatFSFileSystem = 0;
        ErrorThrow(i, FATFSFILE);
        return false;
    }
    f_chdrive("B:");
    return 2;
}
#if HAS_USB_MSC
int InitUSBDrive(void)
{
    if (FatFSFileSystem != 2)
        return 1;
    int i;
    ErrorThrow(0, NONEFILE);
    if (!(USBDriveStat & STA_NOINIT))
    {
        f_chdrive("C:");
        return 1; // already initialised
    }
    for (i = 1; i <= MAXOPENFILES; i++) // only the files open on C: (see InitSDCard)
        if (filesource[i] == FATFSFILE && FileTable[i].fptr->obj.fs == &FatFs_USB)
            ForceFileClose(i);
    i = f_mount(&FatFs_USB, "C:", 1);
    if (i)
    {
        FatFSFileSystem = 0;
        ErrorThrow(i, USBFILE);
        return false;
    }
    f_chdrive("C:");
    return 2;
}
#endif
void getfullfilename(char *fname, char *q)
{
    int waste = 0, t = FatFSFileSystem + 1;
    if (*cmdline)
    {
        t = drivecheck(fname, &waste);
        fname += waste;
    }
    FatFSFileSystem = t - 1;
    char pp[STRINGSIZE] = {0};
    char *p = fname;
    splitfilepath(p, q, pp); // (checked: q and pp are FF_MAX_LFN buffers - Gerad, C1/C2)
    fullpath(q);
    //       	MMPrintString("Was: ");MMPrintString(fname);PRet();
    //      	MMPrintString("Path: ");MMPrintString(filepath[FatFSFileSystem]);PRet();
    //       	MMPrintString("File: ");MMPrintString(pp);PRet();
    if (strlen(fullpathname[FatFSFileSystem]) + 1 + strlen(pp) >= FF_MAX_LFN) // (checked before the copy into q, not
        error("Pathname > % characters", FF_MAX_LFN - 1);                     // after it, and only the name's length)
    strcpy(q, fullpathname[FatFSFileSystem]);
    if (fullpathname[FatFSFileSystem][strlen(fullpathname[FatFSFileSystem]) - 1] != '/')
        strcat(q, "/");
    strcat(q, pp);
    //       	MMPrintString("Full: ");MMPrintString(q);PRet();
}
/* True when the memory BasicFileOpen() will ask for, on drive (0 A:, 1 B:, 2 C:), is there: asked for here first
   with GetMemoryNull() and given back. GetMemory() and GetMemoryNull() search the heap the same way (TopDownFind,
   then the PSRAM), and nothing else allocates in between, so what fits here fits there. On A: the most held at once
   is fullpath()'s two scratch strings (the file's descriptor then goes where one of them was); on B: and C: it is
   the file's descriptor and its buffer, more than the two strings. For the TFTP server (net/MMtftp.c), which runs
   from the network poll: there GetMemory()'s "Not enough memory", an error(), would longjmp out of lwIP's callback
   (issue #171). Keep it in step with BasicFileOpen() and fullpath(). */
_Static_assert(sizeof(lfs_file_t) <= STRINGSIZE, "FileOpenMemoryFits: A:'s descriptor is bigger than a scratch string");
bool FileOpenMemoryFits(int drive)
{
    void *a = GetMemoryNull(drive ? sizeof(FIL) : STRINGSIZE), *b = a ? GetMemoryNull(drive ? SDbufferSize : STRINGSIZE) : NULL;
    if (b)
        FreeMemory(b);
    if (a)
        FreeMemory(a);
    return b != NULL;
}
// this performs the basic duties of opening a file, all file opens in MMBasic should use this
// it will open the file, set the FileTable[] entry and populate the file descriptor
// it returns with true if successful or false if an error
int BasicFileOpen(char *fname, int fnbr, int mode)
{
    if (fnbr < 1 || fnbr > MAXOPENFILES)
        StandardError(18);
    if (FileTable[fnbr].com != 0)
        error("File number already open");
    FileCharPos[fnbr] = 1; // a new file starts at column 1
    char q[FF_MAX_LFN] = {0};
    getfullfilename(fname, q);
    if (FatFSFileSystem)
    {
        if (!InitSDCard())
            return false;
        // if we are writing check the write protect pin (negative pin number means that low = write protect)
        FileTable[fnbr].fptr = GetMemory(sizeof(FIL)); // allocate the file descriptor
        SDbuffer[fnbr] = GetMemory(SDbufferSize);
        FSerror = f_open(FileTable[fnbr].fptr, q, mode); // open it
        if (FSerror != FR_OK)
        {
            /* Never opened: give the descriptor and the buffer back here.
               ErrorCheck(fnbr) would close it as a LittleFS file (filesource
               is not FATFSFILE yet), hand LittleFS a FIL and leak the buffer. */
            FreeMemory((void *)SDbuffer[fnbr]);
            SDbuffer[fnbr] = NULL;
            FreeMemory((void *)FileTable[fnbr].fptr);
            FileTable[fnbr].fptr = NULL;
            clearrepeat();
            ErrorCheck(0); // the error, without touching the file number
            FatFSFileSystem = FatFSFileSystemSave;
            return false;
        }
        filesource[fnbr] = FATFSFILE;
        buffpointer[fnbr] = 0;
        lastfptr[fnbr] = -1;
        bw[fnbr] = -1;
        fmode[fnbr] = mode;
        int fsize = f_size(FileTable[fnbr].fptr);
        if (fsize == 0 && mode == FA_READ) // set the filepointers so that EOF is returned iommediately
        {
            bw[fnbr] = 1;
            buffpointer[fnbr] = 1;
        }
    }
    else
    {
        int lfsmode = 0;
        if (mode == FA_READ)
            lfsmode = LFS_O_RDONLY;
        else if (mode == (FA_WRITE | FA_CREATE_ALWAYS))
            lfsmode = LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC;
        else if (mode == (FA_WRITE | FA_OPEN_APPEND))
            lfsmode = LFS_O_WRONLY | LFS_O_CREAT | LFS_O_APPEND;
        else if (mode == (FA_WRITE | FA_OPEN_APPEND | FA_READ))
            lfsmode = LFS_O_RDWR | LFS_O_CREAT;
        else
            error("Internal error");
        FileTable[fnbr].lfsptr = GetMemory(sizeof(lfs_file_t)); // allocate the file descriptor
        if (mode != LFS_O_RDONLY && ExistsFile(q))
            lfs_removeattr(&lfs, q, 'A');
        FSerror = lfs_file_open(&lfs, FileTable[fnbr].lfsptr, q, lfsmode);
        if (FSerror < 0)
        {
            /* Never opened: free the descriptor here.  ErrorCheck(fnbr) would
               lfs_file_close() a file LittleFS does not know. */
            FreeMemory((void *)FileTable[fnbr].lfsptr);
            FileTable[fnbr].lfsptr = NULL;
            clearrepeat();
            ErrorCheck(0); // the error, without touching the file number
            FatFSFileSystem = FatFSFileSystemSave;
            return false;
        }
        filesource[fnbr] = FLASHFILE; // open: from here ErrorCheck(fnbr) closes it
        if (mode != LFS_O_RDONLY)
        {
            int dt = get_fattime();
            /* (a failed attribute write closes the open file below; it used
               to be left open in LittleFS's list after the error) */
            FSerror = lfs_setattr(&lfs, q, 'A', &dt, 4);
            if (FSerror == 0)
            {
                if (mode != (FA_WRITE | FA_CREATE_ALWAYS))
                    lfs_file_seek(&lfs, FileTable[fnbr].lfsptr, lfs_file_size(&lfs, FileTable[fnbr].lfsptr), LFS_SEEK_SET);
                lfs_file_sync(&lfs, FileTable[fnbr].lfsptr);
            }
        }
        ErrorCheck(fnbr);
    }
    clearrepeat();
    if (FSerror)
    {
        ForceFileClose(fnbr);
        return false;
    }
    else
    {
        FatFSFileSystem = FatFSFileSystemSave;
        return true;
    }
}

#define MAXFILES 2048
int strcicmp(char const *a, char const *b); // forward declaration
// Variable-length file entry: metadata + flexible name (includes D/F prefix)
typedef struct s_fentry
{
    uint16_t fdate;
    uint16_t ftime;
    uint32_t fsize;
    char fn[]; // flexible array: fn[0]='D'|'F', fn[1..]=name, null-terminated
} fentry;

// Find the last '.' in a filename, return pointer to it (including the dot).
// Returns NULL if no extension found.
static const char *find_extension(const char *name)
{
    const char *dot = NULL;
    for (const char *p = name; *p; p++)
        if (*p == '.')
            dot = p;
    return dot;
}

// Sort comparator context: stored in file-scope static so qsort comparators can access it
static int files_sortorder;

static int fentry_cmp_name(const void *a, const void *b)
{
    const fentry *fa = *(const fentry *const *)a;
    const fentry *fb = *(const fentry *const *)b;
    return strcicmp(fa->fn, fb->fn);
}

static int fentry_cmp_time(const void *a, const void *b)
{
    const fentry *fa = *(const fentry *const *)a;
    const fentry *fb = *(const fentry *const *)b;
    uint32_t da = ((uint32_t)fa->fdate << 16) | fa->ftime;
    uint32_t db = ((uint32_t)fb->fdate << 16) | fb->ftime;
    // newest first (descending date)
    if (da < db)
        return 1;
    if (da > db)
        return -1;
    return 0;
}

static int fentry_cmp_size(const void *a, const void *b)
{
    const fentry *fa = *(const fentry *const *)a;
    const fentry *fb = *(const fentry *const *)b;
    if (fa->fsize < fb->fsize)
        return -1;
    if (fa->fsize > fb->fsize)
        return 1;
    return 0;
}

static int fentry_cmp_type(const void *a, const void *b)
{
    const fentry *fa = *(const fentry *const *)a;
    const fentry *fb = *(const fentry *const *)b;
    // Directories (fn[0]='D') sort before files (fn[0]='F')
    if (fa->fn[0] != fb->fn[0])
        return fa->fn[0] - fb->fn[0];
    const char *ea = find_extension(&fa->fn[1]);
    const char *eb = find_extension(&fb->fn[1]);
    // Files without extension sort before files with extension
    if (!ea && !eb)
        return strcicmp(fa->fn, fb->fn);
    if (!ea)
        return -1;
    if (!eb)
        return 1;
    int r = strcicmp(ea, eb);
    if (r != 0)
        return r;
    return strcicmp(fa->fn, fb->fn);
}

int strcicmp(char const *a, char const *b)
{
    for (;; a++, b++)
    {
        int d = tolower(*a) - tolower(*b);
        if (d != 0 || !*a)
            return d;
    }
}
void B2A(unsigned char *fromfile, unsigned char *tofile, int srcfs)
{
    // 1 KB transfer chunk, not 4 KB: keeps this leaf's stack frame small so the
    // FM copy path (cmd_fm + fm_copy_selected already ~5 KB deep, plus USB-host
    // IRQ stacking on HDMIUSB) does not overflow the 8 KB core-0 stack. FatFS /
    // littlefs buffer their own reads, so throughput is essentially unchanged.
    char buff[1024];
    unsigned int nbr = 0;
    int fnbr1, fnbr2;
    // Suppress the abort-on-error longjmp for the duration of the copy so that a
    // mid-copy I/O error can never escape with a file handle still open (that
    // would leak the GetMemory'd FIL/SDbuffer/lfs_file_t until the next RUN/NEW).
    // Errors are collected in MMerrno, both handles are closed unconditionally,
    // and the error is re-thrown afterwards if the caller wanted aborts.
    int oldabort = OptionFileErrorAbort;
    OptionFileErrorAbort = 0;
    MMerrno = 0;
    MMErrMsg[0] = 0;
    fnbr1 = FindFreeFileNbr();
    FatFSFileSystem = srcfs; // set to source FatFS drive
    if (BasicFileOpen((char *)fromfile, fnbr1, FA_READ))
    {
        fnbr2 = FindFreeFileNbr();
        FatFSFileSystem = 0; // set to flash
        if (BasicFileOpen((char *)tofile, fnbr2, FA_WRITE | FA_CREATE_ALWAYS))
        {
            while (!MMerrno && !f_eof(FileTable[fnbr1].fptr))
            {
                FSerror = f_read(FileTable[fnbr1].fptr, buff, sizeof(buff), &nbr);
                ErrorCheck(fnbr1);
                if (MMerrno)
                    break;
                FSerror = lfs_file_write(&lfs, FileTable[fnbr2].lfsptr, buff, nbr);
                if (FSerror > 0)
                    FSerror = 0;
                ErrorCheck(fnbr2);
            }
            FileClose(fnbr2);
        }
        FileClose(fnbr1);
    }
    OptionFileErrorAbort = oldabort;
    FatFSFileSystem = FatFSFileSystemSave;
    if (MMerrno && oldabort)
        error(MMErrMsg);
}
void A2B(unsigned char *fromfile, unsigned char *tofile, int dstfs)
{
    char buff[1024]; // see B2A: small chunk to bound FM-copy stack depth
    unsigned int nbr = 0, bw;
    int fnbr1, fnbr2;
    int oldabort = OptionFileErrorAbort; // see B2A: keep handles closable on error
    OptionFileErrorAbort = 0;
    MMerrno = 0;
    MMErrMsg[0] = 0;
    FatFSFileSystem = 0; // set to flash
    fnbr1 = FindFreeFileNbr();
    if (BasicFileOpen((char *)fromfile, fnbr1, FA_READ))
    {
        fnbr2 = FindFreeFileNbr();
        FatFSFileSystem = dstfs; // set to dest FatFS drive
        if (BasicFileOpen((char *)tofile, fnbr2, FA_WRITE | FA_CREATE_ALWAYS))
        {
            while (!MMerrno && lfs_file_tell(&lfs, FileTable[fnbr1].lfsptr) != lfs_file_size(&lfs, FileTable[fnbr1].lfsptr))
            {
                nbr = lfs_file_read(&lfs, FileTable[fnbr1].lfsptr, buff, sizeof(buff));
                if ((int)nbr < 0)
                    FSerror = nbr;
                ErrorCheck(fnbr1);
                if (MMerrno)
                    break;
                FSerror = f_write(FileTable[fnbr2].fptr, buff, nbr, &bw);
                ErrorCheck(fnbr2);
            }
            FileClose(fnbr2);
        }
        FileClose(fnbr1);
    }
    OptionFileErrorAbort = oldabort;
    FatFSFileSystem = FatFSFileSystemSave;
    if (MMerrno && oldabort)
        error(MMErrMsg);
}
void B2B(unsigned char *fromfile, unsigned char *tofile, int srcfs, int dstfs)
{
    char buff[1024]; // see B2A: small chunk to bound FM-copy stack depth
    /* A 32 KB block from the heap when there is one to spare, the stack buffer when there is not. A card moves
       many sectors in one command far faster than two at a time: measured card to card with the card in SD
       mode (OPTION SDCARD SDIO), 32 MB took 65 s through the 1 KB buffer. GetMemoryNull returns NULL and
       does not throw, so the handles below are still closed on a short heap. */
#ifdef SDIOCARD
    char *big = GetMemoryNull(32768);
#else
    char *big = NULL; /* the RP2040 builds have no SD-mode driver, and no flash to spare for this */
#endif
    char *cb = big ? big : buff;
    unsigned int csize = big ? 32768 : sizeof(buff);
    unsigned int nbr = 0, bw;
    int fnbr1, fnbr2;
    int oldabort = OptionFileErrorAbort; // see B2A: keep handles closable on error
    OptionFileErrorAbort = 0;
    MMerrno = 0;
    MMErrMsg[0] = 0;
    fnbr1 = FindFreeFileNbr();
    FatFSFileSystem = srcfs; // set to source FatFS drive
    if (BasicFileOpen((char *)fromfile, fnbr1, FA_READ))
    {
        FatFSFileSystem = dstfs; // set to dest FatFS drive
        fnbr2 = FindFreeFileNbr();
        if (BasicFileOpen((char *)tofile, fnbr2, FA_WRITE | FA_CREATE_ALWAYS))
        {
            while (!MMerrno && !f_eof(FileTable[fnbr1].fptr))
            {
                FSerror = f_read(FileTable[fnbr1].fptr, cb, csize, &nbr);
                ErrorCheck(fnbr1);
                if (MMerrno)
                    break;
                FSerror = f_write(FileTable[fnbr2].fptr, cb, nbr, &bw);
                ErrorCheck(fnbr2);
            }
            FileClose(fnbr2);
        }
        FileClose(fnbr1);
    }
    if (big)
        FreeMemory((unsigned char *)big);
    OptionFileErrorAbort = oldabort;
    FatFSFileSystem = FatFSFileSystemSave;
    if (MMerrno && oldabort)
        error(MMErrMsg);
}
void A2A(unsigned char *fromfile, unsigned char *tofile)
{
    char buff[512];
    unsigned int nbr = 0;
    int fnbr1, fnbr2;
    int oldabort = OptionFileErrorAbort; // see B2A: keep handles closable on error
    OptionFileErrorAbort = 0;
    MMerrno = 0;
    MMErrMsg[0] = 0;
    fnbr1 = FindFreeFileNbr();
    FatFSFileSystem = 0; // set to FLASH
    if (BasicFileOpen((char *)fromfile, fnbr1, FA_READ))
    {
        fnbr2 = FindFreeFileNbr();
        FatFSFileSystem = 0; // set to FLASH
        if (BasicFileOpen((char *)tofile, fnbr2, FA_WRITE | FA_CREATE_ALWAYS))
        {
            while (!MMerrno && lfs_file_tell(&lfs, FileTable[fnbr1].lfsptr) != lfs_file_size(&lfs, FileTable[fnbr1].lfsptr))
            {
                nbr = lfs_file_read(&lfs, FileTable[fnbr1].lfsptr, buff, 512);
                if ((int)nbr < 0)
                    FSerror = nbr;
                ErrorCheck(fnbr1);
                if (MMerrno)
                    break;
                FSerror = lfs_file_write(&lfs, FileTable[fnbr2].lfsptr, buff, nbr);
                if (FSerror > 0)
                    FSerror = 0;
                ErrorCheck(fnbr2);
            }
            FileClose(fnbr2);
        }
        FileClose(fnbr1);
    }
    OptionFileErrorAbort = oldabort;
    FatFSFileSystem = FatFSFileSystemSave;
    if (MMerrno && oldabort)
        error(MMErrMsg);
}
int drivecheck(char *p, int *waste)
{
    *waste = 0;
    if (strlen(p) == 2)
    {
        if (!(p[1] == ':'))
            return FatFSFileSystem + 1;
        if (*p == 'a' || *p == 'A')
        {
            *waste = 2;
            return FLASHFILE;
        }
        else if (*p == 'b' || *p == 'B')
        {
            *waste = 2;
            return FATFSFILE;
        }
#if HAS_USB_MSC
        else if (*p == 'c' || *p == 'C')
        {
            *waste = 2;
            return USBFILE;
        }
#endif
        else
            error("Invalid disk");
        return FatFSFileSystem + 1;
    }
    else
    {
        if (!(p[1] == ':' && (p[2] == '/')))
            return FatFSFileSystem + 1;
        if (*p == 'a' || *p == 'A')
        {
            *waste = 2;
            return FLASHFILE;
        }
        else if (*p == 'b' || *p == 'B')
        {
            *waste = 2;
            return FATFSFILE;
        }
#if HAS_USB_MSC
        else if (*p == 'c' || *p == 'C')
        {
            *waste = 2;
            return USBFILE;
        }
#endif
        else
            error("Invalid disk");
        return FatFSFileSystem + 1;
    }
}
/*  @endcond */

void MIPS16 cmd_copy(void)
{
    unsigned char *p = GetTempStrMemory();
    memcpy(p, cmdline, STRINGSIZE);
    char ss[2]; // this will be used to split up the argument line
    unsigned char *fromfile, *tofile;
    ss[0] = tokenTO;
    ss[1] = 0;
    int waste;
    unsigned char *tp = checkstring(cmdline, (unsigned char *)"B2A");
    if (tp)
    {
        getargs(&tp, 3, (unsigned char *)ss);
        if (argc != 3)
            SyntaxError();
        ;
        fromfile = getFstring(argv[0]);
        tofile = getFstring(argv[2]);
        B2A(fromfile, tofile, 1);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"A2B");
    if (tp)
    {
        getargs(&tp, 3, (unsigned char *)ss);
        if (argc != 3)
            SyntaxError();
        ;
        fromfile = getFstring(argv[0]);
        tofile = getFstring(argv[2]);
        A2B(fromfile, tofile, 1);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"A2A");
    if (tp)
    {
        getargs(&tp, 3, (unsigned char *)ss);
        if (argc != 3)
            SyntaxError();
        ;
        fromfile = getFstring(argv[0]);
        tofile = getFstring(argv[2]);
        // Check for same file
        char frompath[FF_MAX_LFN] = {0};
        char topath[FF_MAX_LFN] = {0};
        int saveFS = FatFSFileSystem;
        FatFSFileSystem = 0;
        getfullfilename((char *)fromfile, frompath);
        getfullfilename((char *)tofile, topath);
        FatFSFileSystem = saveFS;
        if (strcicmp(frompath, topath) == 0)
            error("Source and destination are the same");
        A2A(fromfile, tofile);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"B2B");
    if (tp)
    {
        getargs(&tp, 3, (unsigned char *)ss);
        if (argc != 3)
            SyntaxError();
        ;
        fromfile = getFstring(argv[0]);
        tofile = getFstring(argv[2]);
        // Check for same file
        char frompath[FF_MAX_LFN] = {0};
        char topath[FF_MAX_LFN] = {0};
        int saveFS = FatFSFileSystem;
        FatFSFileSystem = 1;
        getfullfilename((char *)fromfile, frompath);
        getfullfilename((char *)tofile, topath);
        FatFSFileSystem = saveFS;
        if (strcicmp(frompath, topath) == 0)
            error("Source and destination are the same");
        B2B(fromfile, tofile, 1, 1);
        return;
    }

    getargs(&p, 3, (unsigned char *)ss);
    if (argc != 3)
        SyntaxError();
    ;
    fromfile = getFstring(argv[0]);
    tofile = getFstring(argv[2]);
    int tofilesystem;
    char todir[FF_MAX_LFN] = {0};
    int fromfilesystem;
    char fromdir[FF_MAX_LFN] = {0};
    if (strchr((char *)fromfile, '*') || strchr((char *)fromfile, '?'))
    { // wildcard in the source so bulk copy
        unsigned char *in = GetTempStrMemory();
        unsigned char *out = GetTempStrMemory();
        //         MMPrintString("Bulk copying\r\n");
        int localsave = FatFSFileSystem;
        if (!(ExistsDir((char *)tofile, todir, &tofilesystem)))
        {
            FatFSFileSystem = localsave;
            error("$ not a directory", tofile);
        }
        int waste = 0, t = FatFSFileSystem + 1;
        t = drivecheck((char *)getFstring(argv[0]), &waste);
        argv[0] += waste;
        *argv[0] = '"';
        FatFSFileSystem = t - 1;
        //        uint32_t currentdate;
        char *p;
        //        char ts[FF_MAX_LFN] = {0};
        char pp[FF_MAX_LFN] = {0};
        char q[FF_MAX_LFN] = {0};
        DIR djd;
        FILINFO fnod;
        memset(&djd, 0, sizeof(DIR));
        memset(&fnod, 0, sizeof(FILINFO));
        p = (char *)getFstring(argv[0]);
        splitfilepath(p, q, pp); // (checked: q and pp are FF_MAX_LFN buffers - Gerad, C1/C2)
        if (pp[0] == 0)
            strcpy(pp, "*");
        if (ProgramRunning())
            StandardError(10);
        FatFSFileSystem = t - 1;
        if (!InitSDCard())
            error((char *)FErrorMsg[20]); // setup the SD card
        FatFSFileSystem = t - 1;
        fullpath(q);
        if (!(ExistsDir(fullpathname[FatFSFileSystem], fromdir, &fromfilesystem)))
        {
            FatFSFileSystem = localsave;
            error("$ not a directory", fromdir);
        }
        //        MMPrintString(fromdir);putConsole(':',0);MMPrintString(todir);PRet();
        //        PInt(fromfilesystem);PIntComma(tofilesystem);PRet();
        if (fromfilesystem == tofilesystem && strcicmp(fromdir, todir) == 0)
        {
            FatFSFileSystem = localsave;
            error("Source and destination are the same");
        }
        if (fromfilesystem == 0)
            FSerror = lfs_dir_reopen(&lfs_dir, fromdir);
        else
            FSerror = f_findfirst(&djd, &fnod, fromdir, pp);
        ErrorCheck(0);
        if (fromfilesystem)
        {
            while (FSerror == FR_OK && fnod.fname[0])
            {
                if (!(fnod.fattrib & (AM_SYS | AM_HID | AM_DIR)))
                {
                    // add a prefix to each line so that directories will sort ahead of files
                    //                   currentsize = fnod.fsize;
                    // and concatenate the filename found
                    MMPrintString("Copying ");
                    MMPrintString(fnod.fname);
                    PRet();
                    strcpy((char *)in, fromdir);
                    strcpy((char *)out, todir);
                    if (in[strlen((char *)in) - 1] != '/')
                        strcat((char *)in, "/");
                    if (out[strlen((char *)out) - 1] != '/')
                        strcat((char *)out, "/");
                    strcat((char *)out, fnod.fname);
                    strcat((char *)in, fnod.fname);
                    if (fromfilesystem >= 1 && tofilesystem >= 1)
                        B2B(in, out, fromfilesystem, tofilesystem);
                    else if (fromfilesystem == 0 && tofilesystem == 0)
                        A2A(in, out);
                    else if (fromfilesystem >= 1 && tofilesystem == 0)
                        B2A(in, out, fromfilesystem);
                    else if (fromfilesystem == 0 && tofilesystem >= 1)
                        A2B(in, out, tofilesystem);
                }
                FSerror = f_findnext(&djd, &fnod);
            }
        }
        else
        {
            while (1)
            {
                int found = 0;
                FSerror = lfs_dir_read(&lfs, &lfs_dir, &lfs_info);
                if (FSerror == 0)
                    break;
                if (FSerror < 0)
                    ErrorCheck(0);
                if (lfs_info.type == LFS_TYPE_DIR && pattern_matching(pp, lfs_info.name, 0, 0))
                {
                    continue;
                }
                else if (lfs_info.type == LFS_TYPE_REG && pattern_matching(pp, lfs_info.name, 0, 0))
                {
                    found = 1;
                }
                if (found)
                {
                    //                    currentsize = lfs_info.size;
                    // and concatenate the filename found
                    MMPrintString("Copying ");
                    MMPrintString(lfs_info.name);
                    PRet();
                    strcpy((char *)in, fromdir);
                    strcpy((char *)out, todir);
                    if (in[strlen((char *)in) - 1] != '/')
                        strcat((char *)in, "/");
                    if (out[strlen((char *)out) - 1] != '/')
                        strcat((char *)out, "/");
                    strcat((char *)out, lfs_info.name);
                    strcat((char *)in, lfs_info.name);
                    if (fromfilesystem >= 1 && tofilesystem >= 1)
                        B2B(in, out, fromfilesystem, tofilesystem);
                    else if (fromfilesystem == 0 && tofilesystem == 0)
                        A2A(in, out);
                    else if (fromfilesystem >= 1 && tofilesystem == 0)
                        B2A(in, out, fromfilesystem);
                    else if (fromfilesystem == 0 && tofilesystem >= 1)
                        A2B(in, out, tofilesystem);
                }
            }
        }
        if (fromfilesystem)
            f_closedir(&djd);
        else
            lfs_dir_close(&lfs, &lfs_dir);
        FatFSFileSystem = FatFSFileSystemSave;
        return;
    }

    // Single file copy - check if destination is a directory
    int tolen = strlen((char *)tofile);
    if (tolen > 0 && tofile[tolen - 1] == '/')
    {
        // Destination is a directory - extract filename from source and append
        int localsave = FatFSFileSystem;
        char todir[FF_MAX_LFN] = {0};
        if (!(ExistsDir((char *)tofile, todir, &tofilesystem)))
        {
            FatFSFileSystem = localsave;
            error("$ not a directory", tofile);
        }
        // Extract filename from source
        char *srcname = strrchr((char *)fromfile, '/');
        if (srcname)
            srcname++; // skip the '/'
        else
            srcname = (char *)fromfile; // no path, just filename
        // Skip drive letter if present
        if (strlen(srcname) >= 2 && srcname[1] == ':')
            srcname += 2;
        if (*srcname == '/')
            srcname++;
        // Check we have a valid filename
        if (*srcname == 0)
            error("No filename specified");
        // Build full destination path with drive prefix
        unsigned char *newtofile = GetTempStrMemory();
        strcpy((char *)newtofile, filesystem_drive_prefix(tofilesystem));
        strcat((char *)newtofile, todir);
        if (newtofile[strlen((char *)newtofile) - 1] != '/')
            strcat((char *)newtofile, "/");
        strcat((char *)newtofile, srcname);
        tofile = newtofile;
        FatFSFileSystem = localsave;
    }

    // Resolve full paths for source and destination to check for same file
    char fromfullpath[FF_MAX_LFN] = {0};
    char tofullpath[FF_MAX_LFN] = {0};
    int localsave = FatFSFileSystem;
    int fromfs, tofs;

    // Get source filesystem and full path
    fromfs = drivecheck((char *)fromfile, &waste);
    FatFSFileSystem = fromfs - 1;
    getfullfilename((char *)fromfile, fromfullpath);

    // Get destination filesystem and full path
    tofs = drivecheck((char *)tofile, &waste);
    FatFSFileSystem = tofs - 1;
    getfullfilename((char *)tofile, tofullpath);

    FatFSFileSystem = localsave;

    // Check if source and destination are the same file
    if (fromfs == tofs && strcicmp(fromfullpath, tofullpath) == 0)
    {
        error("Source and destination are the same");
    }

    if (fromfs == FLASHFILE && tofs == FLASHFILE)
    {
        A2A(fromfile, tofile);
        return;
    }
    if (fromfs >= FATFSFILE && tofs >= FATFSFILE)
    {
        B2B(fromfile, tofile, fromfs - 1, tofs - 1);
        return;
    }
    if (fromfs == FLASHFILE && tofs >= FATFSFILE)
    {
        A2B(fromfile, tofile, tofs - 1);
        return;
    }
    if (fromfs >= FATFSFILE && tofs == FLASHFILE)
    {
        B2A(fromfile, tofile, fromfs - 1);
        return;
    }
    FatFSFileSystem = FatFSFileSystemSave;
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

int resolve_path(char *path, char *result, char *pos)
{
    if (*path == '/')
    {
        *result = '/';
        pos = result + 1;
        path++;
    }
    *pos = 0;
    if (!*path)
        return 0;
    while (1)
    {
        char *slash;
        struct stat st;
        st.st_mode = 0;
        slash = *path ? strchr(path, '/') : NULL;
        if (slash)
            *slash = 0;
        if (!path[0] || (path[0] == '.' &&
                         (!path[1] || (path[1] == '.' && !path[2]))))
        {
            pos--;
            if (pos != result && path[0] && path[1])
                while (*--pos != '/')
                    ;
        }
        else
        {
            strcpy(pos, path);
            //	    if (lstat(result,&st) < 0) return -1;
            if (S_ISLNK(st.st_mode))
            {
                char buf[PATH_MAX];
                //		if (readlink(result,buf,sizeof(buf)) < 0) return -1;
                *pos = 0;
                if (slash)
                {
                    *slash = '/';
                    strcat(buf, slash);
                }
                strcpy(path, buf);
                if (*path == '/')
                    result[1] = 0;
                pos = strchr(result, 0);
                continue;
            }
            pos = strchr(result, 0);
        }
        if (slash)
        {
            *pos++ = '/';
            path = slash + 1;
        }
        *pos = 0;
        if (!slash)
            break;
    }
    return 0;
}

void fullpath(char *q)
{
    char *p = GetMemory(STRINGSIZE);
    char *rp = GetMemory(STRINGSIZE);
    char *fp = p;
    char *frp = rp;
    //    int i;
    strcpy(p, q);
    memset(fullpathname[FatFSFileSystem], 0, sizeof(fullpathname[FatFSFileSystem]));
    strcpy(fullpathname[FatFSFileSystem], filepath[FatFSFileSystem]);
    if (strcmp(p, ".") == 0 || strlen(p) == 0)
    {
        memmove(fullpathname[FatFSFileSystem], &fullpathname[FatFSFileSystem][2], strlen(fullpathname[FatFSFileSystem]));
        //    	MMPrintString("Now: ");MMPrintString(fullpathname);PRet();
        FreeMemory((unsigned char *)fp);
        FreeMemory((unsigned char *)frp);
        return; // nothing to do
    }
    if (p[1] == ':')
    { // modify the requested path so that if the disk is specified the pathname is absolute and starts with /
        if (p[2] == '/')
            p += 2;
        else
        {
            p[1] = '/';
            p++;
        }
    }
    /* (Reported by Gerad, 7.00.00 review C11, and found in reviewing it.) rp is STRINGSIZE: the current path and the
       argument, up to 255 characters, overran it. The path is resolved (".." and ".") before its length is tested:
       it was tested first, so a long path with ".." in it was refused, and the unresolved path was stored in
       fullpathname. And the test let FF_MAX_LFN characters and their zero into the FF_MAX_LFN entry: one byte over.
       fp and frp are freed before an error, which lost them. */
    int lead = (*p == '/') ? strlen(filesystem_drive_prefix(FatFSFileSystem)) : strlen(fullpathname[FatFSFileSystem]) + 1;
    if (lead + strlen(p) >= STRINGSIZE)
    {
        FreeMemory((unsigned char *)fp);
        FreeMemory((unsigned char *)frp);
        error("Pathname > % characters", FF_MAX_LFN - 1);
    }
    if (*p == '/')
    { // absolute path specified
        strcpy(rp, filesystem_drive_prefix(FatFSFileSystem));
        strcat(rp, p);
    }
    else
    {                                              // relative path specified
        strcpy(rp, fullpathname[FatFSFileSystem]); // copy the current pathname
        if (rp[strlen(rp) - 1] != '/')
            strcat(rp, "/"); // make sure the previous pathname ends in slash, will only be the case at root
        strcat(rp, p);       // append the new pathname
    }
    strcpy(fp, rp);          // (fp's own path is done with: it is the scratch copy resolve_path takes apart)
    resolve_path(fp, rp, rp); // resolve to single absolute path
    if (is_root_volume_path(rp))
        strcat(rp, "/"); // if root append the slash
    if (strlen(rp) >= FF_MAX_LFN)
    {
        FreeMemory((unsigned char *)fp);
        FreeMemory((unsigned char *)frp);
        error("Pathname > % characters", FF_MAX_LFN - 1);
    }
    strcpy(fullpathname[FatFSFileSystem], rp); // store this back to the filepath variable
    memmove(fullpathname[FatFSFileSystem], &fullpathname[FatFSFileSystem][2], strlen(fullpathname[FatFSFileSystem]));
    //    MMPrintString("Now: ");MMPrintString(fullpathname[FatFSFileSystem]);PRet();
    FreeMemory((unsigned char *)fp);
    FreeMemory((unsigned char *)frp);
}
void getfullpath(char *p, char *q)
{
    //	int j;
    if (strlen(p) >= FF_MAX_LFN) // q is an FF_MAX_LFN buffer (MKDIR, RMDIR): it was copied unchecked (Gerad, C2)
        error("Pathname > % characters", FF_MAX_LFN - 1);
    strcpy(q, p);
    if (q[1] == ':')
        q[0] = '0' + (mytoupper(q[0]) - 'B');
    fullpath(q);
    strcpy(q, fullpathname[FatFSFileSystem]);
}
/* The path p split into its directory, into q (a drive letter made its number: "B:" -> "1:"), and its name, into
   pp; returns where the name starts in p. q and pp are FF_MAX_LFN buffers (63 bytes on the RP2040 and WebMite
   builds) while p can hold 255 characters, so the lengths are checked before anything is copied: this was the
   same unchecked code in getfullfilename, getfullfilepath, KILL, COPY and FILES, and a directory and name of
   more than 62 characters ran over the stack without a word (reported by Gerad, 7.00.00 review C1 and C2). */
static int splitfilepath(char *p, char *q, char *pp)
{
    int i = strlen(p) - 1;
    if (i < 0)
        i = 0; // (an empty name: it read the byte before the string)
    while (i > 0 && !(p[i] == '/'))
        i--;
    if (i > 0)
    {
        if (i >= FF_MAX_LFN)
            error("Pathname > % characters", FF_MAX_LFN - 1);
        memcpy(q, p, i);
        q[i] = 0;
        if (q[1] == ':')
            q[0] = '0' + (mytoupper(q[0]) - 'B');
        i++;
    }
    if (strlen(&p[i]) >= FF_MAX_LFN)
        error("Filename > % characters", FF_MAX_LFN - 1);
    strcpy(pp, &p[i]);
    if ((pp[0] == '/') && i == 0)
    {
        strcpy(q, &pp[1]);
        strcpy(pp, q);
        q[0] = '0' + (FatFSFileSystem - 1);
        q[1] = ':';
        q[2] = '/';
        q[3] = '\0';
    }
    return i;
}
void getfullfilepath(char *p, char *q)
{
    char pp[FF_MAX_LFN] = {0};
    splitfilepath(p, q, pp);
    fullpath(q);
    if (strlen(fullpathname[FatFSFileSystem]) + 1 + strlen(pp) >= FF_MAX_LFN) // q is an FF_MAX_LFN buffer (RENAME)
        error("Pathname > % characters", FF_MAX_LFN - 1);
    strcpy(q, fullpathname[FatFSFileSystem]);
    if (q[strlen(q) - 1] != '/')
        strcat(q, "/");
    strcat(q, pp);
}
/*  @endcond */

// FILES' line for one entry (ts and outbuff are its scratch space); returns 1 for a directory
static int MIPS16 FilesEntry(fentry *fe, char *ts, char *outbuff, int *ListCnt)
{
    int dir = (fe->fn[0] == 'D');
    memset(outbuff, 0, STRINGSIZE);
    if (dir)
        strcpy(outbuff, "   <DIR>  ");
    else
    {
        IntToStrPad(ts, (fe->ftime >> 11) & 0x1F, '0', 2, 10);
        ts[2] = ':';
        IntToStrPad(ts + 3, (fe->ftime >> 5) & 0x3F, '0', 2, 10);
        ts[5] = ' ';
        IntToStrPad(ts + 6, fe->fdate & 0x1F, '0', 2, 10);
        ts[8] = '-';
        IntToStrPad(ts + 9, (fe->fdate >> 5) & 0xF, '0', 2, 10);
        ts[11] = '-';
        IntToStr(ts + 12, ((fe->fdate >> 9) & 0x7F) + 1980, 10);
        ts[16] = ' ';
        IntToStrPad(ts + 17, fe->fsize, ' ', 10, 10);
        strcpy(outbuff, ts);
        strcat(outbuff, "  ");
    }
    // the name is printed from the record, not appended to outbuff: littlefs allows 255 characters, more than fit after
    // the date and size
    char *part[2] = {outbuff, fe->fn + 1};
    for (int k = 0; k < 2; k++)
        for (char *pp = part[k]; *pp; pp++)
        {
            if (!ConsoleRedirect && MMCharPos >= Option.Width) // a line sent to #n is not wrapped
                ListNewLine(ListCnt, 1);
            MMputchar(*pp, 0);
        }
#ifndef USBKEYBOARD
    // fflush(stdout);
    tud_cdc_write_flush();
#endif
    ListNewLine(ListCnt, 1);
    return dir;
}

void MIPS16 cmd_files(void)
{
    THREAD_MAIN_ONLY(); // (in a program it empties the heap for its list, and a thread's stack is in the heap: Thread.c)
    int waste = 0, t = FatFSFileSystem + 1;
    unsigned char cmdbuffer[STRINGSIZE] = {0};
    unsigned char *cmdbuf = cmdbuffer;
    unsigned char *fp = OutputRedirect(cmdline);
    // FILES #n lists each entry as it is read, in directory order. With nothing to sort it
    // needs no file list, so neither the variables nor the open files (#n among them) are cleared
    int stream = ConsoleRedirect;
    if (*fp)
    { /* The name, evaluated now, as a string literal without its drive and followed by the sort order: at
         the prompt the variables are cleared below.  The drive was cut from the command's text, which only
         worked for a quoted name: a variable gave "Invalid syntax". */
        getcsargs(&fp, 3);
        if (!(argc == 1 || argc == 3))
            SyntaxError();
        char *name = (char *)getFstring(argv[0]);
        t = drivecheck(name, &waste);
        if (snprintf((char *)cmdbuf, STRINGSIZE, "\"%s\"%s%s", name + waste, argc == 3 ? "," : "",
                     argc == 3 ? (char *)argv[2] : "") >= STRINGSIZE)
            error("File name too long");
    }
    int oldfont = PromptFont;
    if (!ProgramRunning() && !stream)
    {
        ClearVars(0, true);
        ClearRuntime(true);
    }
    SetFont(oldfont);
    int i, c, dirs = 0;
    static int ListCnt = 2;
    char *p;
    int fcnt, sortorder = 0;
    char ts[FF_MAX_LFN] = {0};
    char pp[FF_MAX_LFN] = {0};
    char q[FF_MAX_LFN] = {0};
    // Variable-length storage: data buffer + pointer array
    char *databuf = NULL;  // packed fentry records
    fentry **fptrs = NULL; // pointer array for sorting
    int databuf_size;
    int maxfiles = MAXFILES;
    char outbuff[STRINGSIZE] = {0};
    DIR djd;
    FILINFO fnod;
    memset(&djd, 0, sizeof(DIR));
    memset(&fnod, 0, sizeof(FILINFO));
    fcnt = 0;
    if (*cmdbuf)
    {
        getcsargs(&cmdbuf, 3);
        if (!(argc == 1 || argc == 3))
            SyntaxError();
        ;
        p = (char *)getFstring(argv[0]);
        i = splitfilepath(p, q, pp); // (checked: q and pp are FF_MAX_LFN buffers - Gerad, C1/C2)
        if (argc == 3)
        {
            if (stream)
                error("No sort order with #n");
            if (checkstring(argv[2], (unsigned char *)"NAME"))
                sortorder = 0;
            else if (checkstring(argv[2], (unsigned char *)"TIME"))
                sortorder = 1;
            else if (checkstring(argv[2], (unsigned char *)"SIZE"))
                sortorder = 2;
            else if (checkstring(argv[2], (unsigned char *)"TYPE"))
                sortorder = 3;
            else
                SyntaxError();
            ;
        }
    }
    if (CurrentLinePtr && !stream)
    {
        CloseAudio(1);
        SaveContext();
        ClearVars(0, false);
        InitHeap(false);
    }
    if (pp[0] == 0)
        strcpy(pp, "*");
    FatFSFileSystem = t - 1;
    if (!InitSDCard())
        error((char *)FErrorMsg[20]); // setup the SD card
    FatFSFileSystem = t - 1;
    fullpath(q);
    if (Option.DISPLAY_CONSOLE && !stream)
    {
        ClearScreen(gui_bcolour);
        CurrentX = 0;
        CurrentY = 0;
    }
    putConsole('A' + FatFSFileSystem, 0);
    putConsole(':', 1);
    MMPrintString(fullpathname[FatFSFileSystem]);
    PRet();
    if (FatFSFileSystem == 0)
        FSerror = lfs_dir_reopen(&lfs_dir, fullpathname[FatFSFileSystem]);
    else
        FSerror = f_findfirst(&djd, &fnod, fullpathname[FatFSFileSystem], pp);
    ErrorCheck(0);
    // Allocate a data buffer for packed variable-length entries and a pointer array
    databuf_size = (heap_memory_size - 16384);
#ifdef rp2350
    if (PSRAMsize)
        databuf_size = MAXFILES * 40; // ~80KB for PSRAM systems (generous average)
#endif
    char *dbcursor, *dbend;
    if (stream)
    { // room for one record, used again for each entry (a temporary, so an error frees it too)
        dbcursor = GetTempMemory(sizeof(fentry) + LFS_NAME_MAX + 5);
        dbend = dbcursor + sizeof(fentry) + LFS_NAME_MAX + 5;
    }
    else
    {
        databuf = GetMemory(databuf_size);
        fptrs = GetMemory(sizeof(fentry *) * maxfiles);
        dbcursor = databuf; // bump allocator cursor
        dbend = databuf + databuf_size;
    }
    // add the file to the list, search for the next and keep looping until no more files
    if (FatFSFileSystem)
    {
        while (FSerror == FR_OK && fnod.fname[0])
        {
#ifdef PICOMITEWEB
            ProcessWeb(1);
#endif
            ProcessBT();
            if (!stream && fcnt >= maxfiles)
            {
                FreeMemorySafe((void **)&fptrs);
                FreeMemorySafe((void **)&databuf);
                f_closedir(&djd);
                error("Too many files to list, max %", maxfiles);
            }
            if (!(fnod.fattrib & (AM_SYS | AM_HID)))
            {
                int namelen = strlen(fnod.fname);
                int entrysize = sizeof(fentry) + 1 + namelen + 1; // prefix + name + null
                // Keep each record 4-byte aligned to avoid unaligned metadata access faults on RP2040.
                entrysize = (entrysize + 3) & ~3;
                if (dbcursor + entrysize > dbend)
                {
                    FreeMemorySafe((void **)&fptrs);
                    FreeMemorySafe((void **)&databuf);
                    f_closedir(&djd);
                    error("Not enough memory for file list");
                }
                fentry *fe = (fentry *)dbcursor;
                if (fnod.fattrib & AM_DIR)
                {
                    fe->fn[0] = 'D';
                    fe->fdate = 0xFFFF;
                    fe->ftime = 0xFFFF;
                    fe->fsize = 0;
                }
                else
                {
                    fe->fn[0] = 'F';
                    fe->fdate = fnod.fdate;
                    fe->ftime = fnod.ftime;
                    fe->fsize = fnod.fsize;
                }
                memcpy(&fe->fn[1], fnod.fname, namelen + 1);
                if (stream)
                {
                    dirs += FilesEntry(fe, ts, outbuff, &ListCnt);
                    CheckAbort();
                }
                else
                {
                    fptrs[fcnt] = fe;
                    dbcursor += entrysize;
                }
                fcnt++;
            }
            FSerror = f_findnext(&djd, &fnod);
        }
    }
    else
    {
        while (1)
        {
#ifdef PICOMITEWEB
            ProcessWeb(1);
#endif
            ProcessBT();
            FSerror = lfs_dir_read(&lfs, &lfs_dir, &lfs_info);
            if (FSerror == 0)
                break;
            if (FSerror < 0)
                ErrorCheck(0);
            int is_dir = (lfs_info.type == LFS_TYPE_DIR && pattern_matching(pp, lfs_info.name, 0, 0));
            int is_file = (lfs_info.type == LFS_TYPE_REG && pattern_matching(pp, lfs_info.name, 0, 0));
            if (is_dir || is_file)
            {
                if (!stream && fcnt >= maxfiles)
                {
                    FreeMemorySafe((void **)&fptrs);
                    FreeMemorySafe((void **)&databuf);
                    lfs_dir_close(&lfs, &lfs_dir);
                    error("Too many files to list, max %", maxfiles);
                }
                int namelen = strlen(lfs_info.name);
                int entrysize = sizeof(fentry) + 1 + namelen + 1;
                // Keep each record 4-byte aligned to avoid unaligned metadata access faults on RP2040.
                entrysize = (entrysize + 3) & ~3;
                if (dbcursor + entrysize > dbend)
                {
                    FreeMemorySafe((void **)&fptrs);
                    FreeMemorySafe((void **)&databuf);
                    lfs_dir_close(&lfs, &lfs_dir);
                    error("Not enough memory for file list");
                }
                fentry *fe = (fentry *)dbcursor;
                if (is_dir)
                {
                    fe->fn[0] = 'D';
                    fe->fdate = 0xFFFF;
                    fe->ftime = 0xFFFF;
                    fe->fsize = 0;
                }
                else
                {
                    fe->fn[0] = 'F';
                    fe->fsize = lfs_info.size;
                    int dt;
                    char fullfilename[STRINGSIZE];
                    strcpy(fullfilename, fullpathname[FatFSFileSystem]);
                    strcat(fullfilename, "/");
                    strcat(fullfilename, lfs_info.name);
                    FSerror = lfs_getattr(&lfs, fullfilename, 'A', &dt, 4);
                    if (FSerror != 4)
                    {
                        fe->fdate = 0;
                        fe->ftime = 0;
                    }
                    else
                    {
                        WORD *wp = (WORD *)&dt;
                        fe->fdate = (WORD)wp[1];
                        fe->ftime = (WORD)wp[0];
                    }
                }
                memcpy(&fe->fn[1], lfs_info.name, namelen + 1);
                if (stream)
                {
                    dirs += FilesEntry(fe, ts, outbuff, &ListCnt);
                    CheckAbort();
                }
                else
                {
                    fptrs[fcnt] = fe;
                    dbcursor += entrysize;
                }
                fcnt++;
            }
        }
    }
    // Sort the pointer array using qsort
    files_sortorder = sortorder;
    if (fcnt > 1 && !stream)
    {
        switch (sortorder)
        {
        case 0:
            qsort(fptrs, fcnt, sizeof(fentry *), fentry_cmp_name);
            break;
        case 1:
            qsort(fptrs, fcnt, sizeof(fentry *), fentry_cmp_time);
            break;
        case 2:
            qsort(fptrs, fcnt, sizeof(fentry *), fentry_cmp_size);
            break;
        case 3:
            qsort(fptrs, fcnt, sizeof(fentry *), fentry_cmp_type);
            break;
        }
    }
    // list the files with a pause every screen full
    ListCnt = 3;
    unsigned char noscroll = Option.NoScroll;
    if ((void *)ReadBuffer != (void *)DisplayNotSet && Option.DISPLAY_CONSOLE)
        Option.NoScroll = 0;
    for (i = 0; !stream && i < fcnt; i++)
    {
#ifdef PICOMITEWEB
        ProcessWeb(1);
#endif
        ProcessBT();
        dirs += FilesEntry(fptrs[i], ts, outbuff, &ListCnt);
        // check if it is more than a screen full
        if (ListCnt >= Option.Height - overlap && i < fcnt)
        {
            unsigned char noscroll = Option.NoScroll;
            if ((void *)ReadBuffer != (void *)DisplayNotSet && Option.DISPLAY_CONSOLE)
                Option.NoScroll = 0;
            clearrepeat();
            MMPrintString("PRESS ANY KEY ...");
            Option.NoScroll = noscroll;
            do
            {
                ShowCursor(1);
#ifdef PICOMITEWEB
                ProcessWeb(1);
#endif
                ProcessBT();
                routinechecks();
                if (MMAbort)
                {
                    FreeMemorySafe((void **)&fptrs);
                    FreeMemorySafe((void **)&databuf);
                    if (FatFSFileSystem)
                        f_closedir(&djd);
                    else
                        lfs_dir_close(&lfs, &lfs_dir);
                    WDTimer = 0; // turn off the watchdog timer
                    memset(inpbuf, 0, STRINGSIZE);
                    ShowCursor(false);
                    FatFSFileSystem = FatFSFileSystemSave;
                    PromptFont = oldfont;
                    if (CurrentLinePtr)
                        RestoreContext(false);
                    MMAbort = false;
                    return;
                    //                        longjmp(mark, 1);
                }
                c = -1;
                if (ConsoleRxBufHead != ConsoleRxBufTail)
                { // if the queue has something in it
                    c = ConsoleRxBuf[ConsoleRxBufTail];
                    ConsoleRxBufTail = (ConsoleRxBufTail + 1) % CONSOLE_RX_BUF_SIZE; // advance the head of the queue
                }
            } while (c == -1);
            ShowCursor(0);
            MMPrintString("\r                 \r");
            if (Option.DISPLAY_CONSOLE)
            {
                ClearScreen(gui_bcolour);
                CurrentX = 0;
                CurrentY = 0;
            }
            ListCnt = 2;
        }
    }
    // display the summary
    IntToStr(ts, dirs, 10);
    MMPrintString(ts);
    MMPrintString(" director");
    MMPrintString(dirs == 1 ? "y, " : "ies, ");
    IntToStr(ts, fcnt - dirs, 10);
    MMPrintString(ts);
    MMPrintString(" file");
    MMPrintString((fcnt - dirs) == 1 ? "" : "s");
    FreeMemorySafe((void **)&fptrs);
    FreeMemorySafe((void **)&databuf);
    if (FatFSFileSystem)
        f_closedir(&djd);
    else
    {
        lfs_dir_close(&lfs, &lfs_dir);
        IntToStr(ts, Option.FlashSize - FlashStoreStart - lfs_fs_size(&lfs) * 4096, 10);
        MMPrintString(", ");
        MMPrintString(ts);
        MMPrintString(" bytes free");
    }
    MMPrintString("\r\n");
    memset(inpbuf, 0, STRINGSIZE);
    FatFSFileSystem = FatFSFileSystemSave;
    Option.NoScroll = noscroll;
    PromptFont = oldfont;
    ConsoleRedirect = 0;
    if (CurrentLinePtr && !stream)
        RestoreContext(false);
    return;
    //        longjmp(mark, 1);
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */
// remove unnecessary text
void CrunchData(unsigned char **p, int c)
{
    static unsigned char inquotes, lastch, incomment;

    if (c == '\n')
        c = '\r'; // CR is the end of line terminator
    if (c == 0 || c == '\r')
    {
        inquotes = false;
        incomment = false; // newline so reset our flags
        if (c)
        {
            if (lastch == '\r')
                return; // remove two newlines in a row (ie, empty lines)
            *((*p)++) = '\r';
        }
        lastch = '\r';
        return;
    }

    if (incomment)
        return; // discard comments
    if (c == ' ' && lastch == '\r')
        return; // trim all spaces at the start of the line
    if (c == '"')
        inquotes = !inquotes;
    if (inquotes)
    {
        *((*p)++) = c; // copy everything within quotes
        return;
    }
    if (c == '\'')
    { // skip everything following a comment
        incomment = true;
        return;
    }
    if (c == ' ' && (lastch == ' ' || lastch == ','))
    {
        lastch = ' ';
        return; // remove more than one space or a space after a comma
    }
    *((*p)++) = lastch = c;
}
/*  @endcond */
int check_line_length(const char *text, int *linein)
{
    int current_length = 0;
    int max_length = 0;
    const char *ptr = text;
    int line = 0;
    while (*ptr)
    {
        if (*ptr == '\r')
        {
            line++;
            // If this line exceeds the max, update
            if (current_length > max_length)
            {
                max_length = current_length;
                *linein = line;
            }
            current_length = 0; // Reset for a new line
        }
        else
        {
            // Increase length for this segment of the line
            current_length++;
        }

        ptr++;
    }

    // Final check in case the last line was the longest
    if (current_length > max_length)
    {
        max_length = current_length;
    }

    return max_length;
}
void cmd_autosave(void)
{
    THREAD_MAIN_ONLY(); // (the main program's only: Thread.c)
    unsigned char *buf, *p;
    int c, prevc = 0, crunch = false;
    int count = 0;
    int noecho = 0;
    uint64_t timeout;
    if (ProgramRunning())
        StandardError(10);
    char *tp = (char *)checkstring(cmdline, (unsigned char *)"APPEND");
    if (tp)
    {
        ClearVars(0, true);
        CloseAudio(1);
        CloseAllFiles();
        ClearExternalIO(); // this MUST come before InitHeap(true)
#ifdef STRUCTENABLED
        // Clear structure type definitions to free heap memory
        for (int i = 0; i < MAX_STRUCT_TYPES; i++)
        {
            if (g_structtbl[i] != NULL)
            {
                FreeMemorySafe((void **)&g_structtbl[i]);
            }
        }
        g_structcnt = 0;
#endif
#ifdef PICOMITEWEB
        if (TCPstate)
        {
            for (int i = 0; i < MaxPcb; i++)
                FreeMemory(TCPstate->buffer_recv[i]);
        }
#endif
        HeapReleaseForBuffer(); // (the variables are cleared and ClearExternalIO has stopped the interrupts)
        p = buf = GetTempMemory(EDIT_BUFFER_SIZE);
        char *fromp = (char *)ProgMemory;
        p = buf;
        while (*fromp != 0xff)
        {
            if (*fromp == T_NEWLINE)
            {
                fromp = (char *)llist((unsigned char *)p, (unsigned char *)fromp); // otherwise expand the line
                p += strlen((char *)p);
                *p++ = '\n';
                *p = 0;
            }
            // finally, is it the end of the program?
            if (fromp[0] == 0 || fromp[0] == 0xff)
                break;
        }
        goto readin;
    }
    if (*cmdline)
    {
        if (mytoupper(*cmdline) == 'C')
            crunch = true;
        else if (mytoupper(*cmdline) == 'N')
            noecho = true;
        else
            SyntaxError();
        ;
    }
    ClearProgram(false); // clear any leftovers from the previous program
    p = buf = GetTempMemory(EDIT_BUFFER_SIZE - 8192);
    CrunchData(&p, 0); // initialise the crunch data subroutine
readin:;
    unsigned char *buf_limit = buf + EDIT_BUFFER_SIZE - 8192;
    bool skip_initial_lf = (p == buf);
    bool first = true;
    uint64_t lastchartime = time_us_64(); // Initialize it!

    while ((c = MMInkey()) != 0x1a && c != F1 && c != F2)
    {
        // Check timeout even when no character received
        if (!first && time_us_64() - lastchartime > 100000)
        {
            if (noecho)
            {
                MMPrintString("Enter ctrl-Z, F1, or F2 to exit\r\n");
                noecho = false;
            }
        }

        // Early exit for no input
        if (c == -1)
        {
            if (count && time_us_64() - timeout > 100000)
            {
#ifndef USBKEYBOARD
                if (!noecho)
                {
                    // fflush(stdout);
                    tud_cdc_write_flush();
                }
#endif
                count = 0;
            }
            continue;
        }

        // Got a valid character - update timestamp and clear first flag
        lastchartime = time_us_64();
        first = false;

        // Handle initial LF
        if (skip_initial_lf && c == '\n')
        {
            skip_initial_lf = false;
            continue;
        }
        skip_initial_lf = false;

        // Buffer overflow check
        if (p >= buf_limit)
            StandardError(29);

        // Process valid characters
        if (isprint(c) || c == '\r' || c == '\n' || c == TAB)
        {
            if (c == TAB)
                c = ' ';

            // Store character
            if (crunch)
                CrunchData(&p, c);
            else
                *p++ = c;

            // Echo logic
            bool should_echo = !(c == '\n' && prevc == '\r');

            if (should_echo)
            {
                timeout = time_us_64();
                if (!noecho)
                    MMputchar(c, 0);
                count++;
            }

            if (c == '\r')
            {
                count = 0;
                if (!noecho)
                {
                    MMputchar('\n', 1);
#ifndef USBKEYBOARD
                    // fflush(stdout);
                    tud_cdc_write_flush();
#endif
                }
            }

            prevc = c;
        }
    }

#ifndef USBKEYBOARD
    // fflush(stdout);
    tud_cdc_write_flush();
#endif
    *p = 0; // terminate the string in RAM
    while (getConsole() != -1)
        ; // clear any rubbish in the input
          //    ClearSavedVars();                                               // clear any saved variables
    SaveProgramToFlash(buf, true, PROGRAM_FLASH);
    ClearSavedVars(); // clear any saved variables
    ClearTempMemory();
#ifdef PICOMITEWEB
    if (TCPstate)
    {
        for (int i = 0; i < MaxPcb; i++)
            TCPstate->buffer_recv[i] = GetMemory(TCP_READ_BUFFER_SIZE);
    }
#endif
    if (c == F2)
    {
        ClearVars(0, true);
        strcpy((char *)inpbuf, "RUN\r\n");
        multi = false;
        tokenise(true);         // turn into executable code
        ExecuteProgram(tknbuf); // execute the line straight away
    }
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void FileOpen(char *fname, char *fmode, char *ffnbr)
{
    int fnbr;
    BYTE mode = 0;
    if (str_equal((const unsigned char *)fmode, (const unsigned char *)"OUTPUT"))
        mode = FA_WRITE | FA_CREATE_ALWAYS;
    else if (str_equal((const unsigned char *)fmode, (const unsigned char *)"APPEND"))
        mode = FA_WRITE | FA_OPEN_APPEND;
    else if (str_equal((const unsigned char *)fmode, (const unsigned char *)"INPUT"))
        mode = FA_READ;
    else if (str_equal((const unsigned char *)fmode, (const unsigned char *)"RANDOM"))
        mode = FA_WRITE | FA_OPEN_APPEND | FA_READ;
    else
        error("File access mode");

    if (*ffnbr == '#')
        ffnbr++;
    fnbr = getinteger((unsigned char *)ffnbr);
    BasicFileOpen(fname, fnbr, mode);
}
/*  @endcond */

void cmd_open(void)
{
    int fnbr;
    char *fname;
    char ss[4]; // this will be used to split up the argument line

    ss[0] = tokenAS;
    ss[1] = tokenFOR;
    ss[2] = ',';
    ss[3] = 0;
    {                                              // start a new block
        getargs(&cmdline, 7, (unsigned char *)ss); // macro must be the first executable stmt in a block
        if (!(argc == 3 || argc == 5 || argc == 7))
            SyntaxError();
        ;
        fname = (char *)getFstring(argv[0]);

        // helper: check if this is a recognised COM port
        int is_comport = mem_equal((unsigned char *)fname, (unsigned char *)"COM1:", 5) || mem_equal((unsigned char *)fname, (unsigned char *)"COM2:", 5)
#ifdef USBKEYBOARD
                         || mem_equal((unsigned char *)fname, (unsigned char *)"COM3:", 5) || mem_equal((unsigned char *)fname, (unsigned char *)"COM4:", 5) || mem_equal((unsigned char *)fname, (unsigned char *)"COM5:", 5) || mem_equal((unsigned char *)fname, (unsigned char *)"COM6:", 5)
#endif
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
                         || mem_equal((unsigned char *)fname, (unsigned char *)"COM7:", 5) // Bluetooth serial device
#endif
            ;

        // check that it is a serial port that we are opening
        if (argc == 5 && !is_comport)
        {
            FileOpen(fname, (char *)argv[2], (char *)argv[4]);
            diskchecktimer = DISKCHECKRATE;
            return;
        }
        if (!is_comport)
            error("Invalid COM port");
        unsigned char *gp = checkstring(argv[2], (unsigned char *)"GPS");
        if (gp != NULL && *gp == 0) // the word GPS, not any name that starts with G (issue #107)
        {
            /* OPEN comspec AS GPS [, , monitor]: the time offset that came after GPS is removed (Peter, 10 December
               2026: "the offset parameter for the gps is removed and replaced by option timezone"). Its place is
               kept, so the monitor is where it was; a value there is an error that says what to use. */
            if (argc >= 5 && *argv[4])
                error("Time offset not allowed: use OPTION TIMEZONE");
            gpsmonitor = 0;
            if (argc == 7)
                gpsmonitor = getint(argv[6], 0, 1);
            // check that it is a serial port that we are opening
            SerialOpen((unsigned char *)fname);
            fnbr = FindFreeFileNbr();
            GPSfnbr = fnbr;
            FileTable[fnbr].com = fname[3] - '0';
            FileCharPos[fnbr] = 1;
            GPSchannel = fname[3] - '0'; // 1-2 = UART, 3-6 = USB CDC host, 7 = Bluetooth (is_comport already validated it)
            gpsbuf = gpsbuf1;
            gpscurrent = 0;
            gpscount = 0;
        }
        else
        {
            if (*argv[2] == '#')
                argv[2]++;
            fnbr = getint(argv[2], 1, MAXOPENFILES);
            if (FileTable[fnbr].com != 0)
                StandardError(31);
            SerialOpen((unsigned char *)fname);
            FileTable[fnbr].com = fname[3] - '0';
            FileCharPos[fnbr] = 1;
        }
    }
}

void fun_inputstr(void)
{
    int i, nbr, fnbr;
    getcsargs(&ep, 3);
    if (argc != 3)
        SyntaxError();
    ;
    sret = GetTempStrMemory(); // this will last for the life of the command
    nbr = getint(argv[0], 1, MAXSTRLEN);
    if (*argv[2] == '#')
        argv[2]++;
    fnbr = getinteger(argv[2]);
    targ = T_STR; // (after the arguments: a function in them, LEN in INPUT$(2 - LEN(a$), #0), sets its own type)
    if (fnbr == 0)
    { // accessing the console
        for (i = 1; i <= nbr && kbhitConsole(); i++)
            sret[i] = getConsole(); // get the char from the console input buffer and save in our returned string
    }
    else
    {
        if (fnbr < 1 || fnbr > MAXOPENFILES)
            StandardError(18);
        if (FileTable[fnbr].com == 0)
            StandardError(19);
        if (FileTable[fnbr].com > MAXCOMPORTS)
        {
            /* Whatever is waiting in the file's read buffer is copied in one piece; FileGetChar is called only
               when there is nothing there, which fills the buffer (and is all there is for a file on A: or one
               open for writing). */
            for (i = 1; i <= nbr;)
            {
                int n = FileGetBuffered(fnbr, (char *)&sret[i], nbr - i + 1);
                if (n)
                    i += n;
                else if (MMfeof(fnbr))
                    break;
                else
                    sret[i++] = FileGetChar(fnbr); // get the char from the SD card and save in our returned string
            }
            *sret = i - 1; // update the length of the string
            return;        // all done so skip the rest
        }
        for (i = 1; i <= nbr && SerialRxStatus(FileTable[fnbr].com); i++)
            sret[i] = SerialGetchar(FileTable[fnbr].com); // get the char from the serial input buffer and save in our returned string
    }
    *sret = i - 1;
}

void fun_eof(void)
{
    int fnbr;
    getcsargs(&ep, 1);
    if (argc == 0)
        SyntaxError();
    ;
    if (*argv[0] == '#')
        argv[0]++;
    fnbr = getinteger(argv[0]);
    iret = MMfeof(fnbr);
    targ = T_INT;
}

void cmd_flush(void)
{
    int fnbr;
    getcsargs(&cmdline, 1);
    if (*argv[0] == '#')
        argv[0]++;
    fnbr = getinteger(argv[0]);
    if (fnbr == 0) // accessing the console
        return;
    else
    {
        if (fnbr < 1 || fnbr > MAXOPENFILES)
            StandardError(18);
        if (FileTable[fnbr].com == 0)
            StandardError(19);
        if (FileTable[fnbr].com > MAXCOMPORTS)
        {
            if (filesource[fnbr] == FATFSFILE)
                f_sync(FileTable[fnbr].fptr);
            else
                lfs_file_sync(&lfs, FileTable[fnbr].lfsptr);
        }
        else
        {
            while (SerialTxStatus(FileTable[fnbr].com))
                CheckAbort(); // a Ctrl-C, from whichever console, ends the program at once and drops the rest
        }
    }
}
#define RoundUptoBlock(a) ((((uint64_t)a) + (uint64_t)(511)) & (uint64_t)(~(511))) // round up to the nearest whole integer

void fun_loc(void)
{
    int fnbr;
    getcsargs(&ep, 1);
    if (argc == 0)
        SyntaxError();
    ;
    if (*argv[0] == '#')
        argv[0]++;
    fnbr = getinteger(argv[0]);
    if (fnbr == 0) // accessing the console
        iret = kbhitConsole();
    else
    {
        if (fnbr < 1 || fnbr > MAXOPENFILES)
            StandardError(18);
        if (FileTable[fnbr].com == 0)
            StandardError(19);
        if (FileTable[fnbr].com > MAXCOMPORTS)
        {
            if (filesource[fnbr] == FLASHFILE)
                iret = lfs_file_tell(&lfs, FileTable[fnbr].lfsptr) + 1;
            else
            {
                /* LOC is one-based; filegetpos is zero-based and knows
                   about the read buffer, including the write case, where it
                   returns FatFS's own offset. */
                iret = filegetpos(fnbr) + 1;
            }
        }
        else
            iret = SerialRxStatus(FileTable[fnbr].com);
    }
    targ = T_INT;
}

void fun_lof(void)
{
    int fnbr;
    getcsargs(&ep, 1);
    if (argc == 0)
        SyntaxError();
    ;
    if (*argv[0] == '#')
        argv[0]++;
    fnbr = getinteger(argv[0]);
    if (fnbr == 0) // accessing the console
        iret = 0;
    else
    {
        if (fnbr < 1 || fnbr > MAXOPENFILES)
            StandardError(18);
        if (FileTable[fnbr].com == 0)
            StandardError(19);
        if (FileTable[fnbr].com > MAXCOMPORTS)
        {
            if (filesource[fnbr] == FATFSFILE)
            {
                f_sync(FileTable[fnbr].fptr);
                iret = f_size(FileTable[fnbr].fptr);
            }
            else
            {
                lfs_file_sync(&lfs, FileTable[fnbr].lfsptr);
                iret = FileTable[fnbr].lfsptr->ctz.size;
            }
        }
        else
            iret = (SerialTxBufferSize(FileTable[fnbr].com) - SerialTxStatus(FileTable[fnbr].com));
    }
    targ = T_INT;
}

/* EOF(, LOC( and LOF( are one function token, to free two of the one-byte function tokens (as the CMM2 did,
   15 Nov 2026): tokenise() writes them EOFLOCLOF(1, EOFLOCLOF(2, and EOFLOCLOF(3, before the file number, and LIST
   turns them back.  Each is limited by its file or serial port, so the selector costs nothing that shows. */
void fun_eofloclof(void)
{
    int which;
    skipspace(ep);
    which = *ep - '0';
    if (which < 1 || which > 3)
        SyntaxError();
    ep++;
    skipspace(ep);
    if (*ep != ',')
        SyntaxError();
    ep++;
    if (which == 1)
        fun_eof();
    else if (which == 2)
        fun_loc();
    else
        fun_lof();
}

void cmd_close(void)
{
    int i, fnbr;
    getcsargs(&cmdline, (MAX_ARG_COUNT * 2) - 1); // macro must be the first executable stmt in a block
    if ((argc & 0x01) == 0)
        SyntaxError();
    ;
    for (i = 0; i < argc; i += 2)
    {
        unsigned char *gp = checkstring(argv[i], (unsigned char *)"GPS");
        if (gp != NULL && *gp == 0) // the word GPS, not any name that starts with G (issue #107)
        {
            if (!GPSfnbr)
                error("Not open");
            SerialClose(FileTable[GPSfnbr].com);
            FileTable[GPSfnbr].com = 0;
            GPSfnbr = 0;
            GPSchannel = 0;
            GPSlatitude = 0;
            GPSlongitude = 0;
            GPSspeed = 0;
            GPSvalid = 0;
            GPStime[1] = '0';
            GPStime[2] = '0';
            GPStime[4] = '0';
            GPStime[5] = '0';
            GPStime[7] = '0';
            GPStime[8] = '0';
            GPSdate[1] = '0';
            GPSdate[2] = '0';
            GPSdate[4] = '0';
            GPSdate[5] = '0';
            GPSdate[9] = '0';
            GPSdate[10] = '0';
            GPStrack = 0;
            GPSdop = 0;
            GPSsatellites = 0;
            GPSaltitude = 0;
            GPSfix = 0;
            gpsmonitor = 0;
        }
        else
        {
            if (*argv[i] == '#')
                argv[i]++;
            fnbr = getint(argv[i], 1, MAXOPENFILES);
            if (FileTable[fnbr].com == 0)
                StandardError(19);
            while (SerialTxStatus(FileTable[fnbr].com)) // wait for anything in the buffer to be transmitted
                CheckAbort();                           // (a Ctrl-C, from whichever console, ends the program at once)
            if (FileTable[fnbr].com > MAXCOMPORTS)
            {
                FileClose(fnbr);
                diskchecktimer = DISKCHECKRATE;
            }
            else
                SerialClose(FileTable[fnbr].com);

            FileTable[fnbr].com = 0;
        }
    }
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void CheckSDCard(void)
{
    // Check SD card
    if (!(SDCardStat & STA_NOINIT))
    { // the card is supposed to be initialised - lets check
        char buff[4];
        if (disk_ioctl(0, MMC_GET_OCR, buff) != RES_OK)
        {
            BYTE s;
            s = SDCardStat;
            s |= (STA_NODISK | STA_NOINIT);
            SDCardStat = s;
            ShowCursor(false);
            if (!CurrentLinePtr)
                MMPrintString("Warning: SDcard Removed\r\n> ");
            if (FatFSFileSystem == 1)
                FatFSFileSystem = 0;
        }
    }
#if HAS_USB_MSC
    // Check USB drive
    if (!(USBDriveStat & STA_NOINIT))
    {
        if (!usb_msc_is_mounted())
        {
            BYTE s;
            s = USBDriveStat;
            s |= (STA_NODISK | STA_NOINIT);
            USBDriveStat = s;
            ShowCursor(false);
            if (!CurrentLinePtr)
                MMPrintString("Warning: USB Drive Removed\r\n> ");
            if (FatFSFileSystem == 2)
                FatFSFileSystem = 0;
        }
    }
#endif
    diskchecktimer = DISKCHECKRATE;
}
/* Pure refresh of the in-RAM Option struct from flash. This is on the
   boot-critical path (first thing main() does) so it deliberately contains
   NO runtime-state logic: if a runtime command (CPU SPEED, RESOLUTION) has
   moved the hardware away from the saved values, it is the CALLER's job to
   preserve that — the error routine uses ReloadOptionsKeepLive() below. */
void LoadOptions(void)
{
    int i = sizeof(struct option_s);
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
    /* Bond-store writes not yet saved (BTKeyboard.c) stay in RAM - btstack's
       TLV state refers to them. bt_tlv is the last member, so stop short. */
    extern volatile bool bt_tlv_dirty;
    if (bt_tlv_dirty)
        i = offsetof(struct option_s, bt_tlv);
#endif
    unsigned char *pp = (unsigned char *)flash_option_contents;
    unsigned char *qq = (unsigned char *)&Option;
    while (i--)
        *qq++ = *pp++;
    RGB121map[0] = BLACK;
    RGB121map[1] = BLUE;
    RGB121map[2] = MYRTLE;
    RGB121map[3] = COBALT;
    RGB121map[4] = MIDGREEN;
    RGB121map[5] = CERULEAN;
    RGB121map[6] = GREEN;
    RGB121map[7] = CYAN;
    RGB121map[8] = RED;
    RGB121map[9] = MAGENTA;
    RGB121map[10] = RUST;
    RGB121map[11] = FUCHSIA;
    RGB121map[12] = BROWN;
    RGB121map[13] = LILAC;
    RGB121map[14] = YELLOW;
    RGB121map[15] = WHITE;
    OptionVResreserved = Option.VRes_reserved;
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
    /* If the user issued KEYBOARD OFF at the prompt, the OSK is latched
       disabled and OptionVResreserved must stay zeroed even across the
       LoadOptions calls that fire from the error handler / soft reset
       paths — otherwise the strip silently re-appears mid-session. */
    if (OSK_IsUserDisabled())
        OptionVResreserved = 0;
#endif
}

/* Error-path reload of the Option struct. The error routine refreshes
   Option from flash to guarantee a clean, uncorrupted state — but unlike a
   boot, execution then CONTINUES on hardware that a runtime command may
   have reconfigured without persisting it. Blindly loading flash would
   leave Option describing a machine that no longer exists:
     - CPU speed: CPU SPEED (non-display builds) / the live RESOLUTION
       switch (full HDMI builds) reprogram PLL_SYS at runtime; the live
       speed is shadowed in LiveCPUSpeed, and every later UART-baud /
       SPI / PWM derivation reads Option.CPU_Speed.
     - Resolution (HDMI builds): RESOLUTION switches the core1 scanout
       without a reboot; the live value is shadowed in HDMIres. Reverting
       it corrupted the display, made a switch back a no-op, and (via the
       fields below) left the console geometry sized for the wrong screen.
       DefaultFont and the console Height/Width were re-derived from the
       live geometry by cmd_resolution / SetFont, so they are part of the
       same reality and are restored with it.
   So: snapshot the live reality, refresh everything from flash, then
   re-assert the reality. When no runtime change is in force the flash
   values ARE the reality and stand exactly as loaded. */
void ReloadOptionsKeepLive(void)
{
#ifdef HDMI
    int liveres = HDMIres;
    int liveDefaultFont = Option.DefaultFont;
    int liveHeight = Option.Height;
    int liveWidth = Option.Width;
#endif
#if PICOMITERP2350
    /* MODE 800 (SSD1963.c, cmd_mode) runs a buffered SSD1963 panel as its direct 800x480 type, with the touch
       calibration doubled, and saves neither. Loaded back, the firmware took the direct panel for the buffered one
       after any error: the buffered paths drawing on an 800x480 screen, MODE 400 refused as already in force. Kept
       while the saved type is still a buffered one (what MODE 800 was switched from). */
    int liveDisplay = Option.DISPLAY_TYPE;
    __typeof__(Option.TOUCH_XZERO) liveXZero = Option.TOUCH_XZERO;
    __typeof__(Option.TOUCH_YZERO) liveYZero = Option.TOUCH_YZERO;
    __typeof__(Option.TOUCH_XSCALE) liveXScale = Option.TOUCH_XSCALE;
    __typeof__(Option.TOUCH_YSCALE) liveYScale = Option.TOUCH_YSCALE;
#endif
    Core1Hold(); // (as in SaveOptions: core 1 must not draw by the saved DISPLAY_TYPE)
    LoadOptions();
#if PICOMITERP2350
    if (LiveDisplayType)
    {
        if (LiveDisplayType == liveDisplay && Option.DISPLAY_TYPE >= SSD1963_5_12BUFF)
        {
            Option.DISPLAY_TYPE = liveDisplay;
            Option.TOUCH_XZERO = liveXZero;
            Option.TOUCH_YZERO = liveYZero;
            Option.TOUCH_XSCALE = liveXScale;
            Option.TOUCH_YSCALE = liveYScale;
        }
        else
            LiveDisplayType = 0; // (the saved display has changed since)
    }
#endif
    Core1Release();
#ifdef HDMI
    if (liveres >= 0 && Option.Resolution != liveres)
    {
        Option.Resolution = liveres;
        Option.DefaultFont = liveDefaultFont;
        Option.Height = liveHeight;
        Option.Width = liveWidth;
    }
#endif
    if (LiveCPUSpeed)
        Option.CPU_Speed = LiveCPUSpeed;
}

void ResetOptions(bool startup)
{
    if (!startup)
    {
        disable_sd();
        disable_audio();
        disable_systemi2c();
        disable_systemspi();
    }
    memset((void *)&Option, 0, sizeof(struct option_s));
    Option.Magic = MagicKey;
    Option.Height = SCREENHEIGHT;
    Option.Width = SCREENWIDTH;
    Option.Tab = 2;
    Option.DefaultFont = 0x01;
    Option.BackLightLevel = 100;
    Option.Baudrate = CONSOLE_BAUDRATE;
    Option.PROG_FLASH_SIZE = MAX_PROG_SIZE;
    Option.ColourCode = 0x01;
    Option.RepeatStart = 600;
    Option.RepeatRate = 150;
    Option.version = hashversion();
#ifdef PICOMITEVGA
    Option.DISPLAY_CONSOLE = 1;
    Option.DISPLAY_TYPE = SCREENMODE1;
    //    Option.VGAFC = 0xFFFF;
    Option.X_TILE = 80;
    Option.Y_TILE = 40;
    Option.Resolution = R640x480f315;
    Option.CPU_Speed = CPUFreqs[Option.Resolution];
#ifdef USBKEYBOARD
#ifdef HDMI
    Option.HDMIclock = 2;
    Option.HDMId0 = 0;
    Option.HDMId1 = 6;
    Option.HDMId2 = 4;
#ifdef HDMICUTDOWN
    /* HDMIBTH/HDMIWEB factory default matches the full HDMI build:
       640x480 at 315 MHz (75 Hz). 1024x600 (252 MHz) and the other
       640x480 speeds are selected with OPTION RESOLUTION (saved) or the
       RESOLUTION command (live). Note R640x480x8 must NOT be used to
       index CPUFreqs[] — its enum value is past the end of that table. */
    Option.Resolution = R640x480x8;
    Option.CPU_Speed = Freq480P;
#endif
#endif
    Option.USBKeyboard = CONFIG_US;
#ifdef MURMULATOR_M2P2
    Option.SerialConsole = 0;
    Option.SerialTX = 0;
    Option.SerialRX = 0;
#else
    Option.SerialConsole = 2;
    Option.SerialTX = 11;
    Option.SerialRX = 12;
#endif
    Option.capslock = 0;
    Option.numlock = 1;
    Option.ColourCode = 1;
#else
#ifdef HDMI
    Option.HDMIclock = 2;
    Option.HDMId0 = 0;
    Option.HDMId1 = 6;
    Option.HDMId2 = 4;
#else
    Option.VGA_HSYNC = 21;
    Option.VGA_BLUE = 24;
#endif
    Option.KEYBOARD_CLOCK = KEYBOARDCLOCK;
    Option.KEYBOARD_DATA = KEYBOARDDATA;
    Option.KeyboardConfig = CONFIG_US;
#endif
#else
    Option.CPU_Speed = FreqDefault;
#ifdef USBKEYBOARD
    Option.USBKeyboard = CONFIG_US;
    Option.RepeatStart = 600;
    Option.RepeatRate = 150;
    Option.SerialConsole = 2;
    Option.SerialTX = 11;
    Option.SerialRX = 12;
    Option.capslock = 0;
    Option.numlock = 1;
    Option.ColourCode = 1;
#else
    Option.KeyboardConfig = NO_KEYBOARD;
    Option.SSD_RESET = -1;
#endif
#endif
#ifdef PICOMITEWEB
    Option.ServerResponceTime = 5000;
#endif
#ifdef PICOMITEBT
    /* PICOMITEBT is headless — no display, no keyboard, no SD by
       default. GP25 is the wireless CS pin and can't be used as the
       heartbeat GPIO; the BT build blinks the CYW43's onboard LED via
       bt_console_poll() instead, so disable the regular heartbeat.
       Force CPU_Speed to 200 MHz on reset — anything lower destabilises
       BLE under sustained traffic (matches MIN_CPU in configuration.h). */
    Option.NoHeartbeat = 1;
    /* Console over BT (it replaces CDC), with a serial backup on GP8/GP9
       (UART1, COM2): SerialConsole 6 = COM2, BOTH. The build has no USB, so
       without it a board whose Bluetooth link can't be used has no console. */
    Option.SerialConsole = 6;
    Option.SerialTX = 11; // GP8
    Option.SerialRX = 12; // GP9
    Option.CPU_Speed = 200000;
#endif
#ifdef PICOMITEBTH
    /* PICOMITEBTH keeps the USB CDC console but the keyboard input
       source is a BLE HID device (BTKeyboard.c). The PS/2 keyboard
       path is disabled at compile time (see PicoMite.c) and via the
       OPTION KEYBOARD command (see MM_Misc.c), so Option.KeyboardConfig
       stays at NO_KEYBOARD from the !USBKEYBOARD branch above. The
       BLE-side layout is selected via Option.USBKeyboard, same field
       the USB-host build uses — defaulting to US matches the existing
       USB-host defaults. RepeatStart/RepeatRate were already set at
       the top of ResetOptions, so we don't re-set them here. Heartbeat:
       GP25 (pseudo-pin 43) is the wireless CS line and is marked UNUSED
       in PinDef, so CheckPin() skips both the regular GPIO heartbeat
       (External.c) and its IRQ toggle (PicoMite.c) regardless of the
       NoHeartbeat flag. That leaves NoHeartbeat free to gate ONLY the
       CYW43 on-module LED that bt_keyboard_poll() blinks — so default it
       ON (NoHeartbeat=0, like WEB) and let OPTION HEARTBEAT OFF darken
       it. Same 200 MHz CPU floor as PICOMITEBT (matches MIN_CPU). */
    Option.USBKeyboard = CONFIG_US;
    Option.capslock = 0;
    Option.numlock = 1;
    Option.NoHeartbeat = 0;
    Option.CPU_Speed = 200000;
#endif
#ifdef PICOMITEHDMIBTH
    /* HDMIBTH: same BTKeyboard heartbeat path as PICOMITEBTH — GP25 is
       the CYW43 CS line, marked UNUSED in PinDef, so the regular GPIO
       heartbeat is skipped by CheckPin() irrespective of NoHeartbeat.
       NoHeartbeat therefore only gates the CYW43 on-module LED that
       bt_keyboard_poll() blinks; default it ON so the LED works out of
       the box (OPTION HEARTBEAT OFF still darkens it). CPU_Speed default
       (FreqX = 250 MHz) is set elsewhere in the HDMIBTH branch. */
    Option.NoHeartbeat = 0;
#endif
#if defined(PICOMITEBT) || defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
    /* btstack TLV uses flash-erase-state semantics (0xFF = empty).
       The ResetOptions caller zeroed the whole Option struct, so the
       TLV banks look like garbage; init to 0xFF so btstack treats
       them as fresh on first boot. */
    memset(Option.bt_tlv, 0xFF, sizeof(Option.bt_tlv));
#endif
    Option.AUDIO_SLICE = 99;
    Option.SDspeed = 12;
    Option.DISPLAY_ORIENTATION = DISPLAY_LANDSCAPE;
    Option.DefaultFont = 0x01;
    Option.DefaultFC = WHITE;
    Option.DefaultBC = BLACK;
    Option.LCDVOP = 0xB1;
    Option.INT1pin = 9;
    Option.INT2pin = 10;
    Option.INT3pin = 11;
    Option.INT4pin = 12;
#ifndef PICOMITEVGA
    Option.TOUCH_XSCALE = 1.0f;
    Option.TOUCH_YSCALE = 1.0f;
#endif
    Option.numlock = 1;
    Option.repeat = 0b101100;
    Option.VGA_HSYNC = 21;
    Option.VGA_BLUE = 24;
#if defined(CYW43_ON_BOARD)
    /* CYW43 builds: the heartbeat LED is on the wireless chip, there is
       no GPIO heartbeat, so don't default to GP25 — a non-zero pin here
       makes OPTION LIST report a phantom HEARTBEAT PIN. The boot-time
       options-validity check in main() exempts these builds from the
       heartbeatpin==0 test. */
    Option.heartbeatpin = 0;
#else
    Option.heartbeatpin = 43;
#endif
#ifdef rp2350
    if (!rp2350a)
    {
#if !defined(PICOMITEWEB) && !defined(PICOMITEBTH) && !defined(PICOMITEHDMIBTH)
        /* RP2350-B (QFN-80) is the PGA2350 / Pico Plus 2 package which
           has no on-board GPIO LED, so the regular gpio heartbeat is
           suppressed. PICOMITEWEB drives the LED via cyw43_arch and
           keeps NoHeartbeat=0 so WebHeartbeat (from routinechecks) runs. The BT
           hosts (PICOMITEBTH / PICOMITEHDMIBTH) are likewise excluded:
           they keep NoHeartbeat at its 0 default so bt_keyboard_poll()
           blinks the CYW43 on-module LED (the GPIO heartbeat is already
           suppressed by GP25 being UNUSED in PinDef, not by this flag). */
        Option.NoHeartbeat = 1;
#endif
        Option.AllPins = 1;
    }
#endif
#ifdef MURMULATOR_M2P2
    /* M2P2 common board wiring, used on a fresh options sector or OPTION RESET. */
    strcpy((char *)Option.platform, "Murmulator 2");
#ifndef MURMULATOR_M2P2_VGA
    Option.HDMIclock = 1;
    Option.HDMId0 = 3;
    Option.HDMId1 = 5;
    Option.HDMId2 = 7;
#else
    Option.VGA_HSYNC = PINMAP[18]; /* GP19 is VSYNC */
#ifdef MURMULATOR_M2P2_VGA222
    Option.VGA_BLUE = PINMAP[12];  /* RGB121 framebuffer -> RGB222 GP12..17 */
#else
    Option.VGA_BLUE = PINMAP[13];  /* Direct RGB121: GP13..16 */
#endif
#endif
    Option.KEYBOARD_CLOCK = PINMAP[2];
    Option.KEYBOARD_DATA = PINMAP[3];
    Option.KeyboardConfig = CONFIG_US;
    Option.MOUSE_CLOCK = PINMAP[0];
    Option.MOUSE_DATA = PINMAP[1];
    Option.SD_CS = PINMAP[5];
    Option.SD_CLK_PIN = PINMAP[6];
    Option.SD_MOSI_PIN = PINMAP[7];
    Option.SD_MISO_PIN = PINMAP[4];
    Option.AUDIO_L = PINMAP[10];
    Option.AUDIO_R = PINMAP[11];
    Option.AUDIO_SLICE = 5; /* GP10/GP11: PWM slice 5 */
    Option.PSRAM_CS_PIN = PINMAP[rp2350a ? 8 : 47];
    Option.ColourCode = 1;
    Option.NoHeartbeat = 1;
#endif
#ifdef MURMULATOR_M2P1
    /* M2P1 VGA: 4-bit RGB121 framebuffer, expanded to six physical
       RGB222 outputs on GP12..17. GP18/GP19 provide HSYNC/VSYNC. */
    strcpy((char *)Option.platform, "Murmulator 2");
    Option.VGA_HSYNC = PINMAP[18]; /* VSYNC uses GP19 */
    Option.VGA_BLUE = PINMAP[12];  /* RGB222 PIO output uses GP12..17 */
    Option.KEYBOARD_CLOCK = PINMAP[2];
    Option.KEYBOARD_DATA = PINMAP[3];
    Option.KeyboardConfig = CONFIG_US;
    Option.MOUSE_CLOCK = PINMAP[0];
    Option.MOUSE_DATA = PINMAP[1];
    Option.SD_CS = PINMAP[5];
    Option.SD_CLK_PIN = PINMAP[6];
    Option.SD_MOSI_PIN = PINMAP[7];
    Option.SD_MISO_PIN = PINMAP[4];
    Option.AUDIO_L = PINMAP[10];
    Option.AUDIO_R = PINMAP[11];
    Option.AUDIO_SLICE = 5; /* GP10/GP11: PWM slice 5 */
    Option.ColourCode = 1;
    Option.NoHeartbeat = 1;
#endif
#if defined(PM_PIO_HDMI_Z0)
    /* Waveshare PiZero: on-board DVI and microSD.
       Native USB host for keyboard/mouse; external PWM follows the Z0 convention. */
#ifdef PM_PIO_HDMI_Z0P1
    strcpy((char *)Option.platform, "RP2040-PiZero");
    Option.AllPins = 1; /* no Pico SMPS/VBUS/VSYS GPIO assignments */
    Option.heartbeatpin = 0; /* GP25 is a TMDS pin, not a user LED */
#else
    strcpy((char *)Option.platform, "RP2350-PiZero");
#endif
    Option.VGA_HSYNC = PINMAP[PM_PIO_HDMI_CLOCK_GPIO];
    Option.VGA_BLUE = PINMAP[PM_PIO_HDMI_DATA_GPIO]; /* lowest data pair, red here */
    Option.Resolution = R640x480f252;
    Option.CPU_Speed = PM_PIO_HDMI_DEFAULT_SPEED;
    Option.USBKeyboard = CONFIG_US;
    Option.KEYBOARD_CLOCK = 0;
    Option.KEYBOARD_DATA = 0;
    Option.KeyboardConfig = NO_KEYBOARD;
    Option.MOUSE_CLOCK = 0;
    Option.MOUSE_DATA = 0;
#ifdef PM_PIO_HDMI_Z0P1
    Option.SD_CS = PINMAP[21];
    Option.SD_CLK_PIN = PINMAP[18];
    Option.SD_MOSI_PIN = PINMAP[19];
    Option.SD_MISO_PIN = PINMAP[20];
#else
    Option.SD_CS = PINMAP[43];
    Option.SD_CLK_PIN = PINMAP[30];
    Option.SD_MOSI_PIN = PINMAP[31];
    Option.SD_MISO_PIN = PINMAP[40];
    Option.PSRAM_CS_PIN = PINMAP[47];
#endif
    Option.AUDIO_L = PINMAP[10];
    Option.AUDIO_R = PINMAP[11];
    Option.AUDIO_SLICE = 5;
    Option.ColourCode = 1;
    Option.NoHeartbeat = 1;
#elif defined(MURMULATOR_M1P1) || defined(MURMULATOR_M1P2)
    /* Murmulator 1.x factory wiring: RGB222 on GP6..11, HSYNC GP12, VSYNC
       GP13, PS/2 keyboard GP0 (clock) / GP1 (data), SD card on SPI0 GP2..5,
       PWM audio GP26 / GP27; the M1 has no PS/2 mouse port. */
    strcpy((char *)Option.platform, "Murmulator 1");
#ifdef PM_PIO_HDMI
    Option.VGA_HSYNC = PINMAP[PM_PIO_HDMI_CLOCK_GPIO];
    Option.VGA_BLUE = PINMAP[PM_PIO_HDMI_DATA_GPIO];
    Option.Resolution = R640x480f252;
    Option.CPU_Speed = PM_PIO_HDMI_DEFAULT_SPEED;
#else
    Option.VGA_HSYNC = PINMAP[12]; /* VSYNC uses GP13 */
    Option.VGA_BLUE = PINMAP[6];   /* RGB222 PIO output uses GP6..11 */
#endif
    Option.KEYBOARD_CLOCK = PINMAP[0];
    Option.KEYBOARD_DATA = PINMAP[1];
    Option.KeyboardConfig = CONFIG_US;
    Option.SD_CS = PINMAP[5];
    Option.SD_CLK_PIN = PINMAP[2];
    Option.SD_MOSI_PIN = PINMAP[3];
    Option.SD_MISO_PIN = PINMAP[4];
    Option.AUDIO_L = PINMAP[26];
    Option.AUDIO_R = PINMAP[27];
    Option.AUDIO_SLICE = 5; /* GP26/GP27: PWM slice 5 */
#ifdef MURMULATOR_M1P2
    Option.PSRAM_CS_PIN = PINMAP[rp2350a ? 19 : 47];
#endif
    Option.ColourCode = 1;
    Option.NoHeartbeat = 1;
#endif

    if (!SuppressOptionFlash)
    {
        /* The default-builder (BuildDefaultOptions) drives ResetOptions purely to
           populate a scratch copy of the defaults in RAM; it must not touch the SPI
           flash (read its size or commit via SaveOptions) nor stall for 250 ms. */
        Option.FlashSize = FlashSizeDetect();
        SaveOptions();
        uSec(250000);
    }
}

/* Populate *dst with the factory defaults for THIS build, without disturbing the
   live configuration or touching flash. ResetOptions writes the defaults into the
   global Option as a long series of field assignments, so we snapshot the live
   Option, let ResetOptions (with the flash tail suppressed) overwrite it with
   defaults, copy those out, then put the live config back. This keeps a SINGLE
   source of truth for the per-build defaults (ResetOptions) shared with the
   OPTION DISK SAVE/LOAD diff/overlay mechanism. FlashSize is hardware-derived, so
   carry the live value across to stop it being seen as a "changed" field. */
void BuildDefaultOptions(struct option_s *dst)
{
    struct option_s *live = (struct option_s *)GetMemory(sizeof(struct option_s));
    memcpy(live, &Option, sizeof(struct option_s));
    SuppressOptionFlash = true;
    ResetOptions(true); // startup=true -> skips the disable_* hardware teardown too
    SuppressOptionFlash = false;
    Option.FlashSize = live->FlashSize;
    memcpy(dst, &Option, sizeof(struct option_s));
    memcpy(&Option, live, sizeof(struct option_s));
    FreeMemory((void *)live);
}

void ResetAllFlash(void)
{
    pm_resident_before_library_write();
    ResetOptions(true);
    ClearSavedVars();
    disable_interrupts_pico();
    for (int i = 0; i < MAXFLASHSLOTS + 1; i++)
    {
        uint32_t j = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + (i * MAX_PROG_SIZE);
        safe_flash_range_erase(j, MAX_PROG_SIZE);
    }
    enable_interrupts_pico();
    FlashWriteInit(PROGRAM_FLASH);
    safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
    FlashWriteByte(0);
    FlashWriteByte(0);
    FlashWriteByte(0); // terminate the program in flash
    FlashWriteClose();
}
void FlashWriteInit(int region)
{
    if (region == LIBRARY_FLASH || region == MAXFLASHSLOTS)
        pm_resident_before_library_write();
    for (int i = 0; i < 64; i++)
        MemWord.i32[i] = 0xFFFFFFFF;
    mi8p = 0;
    if (region == PROGRAM_FLASH)
        realflashpointer = (uint32_t)PROGSTART;
    else if (region == SAVED_VARS_FLASH)
        realflashpointer = (uint32_t)(FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE);
    else if (region == LIBRARY_FLASH)
        realflashpointer = (uint32_t)(PROGSTART - MAX_PROG_SIZE); // i.e the last slot
    else
        realflashpointer = (uint32_t)PROGSTART - MAX_PROG_SIZE * (MAXFLASHSLOTS - region + 1);
    disable_interrupts_pico();
}
void FlashWriteBlock(void)
{
    int i;
    uint32_t address = realflashpointer - 256;
    //    if(address % 32)error("Memory write address");
    safe_flash_range_program((const uint32_t)address, (const uint8_t *)&MemWord.i64[0], 256);
    for (i = 0; i < 64; i++)
        MemWord.i32[i] = 0xFFFFFFFF;
}
void FlashWriteByte(unsigned char b)
{
    realflashpointer++;
    MemWord.i8[mi8p] = b;
    mi8p++;
    mi8p %= 256;
    if (mi8p == 0)
    {
        FlashWriteBlock();
    }
}
void FlashWriteWord(unsigned int i)
{
    FlashWriteByte(i & 0xFF);
    FlashWriteByte((i >> 8) & 0xFF);
    FlashWriteByte((i >> 16) & 0xFF);
    FlashWriteByte((i >> 24) & 0xFF);
}
// Set the pointer to a specific address
void FlashSetAddress(int address)
{
    realflashpointer = (uint32_t)PROGSTART + address;
}

void FlashWriteAlignWord(void)
{
    while ((mi8p % 4) != 0)
    {
        FlashWriteByte(0x0);
    }
    FlashWriteWord(0xFFFFFFFF);
}

void FlashWriteAlign(void)
{
    while (mi8p != 0)
    {
        FlashWriteByte(0x0);
    }
    FlashWriteWord(0xFFFFFFFF);
}
void FlashWriteClose(void)
{
    while (mi8p != 0)
    {
        FlashWriteByte(0xff);
    }
    enable_interrupts_pico();
}
/*  @endcond */

/*******************************************************************************************************************
 The variables are stored in a reserved flash area (which in total is 2K).
 The first few bytes are used for the options. So we must save the options in RAM before we erase, then write the
 options back.  The variables saved by this command are then written to flash starting just after the options.
********************************************************************************************************************/
void MIPS16 cmd_var(void)
{
    unsigned char *p, *buf, *bufp, *varp, *vdata, lastc;
    int i, j, nbr = 1, nbr2 = 1, array, type, SaveDefaultType;
    int VarList[MAX_ARG_COUNT];
    unsigned char *VarDataList[MAX_ARG_COUNT];
    if ((p = checkstring(cmdline, (unsigned char *)"CLEAR")))
    {
        checkend(p);
        ClearSavedVars();
        return;
    }
    if ((p = checkstring(cmdline, (unsigned char *)"RESTORE")))
    {
        char b[MAXVARLEN + 3];
        checkend(p);
        //        SavedVarsFlash = (char*)FLASH_SAVED_VAR_ADDR;      // point to where the variables were saved
        if (*SavedVarsFlash == 0xFF)
            return;                             // zero in this location means that nothing has ever been saved
        SaveDefaultType = DefaultType;          // save the default type
        bufp = (unsigned char *)SavedVarsFlash; // point to where the variables were saved
        while (*bufp != 0xff)
        {                   // 0xff is the end of the variable list
            type = *bufp++; // get the variable type
            array = type & 0x80;
            type &= 0x7f;                 // set array to true if it is an array
            DefaultType = TypeMask(type); // and set the default type to this
            if (array)
            {
                strcpy(b, (const char *)bufp);
                strcat(b, "()");
                vdata = findvar((unsigned char *)b, type | V_EMPTY_OK | V_NOFIND_ERR); // find an array
            }
            else
                vdata = findvar(bufp, type | V_FIND); // find or create a non arrayed variable
            if (TypeMask(VREC(g_VarIndex)->type) != TypeMask(type))
                error("$ type conflict", bufp);
            if (VREC(g_VarIndex)->type & T_CONST)
                error("$ is a constant", bufp);
            bufp += strlen((char *)bufp) + 1; // step over the name and the terminating zero byte
            if (array)
            { // an array has the data size in the next two bytes
                nbr = *bufp++;
                nbr |= (*bufp++) << 8;
                nbr |= (*bufp++) << 16;
                nbr |= (*bufp++) << 24;
                nbr2 = 1;
                for (j = 0; !DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), j)) && j < MAXDIM; j++)
                    nbr2 *= DimElements(RAW_DIM((*VREC(g_VarIndex)), j));
                if (type & T_STR)
                    nbr2 *= VREC(g_VarIndex)->size + 1;
                if (type & T_NBR)
                    nbr2 *= sizeof(MMFLOAT);
                if (type & T_INT)
                    nbr2 *= sizeof(long long int);
                if (nbr2 != nbr)
                    StandardError(17);
            }
            else
            {
                if (type & T_STR)
                    nbr = *bufp + 1;
                if (type & T_NBR)
                    nbr = sizeof(MMFLOAT);
                if (type & T_INT)
                    nbr = sizeof(long long int);
            }
            while (nbr--)
                *vdata++ = *bufp++; // copy the data
        }
        DefaultType = SaveDefaultType;
        return;
    }

    if ((p = checkstring(cmdline, (unsigned char *)"SAVE")))
    {
        getcsargs(&p, (MAX_ARG_COUNT * 2) - 1); // macro must be the first executable stmt in a block
        if (argc && (argc & 0x01) == 0)
            SyntaxError();

        // befor we start, run through the arguments checking for errors
        // before we start, run through the arguments checking for errors
        for (i = 0; i < argc; i += 2)
        {
            checkend(skipvar(argv[i], false));
            VarDataList[i / 2] = findvar(argv[i], V_NOFIND_ERR | V_EMPTY_OK);
            VarList[i / 2] = g_VarIndex;
            if ((VREC(g_VarIndex)->type & (T_CONST | T_PTR)) || VREC(g_VarIndex)->level != 0)
                StandardError(6);
            p = &argv[i][strlen((char *)argv[i]) - 1]; // pointer to the last char
            if (*p == ')')
            { // strip off any empty brackets which indicate an array
                p--;
                if (*p == ' ')
                    p--;
                if (*p == '(')
                    *p = 0;
                else
                    StandardError(6);
            }
        }
        // load the current variable save table into RAM
        // while doing this skip any variables that are in the argument list for this save
        bufp = buf = GetTempMemory(SAVEDVARS_FLASH_SIZE); // build the saved variable table in RAM
                                                          //        SavedVarsFlash = (char*)FLASH_SAVED_VAR_ADDR;      // point to where the variables were saved
        varp = (unsigned char *)SavedVarsFlash;           // point to where the variables were saved
        while (*varp != 0 && *varp != 0xff)
        {                   // 0xff is the end of the variable list, SavedVarsFlash[4] = 0 means that the flash has never been written to
            type = *varp++; // get the variable type
            array = type & 0x80;
            type &= 0x7f; // set array to true if it is an array
            vdata = varp; // save a pointer to the name
            while (*varp)
                varp++; // skip the name
            varp++;     // and the terminating zero byte
            if (array)
            { // an array has the data size in the next two bytes
                nbr = (varp[0] | (varp[1] << 8) | (varp[2] << 16) | (varp[3] << 24)) + 4;
            }
            else
            {
                if (type & T_STR)
                    nbr = *varp + 1;
                if (type & T_NBR)
                    nbr = sizeof(MMFLOAT);
                if (type & T_INT)
                    nbr = sizeof(long long int);
            }
            for (i = 0; i < argc; i += 2)
            {                                              // scan the argument list
                p = &argv[i][strlen((char *)argv[i]) - 1]; // pointer to the last char
                lastc = *p;                                // get the last char
                if (lastc <= '%')
                    *p = 0; // remove the type suffix for the compare
                if (strncasecmp((char *)vdata, (char *)argv[i], MAXVARLEN) == 0)
                { // does the entry have the same name?
                    while (nbr--)
                        varp++; // found matching variable, skip over the entry in flash (ie, do not copy to RAM)
                    i = 9999;   // force the termination of the for loop
                }
                *p = lastc; // restore the type suffix
            }
            // finished scanning the argument list, did we find a matching variable?
            // if not, copy this entry to RAM
            if (i < 9999)
            {
                *bufp++ = type | array;
                while (*vdata)
                    *bufp++ = *vdata++; // copy the name
                *bufp++ = *vdata++;     // and the terminating zero byte
                while (nbr--)
                    *bufp++ = *varp++; // copy the data
            }
        }

        // initialise for writing to the flash
        ClearSavedVars();
        FlashWriteInit(SAVED_VARS_FLASH);
        // now write the variables in RAM recovered from the var save list
        while (buf < bufp)
        {
            FlashWriteByte(*buf++);
        }
        // now save the variables listed in this invocation of VAR SAVE
        for (i = 0; i < argc; i += 2)
        {
            g_VarIndex = VarList[i / 2];                     // previously saved index to the variable
            vdata = VarDataList[i / 2];                      // pointer to the variable's data
            type = TypeMask(VREC(g_VarIndex)->type);      // get the variable's type
            type |= (VREC(g_VarIndex)->type & T_IMPLIED); // set the implied flag
            array = DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0));

            nbr = 1; // number of elements to save
            if (array)
            { // if this is an array calculate the number of elements
                for (j = 0; !DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), j)) && j < MAXDIM; j++)
                    nbr *= DimElements(RAW_DIM((*VREC(g_VarIndex)), j));
                type |= 0x80; // an array has the top bit set
            }

            if (type & T_STR)
            {
                if (array)
                    nbr *= (VREC(g_VarIndex)->size + 1);
                else
                    nbr = *vdata + 1; // for a simple string variable just save the string
            }
            if (type & T_NBR)
                nbr *= sizeof(MMFLOAT);
            if (type & T_INT)
                nbr *= sizeof(long long int);
            if ((uint32_t)realflashpointer + XIP_BASE - (uint32_t)SavedVarsFlash + 36 + nbr > SAVEDVARS_FLASH_SIZE)
            {
                FlashWriteClose();
                StandardError(29);
            }
            FlashWriteByte(type); // save its type
            for (j = 0, p = VREC(g_VarIndex)->name; *p && j < MAXVARLEN; p++, j++)
                FlashWriteByte(*p); // save the name
            FlashWriteByte(0);      // terminate the name
            if (array)
            { // if it is an array save the number of data bytes
                FlashWriteByte(nbr);
                FlashWriteByte(nbr >> 8);
                FlashWriteByte(nbr >> 16);
                FlashWriteByte(nbr >> 24);
            }
            while (nbr--)
                FlashWriteByte(*vdata++); // write the data
        }
        FlashWriteClose();
        return;
    }
    StandardError(36);
}
/*
 * @cond
 * The following section will be excluded from the documentation.
 */

void ClearSavedVars(void)
{
    uSec(250000);
    disable_interrupts_pico();
    safe_flash_range_erase(FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE, SAVEDVARS_FLASH_SIZE);
    enable_interrupts_pico();
    uSec(10000);
}
unsigned short hashversion(void)
{
    uint32_t hash = FNV_offset_basis;
    char build[20] = {0};
    strcpy(build, VERSION);
    char *p = build;
    do
    {
        hash ^= *p++;
        hash *= FNV_prime;
    } while (*p);
    return (unsigned short)hash;
}
void SaveOptions(void)
{
    Option.version = hashversion();
#if PICOMITERP2350
    /* MODE 800 (SSD1963.c, cmd_mode) is not a saved setting. While it is in force the display type saved stays the
       buffered one it was switched from, and the touch calibration is saved at that one's scale (MODE 800 doubles
       it). Saved as they stood, an OPTION typed in MODE 800 left the board starting on the direct driver with touch
       out by two and MODE 400 refused ("Default display type must be buffered"), and a GUI CALIBRATE there was saved
       at the 800x480 scale. The saved type is read before the erase. */
    int mode800 = 0, liveType = Option.DISPLAY_TYPE;
    int savedType = ((const struct option_s *)flash_option_contents)->DISPLAY_TYPE;
    __typeof__(Option.TOUCH_XSCALE) liveXScale = Option.TOUCH_XSCALE;
    __typeof__(Option.TOUCH_YSCALE) liveYScale = Option.TOUCH_YSCALE;
    if (LiveDisplayType)
    {
        if (liveType == LiveDisplayType && savedType >= SSD1963_5_12BUFF)
            mode800 = 1;
        else
            LiveDisplayType = 0; // (a display set up since MODE 800: saved as it is)
    }
#endif
    /* The flash is written only when the record differs from what is saved (the clock in UTC plan, D8: OPTION
       TIMEZONE is allowed in a program, and one that gives the same zone at every start then costs nothing: no erase,
       no 160 ms with the board stopped). What is compared is the record as it would be written: with the version's
       hash, above, and MODE 800's substitution. */
    {
        Core1Hold(); // (core 1's drawing reads Option.DISPLAY_TYPE: a merge in MODE 800 took the panel for the
                     // buffered one while the substitution was in Option, and the board hung, its options lost)
        disable_interrupts_pico();
#if PICOMITERP2350
        if (mode800)
        {
            Option.DISPLAY_TYPE = savedType;
            Option.TOUCH_XSCALE = liveXScale / 2;
            Option.TOUCH_YSCALE = liveYScale / 2;
        }
#endif
        int same = memcmp(&Option, flash_option_contents, sizeof(struct option_s)) == 0;
#if PICOMITERP2350
        if (mode800)
        {
            Option.DISPLAY_TYPE = liveType;
            Option.TOUCH_XSCALE = liveXScale;
            Option.TOUCH_YSCALE = liveYScale;
        }
#endif
        enable_interrupts_pico();
        Core1Release();
        if (same)
            return;
    }
    busy_wait_us(100000); // (not uSec, which polls the network on the WiFi builds: SaveOptions runs from the fault
                          // handler too, and a fault raised in lwIP went back into it from here)
    disable_interrupts_pico();
    safe_flash_range_erase(FLASH_TARGET_OFFSET, FLASH_ERASE_SIZE);
    enable_interrupts_pico();
    // busy_wait_us, not uSec: on the WiFi and Bluetooth builds uSec polls the network, and an error raised there,
    // between the erase and the program, left the options sector erased: every option lost at the next start
    // (issue #172). Interrupts are still taken in the wait.
    busy_wait_us(10000);
    Core1Hold();
    disable_interrupts_pico();
#if PICOMITERP2350
    if (mode800) // (the saved form put in Option only while nothing else runs to read it as the live one: above)
    {
        Option.DISPLAY_TYPE = savedType;
        Option.TOUCH_XSCALE = liveXScale / 2;
        Option.TOUCH_YSCALE = liveYScale / 2;
    }
#endif
    safe_flash_range_program(FLASH_TARGET_OFFSET, (const uint8_t *)&Option, sizeof(struct option_s));
#if PICOMITERP2350
    if (mode800)
    {
        Option.DISPLAY_TYPE = liveType;
        Option.TOUCH_XSCALE = liveXScale;
        Option.TOUCH_YSCALE = liveYScale;
    }
#endif
    enable_interrupts_pico();
    Core1Release();
}

/* Run fn(arg) with a file error left in MM.ERRNO and MM.ERRMSG$ rather than
   thrown (as OPTION FILE ERROR CONTINUE leaves it), and any other error - an
   SD card not configured, no memory - caught on the ON ERROR SKIP path. For
   work done inside the full screen editor or the file manager, or by Print
   Screen, where error() would end it and lose its text or its screen. A file
   left open by an error is closed. True when fn returned true and nothing went
   wrong; otherwise MMErrMsg says what (when anything was recorded). */
bool FileTry(bool (*fn)(void *), void *arg)
{
    jmp_buf errnext;
    bool wasopen[MAXOPENFILES + 1];
    int skip = OptionErrorSkip, abort = OptionFileErrorAbort;
    int fs = FatFSFileSystem, fssave = FatFSFileSystemSave;
    volatile bool ok = false;
    for (int i = 1; i <= MAXOPENFILES; i++)
        wasopen[i] = FileTable[i].com != 0;
    memcpy(errnext, ErrNext, sizeof(jmp_buf));
    MMerrno = 0;
    *MMErrMsg = 0;
    OptionFileErrorAbort = 0;
    OptionErrorSkip = 1;
    if (setjmp(ErrNext) == 0)
        ok = fn(arg) && MMerrno == 0;
    for (int i = 1; i <= MAXOPENFILES; i++)
        if (!wasopen[i] && FileTable[i].com != 0)
            ForceFileClose(i);
    memcpy(ErrNext, errnext, sizeof(jmp_buf));
    OptionErrorSkip = skip;
    OptionFileErrorAbort = abort;
    FatFSFileSystem = fs;
    FatFSFileSystemSave = fssave;
    return ok;
}

/* NAME (RENAME) - or, with to NULL, KILL (FileDelete) - for C code, on the
   drive the names give (from and to on the same one). Errors as the
   commands': thrown, or in MM.ERRNO under FileTry. */
void FileRename(char *from, char *to)
{
    char qold[FF_MAX_LFN] = {0}, qnew[FF_MAX_LFN] = {0};
    int fs = FatFSFileSystem, waste = 0, t;
    if (to)
    {
        drivecheck(to, &waste);
        getfullfilename(to + waste, qnew);
        waste = 0;
    }
    t = drivecheck(from, &waste);
    getfullfilename(from + waste, qold);
    FatFSFileSystem = t - 1;
    if (FatFSFileSystem == 0)
    {
        FSerror = to ? lfs_rename(&lfs, qold, qnew) : lfs_remove(&lfs, qold);
        ErrorCheck(0);
    }
    else if (InitSDCard())
    {
        FSerror = to ? f_rename(qold, qnew) : f_unlink(qold);
        ErrorCheck(0);
    }
    FatFSFileSystem = fs;
}

/* Print Screen: the key's code, 0x9D (KeyboardMap.c gives it to the Print
   Screen key, and a serial terminal can send the byte), saves the display at
   the command prompt, in the editor and in the file manager, as the CMM2 does:
   SCREEN_yyyymmdd_hhmmss.BMP, from the date and time, in the root of the SD
   card when one is configured and otherwise of A:, written by SAVE IMAGE - so
   only on a display SAVE IMAGE can read; .PNG by SAVE PNG under OPTION
   PRINTSCREEN FORMAT PNG (RP2350). The name is not searched for (that
   was up to 1000 file lookups before the save began): a name already taken,
   by two saves in one second or a clock set back (without an RTC it starts
   again at every boot), gets _1, _2 ... rather than being overwritten. It
   prints nothing, and an error (no card, no room, no memory) is caught by
   FileTry, so the editor and the file manager keep their screens and their
   text. Not in the PicoMiteRP2040MIN (no room: ScreenShot() is nothing there,
   FileIO.h). */
#ifndef PICOMITEMIN
static char screenshot_cmd[48];
static bool ScreenShotSave(void *arg)
{
    char name[40];
    int year, month, day, hour, minute, second, len, n;
    (void)arg;
#ifdef rp2350
    bool png = Option.PrintScreenFormat == 1; /* OPTION PRINTSCREEN FORMAT PNG: SAVE PNG instead of SAVE IMAGE */
#else
    bool png = false;
#endif
    cmdline = (unsigned char *)screenshot_cmd; /* (getfullfilename reads *cmdline) */
    strcpy(screenshot_cmd, " ");
    gettimefromepoch(&year, &month, &day, &hour, &minute, &second);
    len = sprintf(name, "%c:/SCREEN_%04d%02d%02d_%02d%02d%02d", SDCardConfigured() ? 'B' : 'A',
                  year, month, day, hour, minute, second);
    for (n = 0; n < 100; n++)
    {
        if (n == 0)
            strcpy(name + len, png ? ".PNG" : ".BMP");
        else
            sprintf(name + len, png ? "_%d.PNG" : "_%d.BMP", n);
        int e = ExistsFile(name);
        if (e < 0)
            return false; /* the card cannot be read */
        if (e == 0)
            break;
    }
    if (n == 100)
        return false;
    sprintf(screenshot_cmd, "%s \"%s\"", png ? "PNG" : "IMAGE", name);
    cmd_save();
    return true;
}

void ScreenShot(void)
{
    unsigned char *savecmdline = cmdline;
    if ((void *)ReadBuffer == (void *)DisplayNotSet)
        return;
    FileTry(ScreenShotSave, NULL);
    cmdline = savecmdline;
}

/* OPTION PRINTSCREEN ON, a temporary option (off at RUN and at the prompt):
   while a program runs, Print Screen and Ctrl-\ save the screen too.  Each
   console producer takes the key where it arrives (PrtScrTake, in its
   interrupt or poll), so the program never reads it, and the screen is saved
   where the program can stop for it: after a statement and in a PAUSE
   (check_interrupt), and in INPUT's wait (MMgetline). */
volatile bool PrintScreenOn, PrintScreenPending;
bool PrtScrTakeKey(int c)
{
    if (!KEY_IS_PRTSCR(c))
        return false;
    PrintScreenPending = true;
    IntSignal(); // so that check_interrupt looks after this statement
    return true;
}

// the save, keeping the program's MM.ERRNO and MM.ERRMSG$ (FileTry clears them)
void PrintScreenNow(void)
{
    char msg[MAXERRMSG];
    int e = MMerrno;
    PrintScreenPending = false;
    strcpy(msg, MMErrMsg);
    ScreenShot();
    MMerrno = e;
    strcpy(MMErrMsg, msg);
}
#endif
/*  @endcond */
