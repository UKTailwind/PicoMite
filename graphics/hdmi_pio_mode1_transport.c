#include "hdmi_pio_mode1.h"
#include "hdmi_pio_mode1.pio.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"

static PIO video_pio;
static unsigned data_dma[3], ctrl_dma[3];
static const uint32_t *volatile next_lane[3];
static unsigned ctrl_mask, completed, current_line, stall_mask;
static volatile unsigned stalls;
static pm_hdmi_mode1_source line_source;

unsigned __not_in_flash_func(pm_hdmi_mode1_stall_lines)(void)
{
    return stalls;
}

static void __not_in_flash_func(publish)(const pm_hdmi_mode1_line *line)
{
    for (unsigned c = 0; c < 3; ++c) next_lane[c] = line->lane[c];
    __dmb();
}

static void __not_in_flash_func(line_irq)(void)
{
    /* Each independent controller acknowledges that it has consumed the
     * current line pointer. Never publish a new pointer for any lane until
     * ALL three have consumed the old one, even if IRQs arrive separately. */
    unsigned done = dma_hw->ints0 & ctrl_mask;
    dma_hw->ints0 = done;
    completed |= done;
    if (completed != ctrl_mask) return;
    completed = 0;
    if (video_pio->fdebug & stall_mask) {
        video_pio->fdebug = stall_mask;
        ++stalls;
    }
    if (++current_line == PM_HDMI_PIO_LINES) current_line = 0;
    publish(line_source(current_line));
}

static void configure_pair(PIO pio, unsigned sm, unsigned pin, bool invert)
{
    for (unsigned i = 0; i < 2; ++i) {
        pio_gpio_init(pio, pin + i);
        gpio_set_drive_strength(pin + i, GPIO_DRIVE_STRENGTH_12MA);
        gpio_set_slew_rate(pin + i, GPIO_SLEW_RATE_FAST);
        gpio_set_outover(pin + i, invert ? GPIO_OVERRIDE_INVERT : GPIO_OVERRIDE_NORMAL);
    }
    if (pio_sm_set_consecutive_pindirs(pio, sm, pin, 2, true) != 0)
        panic("HDMI MODE1: pin directions");
}

static void start(unsigned pio_index, pm_hdmi_pio_pins pins,
                  pm_hdmi_mode1_source source, const unsigned *data, const unsigned *control)
{
    if (!source || clock_get_hz(clk_sys) < 252000000u)
        panic("HDMI MODE1: invalid clock or callback");
    PIO pio = pio_get_instance(pio_index);
#if PICO_RP2350
    if ((pins.data_gpio >= 32 || pins.clock_gpio >= 32) &&
        pio_set_gpio_base(pio, 16) != 0) panic("HDMI MODE1: GPIO base");
#endif
    unsigned sm[3], sm_mask = 0;
    for (unsigned c = 0; c < 3; ++c) {
        sm[c] = pio_claim_unused_sm(pio, true);
        sm_mask |= 1u << sm[c];
    }
    unsigned clk_sm = pio_claim_unused_sm(pio, true);
    sm_mask |= 1u << clk_sm;
    int off = pio_add_program(pio, &pm_hdmi_mode1_lane_program);
    int clk_off = pio_add_program(pio, &pm_hdmi_mode1_clock_program);
    if (off != 0 || clk_off < 0) panic("HDMI MODE1: PIO program placement");
    float divider = (float)clock_get_hz(clk_sys) / 252000000.0f;
    video_pio = pio;
    current_line = stalls = completed = ctrl_mask = stall_mask = 0;
    line_source = source;
    publish(source(0));
    for (unsigned c = 0; c < 3; ++c) {
        unsigned pin = pins.data_gpio + 2u * (pins.red_first ? 2u - c : c);
        pio_sm_config cfg = pm_hdmi_mode1_lane_program_get_default_config(0);
        sm_config_set_sideset_pins(&cfg, pin);
        sm_config_set_out_shift(&cfg, true, true, 20);
        sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TX);
        sm_config_set_clkdiv(&cfg, divider);
        if (pio_sm_init(pio, sm[c], 0, &cfg) != 0) panic("HDMI MODE1: lane init");
        configure_pair(pio, sm[c], pin, pins.invert_data_pairs);
        stall_mask |= 1u << (PIO_FDEBUG_TXSTALL_LSB + sm[c]);
        if (data) {
            data_dma[c] = data[c];
            ctrl_dma[c] = control[c];
            dma_channel_claim(data_dma[c]);
            dma_channel_claim(ctrl_dma[c]);
        } else {
            data_dma[c] = dma_claim_unused_channel(true);
            ctrl_dma[c] = dma_claim_unused_channel(true);
        }
        ctrl_mask |= 1u << ctrl_dma[c];
        dma_channel_config d = dma_channel_get_default_config(data_dma[c]);
        channel_config_set_transfer_data_size(&d, DMA_SIZE_32);
        channel_config_set_read_increment(&d, true);
        channel_config_set_write_increment(&d, false);
        channel_config_set_high_priority(&d, true);
        channel_config_set_dreq(&d, pio_get_dreq(pio, sm[c], true));
        channel_config_set_chain_to(&d, ctrl_dma[c]);
        dma_channel_configure(data_dma[c], &d, &pio->txf[sm[c]], NULL,
                              PM_HDMI_MODE1_WORDS, false);
        d = dma_channel_get_default_config(ctrl_dma[c]);
        channel_config_set_transfer_data_size(&d, DMA_SIZE_32);
        channel_config_set_read_increment(&d, false);
        channel_config_set_write_increment(&d, false);
        channel_config_set_high_priority(&d, true);
        dma_channel_configure(ctrl_dma[c], &d, &dma_hw->ch[data_dma[c]].al3_read_addr_trig,
                              &next_lane[c], 1, false);
        dma_channel_acknowledge_irq0(ctrl_dma[c]);
        dma_channel_set_irq0_enabled(ctrl_dma[c], true);
    }
    pio_sm_config cfg = pm_hdmi_mode1_clock_program_get_default_config((uint)clk_off);
    sm_config_set_set_pins(&cfg, pins.clock_gpio, 2);
    sm_config_set_clkdiv(&cfg, divider);
    if (pio_sm_init(pio, clk_sm, (uint)clk_off, &cfg) != 0) panic("HDMI MODE1: clock init");
    configure_pair(pio, clk_sm, pins.clock_gpio, false);
    irq_set_exclusive_handler(DMA_IRQ_0, line_irq);
    irq_set_priority(DMA_IRQ_0, 0);
    irq_set_enabled(DMA_IRQ_0, true);
    dma_start_channel_mask(ctrl_mask);
    for (unsigned c = 0; c < 3; ++c)
        while (!pio_sm_is_tx_fifo_full(pio, sm[c])) tight_loop_contents();
    pio->fdebug = stall_mask;
    pio_enable_sm_mask_in_sync(pio, sm_mask);
}

void pm_hdmi_mode1_start(unsigned pio_index, pm_hdmi_pio_pins pins,
                         pm_hdmi_mode1_source source)
{
    start(pio_index, pins, source, NULL, NULL);
}

void pm_hdmi_mode1_start_fixed(unsigned pio_index, pm_hdmi_pio_pins pins,
    pm_hdmi_mode1_source source, const unsigned data[3], const unsigned control[3])
{
    start(pio_index, pins, source, data, control);
}
