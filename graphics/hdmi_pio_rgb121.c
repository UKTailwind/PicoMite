#include "hdmi_pio_rgb121.h"

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#include "pico.h"
#define PM_RGB121_RAM(name) __not_in_flash_func(name)
#else
#define PM_RGB121_RAM(name) name
#endif

static unsigned popcount(unsigned x)
{
    unsigned n = 0;
    for (; x; x &= x - 1) ++n;
    return n;
}

/* Reference DVI TMDS symbol encoding (same algorithm as the stage-1 test).
 * The sign alone determines the choice for the four RGB121 component levels. */
static unsigned encode(unsigned v, int rd)
{
    unsigned n = popcount(v), q = v & 1u;
    bool xnor = n > 4 || (n == 4 && !(v & 1u));
    for (unsigned i = 1; i < 8; ++i)
        q |= (((q >> (i - 1)) ^ (v >> i) ^ xnor) & 1u) << i;
    int balance = 2 * (int)popcount(q) - 8;
    unsigned m = !xnor;
    if (rd == 0 || balance == 0)
        return m ? q | 0x100u : (q ^ 0xffu) | 0x200u;
    if ((rd > 0) == (balance > 0))
        return (q ^ 0xffu) | (m << 8) | 0x200u;
    return q | (m << 8);
}

static void pack(pm_hdmi_pio_pixel *p, const unsigned s[3], pm_hdmi_pio_pins pins)
{
    p->word[0] = p->word[1] = 0;
    for (unsigned i = 0; i < 10; ++i) {
        unsigned sample = 0;
        for (unsigned lane = 0; lane < 3; ++lane) {
            unsigned channel = pins.red_first ? 2 - lane : lane;
            unsigned bit = (s[channel] >> i) & 1u;
            unsigned pair = bit | ((bit ^ 1u) << 1);
            if (pins.invert_data_pairs) pair ^= 3u;
            sample |= pair << (lane * 2);
        }
        p->word[i / 5] |= sample << ((i % 5) * 6);
    }
}

void pm_hdmi_rgb121_init(pm_hdmi_rgb121_encoder *encoder,
                        pm_hdmi_pio_pixel table[PM_HDMI_PIO_PIXEL_TABLE_COUNT],
                        pm_hdmi_pio_pins pins)
{
    for (unsigned c = 0; c < 16; ++c) {
        unsigned bgr[3] = {(c & 1u) * 255u, ((c >> 1) & 3u) * 85u,
                           ((c >> 3) & 1u) * 255u};
        for (unsigned sign = 0; sign < 8; ++sign) {
            unsigned index = c | (sign << 4);
            unsigned s[3];
            int32_t delta = 0;
            int weight = 1;
            for (unsigned ch = 0; ch < 3; ++ch) {
                s[ch] = encode(bgr[ch], (sign & (1u << ch)) ? 0 : -2);
                int d = 2 * (int)popcount(s[ch]) - 10;
                /* Each disparity is even and in -8..8. Use its half as
                 * one base-9 digit; update the combined state linearly. */
                delta += (d / 2) * weight;
                weight *= 9;
            }
            encoder->delta[index] = delta;
            pack(&table[index], s, pins);
        }
    }
    for (unsigned r = 0; r < 9; ++r)
        for (unsigned g = 0; g < 9; ++g)
            for (unsigned b = 0; b < 9; ++b)
                encoder->sign[b + 9 * g + 81 * r] =
                    (uint8_t)(((b >= 4) | ((g >= 4) << 1) | ((r >= 4) << 2)) << 4);
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned s[3] = {ctl[i], ctl[0], ctl[0]};
        pack(&table[PM_HDMI_RGB121_CTRL_FIRST + i], s, pins);
    }
}

void pm_hdmi_rgb121_blank(uint8_t line[PM_HDMI_RGB121_LINE_BYTES], bool vsync)
{
    unsigned base = PM_HDMI_RGB121_CTRL_FIRST + (vsync ? 0 : 2);
    for (unsigned x = 0; x < PM_HDMI_RGB121_LINE_BYTES; ++x)
        line[x] = (uint8_t)(base + (x >= 96));
}

/* State is a pointer into the 729-byte base-9 sign table. The signed
 * delta selects the next state; all three channels update with one add.
 * No multiply, divide or sign-gather operation in the scanline loop. */
void PM_RGB121_RAM(pm_hdmi_rgb121_encode_line)(const pm_hdmi_rgb121_encoder *encoder,
                                               const uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES],
                                               uint8_t line[PM_HDMI_RGB121_LINE_BYTES])
{
    const uint8_t *state = encoder->sign + 364; /* 4 + 9*4 + 81*4 */
    uint8_t *out = line + PM_HDMI_RGB121_ACTIVE_X;
    #pragma GCC unroll 1
    for (unsigned i = 0; i < PM_HDMI_RGB121_PACKED_BYTES; ++i) {
        unsigned c = packed[i];
        unsigned a = (c & 15u) | *state;
        state += encoder->delta[a];
        unsigned b = (c >> 4) | *state;
        state += encoder->delta[b];
        *out++ = (uint8_t)a;
        *out++ = (uint8_t)b;
    }
}

void pm_hdmi_rgb121_raw_blank(const pm_hdmi_pio_pixel *table,
                              uint32_t line[PM_HDMI_PIO_RAW_WORDS], bool vsync)
{
    unsigned base = PM_HDMI_RGB121_CTRL_FIRST + (vsync ? 0 : 2);
    for (unsigned x = 0; x < PM_HDMI_RGB121_LINE_BYTES; ++x) {
        const pm_hdmi_pio_pixel *p = &table[base + (x >= 96)];
        line[2 * x] = p->word[0];
        line[2 * x + 1] = p->word[1];
    }
}

void PM_RGB121_RAM(pm_hdmi_rgb121_raw_encode_line)(const pm_hdmi_rgb121_encoder *encoder,
                                                   const pm_hdmi_pio_pixel *table,
                                                   const uint8_t packed[PM_HDMI_RGB121_PACKED_BYTES],
                                                   uint32_t line[PM_HDMI_PIO_RAW_WORDS])
{
    const uint8_t *state = encoder->sign + 364;
    uint32_t *out = line + 2 * PM_HDMI_RGB121_ACTIVE_X;
    #pragma GCC unroll 1
    for (unsigned i = 0; i < PM_HDMI_RGB121_PACKED_BYTES; ++i) {
        unsigned c = packed[i];
        unsigned a = (c & 15u) | *state;
        state += encoder->delta[a];
        unsigned b = (c >> 4) | *state;
        state += encoder->delta[b];
        const pm_hdmi_pio_pixel *p = table + a;
        const pm_hdmi_pio_pixel *q = table + b;
        *out++ = p->word[0];
        *out++ = p->word[1];
        *out++ = q->word[0];
        *out++ = q->word[1];
    }
}

/* For RGB121, a channel's two consecutive standard TMDS symbols for the
 * SAME component depend only on these four classes of initial disparity.
 * Unlike alternating inversion, this preserves exact running disparity. */
static unsigned double_class(unsigned digit)
{
    return digit == 0 ? 0 : digit < 4 ? 1 : digit < 8 ? 2 : 3;
}

unsigned pm_hdmi_rgb121_double_init(pm_hdmi_rgb121_double_encoder *encoder,
                                    pm_hdmi_pio_pair table[PM_HDMI_PIO_TABLE_COUNT],
                                    pm_hdmi_pio_pins pins)
{
    static const int representative[4] = {-8, -6, 0, 8};
    unsigned count = 0;
    for (unsigned state = 0; state < 729; ++state) {
        unsigned b = double_class(state % 9);
        unsigned g = double_class((state / 9) % 9);
        unsigned r = double_class(state / 81);
        encoder->select[state] = (uint16_t)((b | (g << 2) | (r << 4)) << 4);
    }
    for (unsigned cls = 0; cls < 64; ++cls) {
        for (unsigned c = 0; c < 16; ++c) {
            unsigned bgr[3] = {(c & 1u) * 255u, ((c >> 1) & 3u) * 85u,
                               ((c >> 3) & 1u) * 255u};
            unsigned first[3], second[3];
            int delta = 0, weight = 1;
            for (unsigned ch = 0; ch < 3; ++ch) {
                int initial = representative[(cls >> (2 * ch)) & 3u];
                first[ch] = encode(bgr[ch], initial);
                int rd = initial + 2 * (int)popcount(first[ch]) - 10;
                second[ch] = encode(bgr[ch], rd);
                rd += 2 * (int)popcount(second[ch]) - 10;
                delta += ((rd - initial) / 2) * weight;
                weight *= 9;
            }
            pm_hdmi_pio_pixel a, b;
            pack(&a, first, pins);
            pack(&b, second, pins);
            unsigned idx;
            for (idx = 0; idx < count; ++idx) {
                if (idx == PM_HDMI_PIO_CTRL_FIRST) idx += 4;
                if (idx >= count) break;
                const pm_hdmi_pio_pair *p = &table[idx];
                if (p->word[0] == a.word[0] && p->word[1] == a.word[1] &&
                    p->word[2] == b.word[0] && p->word[3] == b.word[1]) break;
            }
            if (idx == PM_HDMI_PIO_CTRL_FIRST) idx += 4;
            if (idx >= count) {
                if (idx >= PM_HDMI_PIO_TABLE_COUNT) return 0;
                table[idx] = (pm_hdmi_pio_pair){{a.word[0], a.word[1], b.word[0], b.word[1]}};
                count = idx + 1;
            }
            encoder->step[cls * 16 + c] = ((uint32_t)(uint16_t)delta << 16) | idx;
        }
    }
    static const unsigned ctl[4] = {0x354, 0x0ab, 0x154, 0x2ab};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned s[3] = {ctl[i], ctl[0], ctl[0]};
        pm_hdmi_pio_pixel p;
        pack(&p, s, pins);
        table[PM_HDMI_PIO_CTRL_FIRST + i] = (pm_hdmi_pio_pair){{p.word[0], p.word[1], p.word[0], p.word[1]}};
    }
    return count > PM_HDMI_PIO_CTRL_FIRST ? count - 4 : count;
}

void pm_hdmi_rgb121_double_blank(uint16_t line[PM_HDMI_PIO_LINE_PAIRS], bool vsync)
{
    unsigned base = PM_HDMI_PIO_CTRL_FIRST + (vsync ? 0 : 2);
    for (unsigned x = 0; x < PM_HDMI_PIO_LINE_PAIRS; ++x)
        line[x] = (uint16_t)(base + (x >= 48));
}

void PM_RGB121_RAM(pm_hdmi_rgb121_double_encode_line)(const pm_hdmi_rgb121_double_encoder *encoder,
                                                      const uint8_t packed[PM_HDMI_RGB121_DOUBLE_BYTES],
                                                      uint16_t line[PM_HDMI_PIO_LINE_PAIRS])
{
    const uint16_t *state = encoder->select + 364;
    uint16_t *out = line + PM_HDMI_PIO_ACTIVE_PAIR;
    #pragma GCC unroll 1
    for (unsigned i = 0; i < PM_HDMI_RGB121_DOUBLE_BYTES; ++i) {
        unsigned c = packed[i];
        uint32_t a = encoder->step[*state | (c & 15u)];
        state += (int32_t)a >> 16;
        uint32_t b = encoder->step[*state | (c >> 4)];
        state += (int32_t)b >> 16;
        *out++ = (uint16_t)a;
        *out++ = (uint16_t)b;
    }
}
