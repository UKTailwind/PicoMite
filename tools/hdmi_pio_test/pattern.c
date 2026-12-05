#include "pattern.h"
#include <stdalign.h>
#include <string.h>

/* 0..255: all RGB121 pairs (neutral test levels).
 * 256..259: control pairs. 260..511: exact-colour bar symbol dictionary. */
alignas(PM_HDMI_PIO_TABLE_ALIGN) pm_hdmi_pio_pair pm_test_table[PM_HDMI_PIO_TABLE_COUNT];
static uint16_t blank[PM_HDMI_PIO_LINE_PAIRS], vsync[PM_HDMI_PIO_LINE_PAIRS];
static uint16_t grid[16][PM_HDMI_PIO_LINE_PAIRS], bars[PM_HDMI_PIO_LINE_PAIRS];
static unsigned dictionary_end;

static unsigned popcount(unsigned x)
{
    unsigned n = 0;
    for (; x; x &= x - 1) ++n;
    return n;
}

/* DVI TMDS encode including running disparity (ones minus zeros). */
static unsigned encode(unsigned v, int *rd)
{
    unsigned n = popcount(v), q = v & 1u;
    bool xnor = n > 4 || (n == 4 && !(v & 1u));
    for (unsigned i = 1; i < 8; ++i)
        q |= (((q >> (i - 1)) ^ (v >> i) ^ xnor) & 1u) << i;
    int balance = 2 * (int)popcount(q) - 8;
    unsigned m = !xnor, s;
    if (*rd == 0 || balance == 0)
        s = m ? q | 0x100u : (q ^ 0xffu) | 0x200u;
    else if ((*rd > 0) == (balance > 0))
        s = (q ^ 0xffu) | (m << 8) | 0x200u;
    else
        s = q | (m << 8);
    *rd += 2 * (int)popcount(s) - 10;
    return s;
}

/* Channels are B,G,R, transmitted least significant bit first.
 * Each FIFO word contains five samples of all six data pins. */
static void pack(uint32_t out[2], const unsigned s[3], pm_hdmi_pio_pins pins)
{
    out[0] = out[1] = 0;
    for (unsigned i = 0; i < 10; ++i) {
        unsigned sample = 0;
        for (unsigned lane = 0; lane < 3; ++lane) {
            unsigned channel = pins.red_first ? 2 - lane : lane;
            unsigned bit = (s[channel] >> i) & 1u;
            unsigned pair = bit | ((bit ^ 1u) << 1);
            if (pins.invert_data_pairs) pair ^= 3u;
            sample |= pair << (lane * 2);
        }
        out[i / 5] |= sample << ((i % 5) * 6);
    }
}

static void pixel(uint32_t out[2], unsigned c, bool neutral, int rd[3], pm_hdmi_pio_pins pins)
{
    /* Neutral levels have zero-disparity standard TMDS symbols at rd=0.
     * They make the static all-pairs grid valid without a per-pixel state.
     * This is only a diagnostic; the exact bars use 0/85/170/255. */
    const unsigned levels[4] = {neutral ? 16u : 0u, 85u, 170u, neutral ? 239u : 255u};
    unsigned bgr[3] = {levels[(c & 1u) * 3], levels[(c >> 1) & 3u], levels[((c >> 3) & 1u) * 3]};
    unsigned sym[3];
    for (unsigned ch = 0; ch < 3; ++ch) sym[ch] = encode(bgr[ch], &rd[ch]);
    pack(out, sym, pins);
}

static void control(pm_hdmi_pio_pair *p, unsigned h, unsigned v, pm_hdmi_pio_pins pins)
{
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    unsigned s[3] = {ctl[h | (v << 1)], ctl[0], ctl[0]};
    pack(p->word, s, pins);
    pack(p->word + 2, s, pins);
}

static void line_blank(uint16_t *line, unsigned v)
{
    /* 96 sync + 48 back porch + 640 active + 16 front porch = 800 pixels.
     * HSYNC and VSYNC are active low, so inactive level is 1. */
    for (unsigned i = 0; i < PM_HDMI_PIO_LINE_PAIRS; ++i)
        line[i] = (uint16_t)(PM_HDMI_PIO_CTRL_FIRST + (i >= 48) + (v << 1));
}

static unsigned dictionary_add(const pm_hdmi_pio_pair *p)
{
    for (unsigned i = 260; i < dictionary_end; ++i)
        if (!memcmp(p, pm_test_table + i, sizeof(*p))) return i;
    if (dictionary_end == PM_HDMI_PIO_TABLE_COUNT) return 0;
    pm_test_table[dictionary_end] = *p;
    return dictionary_end++;
}

unsigned pm_test_pattern_init(pm_hdmi_pio_pins pins)
{
    dictionary_end = 260;
    for (unsigned a = 0; a < 16; ++a)
        for (unsigned b = 0; b < 16; ++b) {
            int rd[3] = {0};
            pm_hdmi_pio_pair *p = &pm_test_table[a * 16 + b];
            pixel(p->word, a, true, rd, pins);
            pixel(p->word + 2, b, true, rd, pins);
            if (rd[0] || rd[1] || rd[2]) return 0;
        }
    for (unsigned v = 0; v < 2; ++v)
        for (unsigned h = 0; h < 2; ++h)
            control(&pm_test_table[PM_HDMI_PIO_CTRL_FIRST + h + 2 * v], h, v, pins);
    line_blank(blank, 1);
    line_blank(vsync, 0);
    for (unsigned y = 0; y < 16; ++y) {
        line_blank(grid[y], 1);
        for (unsigned x = 0; x < 320; ++x)
            grid[y][PM_HDMI_PIO_ACTIVE_PAIR + x] = (uint16_t)((x / 20) * 16 + y);
    }
    line_blank(bars, 1);
    int rd[3] = {0};
    for (unsigned x = 0; x < 320; ++x) {
        pm_hdmi_pio_pair p;
        pixel(p.word, x / 20, false, rd, pins);
        pixel(p.word + 2, x / 20, false, rd, pins);
        unsigned index = dictionary_add(&p);
        if (!index) return 0;
        bars[PM_HDMI_PIO_ACTIVE_PAIR + x] = (uint16_t)index;
    }
    return dictionary_end - 260;
}

const uint16_t *pm_test_pattern_line(unsigned line)
{
    if (line < 2) return vsync;
    if (line < PM_HDMI_PIO_ACTIVE_FIRST || line >= PM_HDMI_PIO_ACTIVE_FIRST + PM_HDMI_PIO_HEIGHT)
        return blank;
    unsigned y = line - PM_HDMI_PIO_ACTIVE_FIRST;
    if (y < 32) return bars;
    return grid[(y - 32) / 28];
}
