# Stage 10: explicit Cortex-M33 hybrid SIO loop

Apply on top of Stage 9. The production raw DMA scanout is unchanged.

## Stage 9 UAT (M1P2, 252 MHz, 2026-12-03)

MODE 1 and MODE 3 still have magenta lines over text; MODE 2 is normal.
The HDMI pin-reservation UAT was reported successful. The core0 SIO probe
returned 384 rows, `two=25/29us hybrid=22/25us lut=30/33us`, and
`errors=0/0/0`. The hybrid is the fastest measured planar encoder, but
22 us plus the earlier 9 us composition sample leaves only about 0.75 us
before the 31.746 us physical line period, excluding scheduling overhead.
These are different tests, not a measured combined live-render time.

## New probe path

Keep all three existing C algorithms and add a fourth `asm` path using
exactly the same B/R expansion table, green LUT and SIO control word as
`hybrid`. The assembly is in the existing SRAM-resident M33 source file;
it accepts explicit input, table, output and SIO pointers. C checks the
SDK register offsets and the fixed input/output dimensions at compile time.
The green state starts at 512 each row; B/R running disparity is reset
by the wrapper. Each byte writes WDATA once, reads PEEK_DOUBLE_L0 then
POP_DOUBLE_L2 exactly once, and writes the three lane words. No calls,
stack references or data-dependent branches inside the unrolled loop.
Eight pairs share four loop-control instructions: 12 instructions per
pair plus 0.5 loop-control instructions per pair (4000 instructions for
320 pairs, excluding setup and return). This is not a cycle count.
No new tables, permanent buffers, DMA channels or PIO state machines.
The BASIC heap remains unchanged.

At 252 MHz in MODE 2 run:

```
PRINT MM.INFO(HDMI SIO)
```

The existing `two`, `hybrid`, `lut` timings are preserved, followed by
`asm=avg/max` (us). `rnd(C/A)=avg/max,avg/max` reports only the 128
pseudorandom rows for the C and assembly hybrids, respectively. All four
paths use the same 256 uniform-byte and 128 random rows; checking happens
outside the timed interval. `errors` is in two/hybrid/lut/asm order,
`first` is the zero-based path/row/pair/lane of the first mismatch. On a
non-M33 build `fallback` means that the fourth path is C, not assembly.
Require `errors=0/0/0/0`. Target 18-20 us or less, subject to actual UAT;
no claim that live core1 rendering meets its deadline is made. The
existing two-DMA raw serializer cannot consume planar lane words;
integration/resource allocation remains a separate stage.

## Host verification

```
clang --target=arm-none-eabi -mcpu=cortex-m33 -mthumb -c \
    graphics/hdmi_pio_rgb121_fast_m33.S -o stage10-m33.o
python tools/hdmi_pio_test/test_sio_hybrid_m33.py stage10-m33.o
```

The instruction model interprets the emitted instructions with reference
SIO side effects (not a hardware emulator). It checks 384 rows and 368640
lane words, every output location written exactly once, the WDATA/PEEK/POP
ordering, stack balance and preservation of callee-saved registers.
The Stage 9 planar and Stage 6 raw pair host regression tests also pass.
A full Pico SDK firmware build and physical SIO timing are still UAT.
