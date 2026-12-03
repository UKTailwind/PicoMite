# Stage 7: M1P2 HDMI composition and exact transition records

Apply after `pico-mm-pio-hdmi-stage6-mode1-252-97cd05d.patch`.
Stage 5 base: `97cd05d8992fb54206c63d4e0272ad1e4f914f36`.

## Stage 6 hardware UAT (2026-12-03)

| CPU (MHz) | MODE 1 | MODE 2 | MODE 3 |
| --- | --- | --- | --- |
| 252 | Irregular magenta lines, approximately every other line | Works | Entirely magenta |
| 378 | Works | Works | Irregular magenta lines, approximately every other line |
| 504 | Works | Works | Works |

Magenta is the Stage 5 fallback line, selected when a ready slot is
missing at its deadline. A physical scanline takes 31.746 us, giving
8000/12000/16000 CPU clocks. The single-request mailbox can overwrite an
unstarted request if the renderer falls behind. Increasing the ring or
lead alone cannot correct sustained insufficient throughput.

## Changes

* MODE 1: compose eight pixels at once from the actual two four-pixel
  foreground/background mask arrays. The mask lookup tables are refreshed
  only when their 16-element source arrays change. Preserve both layers.
* MODE 3: precompute 256 mapped base bytes and 256 overlay entries with
  a transparency mask; replace per-nibble branches with table lookups.
  Compare the full mapped value with the transparent colour before
  masking to RGB121, as in Stage 5. Refresh on remap/transparency changes.
* MODE 1/3 at 252/378 MHz: combine exact TMDS state delta and raw words
  into single/pair records. For equal pixels the 64-class selector
  indexes pointers to 441 deduplicated pair records. Unequal pixels use
  two combined single records. The M33 routine unrolls four input bytes;
  no library calls or stack traffic inside its loop. MODE 2 and the
  504 MHz TMDS encoder stay on Stage 5. Composition LUTs apply at all clocks.
* No changes to DMA, PIO, pinout, timing, framebuffer layout or clock
  allow-list. Only PM_PIO_HDMI is affected. No changes to MODE 2 composition.

On 32-bit ARM, combined tables occupy 16424 bytes in place of Stage 6's
13748. The composition tables occupy 2116 + 786 bytes (before any inter-object
padding), plus small diagnostic counters. Provisionally reduce the heap
from 164 to 156 KiB, preserving the flash/program-slot layout. Revisit with
an actual linker map. Host pointer size is different from the target.

## Diagnostic query

`PRINT MM.INFO(HDMI STATS)` returns a snapshot of the last completed frame:

* `mode`: internal DISPLAY_TYPE value.
* `jobs`: completed logical-line encodes (normally 480 in MODE 1/3,
  240 in MODE 2).
* `pack=avg/maxus`, `tmds=avg/maxus`: integer microseconds per job for
  composition and TMDS, respectively, including IRQ preemption. These
  exclude mailbox pickup and post-encoding bookkeeping. Profiling itself
  adds a small overhead; it is not a cycle-accurate measurement.
* `miss`: number of physical lines using the magenta fallback (0..480).
* `overwritten`: pending mailbox requests replaced before being picked up.
* `stall`: scanline IRQs observing the serializer's sticky TXSTALL flag.
  Not a count of lost pixels.

For an unreadable MODE 3, enter the following from readable MODE 2:

```basic
MODE 3: PAUSE 200: S$=MM.INFO(HDMI STATS): MODE 2: PRINT S$
```

Capture stats at 252/378/504 MHz for MODE 1/2/3 on an unchanged screen;
then repeat with mixed graphics. Report the string and visual result.
A nonzero miss count does not necessarily imply a serializer stall.

## Validation (host)

```sh
cc -std=c11 -O3 -Wall -Wextra -Werror -Igraphics \
    graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_raw_steps.c \
    -o test_raw_steps
./test_raw_steps
```

Portable C: 9984 complete lines (15974400 raw words), 34992 equal-pair
state/colour transitions across three pin configurations, 2097152
composition cases for each of MODE 1 and MODE 3. ASan/UBSan pass.
Cortex-M33 assembly and 32-bit ABI assertions compile with Clang.
The assembly has not been executed on a target or emulator, and the
complete Pico SDK firmware build/real-time throughput is not verified.
