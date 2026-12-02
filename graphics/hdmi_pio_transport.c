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
static const uint16_t *volatile next_line;
static pm_hdmi_pio_line_fn line_source;
static unsigned current_line;

static void __not_in_flash_func(pm_hdmi_pio_irq)(void)
{
    dma_hw->ints0 = 1u << dma_line_ctrl;
    if (++current_line == PM_HDMI_PIO_LINES) current_line = 0;
    next_line = line_source(current_line);
    __dmb();
}

void pm_hdmi_pio_start(unsigned pio_index, pm_hdmi_pio_pins pins,
                       const pm_hdmi_pio_pair *table, pm_hdmi_pio_line_fn line)
{
    if (!table || !line || ((uintptr_t)table & (PM_HDMI_PIO_TABLE_ALIGN - 1u)))
        panic("HDMI PIO: invalid table or line callback");
    if (clock_get_hz(clk_sys) < 252000000u)
        panic("HDMI PIO: clk_sys below 252 MHz");
    PIO pio = pio_get_instance(pio_index);
#if PICO_RP2350
    if ((pins.data_gpio >= 32 || pins.clock_gpio >= 32) &&
        pio_set_gpio_base(pio, 16) != 0)
        panic("HDMI PIO: GPIO base");
#endif
    unsigned sm_serial = pio_claim_unused_sm(pio, true);
    unsigned sm_addr = pio_claim_unused_sm(pio, true);
    int serial_off = pio_add_program(pio, &pm_hdmi_pio_serial_program);
    int addr_off = pio_add_program(pio, &pm_hdmi_pio_address_program);
    if (serial_off < 0 || addr_off < 0) panic("HDMI PIO: instruction memory");

    pio_sm_config ac = pm_hdmi_pio_address_program_get_default_config((uint)addr_off);
    sm_config_set_in_shift(&ac, true, false, 32);
    if (pio_sm_init(pio, sm_addr, (uint)addr_off, &ac) != 0)
        panic("HDMI PIO: address SM init");
    /* Load the table base into X after SM initialization. PUSH clears ISR. */
    pio_sm_put(pio, sm_addr, (uint32_t)((uintptr_t)table >> 13));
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

    dma_line = dma_claim_unused_channel(true);
    dma_line_ctrl = dma_claim_unused_channel(true);
    dma_symbols = dma_claim_unused_channel(true);
    dma_lookup = dma_claim_unused_channel(true);

    /* Source index stream -> address-generating SM. A 16-bit FIFO write
     * replicates the halfword; IN OSR,9 consumes the low 9 bits only. */
    dma_channel_config c = dma_channel_get_default_config(dma_line);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm_addr, true));
    channel_config_set_chain_to(&c, dma_line_ctrl);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_line, &c, &pio->txf[sm_addr], NULL,
                          PM_HDMI_PIO_LINE_PAIRS, false);

    c = dma_channel_get_default_config(dma_line_ctrl);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, false);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_line_ctrl, &c, &dma_hw->ch[dma_line].al3_read_addr_trig,
                          &next_line, 1, false);

    /* Four table words -> serializer, then request next lookup address. */
    c = dma_channel_get_default_config(dma_symbols);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm_serial, true));
    channel_config_set_chain_to(&c, dma_lookup);
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_symbols, &c, &pio->txf[sm_serial], NULL, 4, false);

    c = dma_channel_get_default_config(dma_lookup);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm_addr, false));
    channel_config_set_high_priority(&c, true);
    dma_channel_configure(dma_lookup, &c, &dma_hw->ch[dma_symbols].al3_read_addr_trig,
                          &pio->rxf[sm_addr], 1, false);

    line_source = line;
    current_line = 0;
    next_line = line_source(0);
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
    pio_sm_set_enabled(pio, sm_serial, true);
}
