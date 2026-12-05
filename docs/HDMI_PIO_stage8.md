# Stage 8: exact scanline reuse, word composition and RP2350 SIO feasibility

Apply on top of Stage 7 (`pico-mm-pio-hdmi-stage7-compose-tmds-stats.patch`).
Stage 5 base: `97cd05d8992fb54206c63d4e0272ad1e4f914f36`.

## Stage 7 UAT, M1P2 with QSPI PSRAM (2026-12-03)

`pack` and `tmds` are average/maximum microseconds per completed job.
The CPU frequency is in MHz. Unmeasured combinations are not inferred.

| MHz | MODE | Jobs | Pack | TMDS | Miss | Overwritten | Stall |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 504 | 1 | 480 | 3/4 | 17/18 | 0 | 0 | 0 |
| 504 | 2 | 240 | 12/13 | 17/18 | 0 | 0 | 0 |
| 504 | 3 | 480 | 9/10 | 17/18 | 0 | 0 | 0 |
| 378 | 3 | 441 | 13/14 | 21/22 | 77 | 39 | 0 |
| 252 | 1 | 376 | 7/9 | 32/34 | 206 | 104 | 0 |
| 252 | 3 | 290 | 19/21 | 32/34 | 375 | 190 | 0 |

At 252 MHz, MODE 3 needs at least 37.8% less measured total work to
fit the 31.746 us line period; that leaves no allowance for dispatch.
No serializer stall was reported in these snapshots. Stage 7's equal
colour pair optimization is insufficient. A complete raw arbitrary-pair
LUT has 6664 distinct output/transition records (130.2 KiB at 20 bytes
per record, before the selector). Do not allocate that from BASIC's heap.

## Production changes

* MODE 3: identity palette + aligned framebuffer rows use 32-bit
  composition, eight pixels per iteration, for any transparency key.
  Preserve the Stage 7 byte-LUT path for remapped/unaligned input.
* MODE 1/3 below 504 MHz: compare the full 320-byte **composed** row with
  the last encoded row. Exact match reuses its DMA-visible buffer, without
  encoding or copying it. Alternate the two packed-row buffers on a miss;
  no hash, no assumptions about foreground/background or framebuffer writes.
  Applies equally to text and graphics, but a screen with all distinct
  scanlines does not benefit from reuse. This is not a worst-case deadline
  guarantee and does not change the Stage 7 encoder on cache misses.
* Four raw buffers are retained. Logical slots now carry physical buffer
  IDs. Before writing, exclude the two most recently selected DMA line
  pointers and all unconsumed ready slots. Selection/publication is on
  core1 with IRQs masked; the long encode itself remains interruptible.
  A late job is not republished after its deadline or across a frame/mode
  change. MODE 2 still selects the same immutable line twice. The allocator
  applies at all clocks, not just when reuse is enabled.
* Permanent additional pixel storage is 320 bytes; the small metadata and
  counters add tens of bytes. Heap stays at 156 KiB; no new raw line buffer,
  no changes to flash layout, DMA/PIO assignments, pins or clock allow-list.
  Verify the actual linker map before claiming the SRAM margin is sufficient.

`PRINT MM.INFO(HDMI STATS)` now reports `reuse` (completed jobs that
reused the cached row). `pack` includes row comparison; `tmds` averages
only non-reused jobs and includes buffer acquisition. `tmds=0/0us` is
expected if no encoding was needed in the measured frame. `jobs` still
counts completed jobs, including ones that finish too late for display.

## RP2350 hardware TMDS probe (does not drive the display)

`PRINT MM.INFO(HDMI SIO)` runs an explicit temporary diagnostic on core0.
RP2350 has a core-local TMDS encoder independent of HSTX. The SIO double
registers return two 10-bit symbols per lane, suitable for the Stage 4
planar PIO serializer, not the existing six-bit raw serializer directly.
The colour window is only 16 bits; to preserve full-range RGB121, expand
blue/red to two eight-bit channels in one pass, green in a second pass.
Do not mask away the lower bits of 255/85/170. The probe uses 5696 bytes
of temporary main SRAM and no new DMA or PIO resources. Do not run it
while another native program is using core0's TMDS encoder; its write-only
running disparity history cannot be restored.

It times the full 640-pixel two-pass encoding (not composition or actual
planar DMA), and compares 384 rows (all 256 repeated packed-byte patterns,
128 pseudorandom rows) against the existing exact software palette and
state transitions. Each row has 320 pairs x three lanes. `errors=0` is
required before selecting this algorithm for live output. `first` is the
first row/pair/lane mismatch, with `want` and `got` in hex. If no mismatch,
these fields are zero. Timing on core0 is a feasibility measurement with
current core1 video contention, not a guarantee of core1 scanout timing.

Reference: Raspberry Pi Pico SDK `hardware/structs/tmds_encode.h` and
`hardware/regs/sio.h`, RP2350 SIO TMDS_CTRL, PEEK_DOUBLE and POP_DOUBLE.
The planar integration would require four PIO SMs and six DMA channels
with the existing Stage 4 transport. PIO2 is currently a BASIC resource;
no additional hardware resources are reserved by this patch.

## Host validation

```
cc -std=c11 -O3 -Wall -Wextra -Werror -Igraphics \
    tools/hdmi_pio_test/test_line_cache.c -o test_line_cache
./test_line_cache
cc -std=c11 -O3 -Wall -Wextra -Werror -Igraphics \
    graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_raw_steps.c -o test_raw_steps
./test_raw_steps
```

1,048,576 word composition cases, 2560 individual row bit changes, 160
buffer-allocation combinations, all 256 RGB121 input pair expansions;
Stage 7 composition and 9984 exact full-line regressions pass. The new
host test also passes ASan/UBSan. These tests do not run SIO hardware or
simulate actual DMA bus contention. Full SDK link and hardware UAT pending.

## UAT

Use the existing M1P2HDMI build, first at 504 MHz (regression), then
252 MHz. Record `MM.INFO(HDMI STATS)` for MODE 1/3, including mixed
pixel graphics with different adjacent rows, and `MM.INFO(HDMI SIO)`.
For a mode with unreadable output use the Stage 7 `MODE ...: PAUSE ...`
sequence, ending in MODE 2. Repeat at 378 MHz for MODE 3. At 252 MHz the
SIO probe can be run while in readable MODE 2, but its timing is not
identical to a future planar scanout. Confirm MODE 2 and 504 MHz all modes
still display normally. The goal of this stage is to measure the benefit
of safe exact reuse and determine whether SIO can meet the stricter budget,
not to claim that arbitrary 252 MHz MODE 3 is already solved.
