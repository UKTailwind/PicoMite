# PIO HDMI — stage 2: exact RGB121 and live scanout

Baseline: branch `pio-hdmi`, commit `632a53f72e80ab66725bec4b2c54e4dc0b7426c6`.
The stage-1 image remains available. This stage adds an exact-colour path
and a separate hardware diagnostic, not a new MMBasic firmware variant.

## Why a second transport mode

Stage 1 verified the PIO/DMA topology and physical pin mappings. Its static
256-entry pair palette used neutral test levels (16/239 instead of 0/255).
A full-range arbitrary pixel stream needs to keep the running disparity of
all three channels. For the RGB121 component values 0, 85, 170 and 255,
the choice of the TMDS symbol is determined by the colour and whether the
channel disparity is negative. Zero uses the same symbol as positive
running disparity for these four levels.

The new transport indexes one pixel, not a pair: bits 0..3 are the RGB121
colour, bits 4..6 select the three signs. Entries 128..131 hold control
symbols; all 256 colour pairs are preserved with full-range component values.
Each table entry is two 30-bit FIFO words. The 256-entry, 2048-byte aligned
SRAM table replaces the 8192-byte pair LUT; the input scanline remains 800
bytes (800 byte indices instead of 400 halfword indices). The clock and
640x480 timing remain 252 MHz and 800 x 525 total pixels.

`hdmi_pio_rgb121.c` uses a 729-byte sign table and 128 signed 32-bit state
increments. Disparities -8,-6,...,+8 are represented as three base-9 digits.
One addition updates the combined state. The renderer takes a 320-byte
packed RGB121 line (low nibble first, matching PicoMiteVGA) and produces
640 active byte indices. Horizontal/vertical blanking remains separate.
There is no division, multiply or per-pixel TMDS arithmetic in the hot loop.

The serializer and GPIO ordering are unchanged. Both modes require two PIO
SMs and four DMA channels. The single-pixel mode needs twice the number of
lookup operations: at a 25.2 MHz pixel clock, 25.2 million lookups/s instead
of 12.6 million. Serializer data remains 50.4 million 32-bit words/s. This
increase must be measured on hardware, particularly RP2040 at 252 MHz.

## Diagnostic

Build the second target using the already configured SDK 2.3.1/GCC/Ninja
build directory, for example:

```
cmake --build build-hdmi-test/M1P1HDMI --target pm_hdmi_pio_exact_test
```

Output: `M1P1HDMI-pio-rgb121-test.uf2` (similarly M1P2HDMI, Z0P1HDMI,
Z0P2HDMI). The original `*-pio-test.uf2` is still built by the original target.

The first 120 frames use precomputed exact RGB121 rows. Then a three-slot
ring encodes rows in real time from packed RGB121; the grid rotates slowly.
The last 16 scanlines indicate diagnostic status:

- yellow: static exact-colour test;
- green: live rendering, no observed stalls or missed line deadlines;
- red: at least one scanline IRQ observed the serializer's sticky TXSTALL;
- magenta: at least one live-render deadline missed. A missed active line is
  replaced by a valid magenta line rather than partially rendered data.

The status is sticky until reset. TXSTALL sampling is a lower bound, not a
count of lost pixels. A display that never locks in static mode requires
investigation of the physical transport before live performance is assessed.
A green band does not prove the full PicoMite renderer can meet its budget:
this diagnostic tests packed-line encoding, not tile/layer composition.

The new resource API supports explicit SM and DMA assignments. Standalone
exact test uses PIO0 SM0/SM2 and DMA0..3; SM1 is left available for I2S.
These assignments are NOT suitable as-is for production RP2040: RC7
`configuration.h` reserves ADC_DMA=2, ADC_DMA2=7, PIO_TX_DMA=4/5/6,
PIO_RX_DMA=8/9, SHARE_DMA_DATA/CTRL=10/11, and QVGA_DMA_CB/PIO=0/1.
Reserve or arbitrate extra channels before enabling full MMBasic. RP2350 has
additional DMA channels (ADC_DMA=12); check ownership before choosing 13/14.
Z0P2 also needs the PIO GPIO window at base 16; low-GPIO peripherals cannot
be assumed to coexist on that PIO. No main CMake variants, options or flash
layout are modified in this patch.

## Host validation

```
cc -std=c11 -O2 -Wall -Wextra -Werror -Igraphics graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_rgb121.c -o hdmi-rgb121-test
./hdmi-rgb121-test
```

For each of the three distinct pin layouts this checks 9^3 * 16 = 11664
state transitions, 256 uniform colour-pair rows plus 1024 pseudorandom rows,
1,024,000 total pixel positions, exact TMDS symbol selection and control
symbols. It is not an ARM firmware build or a PIO/DMA throughput test.

## Follow-up: direct DMA and clock tests (2026-12-03)

The single-pixel indexed DMA experiment did not produce an image on M1P1.
The subsequent direct DMA transport bypasses the lookup SM and its two DMA
channels; it sends 1600 pre-encoded 32-bit words per physical scanline to the
same serializer. It uses two DMA channels and one PIO SM, with 6400-byte
line buffers. The static test now lasts 600 frames. The indexed pair
transport from stage 1 remains available. The exact test defaults to
252 MHz on RP2040 and 504 MHz on RP2350; the latter uses 1.60 V and QMI
flash divisor 6. RP2040 also permits an experimental 378 MHz / 1.30 V
configuration with flash divisor 6 and PIO divider 1.5.

Reported hardware UAT of the direct DMA test:

| Board / CPU clock | Static phase | Live phase |
| --- | --- | --- |
| M1P1 / 252 MHz | Image | Magenta fallback |
| M1P1 / 378 MHz | Not separately reported | Magenta fallback |
| M1P2 / 252 MHz | Image | Magenta fallback |
| M1P2 / 504 MHz | Image | Image, green status |

No PiZero hardware result has been reported. This tests the standalone
encoder, not the complete BASIC framebuffer/tile/layer renderer. See
[stage 3](HDMI_PIO_stage3.md) for the successful RP2040 doubled-pixel path.
