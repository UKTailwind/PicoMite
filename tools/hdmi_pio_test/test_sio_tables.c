/* Compare the production boot tables and blank lines with the verified
 * Stage 9 tables, without linking any old encoder into firmware. */
#include "hdmi_pio_sio.h"
#include "hdmi_pio_planar_pairs.h"
#include "hdmi_pio_sio_test.h"
#include <assert.h>
#include <stdio.h>

static pm_hdmi_sio_tables t;
static pm_hdmi_rgb121_encoder reference;
static pm_hdmi_pio_pixel palette[PM_HDMI_PIO_PIXEL_TABLE_COUNT];
static pm_hdmi_planar_pairs planar;
static pm_hdmi_mode1_line line;

int main(void)
{
    pm_hdmi_pio_pins pins = {8, 6, false, true};
    pm_hdmi_rgb121_init(&reference, palette, pins);
    pm_hdmi_planar_pairs_init(&planar, &reference, palette, pins);
    pm_hdmi_sio_tables_init(&t);
    for (unsigned c = 0; c < 256; ++c)
        assert(t.rb[c] == pm_hdmi_sio_rb(c));
    for (unsigned i = 0; i < 9 * 128; ++i)
        assert(t.green[i] == planar.g[i]);
    for (unsigned v = 0; v < 2; ++v) {
        pm_hdmi_sio_blank(&line, v != 0);
        for (unsigned x = 0; x < PM_HDMI_MODE1_WORDS; ++x) {
            unsigned idx = PM_HDMI_RGB121_CTRL_FIRST + (v ? 0 : 2) + (x >= 48);
            for (unsigned ch = 0; ch < 3; ++ch) {
                unsigned s = pm_hdmi_planar_symbol(palette[idx], ch, pins);
                assert(line.lane[ch][x] == (s | (s << 10)));
            }
        }
    }
    puts("PASS: 256 B/R expansion entries, 1152 green transitions, 2400 control words");
}
