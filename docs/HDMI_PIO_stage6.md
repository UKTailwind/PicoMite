# Stage 6: M1P2 PIO HDMI MODE 1 at 252 MHz

Base: `97cd05d8992fb54206c63d4e0272ad1e4f914f36` (`pio-hdmi`).

Stage 5 UAT (2026-12-03): M1P2 with QSPI PSRAM at 504 MHz,
FileManager, MaxiTrek BASIC/C/ELF and audio work. OPTION CPUSPEED
378000 works. At 252000 the initial display glitches, but MODE 2
produces a picture. MODE 3 at 252/378 MHz has not been validated.

## Exact pair shortcut

At 252 MHz a physical 800-pixel scanline takes 8000 CPU clocks.
The existing MODE 1 composition is unchanged. Stage 5 separately
encodes all 640 pixels. For two equal adjacent RGB121 colours the
Stage 3 LUT already contains their exact combined disparity transition
and all four raw serializer words. Use that table directly on core 1;
for unequal colours use the original two sequential transitions.
The single and pair paths share the same base-9 state (initially 364).
No colour approximation or symbol inversion shortcut is used.

The Cortex-M33 Thumb-2 loop uses an LDM/STM transfer for equal pairs
and LDRD/STRD for unequal pairs. The equal-pair path has 14 instructions
per pair including input, branch and loop control; this is an instruction
count, not a cycle measurement. The mixed path remains data dependent.
The portable C equivalent is provided for non-Thumb-2 targets and host tests.
Only MODE 1 at 252 MHz selects this path. MODE 2/3 and higher clock
rates retain the Stage 5 renderer; no changes to the DMA/PIO transport,
clock allow-list, framebuffer ABI, or flash/program-slot layout.

The additional CPU-only pair table is 13,748 bytes (no DMA alignment).
Provisionally reserve 16 KiB by changing HEAP_MEMORY_SIZE from 180 to
164 KiB for PM_PIO_HDMI only. Revisit this after the real ELF/map.

## Validation

Run the host test from the repository root (assertions enabled):

```sh
cc -std=c11 -O3 -Wall -Wextra -Werror -Igraphics \
    graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_raw_pairs.c \
    -o test_raw_pairs
./test_raw_pairs
```

The C implementation is compared bit-for-bit with Stage 5: 9,984
complete lines (15,974,400 32-bit words) and 34,992 equal-pair
state/colour transitions across three pin-order/polarity configurations.
The Thumb-2 source was assembled and its ABI offsets checked with Clang
for Cortex-M33. It has not been executed on a target or emulator.
The complete SDK firmware build and real-time throughput remain unverified.

## UAT

Build M1P2HDMI, boot at 504 MHz, then OPTION CPUSPEED 252000.
Check BASIC prompt, scrolling text and FileManager in MODE 1. Exercise
solid fills, alternating pixels and mixed-colour text/graphics; the
purple fallback line must not occur. Switch MODE 2/3 and back to MODE 1.
Repeat at 378/504 MHz for regressions; check MaxiTrek and audio.
Provide the ELF map to confirm the SRAM/heap reserve. If dense mixed
patterns still miss deadlines, the next step is to optimize MODE 1
composition and the unequal-pair path rather than alter video timing.
