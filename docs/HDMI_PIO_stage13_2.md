# Stage 13.2: RP2040 sparse MODE 1 encoder

Base: `e3dc3bfc9418fbc79bd5241900da179b8cc42f49` plus the Stage 13.1
MODE 1 fast packing patch. Stage 13.1 UAT at 252 MHz: `mode=30 jobs=470
reuse=401 pack=6/8us tmds=31/32us miss=20 overwritten=10 stall=0`.
Z0P2HDMI boot and operation confirmed by the user. The MODE 1 encoder
needs more timing margin; serializer stalls were not reported.

The previous M0+ encoder is retained for dense rows. During mask
preparation, aligned four-cell groups with a zero combined bitmap can
skip the four mask-table lookups and emit four zero offsets directly.
For rows containing at least 12 such groups out of 20, select a sparse
lane loop. Each empty group emits 32 background pixels, using one exact
eight-pixel transition per cell, with the correct independent background
colour and running disparity. The nonempty groups use the existing
four-pixel transitions. There is no approximation and no reduction in
colour resolution. The threshold is provisional, not hardware tuned.

The new tables occupy 576 bytes, and cached background pointers occupy
960 bytes on RP2040. The previous build MAP showed SCRATCH_X empty;
place the M0+ MODE 1 assembly in that bank for integrated PM_PIO_HDMI
builds. Both the dense and sparse assembly loops and mask preparation
fit in less than 1 KiB of SCRATCH_X. This separates instruction fetch
from main SRAM accesses. The SDK linker includes `.scratch_x.*` in
SCRATCH_X with its own load address. Check the linked MAP and hardware
performance; no full SDK build or cycle measurement was performed.
The heap, DMA, PIO, video timings and frequency defaults are unchanged.

Host test: `cc -O2 -Igraphics tools/hdmi_pio_test/test_mode1_sparse.c
 graphics/hdmi_pio_mode1.c -o test_mode1_sparse` (one shell command).
It checks 36 uniform transitions and 2688 rows with all 21 empty-group
densities, varying attributes, merged and separate layers and both sync
templates, comparing the complete output with the previous dense encoder.
The ARM assembly was also assembled and its disassembly interpreted against
reference transitions: 630 mask-preparation cases and 1260 lane encodes,
including register preservation and output guard words.

UAT: repeat MODE 1 and record `MM.INFO(HDMI STATS)` at 252 MHz;
MODE 2 smoke test. No claim is made yet that dense graphics meet the
31.746 us deadline. The dense path needs separate measured validation.
