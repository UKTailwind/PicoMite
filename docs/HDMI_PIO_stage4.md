# Stage 4: full-width MODE 1 feasibility test

Base: `pio-hdmi` at `4b516c6d7ff898426a42e1f55f4b47345dbc5dbc`.
Stages 1–3 remain unchanged. Stage 3 UAT proved MODE 2 (320x240,
2x horizontal and vertical repeat) on M1P1 at 252 MHz. Stage 2 direct
full-width RGB121 passed on M1P2 at 504 MHz, but missed the dynamic
line deadline on M1P1 at both 252 and 378 MHz.

## Encoder

MODE 1 has 80 cells of eight pixels, each with one foreground and one
background RGB121 colour. A four-pixel component group can have at most
two of four component levels. There are only 88 such groups, including
constant groups. For each group and each of nine running-disparity states,
store four exact TMDS symbols as two 20-bit words. The upper bits of the
first word carry the next state; the PIO discards those bits on autopull.
No approximation or change of RGB121 values is needed. All three lanes
reset their running disparity after the control period.

On RP2040 the table occupies 6336 bytes, plus 1024 bytes of component/mask
pointers and 3072 bytes of attribute pointers (10432 bytes in total).
The encoder merges the two 1bpp layer rows and prepares 80 packed cell
descriptors (320 bytes of local storage). The M0+ assembly loop emits four
words per cell/lane, with 18 instructions in the loop body, including
branch and loop test. This instruction count is not a cycle measurement.
The actual 8000-cycle scanline budget at 252 MHz includes SRAM/DMA
contention, IRQ latency and layer processing. RP2350 and host tests use
the portable C implementation of the same algorithm.

## Transport

The Stage 3 pair table cannot hold every exact pair of arbitrary RGB121
colours (14 possible red pairs x 34 green x 14 blue = 6664). Instead this
experiment uses one PIO SM per TMDS data lane and one SM for the pixel
clock, synchronized at 252 MHz. The two-instruction OUT PC differential
serializer follows the technique in pico-bk/libdvi/dvi_serialiser.pio.
Three DMA data channels and three control channels transmit independent
20-bit symbol streams. All three controllers must have consumed the
current pointers before publishing the next line. Sticky TXSTALL is
latched on any data lane. Each complete DMA-ready line occupies 4800
bytes. Neither the successful Stage 3 transport nor its tests change.

This uses an entire PIO instance and six DMA channels; those resources
are NOT yet assigned in the main PicoMite firmware. The test is intended
to measure feasibility, not to claim production integration. The real
core1 stack, DMA assignments, flash lockout, tile attribute handling,
peripherals and switching MODE 1/2 still need to be addressed.

## UAT

Build `pm_hdmi_pio_mode1_test` in the M1P1HDMI-252 test build directory;
flash `M1P1HDMI-pio-mode1-test.uf2`. At 252 MHz the static pattern lasts
600 frames (10 seconds). The upper part has 16 colour bars and the lower
part contains regular fine patterns of all eight pixel positions with
varying tile foreground/background colours. In the dynamic phase the
pattern bands rotate and each physical row is encoded anew, with no
vertical repeat. The bottom two 8-line indicators are yellow in the
static phase. In the dynamic phase both should be green; red upper
indicator means a serializer stall, and magenta lower indicator means
at least one missed encoding deadline. A whole magenta row denotes a
missed line. No random-noise lines are part of the intended test.
Report whether the static image locks, both indicators' colours after
10 seconds, and whether the dynamic image is clean. If no deadline
margin at 252 MHz, repeat on the already configured 378 MHz M1P1 build.

## Verification

Host: `cc -std=c11 -O2 -Igraphics tools/hdmi_pio_test/test_mode1.c graphics/hdmi_pio_mode1.c -o test_mode1`.
The test checks 110592 four-pixel transitions, including all 256 attributes,
all 16 nibble masks and nine initial disparity states on each lane. It
also checks 4096 complete lines (3276800 pixel positions) with randomized
mask, layer, attribute and blanking. Existing Stage 1 and 2/3 host tests
pass. The Thumb-1 loop was assembled and disassembled for Cortex-M0+;
its on-device timing and the complete SDK firmware build require UAT.

## M1P1 UAT at 252 MHz and timing follow-up

Initial UAT: static image visible; dynamic content entirely magenta,
with the green FIFO indicator above the magenta deadline indicator.
This proves that the planar transport can display the static image and
that no stall was reported by the test's sticky TXSTALL indicator at
that point. It does not establish how many cycles the encoder needs.

The follow-up uses an explicit Thumb-1 cell preparation loop (four cells
per iteration) and unrolls the lane encoder four times. It does not
change TMDS symbols, colour values, tables, DMA or PIO. The test now
requests lines two physical lines ahead, keeping four buffers. This
absorbs some IRQ latency but cannot compensate for sustained rendering
slower than one 31.746 us physical line.

During the dynamic phase a new diagnostic band just above the two
status indicators displays the previous frame's AVG and MAX encoding
wall time in microseconds, MISS (missed content lines), and N (completed
encoding jobs). There are 450 content lines per frame in this test.
Both timing reads bracket only pm_hdmi_mode1_encode (including IRQ
preemption); job dispatch and publication are not included. The metrics
are built during vertical blank using seven existing static line buffers,
not by adding another full framebuffer. The upper status band remains
FIFO and the lower remains a latched deadline failure indicator.

Repeat the 252 MHz test. Report AVG, MAX, MISS and N (or a photo),
plus both status bands. A clean result is MISS=0, N=450 and two green
indicators. A single missed line keeps the lower indicator magenta.
Average encoding time approaching or exceeding 31.746 us leaves little
or no time for dispatch, IRQ and the rest of the scanout. If necessary,
repeat exactly the same test on M1P1 at 378 MHz in its existing separate
build directory, without changing any source or test parameters.

## M1P1 timing UAT and direct lookup follow-up

At 252 MHz the timing follow-up produced a visible dynamic picture with
intermittent magenta lines. The reported diagnostic was AVG=34 us,
MAX=36 us, MISS=88, N=406; the FIFO indicator was green and the deadline
indicator was magenta. The 31.746 us line period is still shorter than
average measured encoding time, before dispatch/publication overhead.
MISS and N are separate counters: a completed job can have missed its
selection deadline, so they need not sum to the number of content lines.

Replace the per-pattern pointer table with directly addressed SRAM
records [component pair][disparity][four-pixel mask]. Pre-scale both
mask offsets in a 512-byte table. In the Thumb-1 hot loop the bases and
indices stay in registers; two dependent pointer reads per cell/lane
are replaced with register adds (480 fewer reads per full line in that
loop). The preparation loop adds 80 halfword lookup reads per line,
so the net reduction is 400 data reads, before stack/IRQ effects.
The lane loop is unrolled ten times. No literal address loads, library
calls or stack accesses occur inside either assembly loop. The encoder
object now occupies 22016 bytes on a 32-bit target instead of 10432
(+11584 bytes); this is an experimental speed/space tradeoff, not yet
an allocation in the production PicoMite firmware.

Keep the render worker and diagnostic routines in SRAM after scanout
starts. The diagnostic font, message and working arrays also live in
SRAM; formatting uses bounded subtraction instead of division or libc,
and clears use explicit volatile byte writes. Startup table building
can still use XIP. Complete linked-image auditing and measured timing
remain necessary on the SDK/GCC build.

Repeat the same M1P1HDMI-252 UAT, reporting AVG/MAX/MISS/N and the two
bands. A clean result remains MISS=0, N=450, both bands green. The new
lookup table changes neither the DVI symbols nor the DMA/PIO transport.

## M1P1 direct lookup UAT and tile-attribute reuse

At 252 MHz the direct-lookup follow-up produced a visible dynamic image
with occasional magenta lines: AVG=31 us, MAX=33 us, MISS=12, N=444.
FIFO remained green, and the deadline indicator was magenta. Compared
with the previous 34/36 us and 88 misses, this is an improvement but
not yet enough for sustained full-resolution scanout. AVG is truncated
and excludes job dispatch/publication; do not infer spare cycles from
31 us alone.

In the real PicoMite MODE 1 renderer, the foreground/background colours
are indexed by tile row (see graphics/vga_nextgen.c), whereas the two
1bpp layer masks vary on every physical scanline. Reuse the 80 resolved
pair-table addresses for each of the three lanes across a tile row.
The new pm_hdmi_mode1_attrs cache costs 960 bytes on the target, and
contains only addresses, never encoded pixels. Call prepare_attrs again
when the tile row changes OR its attributes are modified. The future
firmware integration must arrange that invalidation for live BASIC
colour changes; it is not implemented by this standalone test.

The cached encoder prepares only the two nibble offsets for each cell.
On aligned layer rows the Thumb-1 loop reads four bytes from each layer
at once, ORs the words, and emits four mask-offset words. Unaligned rows
retain a byte-load path. The lane loop walks the cached addresses and
mask offsets using register postincrement; the upper offset needs no
extra byte extraction. Between attribute refreshes this removes 480
lane instructions and 340 preparation instructions per physical line
(excluding function setup/return, and not counting cycles). Both paths
remain in SRAM and use the same exact TMDS tables and transport.

The dynamic UAT now changes attributes every 12 physical lines (the
usual 80x40 tile geometry at 640x480) and varies bitmap/layer masks on
every line. Attribute refresh runs inside the existing measured timing
window, so AVG/MAX include its cost. It is not a preencoded-image test.
The static phase and status bands are unchanged. Host tests compare the
cached and uncached paths against the reference, with both per-line
attribute changes and reuse across 12 rows. Re-run M1P1HDMI-252 and
report AVG/MAX/MISS/N and both indicators; clean output remains
MISS=0, N=450, both bands green. The linked GCC/SDK image and on-device
timing are not verified by the host checks.
