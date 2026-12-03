/* PIO/DMA transport derived from the topology in murm386/drivers/hdmi/hdmi.c.
 * No dependency on MMBasic, VGA registers, framebuffer or HSTX. */
#include "hdmi_pio_transport.h"
#include "hdmi_pio_transport.pio.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"

static unsigned dma_line, dma_line_ctrl, dma_symbols, dma_lookup;
static const void *volatile next_line;
static pm_hdmi_pio_pixel_line_fn pixel_source;
static pm_hdmi_pio_raw_line_fn raw_source;
static PIO scanout_pio;
static uint32_t stall_mask;
static volatile unsigned stall_lines;
static pm_hdmi_pio_line_fn line_source;
static unsigned current_line;

unsigned __not_in_flash_func(pm_hdmi_pio_stall_lines)(void)
{
    return stall_lines;
}

static void __not_in_flash_func(pm_hdmi_pio_irq)(void)
{
    dma_hw->ints0 = 1u << dma_line_ctrl;
    if (++current_line == PM_HDMI_PIO_LINES) current_line = 0;
    if (scanout_pio->fdebug & stall_mask) {
        scanout_pio->fdebug = stall_mask;
        ++stall_lines;
    }
    next_line = raw_source ? (const void *)raw_source(current_line)
                           : pixel_source ? (const void *)pixel_source(current_line)
                             : (const void *)line_source(current_line);
    __dmb();
}

static void start(unsigned pio_index, pm_hdmi_pio_pins pins, const void *table,
                  pm_hdmi_pio_line_fn line, pm_hdmi_pio_pixel_line_fn pixels,
                  const pm_hdmi_pio_resources *resources)
{
    const bool single = pixels != NULL;
    unsigned align = single ? PM_HDMI_PIO_PIXEL_TABLE_ALIGN : PM_HDMI_PIO_TABLE_ALIGN;
    if (!table || (!line && !pixels) || ((uintptr_t)table & (align - 1u)))
        panic("HDMI PIO: invalid table or line callback");
    if (clock_get_hz(clk_sys) < 252000000u)
        panic("HDMI PIO: clk_sys below 252 MHz");
    PIO pio = pio_get_instance(pio_index);
#if PICO_RP2350
    if ((pins.data_gpio >= 32 || pins.clock_gpio >= 32) &&
        pio_set_gpio_base(pio, 16) != 0)
        panic("HDMI PIO: GPIO base");
#endif
    unsigned sm_serial, sm_addr;
    if (resources) {
        sm_serial = resources->serial_sm;
        sm_addr = resources->address_sm;
        pio_sm_claim(pio, sm_serial);
        pio_sm_claim(pio, sm_addr);
    } else {
        sm_serial = pio_claim_unused_sm(pio, true);
        sm_addr = pio_claim_unused_sm(pio, true);
    }
    int serial_off = pio_add_program(pio, &pm_hdmi_pio_serial_program);
    int addr_off = pio_add_program(pio, single ? &pm_hdmi_pio_pixel_address_program
                                               : &pm_hdmi_pio_address_program);
    if (serial_off < 0 || addr_off < 0) panic("HDMI PIO: instruction memory");

    pio_sm_config ac = single ? pm_hdmi_pio_pixel_address_program_get_default_config((uint)addr_off)
                              : pm_hdmi_pio_address_program_get_default_config((uint)addr_off);
    sm_config_set_in_shift(&ac, true, false, 32);
    if (pio_sm_init(pio, sm_addr, (uint)addr_off, &ac) != 0)
        panic("HDMI PIO: address SM init");
    /* Load the table base into X after SM initialization. PUSH clears ISR. */
    pio_sm_put(pio, sm_addr, (uint32_t)((uintptr_t)table >> (single ? 11 : 13)));
    pio_sm_exec_wait_blocking(pio, sm_addr, pio_encode_pull(false, true));
    pio_sm_exec_wait_blocking(pio, sm_addr, pio_encode_mov(pio_x, pio_osr));
    pio_sm_exec_wait_blocking(pio, sm_addr, pio_encode_mov(pio_isr, pio_null));

    pio_sm_config sc = pm_hdmi_pio_serial_program_get_default_config((uint)serial_off);
    sm_config_set_out_pins(&sc, pins.data_gpio, 6);
    sm_config_set_sideset_pins(&sc, pins.clock_gpio);
    sm_config_set_out_shift(&sc, true, true, 30);
    sm_config_set_fifo_join(&sc, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&sc, (float)clock_get_hz(clk_sys) / 252000000.0f);
    if (pio_sm_init(pio, sm_serial, (uint)serial_off, &sc) != 0)
        panic("HDMI PIO: serial SM init");
    for (unsigned i = 0; i < 8; ++i) {
        unsigned pin = i < 6 ? pins.data_gpio + i : pins.clock_gpio + i - 6;
        pio_gpio_init(pio, pin);
        gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
        gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
    }
    pio_sm_set_consecutive_pindirs(pio, sm_serial, pins.data_gpio, 6, true);
    pio_sm_set_consecutive_pindirs(pio, sm_serial, pins.clock_gpio, 2, true);

    if (resources) {
        dma_line = resources->line_dma;
        dma_line_ctrl = resources->control_dma;
        dma_symbols = resources->symbols_dma;
        dma_lookup = resources->lookup_dma;
        dma_channel_claim(dma_line);
        dma_channel_claim(dma_line_ctrl);
        dma_channel_claim(dma_symbols);
        dma_channel_claim(dma_lookup);
    } else {
        dma_line = dma_claim_unused_channel(true);
        dma_line_ctrl = dma_claim_unused_channel(true);
        dma_symbols = dma_claim_unused_channel(true);
        dma_lookup = dma_claim_unused_channel(true);
    }

    /* Narrow FIFO writes replicate the byte/halfword; IN consumes only
     * the low 8 or 9 bits. The line always occupies 800 SRAM bytes. */
    dma_channel_config c = dma_channel_get_default_config(dma_line);
    channel_config_set_transfer_data_size(&c, single ? DMA_SIZE_8 : DMA_SIZE_16);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm_addr, true));
    channel_config_set_chain_to(&c, dma_line_ctrl);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_line, &c, &pio->txf[sm_addr], NULL,
                          single ? 2 * PM_HDMI_PIO_LINE_PAIRS : PM_HDMI_PIO_LINE_PAIRS, false);

    c = dma_channel_get_default_config(dma_line_ctrl);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, false);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_line_ctrl, &c, &dma_hw->ch[dma_line].al3_read_addr_trig,
                          &next_line, 1, false);

    /* Two/four table words -> serializer, then request next lookup address. */
    c = dma_channel_get_default_config(dma_symbols);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm_serial, true));
    channel_config_set_chain_to(&c, dma_lookup);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_symbols, &c, &pio->txf[sm_serial], NULL, single ? 2 : 4, false);

    c = dma_channel_get_default_config(dma_lookup);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm_addr, false));
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_lookup, &c, &dma_hw->ch[dma_symbols].al3_read_addr_trig,
                          &pio->rxf[sm_addr], 1, false);

    scanout_pio = pio;
    stall_mask = 1u << (PIO_FDEBUG_TXSTALL_LSB + sm_serial);
    stall_lines = 0;
    pio->fdebug = stall_mask;
    line_source = line;
    pixel_source = pixels;
    raw_source = NULL;
    current_line = 0;
    next_line = single ? (const void *)pixels(0) : (const void *)line(0);
    dma_channel_acknowledge_irq0(dma_line_ctrl);
    dma_channel_set_irq0_enabled(dma_line_ctrl, true);
    irq_set_exclusive_handler(DMA_IRQ_0, pm_hdmi_pio_irq);
    irq_set_priority(DMA_IRQ_0, 0);
    irq_set_enabled(DMA_IRQ_0, true);
    pio_sm_set_enabled(pio, sm_addr, true);
    dma_channel_start(dma_lookup);
    dma_channel_start(dma_line_ctrl);
    /* Fill the serializer FIFO before releasing the bit clock. */
    while (!pio_sm_is_tx_fifo_full(pio, sm_serial)) tight_loop_contents();
    pio->fdebug = stall_mask;
    pio_sm_set_enabled(pio, sm_serial, true);
}

void pm_hdmi_pio_start(unsigned pio_index, pm_hdmi_pio_pins pins,
                       const pm_hdmi_pio_pair *table, pm_hdmi_pio_line_fn line)
{
    start(pio_index, pins, table, line, NULL, NULL);
}

void pm_hdmi_pio_start_pixels(unsigned pio_index, pm_hdmi_pio_pins pins,
                              const pm_hdmi_pio_pixel *table,
                              pm_hdmi_pio_pixel_line_fn line,
                              const pm_hdmi_pio_resources *resources)
{
    start(pio_index, pins, table, NULL, line, resources);
}

/* Bypass the per-pixel DMA lookup chain. The serializer itself is unchanged. */
void pm_hdmi_pio_start_raw(unsigned pio_index, pm_hdmi_pio_pins pins,
                           pm_hdmi_pio_raw_line_fn line,
                           unsigned serial_sm, unsigned line_dma,
                           unsigned control_dma)
{
    if (!line || line_dma == control_dma || clock_get_hz(clk_sys) < 252000000u)
        panic("HDMI PIO: invalid raw configuration");
    PIO pio = pio_get_instance(pio_index);
#if PICO_RP2350
    if ((pins.data_gpio >= 32 || pins.clock_gpio >= 32) &&
        pio_set_gpio_base(pio, 16) != 0)
        panic("HDMI PIO: GPIO base");
#endif
    pio_sm_claim(pio, serial_sm);
    int off = pio_add_program(pio, &pm_hdmi_pio_serial_program);
    if (off < 0) panic("HDMI PIO: instruction memory");
    pio_sm_config sc = pm_hdmi_pio_serial_program_get_default_config((uint)off);
    sm_config_set_out_pins(&sc, pins.data_gpio, 6);
    sm_config_set_sideset_pins(&sc, pins.clock_gpio);
    sm_config_set_out_shift(&sc, true, true, 30);
    sm_config_set_fifo_join(&sc, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&sc, (float)clock_get_hz(clk_sys) / 252000000.0f);
    if (pio_sm_init(pio, serial_sm, (uint)off, &sc) != 0)
        panic("HDMI PIO: serial SM init");
    for (unsigned i = 0; i < 8; ++i) {
        unsigned pin = i < 6 ? pins.data_gpio + i : pins.clock_gpio + i - 6;
        pio_gpio_init(pio, pin);
        gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
        gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
    }
    pio_sm_set_consecutive_pindirs(pio, serial_sm, pins.data_gpio, 6, true);
    pio_sm_set_consecutive_pindirs(pio, serial_sm, pins.clock_gpio, 2, true);

    dma_line = line_dma;
    dma_line_ctrl = control_dma;
    dma_channel_claim(dma_line);
    dma_channel_claim(dma_line_ctrl);
    dma_channel_config c = dma_channel_get_default_config(dma_line);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, serial_sm, true));
    channel_config_set_chain_to(&c, dma_line_ctrl);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_line, &c, &pio->txf[serial_sm], NULL,
                          PM_HDMI_PIO_RAW_WORDS, false);

    c = dma_channel_get_default_config(dma_line_ctrl);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, false);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_line_ctrl, &c, &dma_hw->ch[dma_line].al3_read_addr_trig,
                          &next_line, 1, false);

    scanout_pio = pio;
    stall_mask = 1u << (PIO_FDEBUG_TXSTALL_LSB + serial_sm);
    stall_lines = 0;
    raw_source = line;
    pixel_source = NULL;
    line_source = NULL;
    current_line = 0;
    next_line = line(0);
    dma_channel_acknowledge_irq0(dma_line_ctrl);
    dma_channel_set_irq0_enabled(dma_line_ctrl, true);
    irq_set_exclusive_handler(DMA_IRQ_0, pm_hdmi_pio_irq);
    irq_set_priority(DMA_IRQ_0, 0);
    irq_set_enabled(DMA_IRQ_0, true);
    dma_channel_start(dma_line_ctrl);
    while (!pio_sm_is_tx_fifo_full(pio, serial_sm)) tight_loop_contents();
    pio->fdebug = stall_mask;
    pio_sm_set_enabled(pio, serial_sm, true);
}
