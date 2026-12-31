/***********************************************************************************************************************
PicoMite MMBasic

Memory.c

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
 * @file Memory.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for the MMBasic Memory command
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */

#define INCLUDE_FUNCTION_DEFINES

#include <stdio.h>

#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "TTF.h"
#include "hardware/dma.h"
#include "hardware/pio_instructions.h"

/* Surface FLASH_TARGET_OFFSET as a link-time absolute symbol so the
   post-build check script (GetHighestHexAddress.py) can read the resolved
   value from PicoMite.elf.map without re-parsing configuration.h's nested
   #ifdefs. Costs no flash bytes — .set produces an absolute symbol. */
#define _FWLIM_STR(x) #x
#define _FWLIM_XSTR(x) _FWLIM_STR(x)
__asm__(".global _fw_flash_target_offset\n"
        ".set    _fw_flash_target_offset, " _FWLIM_XSTR(FLASH_TARGET_OFFSET));

#define ASMMAX 6400 // maximum number of bytes that can be copied or set by assembler routines
#define MAXCPY 3200 // tuned maximum number of bytes to copy using ZCOPY

extern const uint8_t *SavedVarsFlash;
extern const uint8_t *flash_progmemory;
// memory management parameters

// allocate static memory for programs, variables and the heap
// this is simple memory management because DOS has plenty of memory
// unsigned char __attribute__ ((aligned (256))) AllMemory[ALL_MEMORY_SIZE];
#ifdef rp2350
#ifdef PICOMITEVGA
#ifdef HDMICUTDOWN
unsigned char __attribute__((aligned(256))) AllMemory[HEAP_MEMORY_SIZE + 256 + FRAMEBUFFER_POOL_SIZE];
unsigned char *FRAMEBUFFER = AllMemory + HEAP_MEMORY_SIZE + 256;
uint32_t framebuffersize = FRAMEBUFFER_POOL_SIZE;
unsigned char *MMHeap = AllMemory;
#else
unsigned char __attribute__((aligned(256))) AllMemory[HEAP_MEMORY_SIZE + 256 + 320 * 240 * 2];
unsigned char *FRAMEBUFFER = AllMemory + HEAP_MEMORY_SIZE + 256;
uint32_t framebuffersize = 320 * 240 * 2;
unsigned char *MMHeap = AllMemory;
#endif
#else
unsigned char __attribute__((aligned(256))) AllMemory[HEAP_MEMORY_SIZE + 256];
unsigned char *MMHeap = AllMemory;
uint32_t framebuffersize = 0;
unsigned char *FRAMEBUFFER = NULL;
#endif
#else
#ifdef PICOMITEVGA
// Page (256 byte) aligned, in a .bss.* subsection so it remains RAM-only (NOBITS) and does
// not inflate the flash image size.  The SDK's linker script orders .bss by alignment and
// then by name, so ".bss.0heap" puts the heap first among the 256-aligned variables, at the
// start of .bss as the old 4 KB alignment did - without the padding below it (up to 3.75 KB,
// and a 4 KB jump whenever RAM code crossed a boundary).  Where the base falls matters to
// PIO MAKE RING BUFFER: a ring of n bytes needs n free bytes on an n boundary, and a program
// that has filled the top of the heap first (la_24_2.bas: 38 KB framebuffer, a 32 KB array,
// then a 16 KB ring) only has room at the bottom.  Named .bss.zheap it sorted after the
// screen buffer, 0x900 past a 16 KB boundary, and that ring no longer fitted.
unsigned char __attribute__((section(".bss.0heap"), aligned(256))) AllMemory[HEAP_MEMORY_SIZE + 256];
unsigned char __attribute__((aligned(256))) video[640 * 480 / 8];
unsigned char *FRAMEBUFFER = video;
uint32_t framebuffersize = 640 * 480 / 8;
unsigned char *MMHeap = AllMemory;
#else
unsigned char __attribute__((aligned(256))) AllMemory[HEAP_MEMORY_SIZE + 256];
unsigned char *MMHeap = AllMemory;
uint32_t framebuffersize = 0;
unsigned char *FRAMEBUFFER = NULL;
#endif
#endif

uint32_t heap_memory_size = HEAP_MEMORY_SIZE;
#ifdef PICOMITEVGA
#ifdef rp2350
uint16_t *tilefcols; //=(uint16_t *)((uint32_t)FRAMEBUFFER+(MODE1SIZE_S*3));
uint16_t *tilebcols; //=(uint16_t *)((uint32_t)FRAMEBUFFER+(MODE1SIZE_S*3)+(MODE1SIZE_S>>1));
#else
uint16_t __attribute__((aligned(256))) tilefcols[80 * 40];
uint16_t __attribute__((aligned(256))) tilebcols[80 * 40];
#endif
#ifdef HDMI
uint8_t *tilefcols_w;
uint8_t *tilebcols_w;
uint16_t HDMIlines[2][848] = {0};
volatile int X_TILE = 80, Y_TILE = 40;
uint32_t core1stack[128];
volatile int ytileheight = 480 / 12;
#else
uint16_t M_Foreground[16] = {
    0x0000, 0x000F, 0x00f0, 0x00ff, 0x0f00, 0x0f0F, 0x0ff0, 0x0fff, 0xf000, 0xf00F, 0xf0f0, 0xf0ff, 0xff00, 0xff0F, 0xfff0, 0xffff};
uint16_t M_Background[16] = {
    0xffff, 0xfff0, 0xff0f, 0xff00, 0xf0ff, 0xf0f0, 0xf00f, 0xf000, 0x0fff, 0x0ff0, 0x0f0f, 0x0f00, 0x00ff, 0x00f0, 0x000f, 0x0000};
volatile int ytileheight = 16;
#endif
#ifdef rp2350
unsigned char *WriteBuf = AllMemory + HEAP_MEMORY_SIZE + 256;
unsigned char *DisplayBuf = AllMemory + HEAP_MEMORY_SIZE + 256;
unsigned char *LayerBuf = AllMemory + HEAP_MEMORY_SIZE + 256;
unsigned char *FrameBuf = AllMemory + HEAP_MEMORY_SIZE + 256;
unsigned char *SecondLayer = AllMemory + HEAP_MEMORY_SIZE + 256;
unsigned char *SecondFrame = AllMemory + HEAP_MEMORY_SIZE + 256;
#else
unsigned char *WriteBuf = video;
unsigned char *DisplayBuf = video;
unsigned char *LayerBuf = video;
unsigned char *FrameBuf = video;
unsigned char *SecondLayer = video;
unsigned char *SecondFrame = video;
#endif
#endif
#ifdef PICOMITE
unsigned char *WriteBuf = NULL;
unsigned char *LayerBuf = NULL;
unsigned char *FrameBuf = NULL;
#endif
#ifdef GUICONTROLS
struct s_ctrl *Ctrl = NULL; // Allocated from heap top when Option.MaxCtrls > 0
#endif
/* HDMIWEB defines PICOMITEWEB but is a PICOMITEVGA/HDMI build, so its
   WriteBuf/LayerBuf/FrameBuf are the real framebuffer pointers defined in the
   PICOMITEVGA block above. Only the framebuffer-less SPI-LCD WebMite needs the
   NULL definitions here. */
#if defined(PICOMITEWEB) && !defined(PICOMITEVGA) && !defined(PICOMITE) // (the PicoMitePicoCalc: the PICOMITE ones above)
unsigned char *WriteBuf = NULL;
unsigned char *LayerBuf = NULL;
unsigned char *FrameBuf = NULL;
#endif

unsigned int mmap[HEAP_MEMORY_SIZE / PAGESIZE / PAGESPERWORD] = {0};
#ifdef rp2350
unsigned int psmap[PSMAPWORDS] = {0};
#ifdef rp2350
_Static_assert(PSRAM_PART_MAX - PSRAM_RESERVE <= PSRAMHEAPMAX,
               "psmap does not cover the heap of the largest PSRAM part used (PSRAM_PART_MAX less PSRAM_RESERVE)");
#endif
unsigned int SBitsGet(unsigned char *addr);
void SBitsSet(unsigned char *addr, int bits);
#endif
static inline unsigned int MBitsGet(unsigned char *addr);
static inline void MBitsSet(unsigned char *addr, int bits);
/* Search hint for the SRAM heap's top-down search (GetMemory: variables,
   LOCAL strings and arrays, DIM).  Every page above heap_top_hint is in use,
   so the search can start there and still find exactly the block a full scan
   from the top would: placement is unchanged, only the walk past pages known
   to be used is saved.  A program that DIMs big arrays first leaves the top of
   the heap full, and without the hint every later LOCAL string or array walked
   past all of it (2.6x the cost of such a call on the RP2350).  FreeMemory
   widens the hint, the search narrows it, and InitHeap / RestoreContext reset
   it (NULL means "not known: start at the top").  A search that fails from the
   hint rescans the pages above it before giving up, so a stale hint can only
   cost time, never a false "not enough memory".
   The bottom-up search (GetSystemMemory, temporaries) has no hint: the bottom
   of the heap is almost always free, so it finds a page at once, and a hint
   there cost every temporary more than it saved.
   GetPSMemory's top-down search of the PSRAM heap has one of its own, kept
   the same way (ps_top_hint): once a program has filled the SRAM heap, every
   temporary comes from PSRAM, and without it each one walked the page map
   down from the top past everything allocated there (11% of a PC-sampled
   Elite).
   On the RP2350, FreeMemory can run in an interrupt (the stepper ISR releases
   arc buffers), so every free bumps heap_frees, and a search that sees it
   change while it ran stores NULL rather than a hint that could hide the pages
   just freed.  The words live in one 16-byte, 16-aligned block so that adding
   them moves every later variable by a multiple of 16: a 12-byte shift left
   hot buffers such as inpbuf and tknbuf only 4-aligned. */
static volatile struct
{
    unsigned char *top;
    unsigned int frees;
    unsigned char *pstop;
    unsigned int spare2;
} __attribute__((aligned(16))) heap_hints = {NULL, 0, NULL, 0};
#define heap_top_hint heap_hints.top
#define heap_frees heap_hints.frees
#define ps_top_hint heap_hints.pstop
void HeapHintsReset(void)
{
    heap_top_hint = NULL;
    ps_top_hint = NULL;
}
#ifdef rp2350
/* store a narrowed hint, then drop it if a free happened since the search began */
#define HEAP_FREES_NOW heap_frees
#define HEAP_SET_HINT(hint, value, frees0) \
    do                                     \
    {                                      \
        hint = (value);                    \
        if (heap_frees != (frees0))        \
            hint = NULL;                   \
    } while (0)
#else
/* no heap frees happen in interrupts on the RP2040 */
#define HEAP_FREES_NOW 0
#define HEAP_SET_HINT(hint, value, frees0) ((void)(frees0), hint = (value))
#endif
static inline __attribute__((always_inline)) void HeapFreed(unsigned char *last)
{
    /* FreeMemory accepts a pointer anywhere in a block's first page, so round
       to the page before a widened end becomes the hint */
#ifdef rp2350
    heap_frees++;
#endif
    if (heap_top_hint != NULL && last > heap_top_hint)
        heap_top_hint = MMHeap + ((unsigned int)(last - MMHeap) & ~(PAGESIZE - 1));
}
#ifdef rp2350
// the same for the PSRAM heap
static inline __attribute__((always_inline)) void PSFreed(unsigned char *last)
{
    heap_frees++;
    if (ps_top_hint != NULL && last > ps_top_hint)
        ps_top_hint = (unsigned char *)PSRAMbase + ((unsigned int)(last - (unsigned char *)PSRAMbase) & ~(PAGESIZE - 1));
}
#endif
#ifdef USE_THREADS
char *g_StrTmp_main[MAXTEMPSTRINGS];          // used to track temporary string space on the heap
char g_StrTmpLocalIndex_main[MAXTEMPSTRINGS]; // used to track the g_LocalIndex for each temporary string space on the heap
char **g_StrTmp = g_StrTmp_main;              // (the running thread's own: Memory.h)
char *g_StrTmpLocalIndex = g_StrTmpLocalIndex_main;
int TempLimit = MAXTEMPSTRINGS;
#else
char *g_StrTmp[MAXTEMPSTRINGS];          // used to track temporary string space on the heap
char g_StrTmpLocalIndex[MAXTEMPSTRINGS]; // used to track the g_LocalIndex for each temporary string space on the heap
#endif

void *getheap(int size);
unsigned int UsedHeap(void);
bool g_TempMemoryIsChanged = false; // used to prevent unnecessary scanning of strtmp[]
int g_StrTmpIndex = 0;              // index to the next unallocated slot in strtmp[]

/***********************************************************************************************************************
 MMBasic commands
************************************************************************************************************************/
/*  @endcond */

/* ============================================================================
 * MEMORY SHARE - Background DMA-to-PIO shared memory between two PicoMites
 * ============================================================================ */
typedef struct
{
    bool active;
    bool is_host;
    PIO pio;
    uint sm;
    uint data_base_gpio;
    uint clk_gpio;
    int data_pins[8]; // physical pin numbers for data (for ExtCfg cleanup)
    int clk_pin_phys; // physical pin number for clock
    uint32_t address;
    uint32_t count;
    uint16_t program_offset;
    uint16_t program_len;
    int bus_width;    // 4 or 8 data pins
    uint dma_data_ch; // DMA data channel
    uint dma_ctrl_ch; // DMA control/retrigger channel
} share_state_t;

static share_state_t share_host_state = {0};
static share_state_t share_client_state = {0};

// Pass address through unchanged — no translation needed.
static inline uint32_t share_dma_address(uint32_t address)
{
    return address;
}

// Startup sync is done in the command handlers using plain GPIO and can wait indefinitely
// (abortable by user). PIO programs are kept stream-only for deterministic timing.

static inline void share_wait_loop(void)
{
    CheckAbort();
    uSec(250);
}

#define SHARE_SYNC_POLL_US 50u
#define SHARE_CLK_DETECT_WINDOW_US 2000u
/* 8-bit sync: host drives 0101 on pins 0-3, client drives 1010 on pins 4-7.
 * 4-bit sync: host drives 01 on pins 0-1, client drives 10 on pins 2-3. */
#define SHARE_HOST_POST_SYNC_MS 5          /* ms host waits after sync before streaming */
#define SHARE_SYNC_TEST_TIMEOUT_US 200000u /* phase-B (both ends present) fault timeout */

// Drive `count` consecutive pins from `base` as outputs holding `pattern` (bit i -> base+i).
static void MIPS16 share_drive_half(uint base, int count, uint pattern)
{
    for (int i = 0; i < count; i++)
    {
        gpio_set_dir(base + i, true);
        gpio_put(base + i, (pattern >> i) & 1);
    }
}

// Set `count` consecutive pins from `base` as inputs with a pull-down, so an absent
// partner reads 0 and never spuriously satisfies a non-zero sync pattern (this keeps
// the phase-A rendezvous waiting indefinitely). An active partner drive overrides it.
static void MIPS16 share_input_half(uint base, int count)
{
    for (int i = 0; i < count; i++)
    {
        gpio_set_dir(base + i, false);
        gpio_pull_down(base + i);
        gpio_set_input_enabled(base + i, true); // RP2350 A9 errata
    }
}

// Poll (read >> shift) & mask until it equals `expected`. timeout_us == 0 waits
// indefinitely (user-abortable); otherwise returns false on timeout.
static bool MIPS16 share_wait_match(uint shift, uint64_t mask, uint expected, uint32_t timeout_us)
{
    uint32_t waited = 0;
    while ((uint)((gpio_get_all64() >> shift) & mask) != expected)
    {
        share_wait_loop();
        if (timeout_us)
        {
            waited += 250; // share_wait_loop() pauses ~250us per iteration
            if (waited >= timeout_us)
                return false;
        }
    }
    return true;
}

// Diagnose which data line(s) failed the connectivity phase. Returns 0 if it actually
// matches now, -1 if the remote end is not responding (driving nothing / every bit
// wrong => aborted or mismatched firmware), otherwise the GPIO number of the first
// stuck line. The caller frees resources before raising the error.
static int MIPS16 share_sync_fault(uint base_gpio, int count, uint64_t mask, uint expected)
{
    uint actual = (uint)((gpio_get_all64() >> base_gpio) & mask);
    uint bad = actual ^ expected;
    if (bad == 0)
        return 0; // matched on the final read - treat as success
    if (actual == 0 || bad == (uint)mask)
        return -1;
    for (int i = 0; i < count; i++)
        if (bad & (1u << i))
            return (int)(base_gpio + i);
    return -1;
}

// Detect a host that is already streaming (clock toggling).
static bool MIPS16 share_clock_is_toggling(uint clk_gpio)
{
    gpio_set_input_enabled(clk_gpio, true); // RP2350 A9 errata
    uint32_t waited = 0;
    bool last = gpio_get(clk_gpio) != 0;
    int transitions = 0;

    while (waited < SHARE_CLK_DETECT_WINDOW_US)
    {
        bool now = gpio_get(clk_gpio) != 0;
        if (now != last)
        {
            transitions++;
            last = now;
            if (transitions >= 2)
                return true;
        }
        CheckAbort();
        uSec(SHARE_SYNC_POLL_US);
        waited += SHARE_SYNC_POLL_US;
    }
    return false;
}

static uint32_t share_dma_scratch; // drain sink so teardown can't corrupt the buffer

// Robustly stop a SHARE DMA channel. A channel stalled waiting on a DREQ - e.g. the
// client RX channel once the host stops clocking, so the PIO RX FIFO never becomes
// non-empty and its DREQ never fires again - will NOT retire on a plain abort, so the
// usual wait-for-idle loop hangs the firmware (console dead, heartbeat still running).
// Redirect writes to a scratch word with no increment, break the chain and switch the
// channel to unpaced so any stalled transfer drains harmlessly instead of waiting on
// the dead DREQ (and without overwriting the share buffer), then abort and wait on the
// channel's own BUSY flag.
static void MIPS16 share_abort_dma_channel(uint ch)
{
    dma_hw->ch[ch].al1_write_addr = (uintptr_t)&share_dma_scratch; // non-trigger alias
    hw_write_masked(&dma_hw->ch[ch].al1_ctrl,
                    (ch << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB) | (0x3fu << DMA_CH0_CTRL_TRIG_TREQ_SEL_LSB),
                    DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS | DMA_CH0_CTRL_TRIG_TREQ_SEL_BITS | DMA_CH0_CTRL_TRIG_INCR_WRITE_BITS);
    dma_channel_set_irq0_enabled(ch, false);
    dma_hw->abort = 1u << ch;
    while (dma_hw->ch[ch].ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)
        tight_loop_contents();
    dma_hw->intr = 1u << ch; // clear any spurious IRQ raised by the abort
}

static void MIPS16 share_prepare_start(PIO pio, uint sm, uint data_base_gpio, uint clk_gpio, int bus_width, uint dma_data_ch, uint dma_ctrl_ch)
{
    // Force SM, DMA and bus pins to a known idle state before every start.
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);

    share_abort_dma_channel(dma_data_ch);
    share_abort_dma_channel(dma_ctrl_ch);

    for (int i = 0; i < bus_width; i++)
    {
        uint gpio = data_base_gpio + i;
        gpio_init(gpio);
        gpio_set_function(gpio, GPIO_FUNC_SIO);
        gpio_set_dir(gpio, false);
        gpio_disable_pulls(gpio);
        gpio_set_input_enabled(gpio, true); // RP2350 A9 errata
    }
    gpio_init(clk_gpio);
    gpio_set_function(clk_gpio, GPIO_FUNC_SIO);
    gpio_set_dir(clk_gpio, false);
    gpio_disable_pulls(clk_gpio);
    gpio_set_input_enabled(clk_gpio, true); // RP2350 A9 errata
}

// RP2350B: each PIO instance only reaches a 32-GPIO window (0-31 or 16-47),
// selected by its GPIO base. Set the base so the SM's OUT/IN/SIDESET/WAIT pins
// reach the chosen clock + data pins; the SDK then maps the absolute pin numbers
// passed to sm_config_set_*_pins / pio_sm_set_consecutive_pindirs / wait-gpio
// relative to it. Must run before pio_add_program and pio_sm_init.
static void MIPS16 share_set_gpio_base(PIO pio, int data_base_gpio, int clk_gpio, int bus_width)
{
#if PICO_PIO_USE_GPIO_BASE
    int lo = (clk_gpio < data_base_gpio) ? clk_gpio : data_base_gpio;
    int hi = data_base_gpio + bus_width - 1;
    if (clk_gpio > hi)
        hi = clk_gpio;
    uint gbase = 0;
    if (hi <= 31)
        gbase = 0;
    else if (lo >= 16 && hi <= 47)
        gbase = 16;
    else
        error("Clock and data pins must lie within one 32-GPIO window"); // no return
    pio_set_gpio_base(pio, gbase);
#else
    (void)pio;
    (void)data_base_gpio;
    (void)clk_gpio;
    (void)bus_width;
#endif
}

// Host sync: three-phase connectivity test. Phase A is the indefinite, user-abortable
// rendezvous (drive pattern on the lower half, wait for the client's ack on the upper
// half - host and client may start in any order, any delay apart). Phase B inverts the
// pattern so every data line is exercised at BOTH levels; it is timed because both ends
// are proven present by then, and a stuck/open line is reported by GPIO number. Phase C
// is a host->client confirmation: each end only reads half the bus, so the host sends a
// final OK on the lower half (only after the upper half passed) and the client waits for
// it - otherwise an upper-half fault would let the client falsely sync while the host
// aborts. 8-bit: lower half = pins 0-3, upper half = pins 4-7.  4-bit: lower 0-1, upper 2-3.
static int MIPS16 share_host_sync(uint data_base_gpio, uint clk_gpio, int bus_width)
{
    int half = bus_width / 2;
    uint64_t mask = (1ULL << half) - 1;
    uint a_lo = (bus_width == 8) ? 0x05u : 0x01u; // host phase-A lower drive (0101 / 01)
    uint a_up = (bus_width == 8) ? 0x0Au : 0x02u; // client phase-A upper ack  (1010 / 10)
    uint b_lo = (uint)(~a_lo) & (uint)mask;       // inverted patterns for phase B
    uint b_up = (uint)(~a_up) & (uint)mask;

    // Clock = output LOW
    gpio_set_dir(clk_gpio, true);
    gpio_put(clk_gpio, 0);

    // Upper half = input (the client's ack/response is read here).
    share_input_half(data_base_gpio + half, half);

    // Phase A: rendezvous - drive lower, wait indefinitely for the client's ack.
    share_drive_half(data_base_gpio, half, a_lo);
    share_wait_match(data_base_gpio + half, mask, a_up, 0);

    // Phase B: inverted pattern verifies every upper (client-driven) line at the
    // opposite level (timed). Only the host reads the upper half, so this is the only
    // place an upper-half fault is caught.
    share_drive_half(data_base_gpio, half, b_lo);
    if (!share_wait_match(data_base_gpio + half, mask, b_up, SHARE_SYNC_TEST_TIMEOUT_US))
    {
        int fault = share_sync_fault(data_base_gpio + half, half, mask, b_up);
        if (fault)
            return fault;
    }

    // Phase C: the upper half passed - drive the confirmation pattern on the lower half
    // (a_lo is the complement of b_lo, so it cannot appear while b_lo collapses on a
    // failing end) so the client, which cannot see its own driven upper half, also
    // learns the link is good. If the host had failed above it returns without sending
    // this, and the client's phase-C wait times out and aborts too.
    share_drive_half(data_base_gpio, half, a_lo);

    // Hold the confirmation so the client registers it.
    uSec(1000);
    return 0;
}

// Client sync: error if host already streaming, then mirror the host's three-phase
// handshake - wait for each pattern on the lower half (the host's drive), ack on the
// upper half. Waiting before acking makes each ack a true "I saw it" confirmation, so
// the host never advances before the client has captured the previous phase. Phase C
// waits for the host's final OK so an upper-half fault (invisible to this end, which
// drives the upper half) still aborts here instead of falsely syncing.
static int MIPS16 share_client_sync(uint data_base_gpio, uint clk_gpio, int bus_width)
{
    int half = bus_width / 2;
    uint64_t mask = (1ULL << half) - 1;
    uint a_lo = (bus_width == 8) ? 0x05u : 0x01u;
    uint a_up = (bus_width == 8) ? 0x0Au : 0x02u;
    uint b_lo = (uint)(~a_lo) & (uint)mask;
    uint b_up = (uint)(~a_up) & (uint)mask;

    // If clock is already toggling the host is streaming - can't synchronise.
    gpio_set_dir(clk_gpio, false);
    gpio_set_input_enabled(clk_gpio, true); // RP2350 A9 errata
    if (share_clock_is_toggling(clk_gpio))
        return -2; // host already running

    // Lower half = input (the host's drive is read here).
    share_input_half(data_base_gpio, half);

    // Phase A: rendezvous - wait indefinitely for the host, then ack on the upper half.
    share_wait_match(data_base_gpio, mask, a_lo, 0);
    share_drive_half(data_base_gpio + half, half, a_up);

    // Phase B: wait for the inverted host pattern (timed) - verifies every lower
    // (host-driven) line - then ack on the upper half.
    if (!share_wait_match(data_base_gpio, mask, b_lo, SHARE_SYNC_TEST_TIMEOUT_US))
    {
        int fault = share_sync_fault(data_base_gpio, half, mask, b_lo);
        if (fault)
            return fault;
    }
    share_drive_half(data_base_gpio + half, half, b_up);

    // Phase C: wait for the host's confirmation. The host only sends it after the upper
    // half passed - which only the host can see - so an upper-half fault that this end
    // cannot detect itself still makes us time out and abort here rather than falsely
    // syncing and stranding the receiver. (Lower-half faults are already symmetric: we
    // abort in phase B and stop acking, so the host times out waiting for our ack.)
    if (!share_wait_match(data_base_gpio, mask, a_lo, SHARE_SYNC_TEST_TIMEOUT_US))
    {
        int fault = share_sync_fault(data_base_gpio, half, mask, a_lo);
        if (fault)
            return fault;
    }

    // Hold so the host registers our final state.
    uSec(1000);
    return 0;
}

static void MIPS16 share_stop_internal(share_state_t *st)
{
    if (!st || !st->active)
        return;

    // Always abort DMA channels regardless of active state.
    share_abort_dma_channel(st->dma_data_ch);
    share_abort_dma_channel(st->dma_ctrl_ch);

    // Stop PIO SM and remove program if one was loaded.
    if (st->program_len > 0)
    {
        pio_sm_set_enabled(st->pio, st->sm, false);
        pio_sm_clear_fifos(st->pio, st->sm);
        pio_sm_restart(st->pio, st->sm);

        pio_program_t prog = {
            .instructions = NULL,
            .length = st->program_len,
            .origin = st->program_offset,
        };
        pio_remove_program(st->pio, &prog, st->program_offset);
    }

    // Reset GPIO and release pin reservations if pins were configured.
    if (st->clk_pin_phys > 0)
    {
        int width = st->bus_width ? st->bus_width : 8;
        for (int i = 0; i < width; i++)
        {
            gpio_init(st->data_base_gpio + i);
            gpio_set_function(st->data_base_gpio + i, GPIO_FUNC_SIO);
            gpio_set_dir(st->data_base_gpio + i, false);
            gpio_disable_pulls(st->data_base_gpio + i);
            if (st->data_pins[i])
                ExtCfg(st->data_pins[i], EXT_NOT_CONFIG, 0);
        }
        gpio_init(st->clk_gpio);
        gpio_set_function(st->clk_gpio, GPIO_FUNC_SIO);
        gpio_set_dir(st->clk_gpio, false);
        gpio_disable_pulls(st->clk_gpio);
        ExtCfg(st->clk_pin_phys, EXT_NOT_CONFIG, 0);
    }

    // Zero all state.
    st->active = false;
    st->is_host = false;
    st->pio = 0;
    st->sm = 0;
    st->data_base_gpio = 0;
    st->clk_gpio = 0;
    st->clk_pin_phys = 0;
    for (uint i = 0; i < 8; i++)
        st->data_pins[i] = 0;
    st->address = 0;
    st->count = 0;
    st->program_offset = 0;
    st->program_len = 0;
    st->bus_width = 0;
    st->dma_data_ch = 0;
    st->dma_ctrl_ch = 0;
}

void MemoryShareStop(void)
{
    share_stop_internal(&share_host_state);
    share_stop_internal(&share_client_state);
}

static void MIPS16 cmd_share_host(unsigned char *tp)
{
    getcsargs(&tp, 15);
    if (argc < 11)
        SyntaxError();

    int pior = getint(argv[0], 0, PIOMAX - 1);
    if (PIO0 == false && pior == 0)
        StandardError(3);
    if (PIO1 == false && pior == 1)
        StandardError(4);
#ifdef rp2350
    if (PIO2 == false && pior == 2)
        StandardError(5);
    PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
    PIO pio = (pior == 0 ? pio0 : pio1);
#endif
    int sm = getint(argv[2], 0, 3);
    int data_pin_phys = getpinarg(argv[4]); // physical pin for first data pin
    int clk_pin_phys = getpinarg(argv[6]);  // physical pin for clock
    uint32_t address = getinteger(argv[8]);
    uint32_t dma_address = share_dma_address(address);
    int count = getinteger(argv[10]);
    MMFLOAT clk_div = 10.0; // default clock divider
    if (argc >= 13 && *argv[12])
        clk_div = getnumber(argv[12]);
    int bus_width = 8; // default 8-bit bus
    if (argc >= 15 && *argv[14])
        bus_width = getint(argv[14], 4, 8);

    if (count <= 0 || (count & 3))
        error("Count must be > 0 and multiple of 4");
    if (clk_div < 3.0)
        error("Clock divider must be >= 3");
    if (bus_width != 4 && bus_width != 8)
        error("Bus width must be 4 or 8");

    // Get GPIO numbers from physical pins
    int data_base_gpio = PinDef[data_pin_phys].GPno;
    int clk_gpio = PinDef[clk_pin_phys].GPno;

    if (data_base_gpio + bus_width - 1 > NUM_BANK0_GPIOS - 1)
        error("Need % consecutive GPIOs from data pin", bus_width);
    if (clk_gpio >= data_base_gpio && clk_gpio <= data_base_gpio + bus_width - 1)
        error("Clock pin overlaps data pins");

    // RP2350B: select the PIO GPIO base window, or reject clock/data spanning two windows.
    share_set_gpio_base(pio, data_base_gpio, clk_gpio, bus_width);

    // Validate and reserve all data + clock pins
    CheckPin(clk_pin_phys, CP_IGNORE_INUSE);
    int data_pins_phys[8] = {0};
    for (int i = 0; i < bus_width; i++)
    {
        data_pins_phys[i] = codemap(data_base_gpio + i);
        CheckPin(data_pins_phys[i], CP_IGNORE_INUSE);
    }

    // Always stop previous host share (cleans up stale PIO programs, DMA, GPIO).
    share_stop_internal(&share_host_state);

    // Begin from a clean SM/DMA/GPIO state.
    share_prepare_start(pio, (uint)sm, (uint)data_base_gpio, (uint)clk_gpio, bus_width, SHARE_DMA_DATA, SHARE_DMA_CTRL);

    // Build host TX stream program (clock push-pull via side-set value, no startup logic).
    static uint16_t host_program[2];
    host_program[0] = pio_encode_out(pio_pins, bus_width) | pio_encode_sideset(1, 0); // clock LOW
    host_program[1] = pio_encode_nop() | pio_encode_sideset(1, 1);                    // clock HIGH

    pio_program_t prog = {
        .instructions = host_program,
        .length = 2,
        .origin = -1,
    };
    if (!pio_can_add_program(pio, &prog))
        error("No PIO instruction space available");
    uint offset = pio_add_program(pio, &prog);

    // Configure state machine
    pio_sm_config cfg = pio_get_default_sm_config();
    sm_config_set_wrap(&cfg, offset + 0, offset + 1);
    sm_config_set_out_pins(&cfg, data_base_gpio, bus_width);
    sm_config_set_sideset_pins(&cfg, clk_gpio);
    sm_config_set_sideset(&cfg, 1, false, false);    // 1 side-set bit drives clock value
    sm_config_set_out_shift(&cfg, true, true, 32);   // shift right, autopull, 32-bit threshold
    sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TX); // join FIFOs for TX
    sm_config_set_clkdiv(&cfg, clk_div);

    pio_sm_init(pio, sm, offset, &cfg);

    // Configure DMA: data channel transfers memory -> PIO TX FIFO
    dma_channel_config c = dma_channel_get_default_config(SHARE_DMA_DATA);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, true));
    channel_config_set_chain_to(&c, SHARE_DMA_CTRL);
    dma_channel_configure(SHARE_DMA_DATA, &c,
                          &pio->txf[sm],       // write to PIO TX FIFO
                          (void *)dma_address, // read from shared memory
                          count / 4,           // transfer count (32-bit words)
                          false);              // don't start yet

    // Configure DMA: control channel resets read address and retriggers data channel
    static uint32_t share_read_addr;
    share_read_addr = dma_address;
    dma_channel_config c2 = dma_channel_get_default_config(SHARE_DMA_CTRL);
    channel_config_set_transfer_data_size(&c2, DMA_SIZE_32);
    channel_config_set_read_increment(&c2, false);
    channel_config_set_write_increment(&c2, false);
    channel_config_set_dreq(&c2, 0x3F); // unpaced
    dma_channel_configure(SHARE_DMA_CTRL, &c2,
                          &dma_hw->ch[SHARE_DMA_DATA].al3_read_addr_trig,
                          &share_read_addr, // pointer to the start address constant
                          1,
                          false);

    // Save state for STOP
    share_host_state.active = true;
    share_host_state.is_host = true;
    share_host_state.pio = pio;
    share_host_state.sm = sm;
    share_host_state.data_base_gpio = data_base_gpio;
    share_host_state.clk_gpio = clk_gpio;
    share_host_state.clk_pin_phys = clk_pin_phys;
    for (int i = 0; i < 8; i++)
        share_host_state.data_pins[i] = (i < bus_width) ? data_pins_phys[i] : 0;
    share_host_state.address = address;
    share_host_state.count = count;
    share_host_state.program_offset = offset;
    share_host_state.program_len = 2;
    share_host_state.bus_width = bus_width;
    share_host_state.dma_data_ch = SHARE_DMA_DATA;
    share_host_state.dma_ctrl_ch = SHARE_DMA_CTRL;

    // Reserve all pins
    for (int i = 0; i < bus_width; i++)
        ExtCfg(data_pins_phys[i], EXT_COM_RESERVED, 0);
    ExtCfg(clk_pin_phys, EXT_COM_RESERVED, 0);

    // Sync: block until client responds, then run the two-phase connectivity test.
    // On failure, free the reserved pins/PIO/DMA before reporting so a retry works.
    int fault = share_host_sync((uint)data_base_gpio, (uint)clk_gpio, bus_width);
    if (fault)
    {
        share_stop_internal(&share_host_state);
        if (fault == -1)
            error("Sync failed - remote end not responding");
        error("Sync failed - data line gp% not responding", fault);
    }

    // Wait 5ms for client to switch to PIO receive mode.
    // Clock is LOW (SIO default) — client PIO starts at "wait 1 gpio CLK"
    // and blocks until host PIO drives clock HIGH with first "nop side 1".
    uSec(SHARE_HOST_POST_SYNC_MS * 1000);

    // Switch data pins to PIO outputs.
    for (int i = 0; i < bus_width; i++)
    {
        gpio_disable_pulls(data_base_gpio + i);
        gpio_set_function(data_base_gpio + i,
                          pio == pio0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
    }
    pio_sm_set_consecutive_pindirs(pio, sm, data_base_gpio, bus_width, true);

    // Now hand clock pin to PIO and set as output.
    gpio_set_function(clk_gpio,
                      pio == pio0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
    pio_sm_set_consecutive_pindirs(pio, sm, clk_gpio, 1, true);

    // Start PIO — set clock HIGH first so client "wait 0 gpio CLK" stays
    // blocked until host PIO's first "out pins,8 side 0" pulls it LOW.
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_set_enabled(pio, sm, true);

    // Start DMA — fills TX FIFO, PIO begins clocking data out.
    dma_start_channel_mask(1u << SHARE_DMA_CTRL);
}

static void MIPS16 cmd_share_client(unsigned char *tp)
{
    getcsargs(&tp, 13);
    if (argc < 11)
        SyntaxError();

    int pior = getint(argv[0], 0, PIOMAX - 1);
    if (PIO0 == false && pior == 0)
        StandardError(3);
    if (PIO1 == false && pior == 1)
        StandardError(4);
#ifdef rp2350
    if (PIO2 == false && pior == 2)
        StandardError(5);
    PIO pio = (pior == 0 ? pio0 : (pior == 1 ? pio1 : pio2));
#else
    PIO pio = (pior == 0 ? pio0 : pio1);
#endif
    int sm = getint(argv[2], 0, 3);
    int data_pin_phys = getpinarg(argv[4]); // physical pin for first data pin
    int clk_pin_phys = getpinarg(argv[6]);  // physical pin for clock (input)
    uint32_t address = getinteger(argv[8]);
    uint32_t dma_address = share_dma_address(address);
    int count = getinteger(argv[10]);
    int bus_width = 8; // default 8-bit bus
    if (argc == 13)
        bus_width = getint(argv[12], 4, 8);

    if (count <= 0 || (count & 3))
        error("Count must be > 0 and multiple of 4");
    if (bus_width != 4 && bus_width != 8)
        error("Bus width must be 4 or 8");

    // Get GPIO numbers from physical pins
    int data_base_gpio = PinDef[data_pin_phys].GPno;
    int clk_gpio = PinDef[clk_pin_phys].GPno;

    if (data_base_gpio + bus_width - 1 > NUM_BANK0_GPIOS - 1)
        error("Need % consecutive GPIOs from data pin", bus_width);
    if (clk_gpio >= data_base_gpio && clk_gpio <= data_base_gpio + bus_width - 1)
        error("Clock pin overlaps data pins");

    // RP2350B: select the PIO GPIO base window, or reject clock/data spanning two windows.
    share_set_gpio_base(pio, data_base_gpio, clk_gpio, bus_width);

    // Validate and reserve all data + clock pins
    CheckPin(clk_pin_phys, CP_IGNORE_INUSE);
    int data_pins_phys[8] = {0};
    for (int i = 0; i < bus_width; i++)
    {
        data_pins_phys[i] = codemap(data_base_gpio + i);
        CheckPin(data_pins_phys[i], CP_IGNORE_INUSE);
    }

    // Always stop previous client share (cleans up stale PIO programs, DMA, GPIO).
    share_stop_internal(&share_client_state);

    // Begin from a clean SM/DMA/GPIO state.
    share_prepare_start(pio, (uint)sm, (uint)data_base_gpio, (uint)clk_gpio, bus_width, SHARE_DMA_DATA, SHARE_DMA_CTRL);

    // Build client RX stream program: autopush after 32 bits.
    // .wrap_target
    //     wait 1 gpio CLK     ; [0] Wait for clock HIGH (data valid)
    //     in pins, N           ; [1] Sample nibble/byte, autopush after 32 bits
    //     wait 0 gpio CLK     ; [2] Wait for clock LOW (host loading new data)
    // .wrap
    static uint16_t client_program[3];
    client_program[0] = pio_encode_wait_gpio(true, clk_gpio);
    client_program[1] = pio_encode_in(pio_pins, bus_width);
    client_program[2] = pio_encode_wait_gpio(false, clk_gpio);

    pio_program_t prog = {
        .instructions = client_program,
        .length = 3,
        .origin = -1,
    };
    if (!pio_can_add_program(pio, &prog))
        error("No PIO instruction space available");
    uint offset = pio_add_program(pio, &prog);

    // Configure state machine
    pio_sm_config cfg = pio_get_default_sm_config();
    sm_config_set_wrap(&cfg, offset + 0, offset + 2);
    sm_config_set_in_pins(&cfg, data_base_gpio);
    sm_config_set_in_shift(&cfg, true, true, 32);    // shift right, autopush at 32 bits
    sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_RX); // join FIFOs for RX
    sm_config_set_clkdiv(&cfg, 1.0);                 // run at full speed to catch clock edges

    pio_sm_init(pio, sm, offset, &cfg);

    // Configure DMA: data channel transfers PIO RX FIFO -> memory
    dma_channel_config c = dma_channel_get_default_config(SHARE_DMA_DATA);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, false)); // RX FIFO not empty
    channel_config_set_chain_to(&c, SHARE_DMA_CTRL);
    dma_channel_configure(SHARE_DMA_DATA, &c,
                          (void *)dma_address, // write to shared memory
                          &pio->rxf[sm],       // read from PIO RX FIFO
                          count / 4,           // transfer count (32-bit words)
                          false);              // don't start yet

    // Configure DMA: control channel resets write address and retriggers data channel
    static uint32_t share_write_addr;
    share_write_addr = dma_address;
    dma_channel_config c2 = dma_channel_get_default_config(SHARE_DMA_CTRL);
    channel_config_set_transfer_data_size(&c2, DMA_SIZE_32);
    channel_config_set_read_increment(&c2, false);
    channel_config_set_write_increment(&c2, false);
    channel_config_set_dreq(&c2, 0x3F); // unpaced
    dma_channel_configure(SHARE_DMA_CTRL, &c2,
                          &dma_hw->ch[SHARE_DMA_DATA].al2_write_addr_trig,
                          &share_write_addr, // pointer to the start address constant
                          1,
                          false);

    // Save state for STOP
    share_client_state.active = true;
    share_client_state.is_host = false;
    share_client_state.pio = pio;
    share_client_state.sm = sm;
    share_client_state.data_base_gpio = data_base_gpio;
    share_client_state.clk_gpio = clk_gpio;
    share_client_state.clk_pin_phys = clk_pin_phys;
    for (int i = 0; i < 8; i++)
        share_client_state.data_pins[i] = (i < bus_width) ? data_pins_phys[i] : 0;
    share_client_state.address = address;
    share_client_state.count = count;
    share_client_state.program_offset = offset;
    share_client_state.program_len = 3;
    share_client_state.bus_width = bus_width;
    share_client_state.dma_data_ch = SHARE_DMA_DATA;
    share_client_state.dma_ctrl_ch = SHARE_DMA_CTRL;

    // Reserve all pins
    for (int i = 0; i < bus_width; i++)
        ExtCfg(data_pins_phys[i], EXT_COM_RESERVED, 0);
    ExtCfg(clk_pin_phys, EXT_COM_RESERVED, 0);

    // Sync: block until host responds, then run the two-phase connectivity test.
    // On failure, free the reserved pins/PIO/DMA before reporting so a retry works.
    int fault = share_client_sync((uint)data_base_gpio, (uint)clk_gpio, bus_width);
    if (fault)
    {
        share_stop_internal(&share_client_state);
        if (fault == -2)
            error("Host already running - cannot synchronise");
        if (fault == -1)
            error("Sync failed - remote end not responding");
        error("Sync failed - data line gp% not responding", fault);
    }

    // Switch ALL data pins and clock to PIO as inputs.
    for (int i = 0; i < bus_width; i++)
    {
        gpio_disable_pulls(data_base_gpio + i);
        gpio_set_function(data_base_gpio + i,
                          pio == pio0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
        gpio_set_input_enabled(data_base_gpio + i, true); // RP2350 A9 errata
    }
    gpio_disable_pulls(clk_gpio);
    gpio_set_function(clk_gpio,
                      pio == pio0 ? GPIO_FUNC_PIO0 : GPIO_FUNC_PIO1);
    gpio_set_input_enabled(clk_gpio, true); // RP2350 A9 errata

    // Start PIO (blocks at wait 0 gpio CLK — no clock yet, host hasn't started).
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_set_enabled(pio, sm, true);

    // Start DMA (blocks on RX FIFO empty — no data until host starts clocking).
    dma_start_channel_mask(1u << SHARE_DMA_CTRL);
}

void MIPS16 cmd_memory(void)
{
    unsigned char *p, *tp;
    tp = checkstring(cmdline, (unsigned char *)"SHARE HOST");
    if (tp)
    {
        cmd_share_host(tp);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"SHARE CLIENT");
    if (tp)
    {
        cmd_share_client(tp);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"SHARE STOP HOST");
    if (tp)
    {
        share_stop_internal(&share_host_state);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"SHARE STOP CLIENT");
    if (tp)
    {
        share_stop_internal(&share_client_state);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"SHARE STOP");
    if (tp)
    {
        MemoryShareStop();
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"PACK");
    if (tp)
    {
        getcsargs(&tp, 7);
        if (argc != 7)
            SyntaxError();
        ;
        int i, n = getinteger(argv[4]);
        if (n <= 0)
            return;
        int size = getint(argv[6], 1, 32);
        if (!(size == 1 || size == 4 || size == 8 || size == 16 || size == 32))
            error((char *)"Invalid size");
        int sourcesize, destinationsize;
        void *top = NULL;
        uint64_t *from = NULL;
        if (CheckEmpty((char *)argv[0]))
        {
            sourcesize = parseintegerarray(argv[0], (int64_t **)&from, 1, 1, NULL, false, NULL);
            if (sourcesize < n)
                error("Source array too small");
        }
        else
            from = (uint64_t *)GetPokeAddr(argv[0]);
        if (CheckEmpty((char *)argv[2]))
        {
            destinationsize = parseintegerarray(argv[2], (int64_t **)&top, 2, 1, NULL, true, NULL);
            if (destinationsize * 64 / size < n)
                StandardError(23);
        }
        else
            top = (void *)GetPokeAddr(argv[2]);
        if ((uint32_t)from % 8)
            error("Address not divisible by 8");
        if (size == 1)
        {
            uint8_t *to = (uint8_t *)top;
            for (i = 0; i < n; i++)
            {
                int s = i % 8;
                if (s == 0)
                    *to = 0;
                *to |= ((*from++) & 0x1) << s;
                if (s == 7)
                    to++;
            }
        }
        else if (size == 4)
        {
            uint8_t *to = (uint8_t *)top;
            for (i = 0; i < n; i++)
            {
                if ((i & 1) == 0)
                {
                    *to = (*from++) & 0xF;
                }
                else
                {
                    *to |= ((*from++) & 0xF) << 4;
                    to++;
                }
            }
        }
        else if (size == 8)
        {
            uint8_t *to = (uint8_t *)top;
            while (n--)
            {
                *to++ = (uint8_t)*from++;
            }
        }
        else if (size == 16)
        {
            uint16_t *to = (uint16_t *)top;
            if ((uint32_t)to % 2)
                error("Address not divisible by 2");
            while (n--)
            {
                *to++ = (uint16_t)*from++;
            }
        }
        else if (size == 32)
        {
            uint32_t *to = (uint32_t *)top;
            if ((uint32_t)to % 4)
                error("Address not divisible by 4");
            while (n--)
            {
                *to++ = (uint32_t)*from++;
            }
        }
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"PRINT");
    if (tp)
    {
        char *fromp = NULL;
        int sourcesize;
        int64_t *aint;
        getcsargs(&tp, 5);
        if (!(argc == 5))
            SyntaxError();
        ;
        if (*argv[0] == '#')
            argv[0]++;
        int fnbr = getint(argv[0], 1, MAXOPENFILES); // get the number
        int n = getinteger(argv[2]);
        if (CheckEmpty((char *)argv[4]))
        {
            sourcesize = parseintegerarray(argv[4], &aint, 3, 1, NULL, false, NULL);
            if (sourcesize * 8 < n)
                error("Source array too small");
            fromp = (char *)aint;
        }
        else
        {
            fromp = (char *)GetPeekAddr(argv[4]);
        }
        if (FileTable[fnbr].com > MAXCOMPORTS)
        {
            FilePutData(fromp, fnbr, n);
        }
        else
            error("File % not open", fnbr);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"INPUT");
    if (tp)
    {
        char *fromp = NULL;
        int sourcesize;
        int64_t *aint;
        getcsargs(&tp, 5);
        if (!(argc == 5))
            SyntaxError();
        ;
        if (*argv[0] == '#')
            argv[0]++;
        int fnbr = getint(argv[0], 1, MAXOPENFILES); // get the number
        int n = getinteger(argv[2]);
        if (CheckEmpty((char *)argv[4]))
        {
            sourcesize = parseintegerarray(argv[4], &aint, 3, 1, NULL, false, NULL);
            if (sourcesize * 8 < n)
                error("Source array too small");
            fromp = (char *)aint;
        }
        else
        {
            fromp = (char *)GetPokeAddr(argv[4]);
        }
        if (FileTable[fnbr].com > MAXCOMPORTS)
        {
            unsigned int bytesRead = 0;
            FileGetData(fnbr, fromp, n, &bytesRead);
            if ((int)bytesRead != n)
                error("End of file");
        }
        else
            error("File % not open", fnbr);
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"UNPACK");
    if (tp)
    {
        getcsargs(&tp, 7);
        if (argc != 7)
            SyntaxError();
        ;
        int i, n = getinteger(argv[4]);
        if (n <= 0)
            return;
        int size = getint(argv[6], 1, 32);
        if (!(size == 1 || size == 4 || size == 8 || size == 16 || size == 32))
            error((char *)"Invalid size");
        int sourcesize, destinationsize;
        uint64_t *to = NULL;
        void *fromp = NULL;
        if (CheckEmpty((char *)argv[0]))
        {
            sourcesize = parseintegerarray(argv[0], (int64_t **)&fromp, 1, 1, NULL, false, NULL);
            if (sourcesize * 64 / size < n)
                error("Source array too small");
        }
        else
        {
            fromp = (void *)GetPokeAddr(argv[0]);
        }
        if (CheckEmpty((char *)argv[2]))
        {
            destinationsize = parseintegerarray(argv[2], (int64_t **)&to, 2, 1, NULL, true, NULL);
            if (n > destinationsize)
                StandardError(23);
        }
        else
            to = (uint64_t *)GetPokeAddr(argv[2]);
        if ((uint32_t)to % 8)
            error("Address not divisible by 8");
        if (size == 1)
        {
            uint8_t *from = (uint8_t *)fromp;
            for (i = 0; i < n; i++)
            {
                int s = i % 8;
                *to++ = ((*from & (1 << s)) ? 1 : 0);
                if (s == 7)
                    from++;
            }
        }
        else if (size == 4)
        {
            uint8_t *from = (uint8_t *)fromp;
            for (i = 0; i < n; i++)
            {
                if ((i & 1) == 0)
                {
                    *to++ = (*from) & 0xF;
                }
                else
                {
                    *to++ = (*from) >> 4;
                    from++;
                }
            }
        }
        else if (size == 8)
        {
            uint8_t *from = (uint8_t *)fromp;
            while (n--)
            {
                *to++ = (uint64_t)*from++;
            }
        }
        else if (size == 16)
        {
            uint16_t *from = (uint16_t *)fromp;
            if ((uint32_t)from % 2)
                error("Address not divisible by 2");
            while (n--)
            {
                *to++ = (uint64_t)*from++;
            }
        }
        else if (size == 32)
        {
            uint32_t *from = (uint32_t *)fromp;
            if ((uint32_t)from % 4)
                error("Address not divisible by 4");
            while (n--)
            {
                *to++ = (uint64_t)*from++;
            }
        }
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"COPY");
    if (tp)
    {
        if ((p = checkstring(tp, (unsigned char *)"INTEGER")))
        {
            int stepin = 1, stepout = 1;
            getcsargs(&p, 9);
            if (argc < 5)
                SyntaxError();
            ;
            int n = getinteger(argv[4]);
            if (n <= 0)
                return;
            uint64_t *from = (uint64_t *)GetPokeAddr(argv[0]);
            uint64_t *to = (uint64_t *)GetPokeAddr(argv[2]);
            if ((uint32_t)from % 8)
                error("Address not divisible by 8");
            if ((uint32_t)to % 8)
                error("Address not divisible by 8");
            if (argc >= 7 && *argv[6])
                stepin = getint(argv[6], 0, 0xFFFF);
            if (argc == 9)
                stepout = getint(argv[8], 0, 0xFFFF);
            if (stepin == 1 && stepout == 1)
                memmove(to, from, n * 8);
            else
            {
                if (from < to)
                {
                    from += (n - 1) * stepin;
                    to += (n - 1) * stepout;
                    while (n--)
                    {
                        *to = *from;
                        to -= stepout;
                        from -= stepin;
                    }
                }
                else
                {
                    while (n--)
                    {
                        *to = *from;
                        to += stepout;
                        from += stepin;
                    }
                }
            }
            return;
        }
        if ((p = checkstring(tp, (unsigned char *)"FLOAT")))
        {
            int stepin = 1, stepout = 1;
            getcsargs(&p, 9); // assume byte
            if (argc < 5)
                SyntaxError();
            ;
            int n = getinteger(argv[4]);
            if (n <= 0)
                return;
            MMFLOAT *from = (MMFLOAT *)GetPokeAddr(argv[0]);
            MMFLOAT *to = (MMFLOAT *)GetPokeAddr(argv[2]);
            if ((uint32_t)from % 8)
                error("Address not divisible by 8");
            if ((uint32_t)to % 8)
                error("Address not divisible by 8");
            if (argc >= 7 && *argv[6])
                stepin = getint(argv[6], 0, 0xFFFF);
            if (argc == 9)
                stepout = getint(argv[8], 0, 0xFFFF);
            if (n <= 0)
                return;
            if (stepin == 1 && stepout == 1)
                memmove(to, from, n * 8);
            else
            {
                if (from < to)
                {
                    from += (n - 1) * stepin;
                    to += (n - 1) * stepout;
                    while (n--)
                    {
                        *to = *from;
                        to -= stepout;
                        from -= stepin;
                    }
                }
                else
                {
                    while (n--)
                    {
                        *to = *from;
                        to += stepout;
                        from += stepin;
                    }
                }
            }
            return;
        }
        getcsargs(&tp, 9); // assume byte
        if (argc < 5)
            SyntaxError();
        ;
        int stepin = 1, stepout = 1;
        char *from = (char *)GetPeekAddr(argv[0]);
        char *to = (char *)GetPokeAddr(argv[2]);
        int n = getinteger(argv[4]);
        if (argc >= 7 && *argv[6])
            stepin = getint(argv[6], 0, 0xFFFF);
        if (argc == 9)
            stepout = getint(argv[8], 0, 0xFFFF);
        if (n <= 0)
            return;
        if (stepin == 1 && stepout == 1)
            memmove(to, from, n);
        else
        {
            if (from < to)
            {
                from += (n - 1) * stepin;
                to += (n - 1) * stepout;
                while (n--)
                {
                    *to = *from;
                    to -= stepout;
                    from -= stepin;
                }
            }
            else
            {
                while (n--)
                {
                    *to = *from;
                    to += stepout;
                    from += stepin;
                }
            }
        }
        return;
    }
    tp = checkstring(cmdline, (unsigned char *)"SET");
    if (tp)
    {
        unsigned char *p;
        if ((p = checkstring(tp, (unsigned char *)"BYTE")))
        {
            getcsargs(&p, 5); // assume byte
            if (argc != 5)
                SyntaxError();
            ;
            char *to = (char *)GetPokeAddr(argv[0]);
            int val = getint(argv[2], 0, 255);
            int n = getinteger(argv[4]);
            if (n <= 0)
                return;
            memset(to, val, n);
            return;
        }
        if ((p = checkstring(tp, (unsigned char *)"SHORT")))
        {
            getcsargs(&p, 5); // assume byte
            if (argc != 5)
                SyntaxError();
            ;
            short *to = (short *)GetPokeAddr(argv[0]);
            if ((uint32_t)to % 2)
                error("Address not divisible by 2");
            short *q = to;
            short data = getint(argv[2], 0, 65535);
            int n = getinteger(argv[4]);
            if (n <= 0)
                return;
            while (n > 0)
            {
                *q++ = data;
                n--;
            }
            return;
        }
        if ((p = checkstring(tp, (unsigned char *)"WORD")))
        {
            getcsargs(&p, 5); // assume byte
            if (argc != 5)
                SyntaxError();
            ;
            unsigned int *to = (unsigned int *)GetPokeAddr(argv[0]);
            if ((uint32_t)to % 4)
                error("Address not divisible by 4");
            unsigned int *q = to;
            unsigned int data = getint(argv[2], 0, 0xFFFFFFFF);
            int n = getinteger(argv[4]);
            if (n <= 0)
                return;
            while (n > 0)
            {
                *q++ = data;
                n--;
            }
            return;
        }
        if ((p = checkstring(tp, (unsigned char *)"INTEGER")))
        {
            int stepin = 1;
            getcsargs(&p, 7);
            if (argc < 5)
                SyntaxError();
            ;
            uint64_t *to = (uint64_t *)GetPokeAddr(argv[0]);
            if ((uint32_t)to % 8)
                error("Address not divisible by 8");
            int64_t data;
            data = getinteger(argv[2]);
            int n = getinteger(argv[4]);
            if (argc == 7)
                stepin = getint(argv[6], 0, 0xFFFF);
            if (n <= 0)
                return;
            if (stepin == 1)
                while (n--)
                    *to++ = data;
            else
            {
                while (n--)
                {
                    *to = data;
                    to += stepin;
                }
            }
            return;
        }
        if ((p = checkstring(tp, (unsigned char *)"FLOAT")))
        {
            int stepin = 1;
            getcsargs(&p, 7); // assume byte
            if (argc < 5)
                SyntaxError();
            ;
            MMFLOAT *to = (MMFLOAT *)GetPokeAddr(argv[0]);
            if ((uint32_t)to % 8)
                error("Address not divisible by 8");
            MMFLOAT data;
            data = getnumber(argv[2]);
            int n = getinteger(argv[4]);
            if (argc == 7)
                stepin = getint(argv[6], 0, 0xFFFF);
            if (n <= 0)
                return;
            if (stepin == 1)
                while (n--)
                    *to++ = data;
            else
            {
                while (n--)
                {
                    *to = data;
                    to += stepin;
                }
            }
            return;
        }
        getcsargs(&tp, 5); // assume byte
        if (argc != 5)
            SyntaxError();
        ;
        char *to = (char *)GetPokeAddr(argv[0]);
        int val = getint(argv[2], 0, 255);
        int n = getinteger(argv[4]);
        if (n <= 0)
            return;
        memset(to, val, n);
        return;
    }
    // MEMORY Usage
    int i, j, var, nbr, vsize, VarCnt;
    int ProgramSize, ProgramPercent, VarSize, VarPercent, GeneralSize, GeneralPercent, SavedVarSize, SavedVarSizeK, SavedVarPercent, SavedVarCnt;
    int CFunctSize, CFunctSizeK, CFunctNbr, CFunctPercent, FontSize, FontSizeK, FontNbr, FontPercent, LibrarySizeK, LibraryPercent, LibraryMaxK;
    unsigned int CurrentRAM, *pint;

    CurrentRAM = heap_memory_size + sizeof(g_slotrec);
#ifdef rp2350
    CurrentRAM += PSRAMsize;
#endif
    // calculate the space allocated to variables on the heap
    for (i = VarCnt = vsize = var = 0; var < MAXVARS; var++)
    {
        if (VREC(var)->type == T_NOTYPE || VREC(var)->type == T_BLOCKED)
            continue; // a free slot, or one an ERASE left blocked
        VarCnt++;
        if (VREC(var)->val.s == NULL)
            continue;
        if (VREC(var)->type & T_PTR)
            continue;
        nbr = DimElements(RAW_DIM((*VREC(var)), 0));
        if (DimIsAllocated(RAW_DIM((*VREC(var)), 0)))
        {
            for (j = 1; j < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(var)), j)); j++)
                nbr *= DimElements(RAW_DIM((*VREC(var)), j));
            if (VREC(var)->type & T_NBR)
                i += MRoundUp(nbr * sizeof(MMFLOAT));
            else if (VREC(var)->type & T_INT)
                i += MRoundUp(nbr * sizeof(long long int));
            else
                i += MRoundUp(nbr * (VREC(var)->size + 1));
        }
        else if (VREC(var)->type & T_STR)
        {
            if (!VAR_INLINE_STR(VREC(var)))
                i += STRINGSIZE;
        }
    }
    j = g_varmem.chunks; // the variables' records, in chunks in the heap
    for (nbr = 0; nbr < (int)(sizeof(g_varmem.lchunk) / sizeof(g_varmem.lchunk[0])); nbr++)
        if (g_varmem.lchunk[nbr] != NULL)
            j++;
    j *= VARCHUNK * sizeof(struct s_vartbl);
    vsize += j;
    VarSize = (vsize + i + 512) / 1024; // this is the memory allocated to variables
    VarPercent = ((vsize + i) * 100) / CurrentRAM;
    if (VarCnt && VarSize == 0)
        VarPercent = VarSize = 1; // adjust if it is zero and we have some variables
    i = UsedHeap() - i - j;
    if (i < 0)
        i = 0;
    GeneralSize = (i + 512) / 1024;
    GeneralPercent = (i * 100) / CurrentRAM;

    // count the space used by saved variables (in flash)
    p = (unsigned char *)SavedVarsFlash;
    SavedVarCnt = 0;
    while (!(*p == 0 || *p == 0xff))
    {
        unsigned char type, array;
        SavedVarCnt++;
        type = *p++;
        array = type & 0x80;
        type &= 0x7f; // set array to true if it is an array
        p += strlen((char *)p) + 1;
        if (array)
            p += (p[0] | p[1] << 8 | p[2] << 16 | p[3] << 24) + 4;
        else
        {
            if (type & T_NBR)
                p += sizeof(MMFLOAT);
            else if (type & T_INT)
                p += sizeof(long long int);
            else
                p += *p + 1;
        }
    }
    SavedVarSize = p - (SavedVarsFlash);
    SavedVarSizeK = (SavedVarSize + 512) / 1024;
    SavedVarPercent = (SavedVarSize * 100) / (/*MAX_PROG_SIZE +*/ SAVEDVARS_FLASH_SIZE);
    if (SavedVarCnt && SavedVarSizeK == 0)
        SavedVarPercent = SavedVarSizeK = 1; // adjust if it is zero and we have some variables

    // count the space used by CFunctions, CSubs and fonts
    CFunctSize = CFunctNbr = FontSize = FontNbr = 0;
    pint = (unsigned int *)CFunctionFlash;
    while (*pint != 0xffffffff)
    {
        // if(*pint < FONT_TABLE_SIZE) {
        if (*pint >> 31)
        {
            pint++;
            FontNbr++;
            FontSize += *pint + 8;
        }
        else
        {
            pint++;
            CFunctNbr++;
            CFunctSize += *pint + 8;
        }
        pint += (*pint + 4) / sizeof(unsigned int);
    }
    CFunctPercent = (CFunctSize * 100) / (MAX_PROG_SIZE + SAVEDVARS_FLASH_SIZE);
    CFunctSizeK = (CFunctSize + 512) / 1024;
    if (CFunctNbr && CFunctSizeK == 0)
        CFunctPercent = CFunctSizeK = 1; // adjust if it is zero and we have some functions
    FontPercent = (FontSize * 100) / (MAX_PROG_SIZE /*+ SAVEDVARS_FLASH_SIZE*/);
    FontSizeK = (FontSize + 512) / 1024;
    if (FontNbr && FontSizeK == 0)
        FontPercent = FontSizeK = 1; // adjust if it is zero and we have some functions

    // count the number of lines in the program
    p = ProgMemory;
    i = 0;
    while (*p != 0xff)
    { // skip if program memory is erased
        if (*p == 0)
            p++; // if it is at the end of an element skip the zero marker
        if (*p == 0)
            break; // end of the program or module
        if (*p == T_NEWLINE)
        {
            i++;                // count the line
            p += T_NEWLINE_HDR; // skip newline + skip byte
        }
        if (*p == T_LINENBR)
            p += 3; // skip over the line number
        skipspace(p);
        if (p[0] == T_LABEL)
            p += p[1] + 2; // skip over the label
        while (*p)
            p++; // look for the zero marking the start of an element
    }
    if (SymTabProg != NULL)
        p += SymTabProg->size; // the program's symbol table counts as program (see Symbols.h)
    ProgramSize = ((p - ProgMemory) + 512) / 1024;
    ProgramPercent = ((p - ProgMemory) * 100) / (MAX_PROG_SIZE /*+ SAVEDVARS_FLASH_SIZE*/);
    if (ProgramPercent > 100)
        ProgramPercent = 100;
    if (i && ProgramSize == 0)
        ProgramPercent = ProgramSize = 1; // adjust if it is zero and we have some lines

    OutputRedirect(cmdline); // MEMORY #n
    MMPrintString("Program:\r\n");
    IntToStrPad((char *)inpbuf, ProgramSize, ' ', 4, 10);
    strcat((char *)inpbuf, "K (");
    IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), ProgramPercent, ' ', 2, 10);
    strcat((char *)inpbuf, "%) Program (");
    IntToStr((char *)inpbuf + strlen((char *)inpbuf), i, 10);
    strcat((char *)inpbuf, " lines)\r\n");
    MMPrintString((char *)inpbuf);

    if (CFunctNbr)
    {
        IntToStrPad((char *)inpbuf, CFunctSizeK, ' ', 4, 10);
        strcat((char *)inpbuf, "K (");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), CFunctPercent, ' ', 2, 10);
        strcat((char *)inpbuf, "%) ");
        MMPrintString((char *)inpbuf);
        IntToStr((char *)inpbuf, CFunctNbr, 10);
        strcat((char *)inpbuf, " Embedded C Routine");
        strcat((char *)inpbuf, CFunctNbr == 1 ? "\r\n" : "s\r\n");
        MMPrintString((char *)inpbuf);
    }

    if (FontNbr)
    {
        IntToStrPad((char *)inpbuf, FontSizeK, ' ', 4, 10);
        strcat((char *)inpbuf, "K (");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), FontPercent, ' ', 2, 10);
        strcat((char *)inpbuf, "%) ");
        MMPrintString((char *)inpbuf);
        IntToStr((char *)inpbuf, FontNbr, 10);
        strcat((char *)inpbuf, "  Embedded Font");
        strcat((char *)inpbuf, FontNbr == 1 ? "\r\n" : "s\r\n");
        MMPrintString((char *)inpbuf);
    }
    /*
        if(SavedVarCnt) {
            IntToStrPad(inpbuf, SavedVarSizeK, ' ', 4, 10); strcat((char *)inpbuf, "K (");
            IntToStrPad(inpbuf + strlen(inpbuf), SavedVarPercent, ' ', 2, 10); strcat((char *)inpbuf, "%)");
            IntToStrPad(inpbuf + strlen(inpbuf), SavedVarCnt, ' ', 2, 10); strcat((char *)inpbuf, " Saved Variable"); strcat((char *)inpbuf, SavedVarCnt == 1 ? " (":"s (");
            IntToStr((char *)inpbuf + strlen(inpbuf), SavedVarSize, 10); strcat((char *)inpbuf, " bytes)\r\n");
            MMPrintString(inpbuf);
        }
    */

    IntToStrPad((char *)inpbuf, ((MAX_PROG_SIZE /* + SAVEDVARS_FLASH_SIZE*/) + 512) / 1024 - ProgramSize - CFunctSizeK - FontSizeK /*- SavedVarSizeK - LibrarySizeK*/, ' ', 4, 10);
    strcat((char *)inpbuf, "K (");
    IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), 100 - ProgramPercent - CFunctPercent - FontPercent /*- SavedVarPercent - LibraryPercent*/, ' ', 2, 10);
    strcat((char *)inpbuf, "%) Free\r\n");
    MMPrintString((char *)inpbuf);

    // Get the library size
    LibrarySizeK = LibraryPercent = 0;
    LibraryMaxK = MAX_PROG_SIZE / 1024;
    if (LibPresent())
    {
        i = 0;
        // first count the normal program code residing in the Library
        p = LibMemory;
        while (!(p[0] == 0 && p[1] == 0))
        {
            p++;
            i++;
        }
        while (*p == 0)
        { // the end of the program can have multiple zeros -count them
            p++;
            i++;
        }
        p++;
        i++; // get 0xFF that ends the program and count it
        while ((unsigned int)p & 0b11)
        { // count to the next word boundary
            p++;
            i++;
        }

        // Now add the binary used for CSUB and Fonts
        if (CFunctionLibrary != NULL)
        {
            j = 0;
            pint = (unsigned int *)CFunctionLibrary;
            while (*pint != 0xffffffff)
            {
                pint++;                                     // step over the address or Font No.
                j += *pint + 8;                             // Read the size
                pint += (*pint + 4) / sizeof(unsigned int); // set pointer to start of next CSUB/Font
            }
            i = i + j;
        }

        LibrarySizeK = (i + 512) / 1024;
        LibraryPercent = (LibrarySizeK * 100) / LibraryMaxK;
        if (LibrarySizeK == 0)
            LibrarySizeK = 1; // adjust if it is zero and we have any library
        if (LibraryPercent == 0)
            LibraryPercent = 1; // adjust if it is zero and we have any library

        MMPrintString("\r\nLibrary:\r\n");

        IntToStrPad((char *)inpbuf, LibrarySizeK, ' ', 4, 10);
        strcat((char *)inpbuf, "K (");
        // IntToStrPad(inpbuf, (128*1024  + 512)/1024  - LibrarySizeK, ' ', 4, 10); strcat((char *)inpbuf, "K (");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), LibraryPercent, ' ', 2, 10);
        strcat((char *)inpbuf, "%) ");
        strcat((char *)inpbuf, "Library\r\n");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), LibraryMaxK - LibrarySizeK, ' ', 4, 10);
        strcat((char *)inpbuf, "K (");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), 100 - LibraryPercent, ' ', 2, 10);
        strcat((char *)inpbuf, "%) Free\r\n");
        MMPrintString((char *)inpbuf);
    }

    MMPrintString("\r\nSaved Variables:\r\n");
    if (SavedVarCnt)
    {
        IntToStrPad((char *)inpbuf, SavedVarSizeK, ' ', 4, 10);
        strcat((char *)inpbuf, "K (");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), SavedVarPercent, ' ', 2, 10);
        strcat((char *)inpbuf, "%)");
        IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), SavedVarCnt, ' ', 2, 10);
        strcat((char *)inpbuf, " Saved Variable");
        strcat((char *)inpbuf, SavedVarCnt == 1 ? " (" : "s (");
        IntToStr((char *)inpbuf + strlen((char *)inpbuf), SavedVarSize, 10);
        strcat((char *)inpbuf, " bytes)\r\n");
        MMPrintString((char *)inpbuf);
    }
    IntToStrPad((char *)inpbuf, ((SAVEDVARS_FLASH_SIZE) + 512) / 1024 - SavedVarSizeK, ' ', 4, 10);
    strcat((char *)inpbuf, "K (");
    IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), 100 - SavedVarPercent, ' ', 2, 10);
    strcat((char *)inpbuf, "%) Free\r\n");
    MMPrintString((char *)inpbuf);

    MMPrintString("\r\nRAM:\r\n");
    IntToStrPad((char *)inpbuf, VarSize, ' ', 4, 10);
    strcat((char *)inpbuf, "K (");
    IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), VarPercent, ' ', 2, 10);
    strcat((char *)inpbuf, "%) ");
    IntToStr((char *)inpbuf + strlen((char *)inpbuf), VarCnt, 10);
    strcat((char *)inpbuf, " Variable");
    strcat((char *)inpbuf, VarCnt == 1 ? "\r\n" : "s\r\n");
    MMPrintString((char *)inpbuf);

    IntToStrPad((char *)inpbuf, GeneralSize, ' ', 4, 10);
    strcat((char *)inpbuf, "K (");
    IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), GeneralPercent, ' ', 2, 10);
    strcat((char *)inpbuf, "%) General\r\n");
    MMPrintString((char *)inpbuf);

    IntToStrPad((char *)inpbuf, (CurrentRAM + 512) / 1024 - VarSize - GeneralSize, ' ', 4, 10);
    strcat((char *)inpbuf, "K (");
    IntToStrPad((char *)inpbuf + strlen((char *)inpbuf), 100 - VarPercent - GeneralPercent, ' ', 2, 10);
    strcat((char *)inpbuf, "%) Free\r\n");
    MMPrintString((char *)inpbuf);
#ifdef USE_THREADS
    { // the program's threads, run from a program (Thread.c): their stacks and records, part of General
        int tk, tn = ThreadMemory(&tk);
        if (tn)
        {
            IntToStrPad((char *)inpbuf, tk, ' ', 4, 10);
            strcat((char *)inpbuf, "K      ");
            IntToStr((char *)inpbuf + strlen((char *)inpbuf), tn, 10);
            strcat((char *)inpbuf, tn == 1 ? " Thread (its stack and the records)\r\n" : " Threads (their stacks and the records)\r\n");
            MMPrintString((char *)inpbuf);
        }
    }
#endif
    ConsoleRedirect = 0; // (MEMORY #n)
}

/*
 * @cond
 * The following section will be excluded from the documentation.
 */

/***********************************************************************************************************************
 Public memory management functions
************************************************************************************************************************/

/* all memory allocation (except for the heap) is made by m_alloc()
   memory layout is based on static allocation of RAM (very simple)
   see the Maximite version of MMBasic for a more complex dynamic memory management scheme

          |--------------------|
          |                    |
          |    MMBasic Heap    |
          |    (grows down)    |
          |                    |
          |--------------------|   <<<   MMHeap

  The variables' records are in the heap too, in chunks of VARCHUNK, reached
  through g_slotrec (MMBasic.h); there is no separate variable table.


          |--------------------|
          |                    |
          |   Program Memory   |
          |     (grows up)     |
          |                    |
          |--------------------|   <<<   ProgMemory and DOS_ProgMemory

  Calls are made to m_alloc() to assign the various pointers (ProgMemory, etc)
  These calls must be made in this sequence:
        m_alloc(M_PROG, size)       Called whenever program memory size changes
        m_alloc(M_VAR, size)        Called when the program is running (the variables need nothing of it now)

   Separately calls are made to getmemory() and FreeHeap() to allocate or free space on the heap (which grows downward).

*/

void m_alloc(int type)
{
    switch (type)
    {

    case M_PROG:
#ifdef rp2350
        if (PSRAMsize)
            memset((uint8_t *)PSRAMbase, 0, PSRAMsize);
#endif
    case M_LIMITED: // this is called initially in InitBasic() to set the base pointer for program memory
        // everytime the program size is adjusted up or down this must be called to check for memory overflow
        ProgMemory = (uint8_t *)flash_progmemory;
        memset(MMHeap, 0, heap_memory_size);
        break;

    case M_VAR: // this must be called to initialises the variable memory pointer
        // everytime the variable table is increased this must be called to verify that enough memory is free
        // (the variables' records are in the heap: InitHeap has already let them go)
        break;
    }
}

// get some memory from the heap
// void *GetMemory(size_t  msize) {
//    return getheap(msize);                                          // allocate space
//}

// Get a temporary buffer of any size
// The space only lasts for the length of the command.
// A pointer to the space is saved in an array so that it can be returned at the end of the command
void __not_in_flash_func (*GetTempMemory)(int NbrBytes)
{
    if (g_StrTmpIndex >= TempLimit)
        StandardError(29);
    g_StrTmpLocalIndex[g_StrTmpIndex] = g_LocalIndex;
    g_StrTmp[g_StrTmpIndex] = GetSystemMemory(NbrBytes);
    g_TempMemoryIsChanged = true;
    return (void *)g_StrTmp[g_StrTmpIndex++];
}
#ifdef rp2350
// GetTempMemory's, but NULL when there is no room (or the list of temporary blocks is full) instead of the error:
// a block whose failure the caller reports once it has tidied up (LOAD JPG's coefficient store for a progressive
// file, with the file open).  From GetMemoryNull: the PSRAM, if there is one, for a large block; freed with the
// others at the command's end.
void *GetTempMemoryNull(int NbrBytes)
{
    void *p;
    if (g_StrTmpIndex >= TempLimit)
        return NULL;
    if ((p = GetMemoryNull(NbrBytes)) == NULL)
        return NULL;
    g_StrTmpLocalIndex[g_StrTmpIndex] = g_LocalIndex;
    g_StrTmp[g_StrTmpIndex++] = p;
    g_TempMemoryIsChanged = true;
    return p;
}
#endif
#if defined(rp2350)
void __not_in_flash_func (*GetTempStrMemory)(void)
{
    if (g_StrTmpIndex >= TempLimit)
        StandardError(29);
    g_StrTmpLocalIndex[g_StrTmpIndex] = g_LocalIndex;
    g_StrTmp[g_StrTmpIndex] = GetSystemMemory(STRINGSIZE);
    g_TempMemoryIsChanged = true;
    return (void *)g_StrTmp[g_StrTmpIndex++];
}

void __not_in_flash_func (*GetTempMainMemory)(int NbrBytes)
{
    if (g_StrTmpIndex >= TempLimit)
        StandardError(29);
    g_StrTmpLocalIndex[g_StrTmpIndex] = g_LocalIndex;
    g_StrTmp[g_StrTmpIndex] = GetMemory(NbrBytes);
    g_TempMemoryIsChanged = true;
    return (void *)g_StrTmp[g_StrTmpIndex++];
}
#endif

// get a temporary string buffer
// this is used by many BASIC string functions.  The space only lasts for the length of the command.
// void *GetTempStrMemory(void) {
//    return GetTempStrMemory();
//}

// clear any temporary string spaces (these last for just the life of a command) and return the memory to the heap
// this will not clear memory allocated with a local index less than g_LocalIndex, sub/funs will increment g_LocalIndex
// and this prevents the automatic use of ClearTempMemory from clearing memory allocated before calling the sub/fun
void __not_in_flash_func(ClearTempMemory)(void)
{
    while (g_StrTmpIndex > 0)
    {
        if (g_StrTmpLocalIndex[g_StrTmpIndex - 1] >= g_LocalIndex)
        {
            g_StrTmpIndex--;
            FreeMemory((void *)g_StrTmp[g_StrTmpIndex]);
            g_StrTmp[g_StrTmpIndex] = NULL;
        }
        else
            break;
    }
    // Checked, whether or not anything was freed.  A return sets the flag with
    // nothing to free (the caller's temporaries stay until its own level), and
    // left set it stopped Route B chaining compiled statements until a string
    // temporary next came and went.  Every allocation and every return sets it
    // again, so nothing that needs the check can miss it.
    g_TempMemoryIsChanged = false;
}

// a temporary block taken off the list, so that it lasts until it is freed as an ordinary one (BLIT LOAD's buffer,
// once its file has decoded: until then an error frees it with the other temporaries).  false if it is not on it.
bool MIPS16 KeepTempMemory(void *addr)
{
    int i;
    for (i = 0; i < g_StrTmpIndex; i++)
    {
        if (g_StrTmp[i] == addr)
        {
            g_StrTmpIndex--;
            while (i < g_StrTmpIndex)
            {
                g_StrTmp[i] = g_StrTmp[i + 1];
                g_StrTmpLocalIndex[i] = g_StrTmpLocalIndex[i + 1];
                i++;
            }
            g_StrTmp[i] = NULL; // Clear the stale entry at end
            return true;
        }
    }
    return false;
}

void MIPS16 ClearSpecificTempMemory(void *addr)
{
    for (int i = 0; i < g_StrTmpIndex; i++)
        if (g_StrTmp[i] == addr && g_StrTmpLocalIndex[i] < g_LocalIndex)
            return; // (a lower level's: a FUNCTION's own result, F$, which is a variable to its statements: SELECT CASE F$)
    if (KeepTempMemory(addr))
        FreeMemory(addr);
}
#ifdef RP2350
void MIPS64 __not_in_flash_func(FreeMemory)(void *addr)
#else
void MIPS32 __not_in_flash_func(FreeMemory)(void *addr)
#endif
{
    if (addr == NULL)
        return;
#if defined(rp2350)
    int bits;
    if (PSRAMsize)
    {
        if ((unsigned char *)addr >= (unsigned char *)PSRAMbase && (unsigned char *)addr < (unsigned char *)(PSRAMbase + PSRAMsize))
        {
            // Validate the address is actually allocated before freeing
            bits = SBitsGet((unsigned char *)addr);
            if (!(bits & PUSED))
                return; // Address not allocated - nothing to free
            do
            {
                bits = SBitsGet((unsigned char *)addr);
                SBitsSet(addr, 0);
                addr += PAGESIZE;
            } while (bits != (PUSED | PLAST));
            PSFreed((unsigned char *)addr - PAGESIZE);
        }
        else
        {
            // Validate the address is actually allocated before freeing
            bits = MBitsGet((unsigned char *)addr);
            if (!(bits & PUSED))
                return; // Address not allocated - nothing to free
            do
            {
                bits = MBitsGet((unsigned char *)addr);
                MBitsSet(addr, 0);
                addr += PAGESIZE;
            } while (bits != (PUSED | PLAST));
            HeapFreed((unsigned char *)addr - PAGESIZE);
        }
    }
    else
    {
        // Validate the address is actually allocated before freeing
        bits = MBitsGet((unsigned char *)addr);
        if (!(bits & PUSED))
            return; // Address not allocated - nothing to free
        do
        {
            bits = MBitsGet((unsigned char *)addr);
            MBitsSet(addr, 0);
            addr += PAGESIZE;
        } while (bits != (PUSED | PLAST));
        HeapFreed((unsigned char *)addr - PAGESIZE);
    }
#else
    int bits;
    // Validate the address is actually allocated before freeing
    bits = MBitsGet((unsigned char *)addr);
    if (!(bits & PUSED))
        return; // Address not allocated - nothing to free
    do
    {
        bits = MBitsGet((unsigned char *)addr);
        MBitsSet(addr, 0);
        addr += PAGESIZE;
    } while (bits != (PUSED | PLAST));
    HeapFreed((unsigned char *)addr - PAGESIZE);
#endif
}

void InitHeap(bool all)
{
    int i;
#ifdef LOADER
    /* A USER module (misc/Loader.c, User.c) lives in this heap: its forget()
       called and its files closed while its code is still there.  The next
       USER loads it again. */
    extern void LoaderModuleForget(void);
    extern void LoaderOwnDrop(int m);
    extern void TTSDrop(void);
    LoaderModuleForget(); /* (USER's and GIT's, and the sockets and TLS they had: their state is in this heap) */
    LoaderOwnDrop(0); /* (the SQL module's the same way: its database closed by its forget()) */
    TTSDrop();        /* (and PLAY TTS's: the speech stopped first) */
    if (all)
        TTFDrop();    /* (the TrueType fonts' is in the PSRAM: misc/TTF.c) */
#endif
#if defined(PICOMITEWEB) && defined(PICOMITEWEB_TLS)
    picomite_tls_heap_wipe(); /* (WEB's TLS: its config, a CA bundle and its sessions are mbedTLS's, in this heap) */
#endif
    /* The PLAY BBC engine's state block (AudioBBC.c) lives in this heap:
       hand it back while the bitmap is still valid, then wipe.          */
    BBCSoundRelease();
#ifdef rp2350
    /* The stepper's planner buffer and arc buffers are in this heap too, and its
       100 kHz interrupt reads them: shut the subsystem down (IRQ off, buffers
       freed) while they are still valid, so RUN, NEW, LOAD, CHAIN... never leave
       it running on wiped memory.  A program must STEPPER INIT again. */
    extern void stepper_close_subsystem(void);
    stepper_close_subsystem();
    /* the stepper ISR's arc buffers waiting to be freed were in this heap */
    extern void StepperForgetRetired(void);
    StepperForgetRetired();
#endif
    /* LOAD FONT's font too: the built-in font 8 is back.  With this heap full it
       is in the PSRAM, whose blocks stay unless all is to go. */
#ifdef rp2350
    if (LoadedFont != NULL && (all || LoadedFont >= MMHeap))
#else
    if (LoadedFont != NULL)
#endif
        LoadedFontSet(NULL);
    memset(mmap, 0, sizeof(mmap));
    HeapHintsReset();
    memset(MMHeap, 0, heap_memory_size + 256);
    /* The IF/ENDIF jump table lives in this heap too; its pointer is now
       dangling and its pages are free again.  Forget it rather than let a
       later IfTableFree() hand back memory that now belongs to something
       else - see IfTableForget() in Commands.c. */
    IfTableForget();
    SymBindForget(); /* and the symbol bindings (see Symbols.h) */
    VarChunksForget(); /* and the globals' records (see MMBasic.h) */
    NameIndexForget(); /* and the index of SUBs, FUNCTIONs and labels */
#ifdef STRUCTENABLED
    /* Same for the TYPE definitions, which are GetMemory blocks too. */
    StructTableForget();
#endif
#ifdef PICOMITEWEB
    /* And JSON$'s parse arena, blocks of this heap chained from a static pointer. */
    JsonArenaForget();
#endif
#ifdef rp2350
    if (all)
        memset(psmap, 0, sizeof(psmap));
#endif
    for (i = 0; i < TempLimit; i++)
        g_StrTmp[i] = NULL;
#ifdef PICOMITEVGA
    WriteBuf = (unsigned char *)FRAMEBUFFER;
    DisplayBuf = (unsigned char *)FRAMEBUFFER;
    LayerBuf = (unsigned char *)FRAMEBUFFER;
    FrameBuf = (unsigned char *)FRAMEBUFFER;
#else
    FrameBuf = NULL;
    WriteBuf = NULL;
    LayerBuf = NULL;
#endif
}

/***********************************************************************************************************************
 Private memory management functions
************************************************************************************************************************/

#ifdef rp2350
unsigned int __not_in_flash_func(SBitsGet)(unsigned char *addr)
{
    unsigned int i, *p;
    addr -= (unsigned int)PSRAMbase;
    p = &psmap[((unsigned int)addr / PAGESIZE) / PAGESPERWORD];              // point to the word in the memory map
    i = ((((unsigned int)addr / PAGESIZE)) & (PAGESPERWORD - 1)) * PAGEBITS; // get the position of the bits in the word
    return (*p >> i) & ((1 << PAGEBITS) - 1);
}

void __not_in_flash_func(SBitsSet)(unsigned char *addr, int bits)
{
    unsigned int i, *p;
    addr -= (unsigned int)PSRAMbase;
    p = &psmap[((unsigned int)addr / PAGESIZE) / PAGESPERWORD];              // point to the word in the memory map
    i = ((((unsigned int)addr / PAGESIZE)) & (PAGESPERWORD - 1)) * PAGEBITS; // get the position of the bits in the word
    *p = (bits << i) | (*p & (~(((1 << PAGEBITS) - 1) << i)));
}
#endif

static inline __attribute__((always_inline)) unsigned int MBitsGet(unsigned char *addr)
{
    unsigned int page_idx = ((unsigned int)addr - (unsigned int)&MMHeap[0]) >> 8; // divide by 256 using shift
    unsigned int *p = &mmap[page_idx >> 4];                                       // divide by 16 using shift
    unsigned int bit_pos = (page_idx & 15) << 1;                                  // (mod 16) * 2, combined operation
    return (*p >> bit_pos) & 3;                                                   // extract 2 bits
}

static inline __attribute__((always_inline)) void MBitsSet(unsigned char *addr, int bits)
{
    unsigned int page_idx = ((unsigned int)addr - (unsigned int)&MMHeap[0]) >> 8; // divide by 256 using shift
    unsigned int *p = &mmap[page_idx >> 4];                                       // divide by 16 using shift
    unsigned int bit_pos = (page_idx & 15) << 1;                                  // (mod 16) * 2, combined operation
    *p = (*p & ~(3u << bit_pos)) | ((unsigned int)bits << bit_pos);
}
// Not enough memory for size bytes.  When the program's symbol bindings
// (Symbols.h) hold at least that much heap, OPTION SYMBOLS OFF at the top of
// the program would have given it back, and the message says so (a program
// tuned to 6.03's heap can fall a few KB short under V7).
static void __attribute__((noinline)) OutOfMemory(int size)
{
    TempStringClearStart = 0;
    ClearTempMemory(); // hopefully this will give us enough to print the prompt
    if (size <= SymBindHeap)
        error("Not enough memory for % bytes: put OPTION SYMBOLS OFF first", size);
    StandardErrorParam(48, size);
}
#ifdef rp2350
/* not inlined into GetSystemMemory's specialised copy: its RAM is the stack's */
void __attribute__((noinline)) __not_in_flash_func (*GetPSMemory)(int size)
{
    unsigned int j, n;
    unsigned char *addr;
    /* A request of zero or fewer bytes makes the page count below 0, and
       the counters are unsigned, so the scan's `--n == 0` / `++n == k`
       test never fires and the whole heap is walked without a match
       however much of it is free.  It then reports "Not enough memory for
       0 bytes", which is why the size is in that message: without it the
       reader is sent after exhaustion that never happened.  No guard here
       - it would only save a scan, and PICO has no flash to spare. */
    /* The search starts at ps_top_hint, every page above which is in use, and
       finds exactly the block a scan from the top would; it narrows the hint,
       and a search that fails from the hint scans again from the top before
       giving up (TopDownFind's rules, in the PSRAM page map, with the whole
       map rescanned: out of PSRAM is rare, and the RAM is the stack's). */
    unsigned int k, frees0 = HEAP_FREES_NOW;
    unsigned char *const bottom = (unsigned char *)PSRAMbase;
    unsigned char *const top = (unsigned char *)(PSRAMbase + PSRAMsize - PAGESIZE);
    unsigned char *start = ps_top_hint, *first_free;
    k = (size + PAGESIZE - 1) / PAGESIZE; // nbr of pages rounded up
    if (start == NULL || start > top || start < bottom)
        start = top;
    for (;;)
    {
        j = n = k;
        first_free = NULL;
        for (addr = start; addr >= bottom; addr -= PAGESIZE)
        {
            if (!(SBitsGet(addr) & PUSED))
            {
                if (first_free == NULL)
                    first_free = addr;
                if (--n == 0)
                { // found a free slot
                    // every page above first_free is used; so is this block once taken
                    HEAP_SET_HINT(ps_top_hint, (addr + (k - 1) * PAGESIZE == first_free) ? addr - PAGESIZE : first_free, frees0);
                    j--;
                    SBitsSet(addr + (j * PAGESIZE), PUSED | PLAST); // show that this is used and the last in the chain of pages
                    while (j--)
                        SBitsSet(addr + (j * PAGESIZE), PUSED); // set the other pages to show that they are used
                    memset(addr, 0, size);                      // zero the memory
                    return (void *)addr;
                }
            }
            else
                n = j; // not enough space here so reset our count
        }
        if (start == top)
            break;
        start = top; // failed from the hint: from the top
    }
    ps_top_hint = NULL;
    // out of memory
    OutOfMemory(size);
    return NULL; // keep the compiler happy
}
#endif
/* The top-down search shared by GetMemory and GetMemoryNull: find and mark
   the first run of pages big enough for size, scanning down from the highest
   page that can be free.  Returns NULL (with the hint left valid) if the SRAM
   heap has no such run. */
static inline __attribute__((always_inline)) unsigned char *TopDownFind(int size)
{
    unsigned int j, n, k;
    unsigned char *addr, *first_free = NULL, *ff0 = NULL, *limit = MMHeap;
    unsigned char *const top = MMHeap + heap_memory_size - PAGESIZE;
    unsigned int frees0 = HEAP_FREES_NOW;
    unsigned char *start = heap_top_hint;
    k = (size + PAGESIZE - 1) / PAGESIZE; // nbr of pages rounded up
    if (start == NULL || start > top || start < MMHeap)
        start = top;
    if (k == 1 && !(MBitsGet(start) & PUSED))
    { // the usual case: one page, and the page at the hint is free
        MBitsSet(start, PUSED | PLAST);
        HEAP_SET_HINT(heap_top_hint, start - PAGESIZE, frees0);
        memset(start, 0, size); // zero the memory
        return start;
    }
    for (;;)
    {
        j = n = k;
        first_free = NULL;
        for (addr = start; addr >= limit; addr -= PAGESIZE)
        {
            if (!(MBitsGet(addr) & PUSED))
            {
                if (first_free == NULL)
                    first_free = addr;
                if (--n == 0)
                { // found a free slot
                    // every page above first_free is used; so is this block once taken
                    HEAP_SET_HINT(heap_top_hint, (addr + (k - 1) * PAGESIZE == first_free) ? addr - PAGESIZE : first_free, frees0);
                    j--;
                    MBitsSet(addr + (j * PAGESIZE), PUSED | PLAST); // show that this is used and the last in the chain of pages
                    while (j--)
                        MBitsSet(addr + (j * PAGESIZE), PUSED); // set the other pages to show that they are used
                    memset(addr, 0, size);                      // zero the memory
                    return addr;
                }
            }
            else
                n = j; // not enough space here so reset our count
        }
        if (start == top)
            break;
        /* Failed from the hint: rescan from the top before giving up.  A run
           the first pass missed must reach above the hint, so the rescan can
           stop k-1 pages below it. */
        ff0 = first_free;
        limit = (k >= 1 && (unsigned int)(start - MMHeap) >= (k - 1) * PAGESIZE) ? start - (k - 1) * PAGESIZE : MMHeap;
        start = top;
    }
    HEAP_SET_HINT(heap_top_hint, first_free ? first_free : (ff0 ? ff0 : MMHeap - PAGESIZE), frees0);
    return NULL;
}
#ifdef rp2350
void MIPS64 __not_in_flash_func (*GetSystemMemory)(int size)
#else
void MIPS32 __not_in_flash_func (*GetSystemMemory)(int size)
#endif
{ // get memory from the bottom up
    int n = 0, k;
    unsigned char *addr;
    k = (size + PAGESIZE - 1) / PAGESIZE; // nbr of pages rounded up
    for (addr = MMHeap; addr < MMHeap + heap_memory_size - PAGESIZE; addr += PAGESIZE)
    {
        if (!(MBitsGet(addr) & PUSED))
        {
            if (++n == k)
            { // found a free slot
                k--;
                MBitsSet(addr, PUSED | PLAST); // show that this is used and the last in the chain of pages
                while (k--)
                {
                    addr -= PAGESIZE;
                    MBitsSet(addr, PUSED);
                }
                memset(addr, 0, size); // zero the memory
                return (void *)addr;
            }
        }
        else
            n = 0; // not enough space here so reset our count
    }
    // out of memory
#ifdef rp2350
    if (PSRAMsize)
        return GetPSMemory(size);
#endif
    OutOfMemory(size);
    return NULL; // keep the compiler happy
}
#ifdef rp2350
void MIPS64 __not_in_flash_func (*GetMemory)(int size)
#else
void MIPS32 __not_in_flash_func (*GetMemory)(int size)
#endif
{
#ifdef rp2350
#ifdef PSRAMHEAP_TEST
    /* timing test (CMake PSRAMHEAP_TEST): every block from here goes to PSRAM; the
       variables' records (GetVarMemory) and the temporaries (GetTempMemory) stay in SRAM */
    if (PSRAMsize)
        return GetPSMemory(size);
#endif
    if (PSRAMsize && size > heap_memory_size / 2)
        return GetPSMemory(size);
#endif
    unsigned char *addr = TopDownFind(size);
    if (addr != NULL)
        return (void *)addr;
    // out of memory
#ifdef rp2350
    if (PSRAMsize)
        return GetPSMemory(size);
#endif
    OutOfMemory(size);
    return NULL; // keep the compiler happy
}

#ifdef rp2350
/* A chunk of variables' records: the SRAM heap, where every access to a
   variable reads its record.  PSRAM only when the SRAM heap is full - a
   program whose arrays have filled it can still make variables (RUN has
   already taken the records of the globals it declares: VarChunkReserve).
   SAVE CONTEXT copies a chunk in PSRAM with the heap (Commands.c). */
void *GetVarMemory(int size)
{
    unsigned char *addr = TopDownFind(size);
    if (addr != NULL)
        return (void *)addr;
    if (PSRAMsize)
        return GetPSMemory(size);
    OutOfMemory(size);
    return NULL; // keep the compiler happy
}

// the SRAM heap or NULL (VarChunkReserve: as many as it holds)
void *GetSRAMMemoryNull(int size)
{
    return (void *)TopDownFind(size);
}
#endif

#if PICO_HEAP_SIZE <= 0x800
/* The 256 bytes that littlefs keeps for each open file (lfs_util.h).  They came from the C heap, which has 2 KB on
   these builds and lies under the stack: with a few files open on A: it went on into the stack's room.  NULL and not
   an error if there is none: lfs_file_open has the file in its list by then, and takes it out again.  Never PSRAM:
   the flash is written from here.  With the heap full (its program's next arrays go to the PSRAM), up to four are the
   C heap's again. */
static uint8_t LfsBuffersC = 0;
void *LfsBuffer(int size)
{
    void *p = TopDownFind(size);
    if (p == NULL && LfsBuffersC < 4 && (p = malloc(size)) != NULL)
        LfsBuffersC++;
    return p;
}
void LfsBufferFree(void *p)
{
    if ((uint32_t)p - (uint32_t)MMHeap < heap_memory_size)
        FreeMemory(p);
    else
    {
        free(p);
        LfsBuffersC--;
    }
}
#endif

/* The memory for long numbers.  strtod (a number with more than 15 digits or a large exponent, in a program, VAL,
   READ or INPUT) and format_digits (MM_Misc.c) reckon in newlib's big integers, which came from the C heap and were
   never given back: up to 3.8 KB in time.  The C heap lies under the main stack.  On a build with 2 KB of it they went
   on into the stack's room, and a stack overflow wrote over them: the board restarted at the next long number.
   None is wanted after the conversion, so they are made in the room free at that moment, from the end of the C heap
   up to the main stack, and forgotten after it.  newlib takes them all through _calloc_r (the linker's --wrap). */
static unsigned char *NumbersNext = NULL; // the next one's place; NULL outside a conversion
extern void *_sbrk(int);
extern void *__real__calloc_r(struct _reent *r, size_t n, size_t size);
extern double __real_strtod(const char *s, char **end);
extern double __real__strtod_r(struct _reent *r, const char *s, char **end);
static void NumbersForget(void)
{
    struct _reent *r = _REENT;
    _REENT_MP_FREELIST(r) = NULL;
    _REENT_MP_P5S(r) = NULL;
    _REENT_MP_RESULT(r) = NULL;
}
void NumbersBegin(void)
{
    NumbersForget();
    NumbersNext = (unsigned char *)(((uint32_t)_sbrk(0) + 7) & ~7);
}
void NumbersEnd(void)
{
    NumbersForget();
    NumbersNext = NULL;
}
void *__wrap__calloc_r(struct _reent *r, size_t n, size_t size)
{
    if (NumbersNext == NULL || __get_current_exception()) // (calloc's own, or an interrupt's during a conversion)
        return __real__calloc_r(r, n, size);
    unsigned char *p = NumbersNext;
    size = (n * size + 7) & ~7;
    if (p + size + 768 > (unsigned char *)__get_MSP()) // (kept free: the rest of the conversion, and an interrupt)
    {
        NumbersEnd();
        error("Stack overflow, at depth %", g_LocalIndex);
    }
    NumbersNext += size;
    return memset(p, 0, size);
}
double __wrap_strtod(const char *s, char **end)
{
    NumbersBegin();
    double x = __real_strtod(s, end);
    NumbersEnd();
    return x;
}
double __wrap__strtod_r(struct _reent *r, const char *s, char **end) // (sscanf's)
{
    NumbersBegin();
    double x = __real__strtod_r(r, s, end);
    NumbersEnd();
    return x;
}

void __not_in_flash_func (*CallocMemory)(size_t num, size_t size)
{
    size_t total_size = num * size;
#ifdef rp2350
    /* mbedtls' allocator (MBEDTLS_PLATFORM_CALLOC_MACRO): a TLS handshake
       takes dozens of blocks, none of them read by an interrupt and none
       speed-critical, so on a PSRAM build they go to PSRAM outright rather
       than filling the SRAM heap first and pushing the program's own
       variables out (the PC3's SRAM heap is 108 KB).  GetPSMemory zeroes
       the block, as calloc must, and FreeMemory knows both heaps. */
    if (PSRAMsize)
        return GetPSMemory(total_size);
#endif
    void *ptr = GetMemory(total_size);
    return ptr;
}

/* NULL-returning allocators for lwIP. GetMemory/CallocMemory call error()
   (longjmp to the prompt) when the heap is exhausted; that is fine for the
   synchronous TLS handshake path, but lwIP allocates pbufs deep inside the
   packet-RX path and relies on a NULL return to drop-and-retry. Unwinding the
   stack with longjmp from there would corrupt lwIP/cyw43 state, so these
   variants return NULL instead. Same allocation logic + auto-PSRAM + zeroing
   as the originals; the originals are left untouched to keep the interpreter's
   hot path free of an extra call layer. */
#ifdef rp2350
void __not_in_flash_func (*GetPSMemoryNull)(int size)
{
    unsigned int j, n;
    unsigned char *addr;
    j = n = (size + PAGESIZE - 1) / PAGESIZE; // nbr of pages rounded up
    for (addr = (unsigned char *)(PSRAMbase + PSRAMsize - PAGESIZE); addr >= (unsigned char *)PSRAMbase; addr -= PAGESIZE)
    {
        if (!(SBitsGet(addr) & PUSED))
        {
            if (--n == 0)
            { // found a free slot
                j--;
                SBitsSet(addr + (j * PAGESIZE), PUSED | PLAST);
                while (j--)
                    SBitsSet(addr + (j * PAGESIZE), PUSED);
                memset(addr, 0, size); // zero the memory (calloc semantics)
                return (void *)addr;
            }
        }
        else
            n = j;
    }
    return NULL; // out of PSRAM — let the caller (lwIP) handle it
}
#endif
#ifdef rp2350
void MIPS64 __not_in_flash_func (*GetMemoryNull)(int size)
#else
void MIPS32 __not_in_flash_func (*GetMemoryNull)(int size)
#endif
{
#ifdef rp2350
    if (PSRAMsize && size > heap_memory_size / 2)
        return GetPSMemoryNull(size);
#endif
    unsigned char *addr = TopDownFind(size); // zeroes the memory (calloc semantics)
    if (addr != NULL)
        return (void *)addr;
#ifdef rp2350
    if (PSRAMsize)
        return GetPSMemoryNull(size);
#endif
    return NULL; // out of heap — let the caller (lwIP) handle it
}
void __not_in_flash_func (*CallocMemoryNull)(size_t num, size_t size)
{
    return GetMemoryNull((int)(num * size));
}

// A block of size bytes (a power of two from PAGESIZE up) on a size boundary, as a DMA
// ring buffer needs: the lowest such block whose pages are all free.  Every boundary in
// the heap is tried, so the heap itself need only be page aligned.  (It used to try the
// first boundary only, and fail if anything there was in use - a temporary, say.)
void *GetAlignedMemory(int size)
{
    unsigned char *const top = MMHeap + heap_memory_size;
    unsigned char *addr = (unsigned char *)(((uint32_t)MMHeap + size - 1) & ~(uint32_t)(size - 1));
    for (; addr + size <= top; addr += size)
    {
        unsigned char *p = addr;
        while (p < addr + size && !(MBitsGet(p) & PUSED))
            p += PAGESIZE;
        if (p == addr + size)
        { // all free: take them
            for (p = addr; p < addr + size - PAGESIZE; p += PAGESIZE)
                MBitsSet(p, PUSED);
            MBitsSet(p, PUSED | PLAST);
            return addr;
        }
    }
    error("Not enough aligned memory");
    return NULL;
}

int FreeSpaceOnHeap(void)
{
    unsigned int nbr;
    unsigned char *addr;
    nbr = 0;
    for (addr = MMHeap + heap_memory_size - PAGESIZE; addr >= MMHeap; addr -= PAGESIZE)
        if (!(MBitsGet(addr) & PUSED))
            nbr++;
#ifdef rp2350
    if (PSRAMsize)
    {
        for (addr = (unsigned char *)(PSRAMbase + PSRAMsize - PAGESIZE); addr >= (unsigned char *)PSRAMbase; addr -= PAGESIZE)
            if (!(SBitsGet(addr) & PUSED))
                nbr++;
    }
#endif
    return nbr * PAGESIZE;
}

/* The largest block the SRAM heap could give now, in bytes: its longest run of free pages, the most that TopDownFind
   (GetSRAMMemoryNull) finds in one piece. A thread's stack is one such block, and its record another, in the SRAM
   while it has room (MM.INFO(THREAD FREE): the larger of this and LargestFreePSRAMBlock). */
int LargestFreeSRAMBlock(void)
{
    unsigned int run = 0, best = 0;
    unsigned char *addr;
    for (addr = MMHeap; addr < MMHeap + heap_memory_size; addr += PAGESIZE)
    {
        if (MBitsGet(addr) & PUSED)
            run = 0;
        else if (++run > best)
            best = run;
    }
    return best * PAGESIZE;
}

#ifdef rp2350
/* The same of the PSRAM heap: the most GetPSMemoryNull finds in one piece (0 without PSRAM). A thread's stack and
   record go there when the SRAM has no room for them (Thread.c). */
int LargestFreePSRAMBlock(void)
{
    unsigned int run = 0, best = 0;
    unsigned char *addr;
    if (!PSRAMsize)
        return 0;
    for (addr = (unsigned char *)PSRAMbase; addr < (unsigned char *)(PSRAMbase + PSRAMsize); addr += PAGESIZE)
    {
        if (SBitsGet(addr) & PUSED)
            run = 0;
        else if (++run > best)
            best = run;
    }
    return best * PAGESIZE;
}
#endif

int LargestContiguousHeap(void)
{
    unsigned int nbr;
    unsigned char *addr;
    nbr = 0;
    for (addr = MMHeap; addr < MMHeap + heap_memory_size - PAGESIZE; addr += PAGESIZE)
    {
        if (!(MBitsGet(addr) & PUSED))
            nbr++;
        else
            break;
    }
    return nbr * PAGESIZE;
}

unsigned int UsedHeap(void)
{
    unsigned int nbr;
    unsigned char *addr;
    nbr = 0;
    for (addr = MMHeap + heap_memory_size - PAGESIZE; addr >= MMHeap; addr -= PAGESIZE)
        if (MBitsGet(addr) & PUSED)
            nbr++;
#ifdef rp2350
    if (PSRAMsize)
    {
        for (addr = (unsigned char *)(PSRAMbase + PSRAMsize - PAGESIZE); addr >= (unsigned char *)PSRAMbase; addr -= PAGESIZE)
            if (SBitsGet(addr) & PUSED)
                nbr++;
    }
#endif
    return nbr * PAGESIZE;
}

// The bytes from addr to the end of the heap (or PSRAM) block that holds it,
// or 0 if addr is not inside an allocated block.
int MemRemaining(void *addr)
{
    unsigned char *a = (unsigned char *)addr, *pg, *p;
    int bits;
#ifdef rp2350
    if (PSRAMsize && a >= (unsigned char *)PSRAMbase && a < (unsigned char *)(PSRAMbase + PSRAMsize))
    {
        pg = (unsigned char *)PSRAMbase + ((a - (unsigned char *)PSRAMbase) / PAGESIZE) * PAGESIZE;
        for (p = pg; p < (unsigned char *)(PSRAMbase + PSRAMsize); p += PAGESIZE)
        {
            bits = SBitsGet(p);
            if (!(bits & PUSED))
                return 0;
            if (bits & PLAST)
                return p + PAGESIZE - a;
        }
        return 0;
    }
#endif
    if (a >= MMHeap && a < MMHeap + heap_memory_size)
    {
        pg = MMHeap + ((a - MMHeap) / PAGESIZE) * PAGESIZE;
        for (p = pg; p < MMHeap + heap_memory_size; p += PAGESIZE)
        {
            bits = MBitsGet(p);
            if (!(bits & PUSED))
                return 0;
            if (bits & PLAST)
                return p + PAGESIZE - a;
        }
    }
    return 0;
}

int MemSize(void *addr)
{ // returns the amount of heap memory allocated to an address
    int i = 0;
    int bits;
#ifdef rp2350
    if (addr >= (void *)PSRAMbase && addr < (void *)(PSRAMbase + PSRAMsize))
    {
        if (addr >= (void *)PSRAMbase && addr < (void *)(PSRAMbase + PSRAMsize))
        {
            do
            {
                bits = SBitsGet(addr);
                addr += PAGESIZE;
                i += PAGESIZE;
            } while (bits != (PUSED | PLAST));
        }
        return i;
    }
#endif
    if (addr >= (void *)MMHeap && addr < (void *)(MMHeap + heap_memory_size))
    {
        do
        {
            bits = MBitsGet(addr);
            addr += PAGESIZE;
            i += PAGESIZE;
        } while (bits != (PUSED | PLAST));
    }
    return i;
}

void *ReAllocMemory(void *addr, size_t msize)
{
    int size = MemSize(addr);
    if (msize <= size)
        return addr;
    void *newaddr = GetMemory(msize);
    if (addr != NULL && size != 0)
    {
        memcpy(newaddr, addr, MemSize(addr));
        FreeMemory(addr);
        addr = NULL;
    }
    return newaddr;
}
void __not_in_flash_func(FreeMemorySafe)(void **addr)
{
    if (*addr != NULL)
    {
        if (*addr >= (void *)MMHeap && *addr < (void *)(MMHeap + heap_memory_size))
        {
            FreeMemory(*addr);
            *addr = NULL;
        }
#ifdef rp2350
        if (*addr >= (void *)PSRAMbase && *addr < (void *)(PSRAMbase + PSRAMsize))
        {
            FreeMemory(*addr);
            *addr = NULL;
        }
#endif
    }
}
/*  @endcond */
