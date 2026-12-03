# Stage 13.4: arbitrary MODE 1 bitmap throughput on RP2040

Base: d648c143ac79fa351e85b135ef5adff65515f700 (Stage 13.3).
Stage 13.3 passed text-screen UAT at 252 MHz, but long horizontal lines
still exhibit magenta fallback. Do not optimise only solid lines: dense
arbitrary patterns with independent colour lanes must be supported.

## Explicit colour representation tradeoff

M1P1HDMI has a build option `PM_HDMI_MODE1_FAST_RB` (ON for this UAT).
OFF retains the exact expanded RGB888 encoder and lane-reuse path of
Stage 13.3, with the general four-word store improvement below.
RP2350 and MODE 2 are unchanged.

RGB121 contains one red bit, two green bits and one blue bit. With ON,
red/blue samples at even active pixel positions are still 0 or 255.
At odd active pixel positions they are 1 or 254, respectively. All four
possible binary pixel pairs have zero running disparity after canonical
DVI TMDS encoding of these samples, starting from zero. The logical
RGB121 value and its significant bits are unchanged; expanded RGB888
red/blue values are not bit-identical (maximum absolute error 1).
Green retains exact expanded levels 0/85/170/255 and exact running
metadata. This is not a noncanonical TMDS code or a change of resolution.
It is an explicit low-bit dithering tradeoff. Display appearance and
performance require hardware UAT. The LSB balancing idea is described
for duplicated pixels in the PicoDVI README; the four arbitrary binary
pairs used here are independently verified by the host test.

## Fixed-cost red/blue kernel

One shared 4096-byte table contains all 256 eight-pixel binary patterns.
A cell's two colour bits map its raw mask m to bg*255+(fg-bg)*m. Cache the
byte stride -16/0/+16 and base pointer for each red/blue cell. The M0+
loop uses LDM, LDRB, MULS, ADD, LDM4, STM4 for every cell regardless of
bitmap density or colour. No disparity chain remains between cells.
Identical red/blue lanes can still be reused; green must not be copied
from a dithered lane. Green keeps its exact dense/sparse encoder. Both
exact encoders use one STM4 instead of two STM2 per mixed cell, with the
same output words (including metadata). No transport/scheduler changes.

The 32-bit attribute cache is still 1924 bytes: two 8-byte RB descriptors
per cell and two 4-byte green pointers per cell, plus equivalence flags.
The new table costs 4096 bytes of main SRAM; the optional merged bitmap
uses up to 80 additional stack bytes. BASIC heap is unchanged at 56 KiB;
verify final linker placement and free RAM using the new MAP file.

Host tests: compile `test_mode1_fast_rb.c` with
`-DPM_HDMI_MODE1_FAST_RB=1 -Igraphics` and `graphics/hdmi_pio_mode1.c`.
65536 attribute/mask combinations, 4916 complete rows, all alignments,
separate layers, all active symbols and control periods, canonical
encoding and decoded RGB121 checks; ASan/UBSan. The old exact tests
compile with the option off. The machine test accepts the assembled
Cortex-M0+ object and interprets its disassembly; no hardware cycle
or contention model is implied.

## Worst-case UAT (M1P1HDMI, 252 MHz)

Run `tools/hdmi_pio_test/stress_mode1_dense.bas` on a fresh MODE 1 screen.
It populates 38400 bitmap bytes via MM.INFO(WRITEBUFF), makes every row
unique, and uses all 16 tile colours in each tile row. The remaining
78 bytes of each row are random nonzero masks. The result should exercise
three independent lanes without relying on sparse or line reuse. The
script captures last-completed-frame statistics before switching to
MODE 2. Aim for jobs=480, reuse=0, miss=0, overwritten=0, stall=0. Also
exercise ordinary text, long horizontal lines, MODE 2, FM and sound.
Test repeated captures; one successful frame is not a throughput proof.
The BASIC script syntax was checked against current sources; it has not
been executed on hardware here.
