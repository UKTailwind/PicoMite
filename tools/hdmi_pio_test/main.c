#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "pattern.h"

int main(void)
{
#if PICO_RP2040
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    sleep_ms(10);
#endif
    set_sys_clock_khz(252000, true);
    const pm_hdmi_pio_pins pins = {
        .data_gpio = PM_TEST_DATA_GPIO,
        .clock_gpio = PM_TEST_CLOCK_GPIO,
        .red_first = PM_TEST_ZERO,
        .invert_data_pairs = !PM_TEST_ZERO
    };
    if (!pm_test_pattern_init(pins)) panic("HDMI PIO: invalid test pattern");
    pm_hdmi_pio_start(0, pins, pm_test_table, pm_test_pattern_line);
    while (true) tight_loop_contents();
}
