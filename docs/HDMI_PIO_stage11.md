# Stage 11: production planar SIO/M33 scanout on M1P2

Apply after Stage 10. M1P2 at 252 MHz Stage 10 UAT: MODE 1/3 still
had magenta over text, MODE 2 normal; the isolated core0 encoder returned
`two=25/29us hybrid=22/26us lut=30/33us asm=19/23us`
`rnd(C/A)=22/25,19/22us errors=0/0/0/0`. The prior HDMI pin reservation
was also confirmed by the user. These timings are not live core1 timings.

## Production renderer

Use only the measured Stage 10 hybrid M33 kernel for all three modes and
all three allowed CPU speeds (252, 378, 504 MHz). Core1 resets SIO B/R
running disparity for each new row and uses the exact green pair LUT.
The production assembly writes directly into the active region of the
three planar DMA lanes (400 words per lane, first active pair 72, 320
active pairs). The old 320-word diagnostic stride is deliberately not used.
Blanking and sync words are generated once, remain untouched by encoding.
Four live buffers plus blank, vsync and magenta fallback remain. Exact
previous-row reuse applies across modes and speeds; MODE 2 additionally
repeats a selected row twice vertically, as before. The previous two
published/in-flight buffer references protect all three DMA lanes; the
transport advances the source callback only after all three control DMAs
have consumed their pointers. Keep the existing missed-deadline fallback.

The main firmware CMake target no longer links hdmi_pio_transport.c,
hdmi_pio_rgb121.c, hdmi_pio_rgb121_fast_m33.S or the old encoders. Their
standalone historical tests remain available; they are not part of this
firmware. Remove MM.INFO(HDMI SIO) and its benchmark and reference tables.
MM.INFO(HDMI STATS) reports only the real renderer, with the same fields
and semantics; tmds averages are over non-reused rows only. No choice of
encoder based on CPU speed remains. HSTX and VGA targets are unchanged.

## Resource assignment (M1P2HDMI only)

Reuse the Stage 4 synchronized planar serializer (PIO0, 4 SMs, fixed
origin 0). DMA data/control assignments respectively: B 1/0, G 3/2,
R 14/13. The six channels are explicitly claimed, not taken from the
SDK's unused-channel pool. Static assertions check the fixed mask and
non-overlap with ADC_DMA, ADC_DMA2, PIO_TX/RX DMA and shared DMA. BASIC
retains DMA 4..12; channel 15 is not taken. The control IRQ acknowledges
only video channels; it counts a line once all three acknowledge. A
sticky TXSTALL on any data lane is reported as a stall line; a stall
can disturb relative lane phase and is a failed UAT, not a tolerated miss.

PIO0 was already hidden from BASIC. With PWM audio PIO1 and PIO2 remain
available. With I2S, move its program and SM1 to PIO2 and use the existing
start_i2s mechanism to hide that block; PIO1 remains available. The I2S
option's GPIO-window validation and piomap are moved to the same PIO.
This is the explicit cost of having four synchronized video SMs on one
block. PWM audio and HDMI GPIO reservations are unchanged.
No new hardware pin assignments, changes to settings format or flash
layout. The fixed output timing is still 640x480 with a 252 MHz serial
clock and PIO divider 1/1.5/2.

## SRAM

Seven lines now occupy 7*4800=33600 bytes (was 44800). Remove 16424-byte
combined transition tables, 1244-byte single encoder and 2048-byte raw
palette; replace with 5632-byte B/R input and green transition tables.
The nominal data saving is 25284 bytes, before code/linker alignment and
transport state. Increase core1 stack from 512 to 2048 bytes (+1536) to
allow for three-lane startup/IRQ. Restore 20 KiB of BASIC heap, 156->176
KiB. Leave the rest as margin; MAX_PROG_SIZE stays fixed. Review the
linked map before returning further SRAM to BASIC.

## UAT

Build M1P2HDMI and cold boot at the previously working 504 MHz. Check
MODE 1/2/3, FileManager, keyboard, SD, PWM sound and native BASIC/C/ELF
applications; check HDMI pin reservation as before. Check 378 MHz then
252 MHz with OPTION CPUSPEED, including switching modes. Use
PRINT MM.INFO(HDMI STATS) in each; capture stats before switching to
MODE 2 if text is unreadable. Require stall=0; inspect for lane colour
swaps, displaced image or sync loss separately from magenta deadline
fallback. Check I2S on configured hardware separately if available.

For a full-width workload that prevents the previous-row cache from
hiding the cost, run this BASIC program in MODE 3 (then repeat with MODE 1):

```
10 MODE 3
20 CLS
30 FOR Y=0 TO 479
40 LINE 0,Y,639,Y,1,RGB(255*(Y MOD 2),255,255*(1-(Y MOD 2)))
50 NEXT Y
60 PAUSE 200
70 S$=MM.INFO(HDMI STATS)
80 MODE 2
90 PRINT S$
```

At 252 MHz expect to measure live pack/TMDS times, not necessarily zero
misses. The Stage 10 19 us encoder + Stage 8 9 us composition was a
calculation with only 3.75 us average margin, before the new IRQ and
DMA contention. Check reuse is near zero for distinct adjacent rows;
all-reuse measurements cannot establish full-width render throughput.

## Host checks

```
cc -std=c11 -O2 -Wall -Wextra -Werror -Igraphics graphics/hdmi_pio_sio.c \
  graphics/hdmi_pio_rgb121.c tools/hdmi_pio_test/test_sio_tables.c -o sio-tables
./sio-tables
clang --target=arm-none-eabi -mcpu=cortex-m33 -mthumb -c \
  graphics/hdmi_pio_sio_m33.S -o sio-m33.o
python tools/hdmi_pio_test/test_sio_hybrid_m33.py sio-m33.o
```

Tables compare all 256 B/R and 1152 green entries plus 2400 control
words against Stage 9. The instruction model verifies 384 rows, 368640
active lane words, that the 240 control words per row are not touched,
SIO read order, ABI preservation and the existing instruction count.
The old Stage 10 instruction model layout also still passes. Existing
line-cache and composition host tests pass. These checks do not simulate
physical PIO/DMA contention, full firmware linking, or real SIO latency.

## Integrated M1P2HDMI UAT at 252 MHz

User-reported results: MODE 1, MODE 2 and MODE 3 work; file manager and
sound work with the existing PWM audio configuration. HDMI pin reservation
was confirmed in Stage 9. OPTION LIST shows GP6..13 and the old
MM.INFO(HDMI SIO) command is no longer accepted. One MODE 3 text-screen
frame reported:

```
mode=32 jobs=480 reuse=311 pack=8/10us tmds=18/19us miss=0 overwritten=0 stall=0
```

169 lines were encoded and 311 reused. This is not the all-distinct-row
stress test. I2S on PIO2 SM1, the integrated 378/504 MHz configurations and
the remaining board profiles have not been confirmed in this UAT.

Follow-up: set PM_PIO_HDMI_DEFAULT_SPEED to 252000 kHz. Factory options
(ResetOptions and BuildDefaultOptions) and OPTION RESOLUTION 640 without
an explicit speed use this value. The allowed speeds remain 252/378/504
MHz; existing saved settings are not forcibly changed. The user-facing
[I2S and clock setup guide](HDMI_PIO_User_Manual.md) documents the new
PIO allocation and the unchanged BASIC commands.
