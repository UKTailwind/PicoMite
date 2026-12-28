/* The Pimoroni Presto's panel (the PicoMitePresto, docs/Presto_Build.md): a 480 x 480 ST7701 with no memory of its own,
   so the picture is sent to it all the time, 18 bits a pixel, from MMBasic's RGB332 frame buffer. PIO0 has three state
   machines: the sync signals, the pixels, and a palette lookup that turns each byte of the frame buffer into the address
   of its entry in the 256-colour table (SPI-LCD.c's RGB332_LUT); four DMA channels join them. Drawing is then a write to
   the frame buffer, with no copy to the panel as the other buffered ones need.
   The PIO programs (graphics/presto), the timing and the panel's initialisation are from Pimoroni's presto repository:
   MIT licence, (c) 2024 Pimoroni Ltd (graphics/presto/LICENSE).
   The two interrupts are core 1's. They and all they touch are in the SRAM: they run while core 0 writes the flash. */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/spi.h"
#include "hardware/clocks.h"
#include "st7701_palette.pio.h"
#include "st7701_parallel.pio.h"
#include "st7701_timing.pio.h"
#include "ST7701.h"
#define P_PIO pio0 /* GP1-22: window 0. PIO1 is free for BASIC, and PIO2 is the radio's */
#define P_D0 1
#define P_HSYNC 19
#define P_DE 21
#define P_DOTCLK 22
#define P_CLK 26
#define P_DAT 27
#define P_CS 28
#define P_LCDRESET 44
#define LINES 480
#define V_PULSE 8
#define V_BACK (5 + V_PULSE)
#define V_DISPLAY (LINES + V_BACK)
#define V_FRONT (5 + V_DISPLAY)
#define H_FRONT 4
#define H_PULSE 16
#define H_BACK 30
#define H_DISPLAY 480
/* The DMA channels are fixed, as the others are (configuration.h): 0 and 1 are left for the radio, whose driver takes the
   lowest two that are unclaimed, and 4, 5 and 7 to 12 are PIO's, the ADC's and MEMORY COPY's */
#define P_DMA_LINE 2
#define P_DMA_NEXT 3
#define P_DMA_PIXEL 6 /* (PIO_TX_DMA3: the VGA222 displays', which this build cannot have) */
#define P_DMA_LOOKUP 15
uint32_t *ST7701Palette; /* 256 entries, 1 KB aligned (SPI-LCD.c's RGB332_LUT) */
volatile int ST7701Scroll;
static uint sm_par, sm_tim, sm_pal, off_par;
static uint8_t *fb;
static int width, height, row_shift;
static volatile int row;
static uint32_t *volatile next_line;
static int t_row, t_phase;

static void __isr __no_inline_not_in_flash_func(st_timing_isr)(void)
{
    while (!pio_sm_is_tx_fifo_full(P_PIO, sm_tim))
    {
        uint32_t v = (t_row >= V_PULSE) ? 0x80000000u : 0;
        if (t_phase == 0)
            v |= 0x4000B042u | ((H_FRONT - 3) << 16);
        else if (t_phase == 1)
            v |= 0x0000B042u | ((H_PULSE - 3) << 16);
        else if (t_phase == 2)
            v |= 0x40000000u | ((H_BACK - 3) << 16) | ((t_row >= V_BACK && t_row < V_DISPLAY) ? 0xD004u : 0xB042u);
        else
        {
            v |= 0x40000000u | ((H_DISPLAY - 3) << 16);
            v |= (t_row == V_DISPLAY) ? 0xD001u : (t_row >= V_BACK - 1 && t_row < V_DISPLAY) ? 0xD000u : 0xB042u;
            if (++t_row >= V_FRONT)
                t_row = 0;
        }
        pio_sm_put(P_PIO, sm_tim, v);
        t_phase = (t_phase + 1) & 3;
    }
}
static inline uint32_t *line_addr(int r)
{
    int y = (r >> row_shift) + ST7701Scroll; /* the hardware scroll the buffered panels' drawing expects */
    if (y >= height)
        y -= height;
    return (uint32_t *)(fb + y * width);
}
static void __isr __no_inline_not_in_flash_func(st_line_isr)(void)
{
    if (P_PIO->irq & 2)
    { /* a new frame */
        hw_clear_bits(&P_PIO->irq, 2);
        next_line = 0;
        dma_channel_abort(P_DMA_LINE);
        pio_sm_set_enabled(P_PIO, sm_par, false);
        pio_sm_clear_fifos(P_PIO, sm_par);
        pio_sm_restart(P_PIO, sm_par);
        pio_sm_exec(P_PIO, sm_par, pio_encode_jmp(off_par));
        pio_sm_set_enabled(P_PIO, sm_par, true);
        row = 0;
        next_line = line_addr(0);
        dma_channel_set_read_addr(P_DMA_LINE, line_addr(0), true);
    }
    else
    {
        hw_clear_bits(&P_PIO->irq, 1);
        next_line = (++row == LINES) ? 0 : line_addr(row);
    }
}
uint32_t ST7701Entry(uint32_t rgb)
{ /* RGB666 as the PIO wants it: bits reversed there, the low bit of red last */
    return ((rgb << 8) & 0xF8000000) | ((rgb << 11) & 0x07E00000) | ((rgb << 13) & 0x001F8000) | ((rgb >> 4) & 0x00004000);
}
static void MIPS16 st_cmd(uint8_t cmd, int n, const char *d)
{
    uint16_t w = cmd;
    gpio_put(P_CS, 0);
    spi_write16_blocking(spi1, &w, 1);
    while (n--)
    {
        w = 0x100 | (uint8_t)*d++;
        spi_write16_blocking(spi1, &w, 1);
    }
    gpio_put(P_CS, 1);
}
static const char init_seq[] = /* cmd, count, data */
    "\xFF\x05\x77\x01\x00\x00\x10" "\xC0\x02\x3b\x00" "\xC1\x02\x0d\x02" "\xC2\x02\x31\x01" "\xCD\x01\x08"
    "\xB0\x10\x00\x11\x18\x0e\x11\x06\x07\x08\x07\x22\x04\x12\x0f\xaa\x31\x18"
    "\xB1\x10\x00\x11\x19\x0e\x12\x07\x08\x08\x08\x22\x04\x11\x11\xa9\x32\x18" "\xC3\x03\x80\x2e\x0e"
    "\xFF\x05\x77\x01\x00\x00\x11" "\xB0\x01\x60" "\xB1\x01\x32" "\xB2\x01\x07" "\xB3\x01\x80" "\xB5\x01\x49"
    "\xB7\x01\x85" "\xB8\x01\x21" "\xC1\x01\x78" "\xC2\x01\x78"
    "\xE0\x03\x00\x1b\x02" "\xE1\x0B\x08\xa0\x00\x00\x07\xa0\x00\x00\x00\x44\x44"
    "\xE2\x0C\x11\x11\x44\x44\xed\xa0\x00\x00\xec\xa0\x00\x00" "\xE3\x04\x00\x00\x11\x11" "\xE4\x02\x44\x44"
    "\xE5\x10\x0a\xe9\xd8\xa0\x0c\xeb\xd8\xa0\x0e\xed\xd8\xa0\x10\xef\xd8\xa0" "\xE6\x04\x00\x00\x11\x11" "\xE7\x02\x44\x44"
    "\xE8\x10\x09\xe8\xd8\xa0\x0b\xea\xd8\xa0\x0d\xec\xd8\xa0\x0f\xee\xd8\xa0" "\xEB\x07\x02\x00\xe4\xe4\x88\x00\x40"
    "\xEC\x02\x3c\x00" "\xED\x10\xab\x89\x76\x54\x02\xff\xff\xff\xff\xff\xff\x20\x45\x67\x98\xba" "\x36\x01\x00"
    "\xFF\x05\x77\x01\x00\x00\x13" "\xE5\x01\xe4" "\xFF\x05\x77\x01\x00\x00\x00" "\x3A\x01\x66" "\x36\x01\x00"
    "\xFF\x05\x77\x01\x00\x00\x10" "\xC7\x01\x00" "\xFF\x05\x77\x01\x00\x00\x00" "\x21\x00";
static void MIPS16 dma_cfg(int ch, volatile void *to, const volatile void *from, int n, int dreq, bool inc, bool swap, int chain, bool go)
{
    dma_channel_config c = dma_channel_get_default_config(ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, inc);
    if (dreq >= 0)
        channel_config_set_dreq(&c, dreq);
    channel_config_set_bswap(&c, swap);
    if (chain >= 0)
        channel_config_set_chain_to(&c, chain);
    dma_channel_configure(ch, &c, to, from, n, go);
}
void MIPS16 ST7701Start(void) /* on core 1, which then takes the interrupts */
{
    PIO p = P_PIO;
    fb = FRAMEBUFFER;
    width = HRes;
    height = VRes;
    row_shift = (height == 240) ? 1 : 0;
    gpio_init(P_LCDRESET);
    gpio_put(P_LCDRESET, 1);
    gpio_set_dir(P_LCDRESET, GPIO_OUT);
    spi_init(spi1, 8000000);
    spi_set_format(spi1, 9, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_init(P_CS);
    gpio_put(P_CS, 1);
    gpio_set_dir(P_CS, GPIO_OUT);
    gpio_set_function(P_CLK, GPIO_FUNC_SPI);
    gpio_set_function(P_DAT, GPIO_FUNC_SPI);
    st_cmd(1, 0, NULL);
    busy_wait_ms(150);
    for (const char *q = init_seq; q < init_seq + sizeof(init_seq) - 1; q += 2 + q[1])
        st_cmd(q[0], q[1], q + 2);
    busy_wait_ms(1);
    st_cmd(0x11, 0, NULL);
    busy_wait_ms(120);
    st_cmd(0x29, 0, NULL);
    busy_wait_ms(50);
    pio_set_gpio_base(p, 0);
    for (int i = 0; i < 22; i++)
        pio_gpio_init(p, P_D0 + i);
    sm_par = pio_claim_unused_sm(p, true);
    sm_tim = pio_claim_unused_sm(p, true);
    sm_pal = pio_claim_unused_sm(p, true);
    uint off_tim = pio_add_program(p, &st7701_timing_program), off_pal = pio_add_program(p, &st7701_palette_program);
    off_par = pio_add_program(p, &st7701_parallel_18bpp_program);
    pio_sm_set_consecutive_pindirs(p, sm_par, P_D0, 22, true);
    uint32_t div = (clock_get_hz(clk_sys) + 33999999) / 34000000;
    if (width == 480)
    {
        if (div < 8)
            div = 8;
        div += div & 1;
    }
    pio_sm_config c = st7701_parallel_18bpp_program_get_default_config(off_par);
    sm_config_set_out_pins(&c, P_D0, 18);
    sm_config_set_sideset_pins(&c, P_DE);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_out_shift(&c, true, true, 32);
    sm_config_set_in_shift(&c, false, false, 32);
    sm_config_set_clkdiv_int_frac8(&c, width == 480 ? div / 2 : div, 0);
    pio_sm_init(p, sm_par, off_par, &c);
    pio_sm_exec(p, sm_par, pio_encode_out(pio_y, 32));
    pio_sm_put(p, sm_par, width / 2 - 1);
    pio_sm_set_enabled(p, sm_par, true);
    c = st7701_timing_program_get_default_config(off_tim);
    sm_config_set_out_pins(&c, P_HSYNC, 2);
    sm_config_set_sideset_pins(&c, P_DOTCLK);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_out_shift(&c, false, true, 32);
    sm_config_set_clkdiv_int_frac8(&c, div, 0);
    pio_sm_init(p, sm_tim, off_tim, &c);
    pio_sm_set_enabled(p, sm_tim, true);
    c = st7701_palette_program_get_default_config(off_pal);
    sm_config_set_out_shift(&c, false, true, 32);
    sm_config_set_in_shift(&c, true, true, 30);
    pio_sm_init(p, sm_pal, off_pal, &c);
    pio_sm_exec(p, sm_pal, pio_encode_out(pio_x, 32));
    pio_sm_put(p, sm_pal, (uintptr_t)ST7701Palette >> 10);
    pio_sm_set_enabled(p, sm_pal, true);
    dma_claim_mask(1u << P_DMA_LINE | 1u << P_DMA_NEXT | 1u << P_DMA_PIXEL | 1u << P_DMA_LOOKUP);
    dma_cfg(P_DMA_LINE, &p->txf[sm_pal], NULL, width / 4, pio_get_dreq(p, sm_pal, true), true, true, P_DMA_NEXT, false);
    dma_cfg(P_DMA_NEXT, &dma_hw->ch[P_DMA_LINE].al3_read_addr_trig, &next_line, 1, -1, false, false, -1, false);
    dma_cfg(P_DMA_PIXEL, &p->txf[sm_par], NULL, 1, pio_get_dreq(p, sm_par, true), false, false, P_DMA_LOOKUP, false);
    dma_cfg(P_DMA_LOOKUP, &dma_hw->ch[P_DMA_PIXEL].al3_read_addr_trig, &p->rxf[sm_pal], 1, pio_get_dreq(p, sm_pal, false), false, false, -1, true);
    hw_set_bits(&p->inte1, 0x010 << sm_tim);
    irq_set_exclusive_handler(pio_get_irq_num(p, 1), st_timing_isr);
    irq_set_priority(pio_get_irq_num(p, 1), 0x40);
    irq_set_enabled(pio_get_irq_num(p, 1), true);
    hw_set_bits(&p->inte0, 0x300);
    irq_set_exclusive_handler(pio_get_irq_num(p, 0), st_line_isr);
    irq_set_priority(pio_get_irq_num(p, 0), 0x40);
    irq_set_enabled(pio_get_irq_num(p, 0), true);
}
