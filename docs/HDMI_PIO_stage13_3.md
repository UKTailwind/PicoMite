# Stage 13.3: exact colour-lane reuse on RP2040

Apply after Stage 13.2 (sparse encoder and SCRATCH_X placement).
Reported MODE 1 at 252 MHz: `mode=30 jobs=477 reuse=414 pack=6/7us
 tmds=28/31us miss=5 overwritten=3 stall=0` (Stage 13.1: 20 misses).
The transport remains stable by the reported stall counter, but unique
rows still take too long. Timing differences are UAT observations, not
controlled measurements of the same input frame.

Each scanline begins at zero running disparity. Two lanes whose foreground
and background component values match for every cell must produce exactly
the same active TMDS words for any bitmap. Cache this equivalence when
preparing the tile attributes; compare both nibbles of all 80 attributes,
not just the current foreground or a hash. The existing tile-cache
invalidation checks the actual live attributes. Encode each distinct lane
once and copy exactly 320 active words to matching lanes. Blue control
periods differ from red/green, so the blanking words are never copied.
The M0+ copy loop loads five words per LDM, and can write two lanes in
one pass. DMA pointers, independent line ownership, disparity metadata,
blanking, sparse/dense selection and MODE 2 are unchanged.

All five equality partitions are supported (none, B=G, B=R, G=R, all).
No extra lookup tables or scanline storage; the attribute cache grows by
four bytes on RP2040. The assembly object has 814 bytes of SCRATCH_X code
(before linker placement/padding). The frequency default and BASIC heap
are unchanged. The optimization is exact, but cannot reduce the number
of encodes when all three lane patterns differ. Dense arbitrary-colour
MODE 1 throughput remains unverified. RP2350 production uses its separate
SIO encoder and is unaffected.

Host verification: `cc -std=c11 -O2 -Igraphics
 tools/hdmi_pio_test/test_mode1_lane_reuse.c graphics/hdmi_pio_mode1.c
 -o test_lane_reuse` (one shell command). 7744 full rows, all 256 constant
attributes, all five lane-equivalence partitions, all four input
alignments, all 21 empty-group densities, varying attributes and late
attribute differences. Compare every output word against the dense
reference path, including control periods. ASan/UBSan pass. Stage 13.2's
2688-row sparse regression also passes. Assembled for Cortex-M0+; the
actual disassembly was interpreted for 128 copy cases (single and dual
outputs), checking source immutability, destination guard words and
callee-saved registers. The copy executes 168/232 instructions for one/two
outputs respectively; these are not cycle counts. Full SDK build and
hardware timing still require UAT.

UAT at 252 MHz: repeat the previous MODE 1 text-screen test, then try
MODE 1 with varying tile colours and MODE 2. Read MM.INFO(HDMI STATS).
Aim for zero miss, overwritten and stall. The text-screen test alone
cannot establish worst-case full-colour graphics throughput.
