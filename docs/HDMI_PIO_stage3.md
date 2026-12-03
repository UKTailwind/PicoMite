# Stage 3: exact horizontally doubled RGB121

Hardware results reported after Stage 2 direct-DMA and clock fixes:

- M1P2HDMI at 504 MHz: static phase and live phase work; green status.
- M1P1HDMI at 252 MHz: static phase works; magenta in live phase.
- A green status in the standalone test does not establish MMBasic's total
  render budget. Neither PiZero configuration has a reported result here.

This stage tests a second exact encoder for the future 320x240 MODE 2 path.
It consumes a packed 320-pixel source row (160 bytes), horizontally doubles
it to 640 physical pixels and keeps the established 800x525 timing. The original diagnostic encoded every active physical row without vertical
line reuse; the follow-up below supersedes that scheduling policy. It does not implement the full-width MODE 1 renderer.

Each channel's initial running disparity has nine possible even values
(-8..8). For TWO copies of the same RGB121 component, its two exact TMDS
symbols and net disparity change depend only on four classes: -8,
-6..-2, 0..6, +8. The product of the three channel classes is 64.
A 729-entry selector maps the combined base-9 state to its class; a
64 x 16 table gives the pair dictionary index and the combined state delta.
The hot loop needs one selector lookup and one step lookup per logical
pixel, plus one 16-bit output. It performs no direct TMDS word copying.

Deduplication yields exactly 441 active pair entries; indices 256..259
remain reserved for the four control symbols. All 16 full-range RGB121
colours are preserved, including black and white. The stage-1 PIO/DMA
transport consumes the resulting 400 halfword indices per physical line.

Storage (excluding alignment padding and diagnostic-only static rows):

- 8192-byte aligned pair dictionary, 8192 bytes;
- 4096-byte step table + 1458-byte selector (5556 bytes with C padding);
- 800 bytes per line buffer (instead of 6400 for raw direct DMA).

The price is four DMA channels and two state machines instead of two
channels and one SM. This is an isolated diagnostic, not a resolution of
PicoMite's fixed ADC/PIO/DMA reservations. No production build or HSTX
configuration is modified.

## Build and test

Use the existing `tools/hdmi_pio_test` build directories with target
`pm_hdmi_pio_double_test`. The output is `<COMPILE>-pio-rgb121-double-test.uf2`.
The exact test's CPU settings (252 MHz RP2040, 504 MHz RP2350 by default)
are reused. The existing stage-1 and full-width exact targets remain.

The screen initially shows static full-range colour bars and a colour grid
with a yellow status strip for 600 frames. The live phase moves the grid,
uses a pseudo-random packed row every eighth line, and should show a green
status strip. Red indicates a serializer FIFO stall; magenta indicates at
least one missed line deadline since boot. Magenta active rows are fallback
lines. The lower strip is deliberately sticky to expose intermittent misses.

Host regression:

```
cc -std=c11 -O2 -Wall -Wextra -Werror -Igraphics graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_rgb121.c -o hdmi-rgb121-test
./hdmi-rgb121-test
```

The test independently checks the two emitted symbols and next state for
all 729 x 16 initial state/colour combinations per wiring, then compares
all words of 1280 active and 1280 blank lines to the full-resolution exact
encoder, including pseudo-random data. It does not model DMA bus contention.

## Follow-up: vertical doubling (320x240)

Reported hardware results at 378 MHz on M1P1: full-width exact test still
misses deadlines; the horizontally doubled test displays live content but
with irregular-looking rows. The preceding test deliberately inserted a
pseudo-random row every eighth physical line, so appearance alone cannot
identify DMA corruption or missed deadlines.

The updated double test encodes one logical row for two physical scanlines.
Four 800-byte buffers are used, and each row is requested two physical line
intervals before selection. Both scanlines use the same selected buffer,
even on a miss. The available time per logical row is 63.49 us (16000 CPU
cycles at 252 MHz or 24000 at 378 MHz), before interrupt/scanout overhead.
The random-looking rows are replaced by a deterministic fine-stripe band
immediately above the status area. The status area has two independent
sticky indicators: upper eight lines red on a serializer FIFO stall, lower
eight lines magenta on a missed logical-row deadline, otherwise green.
Both are yellow during the initial static phase. No change to TMDS encoding,
transport or the full-width exact test. This isolates vertical reuse before
adding framebuffer composition and resolving DMA reservations in MMBasic.


## Hardware UAT: vertically doubled test (2026-12-03)

Image: `M1P1HDMI-pio-rgb121-double-test.uf2`, target
`pm_hdmi_pio_double_test`.

| CPU / VREG | PIO divider | Static phase | Live phase |
| --- | --- | --- | --- |
| 378 MHz / 1.30 V | 1.5 | Image, yellow status | Normal image, green status |
| 252 MHz / 1.20 V | 1 | Image, yellow status | Image, green status |

The 252 MHz run used the separate `build-hdmi-test/M1P1HDMI-252` directory
and `PM_HDMI_TEST_CPU_KHZ=252000`. Both runs are user-reported hardware UAT;
no quantitative spare CPU budget was measured. The live status covers the
sticky FIFO/deadline indicators in the diagnostic, not a stress test of
concurrent BASIC execution.

Decision: use 252 MHz as the RP2040 MODE 2 baseline. No fractional PIO
clock divider is needed for the tested standalone scanout. Retain 378 MHz
as an optional experiment, not a requirement. The full-width MODE 1 path
still needs a different optimization; neither reducing its resolution nor
changing existing HSTX variants is implied by this result. Full MMBasic
integration, DMA resource arbitration, framebuffer composition under load,
and both PiZero boards remain to be validated.
