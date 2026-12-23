/***********************************************************************************************************************
PicoMite MMBasic

SDIO.c

SD card in 4-bit SD mode ("SDIO") on PIO1, RP2350 builds.   OPTION SDCARD SDIO CLKpin, CMDpin, D0pin

Written from the SD Physical Layer Simplified Specification. No code from any other SD host driver is used.
Design notes are in docs/SDIO_4bit_Design_Review.md. In outline:

  SM0  commands and responses on CMD, at 400 kHz for identification and 25 MHz or less afterwards.
  SM1  data on D0-D3: a receive program and a transmit program, loaded as needed.
  CLK  is the side-set pin of both state machines and only toggles while one of them is working (a gated
       clock), so a stalled state machine pauses the card and nothing can overrun.
  DMA  moves data a byte at a time between the SM1 FIFO and the caller's buffer.
  CRC  CRC7 on commands; CRC16 on each of the four data lines, computed 32 bits at a time and always checked.

The PIO programs are built at run time because the clock period and the point in it where the data lines are
sampled depend on the CPU speed, and the sample point is found by trial at mount (sdio_calibrate).

A card that has been used in SPI mode stays in SPI mode until its power is removed, so changing from
OPTION SDCARD (SPI) to OPTION SDCARD SDIO needs the card or the board power cycled.
************************************************************************************************************************/
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#ifdef SDIOCARD
#include <stddef.h>
#include "diskio.h"
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/pio_instructions.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"
#include "SDIO.h"

#define SDIO_PIO pio1
#define SM_CMD 0
#define SM_DAT 1
#define CMD_OFF 0 /* command program: 15 instructions */
#define CMD_LEN 15
#define DAT_OFF 15 /* data program: 12 (receive) or 3 (transmit) */
#define DAT_LEN 12
#define DAT_NONE 0
#define DAT_RX 1
#define DAT_TX 2
#define SDIO_CHUNK 32 /* blocks per DMA chain, sets the size of crcbuf */

/* errors (internal) */
#define E_TIMEOUT -1
#define E_CRC -2
#define E_RESP -3
#define E_CARD -4
#define E_WRITE -5

/* response types */
#define R_NONE 0
#define R_48 1    /* 48 bits, CRC7 and command index checked (R1, R6, R7) */
#define R_48RAW 2 /* 48 bits, nothing checked (R3) */
#define R_136 3   /* 136 bits (R2: CID, CSD) */

/* R1 card status bits that mean the command just sent has failed */
#define R1_ERRORS 0xE4380000u

/* optional side-set of one bit: bit 12 enables, bit 11 is the value; delay in bits 10:8 */
#define SIDE(v) (0x1000u | ((v) ? 0x0800u : 0))
#define RISE SIDE(1)
#define FALL SIDE(0)
#define DLY(n) ((uint)(n) << 8)

#define RXEMPTY(sm) (SDIO_PIO->fstat & (1u << (PIO_FSTAT_RXEMPTY_LSB + (sm))))
#define TXEMPTY(sm) (SDIO_PIO->fstat & (1u << (PIO_FSTAT_TXEMPTY_LSB + (sm))))
#define TXFULL(sm) (SDIO_PIO->fstat & (1u << (PIO_FSTAT_TXFULL_LSB + (sm))))

extern volatile BYTE SDCardStat;
extern bool PIO1;
extern uint64_t piomap[];

struct sdio_info_s sdio_info;

static uint8_t gp_clk, gp_cmd, gp_d0; /* GPIO numbers */
static uint8_t dat_mode;              /* which data program is loaded */
static uint8_t dat_T, dat_H, dat_phase, dat_div;
static uint16_t cmd_div;
static uint8_t cmd_hs;
static uint32_t cmd_timeout_us;
static uint32_t bb_delay; /* cycles to wait after a bit-banged clock edge */
static uint32_t card_rca, card_ocr;
static uint8_t card_csd[16], card_cid[16];
static uint8_t card_type;
static bool stream_open;     /* a CMD18 read is in progress with the clock stopped */
static uint32_t stream_next; /* the sector it will deliver next */
static uint8_t crcbuf[8 * SDIO_CHUNK];
static uint8_t tmpblk[512];

/* A buffer that is not in the SRAM: PSRAM (a loadable program's heap, its .bss and often its stack; MMBasic's own
   heap once the SRAM's is full) or flash, both behind the XIP cache. The DMA is never given such an address: a
   block goes by way of tmpblk and memcpy. Measured on a PicoMitePC3 at 315 MHz with HDMI (7 December 2026,
   docs/Internet_Radio_Study.md): whole sectors read straight into PSRAM failed their CRC (a write there that misses
   the cache takes longer than the 44 ns a byte has at 45 MHz), and sectors written straight from PSRAM, though
   stored right, held the DMA long enough to put the HDMI scan-out's two channels out of step, which lost the
   picture until the resolution was set again. */
#define NOT_SRAM(p) ((uintptr_t)(p) < 0x20000000u)
static bool calibrating; /* errors are expected, and not counted */
static uint8_t crc_since_cal; /* CRC errors since the timing was last settled */
#define COUNT(x)           \
    do                     \
    {                      \
        if (!calibrating)  \
            sdio_info.x++; \
    } while (0)
#define SDIO_MAX_T 14 /* slowest data clock tried, in PIO cycles a bit (the delay fields allow no more) */

/*----------------------------------------------------------------------------------------------------------------------
 CRC
----------------------------------------------------------------------------------------------------------------------*/
static uint8_t crc7(const uint8_t *p, int n)
{
    uint8_t c = 0;
    while (n--)
    {
        uint8_t d = *p++;
        for (int i = 0; i < 8; i++)
        {
            c <<= 1;
            if ((d ^ c) & 0x80)
                c ^= 0x09;
            d <<= 1;
        }
    }
    return c & 0x7F;
}

/* CRC16-CCITT of each of the four data lines at once. The state is 16 nibbles; nibble i holds bit i of the four
   CRCs, D3 in its top bit, which is also the order the CRC goes on the wire. Each step takes 8 nibbles in wire
   order (4 bytes, big-endian): the table-free byte update with every shift made four times as long. */
static uint64_t MIPS32 __not_in_flash_func(crc16x4)(const uint8_t *p, uint len)
{
    uint32_t hi = 0, lo = 0;
    const uint8_t *e = p + len;
    while (p < e)
    {
        uint32_t w;
        memcpy(&w, p, 4);
        p += 4;
        uint32_t x = hi ^ __builtin_bswap32(w);
        x ^= x >> 16;
        hi = lo ^ (x << 16) ^ (x >> 12);
        lo = (x << 20) ^ x;
    }
    return ((uint64_t)hi << 32) | lo;
}

/*----------------------------------------------------------------------------------------------------------------------
 The command state machine

 One FIFO word of counts, then 64 bits to send: 16 idle ones and the 48-bit command, so that every command is
 preceded by the idle clocks the card needs after the previous one. The response, less its start bit, comes back
 in the RX FIFO 32 bits at a time and the final push marks the end, response or not.

 CMD is driven high whenever it is idle and released only from the end of a command to the end of its response.
 Left to its pull-up it picks up the data lines switching beside it, and the card takes that for a command.

 Half a bit time per instruction; the clock divider sets the rate. A Default Speed card changes CMD on the
 falling edge and a High Speed card on the rising edge, so the response is sampled by the instruction that makes
 the falling edge (hs = 0) or the rising edge (hs = 1): either way the value seen was launched a full period
 earlier, and the input synchroniser hides the edge being made.
----------------------------------------------------------------------------------------------------------------------*/
static void MIPS16 cmd_sm_setup(int hs, uint div)
{
    PIO pio = SDIO_PIO;
    const uint o = CMD_OFF;
    const uint A = hs ? RISE : FALL, B = hs ? FALL : RISE;
    const uint16_t prog[CMD_LEN] = {
        pio_encode_out(pio_x, 8),              /*  0 bits of response to read after its start bit, 0 = none */
        pio_encode_out(pio_y, 8),              /*  1 bits to send, less one */
        pio_encode_out(pio_null, 16),          /*  2 */
        pio_encode_set(pio_pindirs, 1) | FALL, /*  3 drive CMD */
        pio_encode_out(pio_pins, 1) | FALL,    /*  4 next bit on the falling edge */
        pio_encode_jmp_y_dec(o + 4) | RISE,    /*  5 */
        pio_encode_set(pio_pindirs, 0) | FALL, /*  6 release CMD */
        pio_encode_jmp_not_x(o + 13),          /*  7 */
        pio_encode_nop() | B,                  /*  8 wait for the start bit */
        pio_encode_jmp_pin(o + 8) | A,         /*  9 */
        pio_encode_jmp_x_dec(o + 11) | B,      /* 10 */
        pio_encode_in(pio_pins, 1) | A,        /* 11 */
        pio_encode_jmp_x_dec(o + 11) | B,      /* 12 */
        pio_encode_push(false, true),          /* 13 */
        pio_encode_set(pio_pindirs, 1),        /* 14 hold CMD high until the next command */
    };
    pio_sm_set_enabled(pio, SM_CMD, false);
    for (int i = 0; i < CMD_LEN; i++)
        pio->instr_mem[o + i] = prog[i];
    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_out_pins(&c, gp_cmd, 1);
    sm_config_set_set_pins(&c, gp_cmd, 1);
    sm_config_set_in_pins(&c, gp_cmd);
    sm_config_set_jmp_pin(&c, gp_cmd);
    sm_config_set_sideset(&c, 2, true, false);
    sm_config_set_sideset_pins(&c, gp_clk);
    sm_config_set_out_shift(&c, false, true, 32);
    sm_config_set_in_shift(&c, false, true, 32);
    sm_config_set_clkdiv_int_frac(&c, div, 0);
    sm_config_set_wrap(&c, o, o + CMD_LEN - 1);
    pio_sm_init(pio, SM_CMD, o, &c);
    pio_sm_exec(pio, SM_CMD, pio_encode_set(pio_pins, 1));
    pio_sm_exec(pio, SM_CMD, pio_encode_set(pio_pindirs, 1));
    pio_sm_set_enabled(pio, SM_CMD, true);
    cmd_hs = hs;
    cmd_div = div;
    /* 64 sent, up to 64 before the response starts, 136 of response: allow 400 bit times and a margin */
    cmd_timeout_us = (uint32_t)((uint64_t)800 * div * 1000000 / sdio_info.clk_sys) + 500;
}

/* Take the words of a command's result from the FIFO. */
static int cmd_collect(uint32_t *w, int n)
{
    uint64_t limit = time_us_64() + cmd_timeout_us;
    for (int i = 0; i < n; i++)
    {
        while (RXEMPTY(SM_CMD))
        {
            if (time_us_64() > limit)
            {
                COUNT(timeouts);
                cmd_sm_setup(cmd_hs, cmd_div); /* it is waiting for a start bit that never came */
                return E_TIMEOUT;
            }
        }
        w[i] = SDIO_PIO->rxf[SM_CMD];
    }
    return 0;
}

/* Send a command and collect the response: a uint32_t for the 48-bit ones, 16 bytes for R_136. The data state
   machine must be idle: both drive CLK. */
static int sdio_command(uint cmd, uint32_t arg, int rtype, void *resp)
{
    PIO pio = SDIO_PIO;
    uint32_t w[5];
    uint8_t b[6] = {0x40 | cmd, arg >> 24, arg >> 16, arg >> 8, arg, 0};
    int e;
    b[5] = (crc7(b, 5) << 1) | 1;
    while (!RXEMPTY(SM_CMD))
        (void)pio->rxf[SM_CMD];
    pio->txf[SM_CMD] = ((rtype == R_NONE ? 0 : (rtype == R_136 ? 135u : 47u)) << 24) | (63u << 16);
    pio->txf[SM_CMD] = 0xFFFF0000u | (b[0] << 8) | b[1];
    pio->txf[SM_CMD] = ((uint32_t)b[2] << 24) | (b[3] << 16) | (b[4] << 8) | b[5];
    if ((e = cmd_collect(w, rtype == R_NONE ? 1 : (rtype == R_136 ? 5 : 2))))
        return e;
    if (rtype == R_NONE)
        return 0;
    if (rtype == R_136)
    {
        /* 135 bits: the transmission bit, six reserved, then bits 127..0 of the register */
        uint8_t *r = resp;
        w[4] <<= 25;
        for (int i = 0; i < 16; i++)
        {
            uint o = 7 + 8 * i, k = o >> 5, s = o & 31;
            uint32_t v = w[k] << s;
            if (s > 24)
                v |= w[k + 1] >> (32 - s);
            r[i] = v >> 24;
        }
        if (crc7(r, 15) != (r[15] >> 1))
            return E_CRC;
        return 0;
    }
    /* 47 bits: transmission bit, index (6), payload (32), CRC7, end bit */
    uint32_t v = (w[0] << 7) | ((w[1] >> 8) & 0x7F);
    *(uint32_t *)resp = v;
    if (rtype == R_48)
    {
        uint8_t rb[5] = {(w[0] >> 25) & 0x7F, v >> 24, v >> 16, v >> 8, v};
        if (crc7(rb, 5) != ((w[1] >> 1) & 0x7F))
            return E_CRC;
        if (rb[0] != cmd)
            return E_RESP;
    }
    return 0;
}

/* Application command: CMD55 first. */
static int MIPS16 sdio_acmd(uint cmd, uint32_t arg, int rtype, void *resp)
{
    uint32_t r;
    int e = sdio_command(55, card_rca << 16, R_48, &r);
    if (e)
        return e;
    return sdio_command(cmd, arg, rtype, resp);
}

/* n x 32 clocks with CMD held high. */
static void MIPS16 sdio_idle_clocks(int n)
{
    uint32_t w;
    while (n--)
    {
        SDIO_PIO->txf[SM_CMD] = 31u << 16;
        SDIO_PIO->txf[SM_CMD] = 0xFFFFFFFFu;
        if (cmd_collect(&w, 1))
            return;
    }
}

/*----------------------------------------------------------------------------------------------------------------------
 The data state machine

 Receive. Two words start it: the number of blocks less one, then the nibbles to take from each block (data and
 CRC). For each block it clocks until D0 falls (the start bit) and then shifts the nibbles in, a byte to a push.
 The loop is three instructions, I0 (nop), I1 (the sample) and I2 (the jump), with the period T shared between
 them as delays. The rising and falling clock edges ride on whichever instructions put the sample `phase` cycles
 after the rising edge, so every one of the T sample points can be had. The wait for the start bit uses the same
 three slots, so it sees D0 at the same point in the period.

 Transmit. Three instructions: a nibble out, the falling edge, the rising edge. It runs for as long as the FIFO
 has bytes and stalls, clock high, when it has none. The nibble goes out shortly after the rising edge and not
 with the falling one: when several data lines switch together the ground of a card on long wires moves against
 ours, and with CLK low that can look like a clock edge to the card. With CLK high there is more room.
----------------------------------------------------------------------------------------------------------------------*/
static void MIPS16 dat_sm_setup(int mode)
{
    PIO pio = SDIO_PIO;
    const uint o = DAT_OFF;
    const uint T = dat_T, H = dat_H, L = T - H, p = dat_phase;
    pio_sm_set_enabled(pio, SM_DAT, false);
    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_out_pins(&c, gp_d0, 4);
    sm_config_set_set_pins(&c, gp_d0, 4);
    sm_config_set_in_pins(&c, gp_d0);
    sm_config_set_jmp_pin(&c, gp_d0);
    sm_config_set_sideset(&c, 2, true, false);
    sm_config_set_sideset_pins(&c, gp_clk);
    sm_config_set_clkdiv_int_frac(&c, dat_div, 0);
    if (mode == DAT_RX)
    {
        uint e0, e1, e2, d0, d1, d2;
        if (p == 0) /* sample with the rising edge */
            e0 = 0, e1 = RISE, e2 = FALL, d0 = 0, d1 = H - 1, d2 = L - 2;
        else if (p < H) /* rise, sample, fall */
            e0 = RISE, e1 = 0, e2 = FALL, d0 = p - 1, d1 = H - p - 1, d2 = L - 1;
        else if (p == H) /* sample with the falling edge */
            e0 = RISE, e1 = FALL, e2 = 0, d0 = H - 1, d1 = 0, d2 = L - 2;
        else /* rise, fall, sample */
            e0 = FALL, e1 = 0, e2 = RISE, d0 = p - H - 1, d1 = T - p - 1, d2 = H - 1;
        pio->instr_mem[o + 0] = pio_encode_pull(false, true);
        pio->instr_mem[o + 1] = pio_encode_mov(pio_y, pio_osr); /* blocks - 1 */
        pio->instr_mem[o + 2] = pio_encode_pull(false, true);   /* nibbles per block, stays in OSR */
        pio->instr_mem[o + 3] = pio_encode_mov(pio_x, pio_osr);
        pio->instr_mem[o + 4] = pio_encode_nop() | e0 | DLY(d0); /* wait for the start bit */
        pio->instr_mem[o + 5] = pio_encode_jmp_pin(o + 7) | e1 | DLY(d1);
        pio->instr_mem[o + 6] = pio_encode_jmp_x_dec(o + 8) | e2 | DLY(d2);
        pio->instr_mem[o + 7] = pio_encode_jmp(o + 4) | e2 | DLY(d2);
        pio->instr_mem[o + 8] = pio_encode_nop() | e0 | DLY(d0); /* the nibbles */
        pio->instr_mem[o + 9] = pio_encode_in(pio_pins, 4) | e1 | DLY(d1);
        pio->instr_mem[o + 10] = pio_encode_jmp_x_dec(o + 8) | e2 | DLY(d2);
        pio->instr_mem[o + 11] = pio_encode_jmp_y_dec(o + 3); /* next block */
        sm_config_set_wrap(&c, o, o + 11);
        sm_config_set_in_shift(&c, false, true, 8);
        sm_config_set_out_shift(&c, false, false, 32);
    }
    else
    {
        /* The nibble changes `hold` cycles after the rising edge, while CLK is still high: about 4 ns, which
           covers the card's 2 ns hold time and leaves the rest of the period as setup. */
        uint hold = (sdio_info.clk_sys / 1000000 * 4 + 999) / 1000;
        if (hold > H - 1)
            hold = H - 1;
        pio->instr_mem[o + 0] = pio_encode_out(pio_pins, 4) | DLY(H - hold - 1);
        pio->instr_mem[o + 1] = pio_encode_nop() | FALL | DLY(L - 1);
        pio->instr_mem[o + 2] = pio_encode_nop() | RISE | DLY(hold - 1);
        sm_config_set_wrap(&c, o, o + 2);
        sm_config_set_in_shift(&c, false, false, 32);
        sm_config_set_out_shift(&c, false, true, 8);
    }
    pio_sm_init(pio, SM_DAT, o, &c);
    pio_sm_exec(pio, SM_DAT, pio_encode_set(pio_pindirs, 0));
    dat_mode = mode;
    /* The receive program idles on a pull, with no side-set, so it can stay enabled. The transmit program
       stalls where the next rising edge would be a second one, so it is only enabled while a block goes out. */
    if (mode == DAT_RX)
        pio_sm_set_enabled(pio, SM_DAT, true);
}

/* Stop both DMA channels, whatever they are doing. */
static void dma_stop(void)
{
    hw_clear_bits(&dma_hw->ch[SDIO_DMA_DATA].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    hw_clear_bits(&dma_hw->ch[SDIO_DMA_CRC].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_hw->abort = (1u << SDIO_DMA_DATA) | (1u << SDIO_DMA_CRC);
    while (dma_hw->abort & ((1u << SDIO_DMA_DATA) | (1u << SDIO_DMA_CRC)))
        tight_loop_contents();
}

/* One clock by hand, on the data state machine's side-set, returning D0 as the card left it after the rising
   edge. Good in both speed modes: a Default Speed card changed D0 on the falling edge before, a High Speed card
   on this rising edge, and the wait covers its output delay. The data state machine must not be executing an
   instruction that carries a side-set while this is used. */
static int clk_bit(void)
{
    PIO pio = SDIO_PIO;
    pio->sm[SM_DAT].instr = pio_encode_nop() | RISE;
    busy_wait_at_least_cycles(bb_delay);
    int v = gpio_get(gp_d0);
    pio->sm[SM_DAT].instr = pio_encode_nop() | FALL;
    busy_wait_at_least_cycles(bb_delay);
    return v;
}

/* Clock the card until it lets D0 go (end of busy), then give it eight clocks more. */
static int sdio_wait_ready(uint ms)
{
    uint64_t limit = time_us_64() + (uint64_t)ms * 1000;
    uint n = 0;
    while (!clk_bit())
    {
        if (!(++n & 0x3F) && time_us_64() > limit)
        {
            COUNT(timeouts);
            return E_TIMEOUT;
        }
    }
    for (n = 0; n < 8; n++)
        clk_bit();
    return 0;
}

/* Receive nblk blocks of blksz bytes into buf, checking the CRC of each. The command that makes the card send
   them has already had its response. nblk is at most SDIO_CHUNK. */
static int sdio_rx(uint8_t *buf, uint blksz, uint nblk, uint ms)
{
    PIO pio = SDIO_PIO;
    int e = 0;
    uint done = 0;
    if (dat_mode != DAT_RX)
        dat_sm_setup(DAT_RX);
    while (!RXEMPTY(SM_DAT))
        (void)pio->rxf[SM_DAT];
    /* data to the buffer, then the 8 CRC bytes to crcbuf, then round again for the next block */
    dma_channel_config c = dma_channel_get_default_config(SDIO_DMA_CRC);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_dreq(&c, pio_get_dreq(pio, SM_DAT, false));
    channel_config_set_chain_to(&c, SDIO_DMA_DATA);
    dma_channel_configure(SDIO_DMA_CRC, &c, crcbuf, &pio->rxf[SM_DAT], 8, false);
    channel_config_set_chain_to(&c, SDIO_DMA_CRC);
    dma_channel_configure(SDIO_DMA_DATA, &c, buf, &pio->rxf[SM_DAT], blksz, true);
    pio->txf[SM_DAT] = nblk - 1;
    pio->txf[SM_DAT] = blksz * 2 + 16;
    uint64_t limit = time_us_64() + (uint64_t)ms * 1000;
    while (done < nblk)
    {
        uint got = (dma_hw->ch[SDIO_DMA_CRC].write_addr - (uintptr_t)crcbuf) >> 3;
        if (got > done)
        {
            uint64_t rx;
            memcpy(&rx, crcbuf + 8 * done, 8);
            if (crc16x4(buf + done * blksz, blksz) != __builtin_bswap64(rx))
            {
                COUNT(crc_errors);
                e = E_CRC;
                break;
            }
            done++;
            limit = time_us_64() + (uint64_t)ms * 1000;
        }
        else if (time_us_64() > limit)
        {
            COUNT(timeouts);
            e = E_TIMEOUT;
            break;
        }
    }
    dma_stop();
    if (e)
        dat_sm_setup(DAT_RX); /* it may still be clocking */
    return e;
}

/* Send one 512-byte block, whose CRC is crc, and wait for the card to accept and program it. While the block is
   on its way the CRC of the next one is worked out, if there is a next one. */
static int sdio_tx_block(const uint8_t *buf, uint64_t crc, const uint8_t *next, uint64_t *nextcrc)
{
    PIO pio = SDIO_PIO;
    uint64_t limit;
    int i, s;
    if (dat_mode != DAT_TX)
        dat_sm_setup(DAT_TX);
    pio_sm_exec(pio, SM_DAT, pio_encode_set(pio_pins, 0xF));
    pio_sm_exec(pio, SM_DAT, pio_encode_set(pio_pindirs, 0xF));
    /* three idle nibbles and the start nibble; the top byte of each FIFO word is what goes out */
    pio->txf[SM_DAT] = 0xFF000000u;
    pio->txf[SM_DAT] = 0xF0000000u;
    dma_channel_config c = dma_channel_get_default_config(SDIO_DMA_DATA);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, SM_DAT, true));
    dma_channel_configure(SDIO_DMA_DATA, &c, &pio->txf[SM_DAT], buf, 512, true);
    pio_sm_set_enabled(pio, SM_DAT, true);
    if (next)
        *nextcrc = crc16x4(next, 512);
    limit = time_us_64() + 100000;
    while (dma_hw->ch[SDIO_DMA_DATA].ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)
        if (time_us_64() > limit)
            goto timeout;
    /* the CRC, then the end nibble and one idle nibble more */
    for (i = 0; i < 9; i++)
    {
        while (TXFULL(SM_DAT))
            if (time_us_64() > limit)
                goto timeout;
        pio->txf[SM_DAT] = i < 8 ? (uint32_t)(crc >> (56 - 8 * i)) << 24 : 0xFF000000u;
    }
    /* wait for the state machine to run dry: FIFO empty and stalled on it */
    while (!TXEMPTY(SM_DAT))
        if (time_us_64() > limit)
            goto timeout;
    pio->fdebug = 1u << (PIO_FDEBUG_TXSTALL_LSB + SM_DAT);
    while (!(pio->fdebug & (1u << (PIO_FDEBUG_TXSTALL_LSB + SM_DAT))))
        if (time_us_64() > limit)
            goto timeout;
    pio_sm_set_enabled(pio, SM_DAT, false);
    pio_sm_exec(pio, SM_DAT, pio_encode_set(pio_pindirs, 0));
    /* the CRC status on D0: start bit, three bits, end bit, then busy */
    for (i = 0; i < 64 && clk_bit(); i++)
        ;
    if (i == 64)
    {
        COUNT(timeouts);
        return E_TIMEOUT;
    }
    s = clk_bit() << 2;
    s |= clk_bit() << 1;
    s |= clk_bit();
    clk_bit();
    if ((i = sdio_wait_ready(1000)))
        return i;
    if (s != 2)
    {
        if (s == 5)
            COUNT(crc_errors);
        return s == 5 ? E_CRC : E_WRITE;
    }
    return 0;
timeout:
    COUNT(timeouts);
    dma_stop();
    dat_sm_setup(DAT_TX);
    return E_TIMEOUT;
}

/*----------------------------------------------------------------------------------------------------------------------
 Reading and writing sectors
----------------------------------------------------------------------------------------------------------------------*/
/* Get the card back to the transfer state, ready for a command, whatever it was doing and whether or not it was
   doing anything. CMD12 is refused, unanswered, by a card with nothing in progress, and can be missed by one
   that is in the middle of sending data, so it is the card's own account of its state (CMD13) that counts. */
static int sdio_stop(void)
{
    uint32_t r;
    bool quiet = calibrating;
    int e = E_CARD;
    calibrating = true; /* a timeout here is not news */
    for (int i = 0; i < 4 && e; i++)
    {
        sdio_command(12, 0, R_48, &r);
        sdio_wait_ready(500);
        if (!sdio_command(13, card_rca << 16, R_48, &r) && ((r >> 9) & 15) == 4)
            e = 0;
    }
    calibrating = quiet;
    return e;
}

/* End an open read: stop the card and wait for it to be ready for a command. */
static void stream_close(void)
{
    uint32_t r;
    if (!stream_open)
        return;
    stream_open = false;
    if (!sdio_command(12, 0, R_48, &r) && !sdio_wait_ready(500))
        return;
    sdio_stop(); /* the card did not answer: make sure of it */
}

/* A read is left open when it ends: the card stays in the middle of CMD18 with the clock stopped, and a read
   that carries on from the same sector needs no command at all. */
static int read_once(uint8_t *buf, uint32_t sector, uint count, uint ms)
{
    uint32_t r;
    int e;
    if (!(stream_open && stream_next == sector))
    {
        stream_close();
        if ((e = sdio_command(18, (card_type & CT_BLOCK) ? sector : sector * 512, R_48, &r)))
            return e;
        if (r & R1_ERRORS)
            return E_CARD;
        stream_open = true;
    }
    stream_next = sector + count;
    while (count)
    {
        uint n = count > SDIO_CHUNK ? SDIO_CHUNK : count;
        if (NOT_SRAM(buf))
        {
            n = 1; /* a block at a time, by way of tmpblk (see NOT_SRAM) */
            if ((e = sdio_rx(tmpblk, 512, 1, ms)))
                return e;
            memcpy(buf, tmpblk, 512);
        }
        else if ((e = sdio_rx(buf, 512, n, ms)))
            return e;
        buf += n * 512;
        sector += n;
        count -= n;
    }
    return 0;
}

static int write_once(const uint8_t *buf, uint32_t sector, uint count)
{
    uint32_t r;
    uint64_t crc, nextcrc = 0;
    int e;
    stream_close();
    if (count > 1)
        sdio_acmd(23, count, R_48, &r); /* pre-erase; a refusal does not matter */
    if ((e = sdio_command(count > 1 ? 25 : 24, (card_type & CT_BLOCK) ? sector : sector * 512, R_48, &r)))
    {
        sdio_stop();
        return e;
    }
    if (r & R1_ERRORS)
    {
        sdio_stop();
        return E_CARD;
    }
    crc = crc16x4(buf, 512);
    for (uint i = 0; i < count && !e; i++)
    {
        const uint8_t *b = buf + i * 512;
        if (NOT_SRAM(b)) /* sent from tmpblk (see NOT_SRAM); the next block's CRC is worked out where it lies */
        {
            memcpy(tmpblk, b, 512);
            b = tmpblk;
        }
        e = sdio_tx_block(b, crc, i + 1 < count ? buf + (i + 1) * 512 : NULL, &nextcrc);
        crc = nextcrc;
    }
    if (!e && count > 1)
    {
        e = sdio_command(12, 0, R_48, &r);
        int e3 = sdio_wait_ready(1000);
        if (!e)
            e = e3;
    }
    if (e)
        sdio_stop();
    return e;
}

/*----------------------------------------------------------------------------------------------------------------------
 Timing
----------------------------------------------------------------------------------------------------------------------*/
/* A read with a CRC that changes nothing: the 64-byte SD Status. */
static int MIPS16 test_read(void)
{
    uint32_t r;
    int e = sdio_acmd(13, 0, R_48, &r);
    if (!e)
        e = sdio_rx(tmpblk, 64, 1, 20);
    if (e)
    {
        sdio_stop();
    }
    return e;
}

/* Read `blocks` sectors from `sector`, one at a time, as a test. */
static int MIPS16 test_blocks(uint32_t sector, int blocks)
{
    int e = 0;
    for (int k = 0; k < blocks && !e; k++)
        e = read_once(tmpblk, sector + k, 1, 50);
    stream_open = true; /* whatever happened, stop it */
    stream_close();
    return e;
}

/* Try every sample point and settle on the middle of the longest run of ones that work. The length of that run
   is returned. To pass, a point has to read the SD Status three times and then `blocks` sectors from `sector`. */
static int MIPS16 sdio_calibrate(uint32_t sector, int blocks)
{
    uint T = dat_T, ok = 0, best = 0, bestlen = 0;
    stream_close();
    calibrating = true;
    for (uint p = 0; p < T; p++)
    {
        int good = 1;
        dat_phase = p;
        dat_sm_setup(DAT_RX);
        for (int k = 0; k < 3 && good; k++)
            good = !test_read();
        if (good && blocks)
            good = !test_blocks(sector, blocks);
        if (good)
            ok |= 1u << p;
    }
    calibrating = false;
    for (uint s = 0; s < T; s++)
    {
        uint len = 0;
        while (len < T && (ok & (1u << ((s + len) % T))))
            len++;
        if (len > bestlen)
        {
            bestlen = len;
            best = (s + (len - 1) / 2) % T;
        }
    }
    sdio_info.phase_ok = ok;
    sdio_info.run = bestlen;
    sdio_info.phase = dat_phase = best;
    dat_sm_setup(DAT_RX);
    return bestlen;
}

static void MIPS16 set_T(uint T)
{
    dat_T = T;
    dat_H = T / 2;
    sdio_info.T = T;
    sdio_info.H = dat_H;
    sdio_info.div = dat_div;
    sdio_info.sd_hz = sdio_info.clk_sys / (T * dat_div);
}

/* Find a data clock with room to spare. The sample point moves in whole PIO cycles, and at the full clock rate
   the time for which the card's data is valid may be no more than a cycle or two wide. So starting from T cycles
   a bit, slow down a step at a time until three sample points in a row work on the test data: the middle one
   then has a whole cycle of margin either side. If no clock gives three, the widest run found is used, as long
   as it is more than a single point. */
static int MIPS16 sdio_settle(uint T, uint32_t sector, int blocks)
{
    uint bestT = 0, bestrun = 0;
    crc_since_cal = 0;
    for (; T <= SDIO_MAX_T; T++)
    {
        set_T(T);
        uint run = sdio_calibrate(sector, blocks);
        if (run >= 3)
            return 0;
        if (run > bestrun)
            bestrun = run, bestT = T;
    }
    if (bestrun < 2)
        return E_CRC;
    set_T(bestT);
    return sdio_calibrate(sector, blocks) ? 0 : E_CRC;
}

/* Sectors with something in them to calibrate on: the start of the first FAT. An empty card's is nearly all
   zeros, but then so is the rest of it. */
static uint32_t MIPS16 busy_sector(void)
{
    uint32_t part = 0, sector = 0;
    calibrating = true;
    if (!read_once(tmpblk, 0, 1, 100) && tmpblk[510] == 0x55 && tmpblk[511] == 0xAA)
    {
        if (tmpblk[0] != 0xEB && tmpblk[0] != 0xE9) /* a partition table, not a boot sector */
        {
            part = tmpblk[454] | (tmpblk[455] << 8) | (tmpblk[456] << 16) | ((uint32_t)tmpblk[457] << 24);
            if (read_once(tmpblk, part, 1, 100) || tmpblk[510] != 0x55 || tmpblk[511] != 0xAA)
                part = 0, tmpblk[14] = tmpblk[15] = 0;
        }
        sector = part + (tmpblk[14] | (tmpblk[15] << 8)); /* reserved sectors come before the FAT */
    }
    stream_open = true;
    stream_close();
    calibrating = false;
    return sector;
}

/* Build the timing for the present CPU speed and the card's speed mode. Commands go at 25 MHz or less. The data
   clock starts at the fastest the mode allows (50 MHz High Speed, 25 MHz Default Speed) and is settled first on
   the SD Status alone, which is enough to read the card at all, and then on 32 sectors of real data. A High
   Speed card's timing holds at any clock up to 50 MHz, so slowing down needs no word with the card. */
static int MIPS16 sdio_retime(int hs)
{
    uint32_t f = clock_get_hz(clk_sys);
    uint T = (f + 49999999) / 50000000;
    sdio_info.clk_sys = f;
    sdio_info.highspeed = hs;
    bb_delay = f / 30000000 + 4; /* 33 ns and the input synchroniser */
    cmd_sm_setup(hs, T);
    dat_div = hs ? 1 : 2;
    if (sdio_settle(T < 4 ? 4 : T, 0, 0))
        return E_CRC;
    return sdio_settle(dat_T, busy_sector(), 32);
}

/* A CRC error that a retry did not cure, or the third since the timing was settled: there is too little margin
   for these conditions (a warm card, a noisy supply, data busier than the calibration saw). Slow the data clock
   a step and settle again on the sectors that failed. CRC errors are not to be lived with: on the test rig, wiring
   poor enough to give them regularly also made the card send, now and then, wrong data with a good CRC. */
static void MIPS16 sdio_slower(uint32_t sector)
{
    sdio_info.recal++;
    sdio_settle(dat_T < SDIO_MAX_T ? dat_T + 1 : dat_T, sector, 32);
}

/* CMD6: ask about (mode 0) or switch (mode 1) the card's functions. The 64 bytes of status it sends as data are
   left in tmpblk. E_RESP: the card would not take the command. E_CRC: the status did not arrive intact. */
static int MIPS16 sdio_cmd6(uint32_t arg)
{
    uint32_t r;
    if (sdio_command(6, arg, R_48, &r))
        return E_RESP;
    if (sdio_rx(tmpblk, 64, 1, 100))
    {
        sdio_stop();
        return E_CRC;
    }
    return 0;
}

/*----------------------------------------------------------------------------------------------------------------------
 Boot: pins, PIO and DMA. Called from InitReservedIO when OPTION SDCARD SDIO is set.
----------------------------------------------------------------------------------------------------------------------*/
void MIPS16 sdio_init_pins(void)
{
    PIO pio = SDIO_PIO;
    static const uint16_t blank[CMD_LEN + DAT_LEN] = {0};
    static const pio_program_t whole = {.instructions = blank, .length = CMD_LEN + DAT_LEN, .origin = 0};
    static bool done = false;
    if (done)
        return;
    done = true;
    gp_clk = PinDef[Option.SD_CLK_PIN].GPno;
    gp_cmd = PinDef[Option.SD_MOSI_PIN].GPno;
    gp_d0 = PinDef[Option.SD_MISO_PIN].GPno;
    ExtCfg(Option.SD_CLK_PIN, EXT_BOOT_RESERVED, 0);
    ExtCfg(Option.SD_MOSI_PIN, EXT_BOOT_RESERVED, 0);
    piomap[1] |= (1ull << gp_clk) | (1ull << gp_cmd) | (0xFull << gp_d0);
    if (piomap[1] >> 32)
        pio_set_gpio_base(pio, 16);
    /* 4 mA and slow slew on every pin: ample for 50 MHz into a card, and far kinder to it than 8 mA fast. On a
       hand-wired test rig the stronger setting made the difference between a clean bus and regular errors. */
    for (int i = 0; i < 4; i++)
    {
        ExtCfg(PINMAP[gp_d0 + i], EXT_BOOT_RESERVED, 0);
        gpio_set_pulls(gp_d0 + i, true, false);
        gpio_set_drive_strength(gp_d0 + i, GPIO_DRIVE_STRENGTH_4MA);
        gpio_set_slew_rate(gp_d0 + i, GPIO_SLEW_RATE_SLOW);
        pio_gpio_init(pio, gp_d0 + i);
    }
    gpio_set_pulls(gp_cmd, true, false);
    gpio_set_drive_strength(gp_cmd, GPIO_DRIVE_STRENGTH_4MA);
    gpio_set_slew_rate(gp_cmd, GPIO_SLEW_RATE_SLOW);
    pio_gpio_init(pio, gp_cmd);
    gpio_disable_pulls(gp_clk);
    gpio_set_drive_strength(gp_clk, GPIO_DRIVE_STRENGTH_4MA);
    gpio_set_slew_rate(gp_clk, GPIO_SLEW_RATE_SLOW);
    pio_gpio_init(pio, gp_clk);
    PIO1 = false; /* not for user PIO programs */
    pio_sm_claim(pio, SM_CMD);
    pio_sm_claim(pio, SM_DAT);
    pio_add_program_at_offset(pio, &whole, 0); /* keeps the SDK's allocator off these slots */
    if (!dma_channel_is_claimed(SDIO_DMA_DATA))
        dma_channel_claim(SDIO_DMA_DATA);
    if (!dma_channel_is_claimed(SDIO_DMA_CRC))
        dma_channel_claim(SDIO_DMA_CRC);
    pio_sm_set_consecutive_pindirs(pio, SM_CMD, gp_clk, 1, true);
    pio_sm_set_consecutive_pindirs(pio, SM_CMD, gp_cmd, 1, false);
    pio_sm_set_consecutive_pindirs(pio, SM_DAT, gp_d0, 4, false);
    sdio_info.clk_sys = clock_get_hz(clk_sys);
    cmd_sm_setup(0, 255);
    pio_sm_exec(pio, SM_CMD, pio_encode_set(pio_pins, 1));
    pio_sm_exec(pio, SM_CMD, pio_encode_nop() | FALL);
}

/*----------------------------------------------------------------------------------------------------------------------
 Mount

 It takes nearly 200 commands, most of them ACMD41 asking whether the card is ready, and it used to end at the first
 reply that was lost or damaged: on wiring where that happens now and then, a card that reads (a read is tried four
 times) might not be mounted again ("SD Card not found" time after time, 17 December 2026). So a few lost replies in a
 row are allowed while the card gets ready, and the whole is done up to MOUNT_TRIES times, but not after a second: a
 card that never gets ready, or whose data lines are not all connected, takes that long to fail once. With no card it
 is over in about 10 ms.
----------------------------------------------------------------------------------------------------------------------*/
#define MOUNT_TRIES 4
#define MOUNT_LOST 4 /* replies lost one after another before the card is taken not to be there */

static DSTATUS MIPS16 sdio_mount(void)
{
    uint32_t r, f = clock_get_hz(clk_sys);
    int v2, e, lost = 0;
    uint64_t limit;
    SDCardStat |= STA_NOINIT;
    stream_open = false;
    card_type = 0;
    card_rca = 0;
    memset(&sdio_info, 0, sizeof(sdio_info));
    sdio_info.clk_sys = f;
    bb_delay = f / 30000000 + 4;
    dma_stop();
    dat_T = 8, dat_H = 4, dat_div = 2, dat_phase = 4; /* anything legal: the side-set pin is all that is used yet */
    dat_sm_setup(DAT_RX);

    /* identification, at 400 kHz or less */
    cmd_sm_setup(0, (f + 799999) / 800000);
    sdio_idle_clocks(3);
    sdio_command(0, 0, R_NONE, NULL);
    v2 = !sdio_command(8, 0x1AA, R_48, &r) && (r & 0xFFF) == 0x1AA;
    if (!v2)
        sdio_command(0, 0, R_NONE, NULL);
    limit = time_us_64() + 1000000;
    do
    {
        if (!sdio_acmd(41, v2 ? 0x50FF8000 : 0x00FF8000, R_48RAW, &r))
            lost = 0;
        else if (++lost > MOUNT_LOST)
            return SDCardStat; /* no card, or one that is in SPI mode until its power is cycled */
        else
            r = 0; /* ask again */
        if (time_us_64() > limit)
            return SDCardStat;
    } while (!(r & 0x80000000u));
    card_ocr = r;
    if (sdio_command(2, 0, R_136, card_cid))
        return SDCardStat;
    if (sdio_command(3, 0, R_48, &r))
        return SDCardStat;
    card_rca = r >> 16;
    if (sdio_command(9, card_rca << 16, R_136, card_csd))
        return SDCardStat;

    /* transfer, Default Speed: commands at 25 MHz or less */
    cmd_sm_setup(0, (f + 49999999) / 50000000);
    if (sdio_command(7, card_rca << 16, R_48, &r) || sdio_wait_ready(500))
        return SDCardStat;
    card_type = v2 ? ((card_ocr & 0x40000000) ? CT_SD2 | CT_BLOCK : CT_SD2) : CT_SD1;
    if (!(card_type & CT_BLOCK) && sdio_command(16, 512, R_48, &r))
        return SDCardStat;
    sdio_acmd(42, 0, R_48, &r); /* take the card's pull-up off D3 */
    if (sdio_acmd(6, 2, R_48, &r))
        return SDCardStat; /* four data lines */
    /* High Speed, if the card has it. The question is asked at Default Speed, where the card changes its outputs
       just after the falling clock edge. On poor wiring that is the moment at which four lines switching
       together can put a false edge on the card's clock, and a block is then a nibble short. So a damaged
       answer is not taken as a no: the switch is tried anyway, and what the card says afterwards, read with
       High Speed timing, decides. */
    dat_div = 2;
    set_T(f < 200000000 ? 4 : (f + 49999999) / 50000000);
    dat_phase = dat_H;
    dat_sm_setup(DAT_RX);
    e = sdio_cmd6(0x00FFFFF1);
    if (e == E_CRC || (!e && (tmpblk[13] & 2)))
    {
        sdio_cmd6(0x80FFFFF1);
        sdio_idle_clocks(1);
        /* 0x00FFFFFF changes nothing and reports the functions in use: 1 in group 1 is High Speed */
        if (sdio_retime(1) || sdio_cmd6(0x00FFFFFF) || (tmpblk[16] & 0x0F) != 1)
        {
            if (!e)
                return SDCardStat; /* it switched and cannot be read */
            sdio_info.highspeed = 0;
        }
    }
    if (!sdio_info.highspeed && sdio_retime(0))
        return SDCardStat; /* most likely D0-D3 are not all connected */
    sdio_info.type = card_type;
    SDCardStat &= ~STA_NOINIT;
    return SDCardStat;
}

DSTATUS MIPS16 sdio_disk_initialize(void)
{
    uint64_t limit = time_us_64() + 1000000;
    for (int i = 0; i < MOUNT_TRIES && (sdio_mount() & STA_NOINIT) && time_us_64() < limit; i++)
        ;
    return SDCardStat;
}

/*----------------------------------------------------------------------------------------------------------------------
 FatFS disk functions
----------------------------------------------------------------------------------------------------------------------*/
DRESULT sdio_disk_read(BYTE *buff, LBA_t sector, UINT count)
{
    int e = 0;
    if (!count)
        return RES_PARERR;
    if (SDCardStat & STA_NOINIT)
        return RES_NOTRDY;
    if (clock_get_hz(clk_sys) != sdio_info.clk_sys && sdio_retime(sdio_info.highspeed))
        return RES_ERROR;
    for (int attempt = 0; attempt < 4; attempt++)
    {
        if (!(e = read_once(buff, sector, count, 300)))
            return RES_OK;
        sdio_info.retries++;
        stream_open = false;
        sdio_stop(); /* the card may be anywhere */
        if (e == E_CRC && (attempt || ++crc_since_cal >= 3))
            sdio_slower(sector);
    }
    return RES_ERROR;
}

DRESULT sdio_disk_write(const BYTE *buff, LBA_t sector, UINT count)
{
    int e = 0;
    if (!count)
        return RES_PARERR;
    if (SDCardStat & STA_NOINIT)
        return RES_NOTRDY;
    if (clock_get_hz(clk_sys) != sdio_info.clk_sys && sdio_retime(sdio_info.highspeed))
        return RES_ERROR;
    for (int attempt = 0; attempt < 4; attempt++)
    {
        if (!(e = write_once(buff, sector, count)))
            return RES_OK;
        sdio_info.retries++;
        if (e == E_CRC && (attempt || ++crc_since_cal >= 3))
            sdio_slower(sector); /* the card saw a bad CRC: the same clock, the other direction */
    }
    return RES_ERROR;
}

DRESULT MIPS16 sdio_disk_ioctl(BYTE cmd, void *buff)
{
    uint32_t r;
    BYTE *csd = card_csd;
    if (SDCardStat & STA_NOINIT)
        return RES_NOTRDY;
    switch (cmd)
    {
    case CTRL_SYNC: /* writes are complete before sdio_disk_write returns */
        return RES_OK;
    case GET_SECTOR_COUNT:
        if ((csd[0] >> 6) == 1)
            *(DWORD *)buff = (csd[9] + ((DWORD)csd[8] << 8) + ((DWORD)(csd[7] & 63) << 16) + 1) << 10;
        else
        {
            BYTE n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
            DWORD csz = (csd[8] >> 6) + ((WORD)csd[7] << 2) + ((WORD)(csd[6] & 3) << 10) + 1;
            *(DWORD *)buff = csz << (n - 9);
        }
        return RES_OK;
    case GET_BLOCK_SIZE:
    case MMC_GET_SDSTAT:
        stream_close();
        if (sdio_acmd(13, 0, R_48, &r) || sdio_rx(tmpblk, 64, 1, 100))
        {
            sdio_stop();
            return RES_ERROR;
        }
        if (cmd == GET_BLOCK_SIZE)
            *(DWORD *)buff = 16UL << (tmpblk[10] >> 4);
        else
            memcpy(buff, tmpblk, 64);
        return RES_OK;
    case MMC_GET_TYPE:
        *(BYTE *)buff = card_type;
        return RES_OK;
    case MMC_GET_CSD:
        memcpy(buff, card_csd, 16);
        return RES_OK;
    case MMC_GET_CID:
        memcpy(buff, card_cid, 16);
        return RES_OK;
    case MMC_GET_OCR:
        /* CheckSDCard uses this, twice a second, to see whether the card is still there, so ask the card something.
           A failure has the card taken as removed, so one lost reply is not enough: sdio_stop asks four times more */
        stream_close();
        if (sdio_command(13, card_rca << 16, R_48, &r) && sdio_stop())
            return RES_ERROR;
        for (int i = 0; i < 4; i++)
            ((BYTE *)buff)[i] = card_ocr >> (24 - 8 * i);
        return RES_OK;
    case CTRL_POWER:
        stream_close();
        SDCardStat |= STA_NOINIT;
        return RES_OK;
    }
    return RES_PARERR;
}

#ifdef SDIO_DEBUG
/*----------------------------------------------------------------------------------------------------------------------
 Development aid, compiled in by SDIO_DEBUG (configuration.h):

   OPTION SDCARD SDIO TEST                      what the driver settled on, and its error counts
   OPTION SDCARD SDIO TEST sectors [, first]    time a raw read of that many sectors
   OPTION SDCARD SDIO TEST sectors, 0, 1        write that many sectors of pattern to B:/sdiotest.bin, timed
   OPTION SDCARD SDIO TEST sectors, 0, 2        read them back, timed, and check every word
   OPTION SDCARD SDIO TEST T, sector, 3         data clock of T PIO cycles a bit, calibrated on 32 sectors from there
----------------------------------------------------------------------------------------------------------------------*/
void MIPS16 sdio_debug(unsigned char *p)
{
    char s[160];
    getcsargs(&p, 5);
    if (argc == 0)
    {
        sprintf(s, "clk_sys %lu Hz, SD clock %lu Hz, T=%d H=%d div=%d, sample %d of mask 0x%X (run %d), %s Speed, type %d\r\n",
                sdio_info.clk_sys, sdio_info.sd_hz, sdio_info.T, sdio_info.H, sdio_info.div, sdio_info.phase,
                sdio_info.phase_ok, sdio_info.run, sdio_info.highspeed ? "High" : "Default", sdio_info.type);
        MMPrintString(s);
        sprintf(s, "CRC errors %lu, timeouts %lu, retries %lu, recalibrations %lu, status 0x%02X\r\n",
                sdio_info.crc_errors, sdio_info.timeouts, sdio_info.retries, sdio_info.recal, SDCardStat);
        MMPrintString(s);
        return;
    }
    uint n = getint(argv[0], 1, 0x7FFFFFFF), first = argc >= 3 ? getint(argv[2], 0, 0x7FFFFFFF) : 0;
    int mode = argc == 5 ? getint(argv[4], 1, 3) : 0;
    uint chunk = 128, left = n;
    uint64_t t, total = 0;
    if (mode == 3)
    {
        if (n < 4 || n > SDIO_MAX_T || (SDCardStat & STA_NOINIT))
            error("Invalid");
        set_T(n);
        int run = sdio_calibrate(first, 32);
        sprintf(s, "T=%d (%lu Hz): %d sample points in a row, mask 0x%X, using %d\r\n", dat_T, sdio_info.sd_hz, run,
                sdio_info.phase_ok, sdio_info.phase);
        MMPrintString(s);
        return;
    }
    uint8_t *buf = GetMemory(chunk * 512);
    if (mode == 0)
    {
        DRESULT res = RES_OK;
        t = time_us_64();
        for (uint sec = first; left && res == RES_OK;)
        {
            uint c = left > chunk ? chunk : left;
            res = disk_read(0, buf, sec, c);
            sec += c;
            left -= c;
        }
        total = time_us_64() - t;
        sprintf(s, "read %u sectors from %u: result %d, %lu us, %lu KB/s\r\n", n, first, res, (uint32_t)total,
                (uint32_t)((uint64_t)n * 512 * 1000 / (total ? total : 1)));
    }
    else
    {
        FIL *f = GetMemory(sizeof(FIL));
        FRESULT fr = FR_NOT_READY;
        UINT got;
        uint32_t x, bad = 0;
        if (InitSDCard())
            fr = f_open(f, "B:/sdiotest.bin", mode == 1 ? (FA_WRITE | FA_CREATE_ALWAYS) : FA_READ);
        for (uint k = 0; left && fr == FR_OK; k++)
        {
            uint c = left > chunk ? chunk : left;
            x = 0x12345678 + k;
            if (mode == 1)
                for (uint i = 0; i < c * 128; i++)
                {
                    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
                    ((uint32_t *)buf)[i] = x;
                }
            t = time_us_64();
            fr = mode == 1 ? f_write(f, buf, c * 512, &got) : f_read(f, buf, c * 512, &got);
            total += time_us_64() - t;
            if (fr == FR_OK && got != c * 512)
                fr = FR_DENIED;
            if (mode == 2)
                for (uint i = 0; i < c * 128; i++)
                {
                    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
                    if (((uint32_t *)buf)[i] != x && !bad++)
                    {
                        sprintf(s, "  first bad word at byte %lu: %08lX for %08lX\r\n", (uint32_t)(k * chunk * 512 + i * 4),
                                ((uint32_t *)buf)[i], x);
                        MMPrintString(s);
                    }
                }
            left -= c;
        }
        t = time_us_64();
        if (fr != FR_NOT_READY)
            f_close(f);
        total += time_us_64() - t;
        FreeMemory((void *)f);
        sprintf(s, "file %s %u sectors: result %d, %lu us, %lu KB/s, %lu bad words\r\n", mode == 1 ? "write" : "read", n,
                fr, (uint32_t)total, (uint32_t)((uint64_t)n * 512 * 1000 / (total ? total : 1)), bad);
    }
    FreeMemory(buf);
    MMPrintString(s);
}
#endif
#endif /* SDIOCARD */
