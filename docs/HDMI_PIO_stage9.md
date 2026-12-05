# Stage 9: exact planar pair benchmark and fixed HDMI pin ownership

Apply on top of Stage 8 **and** its `fix-elapsed` follow-up. This stage
keeps the production raw DMA scanout unchanged. No extra permanent
framebuffer, DMA channel or PIO SM; BASIC heap stays at 156 KiB.

## Stage 8 UAT (M1P2, 252 MHz, 2026-12-03)

| Mode | Jobs | Reuse | Pack avg/max (us) | TMDS avg/max (us) | Miss | Overwritten | Stall |
| --- | ---: | ---: | --- | --- | ---: | ---: | ---: |
| 1 | 480 | 480 | 9/10 | 0/0 | 0 | 0 | 0 |
| 3 | 480 | 480 | 9/10 | 0/0 | 0 | 0 | 0 |

The MODE/PAUSE samples contain only reused rows; a photo of the text
console still shows magenta lines in the text area. The samples do not
establish performance on distinct rows. SIO diagnostic: 384 rows,
25/28 us avg/max, zero mismatches. This is the core0 feasibility probe,
not live core1 rendering. At 252 MHz, 9 + 25 us exceeds the 31.746 us
physical line period even before dispatch overhead.

## Compare three exact encoders

`PRINT MM.INFO(HDMI SIO)` now compares the original two-pass SIO path
(`two`), the one-pass SIO B/R plus green pair LUT (`hybrid`), and a pure
software three-lane pair LUT (`lut`). All use identical 384 test rows:
256 repeated arbitrary input-byte patterns and 128 pseudorandom rows.
Each produces 320 words per lane (two 10-bit symbols per word).

The LUT stores independent disparity states for each lane. A pair
transition encodes two arbitrary component values, not just repeated
pixels. A shared B/R table uses a 32-entry sparse index for each of nine
states; the green table uses 128 entries per state. A record contains
20 bits of TMDS output and a pre-scaled next-state index in bits 20..31.
The Stage 4 planar serializer consumes only the low 20 bits. Tables occupy
5760 bytes and are built from the previously verified exact encoder.
The hybrid needs no second SIO pass; each iteration loads one input byte,
feeds the hardware B/R encoder and performs one green LUT transition.
The pure LUT path does not require RP2350 SIO, so it is also a candidate
for a later RP2040 planar encoder. Neither path is selected for live
scanout. The diagnostic uses 11456 bytes temporary main SRAM (prior
5696 + 5760); it adds no persistent table. As before, an explicit SIO
probe clears core0's prior disparity history and must not run concurrently
with another native SIO TMDS user.

Output: `two`, `hybrid`, `lut` are avg/max in us; `errors` gives the
three mismatch counts in that order; `first` is the zero-based
path/row/pair/lane of the first mismatch. `want` and `got` are the low
20 bits. Zero errors are required. Timing includes function dispatch,
not table initialization or checking. No cycle or throughput guarantee
is made without measured UAT. The current raw serializer cannot consume
these three independent streams directly. The Stage 4 transport needs
four SMs and six DMA channels; resource arbitration remains separate.

## HDMI pins (M1P2)

Stage 5 already inherited boot reservation through InitReservedIO ->
VGArecovery and the VGA222 macro. It suppressed the VGA pins listing;
pinsearch also reported misleading VGA names (or unknown for some pins).
Make reservation explicit for GP6..13 using the fixed HDMI layout.
Maintain piomap and the existing I2S entries. OPTION LIST prints all eight
pins as OPTION HDMI PINS. Replaying exactly that list is a no-op; a
changed list is rejected. LIST PINS and MM.INFO(PIN ...) label the clock,
blue, green and red pairs. Standard CheckPin rejects boot-reserved pins.
This is PicoMite's normal API reservation, not protection against native
code writing directly to GPIO/PIO registers. Existing VGA/HSTX builds
are unchanged. No new pin-selection setting or flash format change.

## Host checks / UAT

```
cc -std=c11 -O3 -Wall -Wextra -Werror -Igraphics \
    graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_planar_pairs.c -o test_planar_pairs
./test_planar_pairs
```

559872 combined state/pair transitions (729 * 256 * 3 pin layouts),
3840 complete rows, ASan/UBSan, and Stage 7 raw encoder regressions pass
on host. Hardware SIO and full SDK build have not been tested here.

At 252 MHz in MODE 2, record PRINT MM.INFO(HDMI SIO). Check OPTION LIST
and LIST PINS; PRINT MM.INFO(PIN GP6) and PRINT MM.INFO(PIN GP13) should
identify boot-reserved HDMI pins. SETPIN GP6,DOUT and SETPIN GP13,DOUT
must be rejected, with video still working. Repeat after reboot. The
ordinary fixed pins are not reconfigurable; no need to change frequency
or other options for the pin tests.
