# Stage 13: M1P1HDMI (RP2040)

Base: `pio-hdmi` at `842969d36b7cecc90bb4cba32aebea94cc035080`.
The user confirmed that the initial Z0P2HDMI PS/2 build compiles and
boots, and applied/pushed its native USB host revision. USB HID hardware
UAT remains open. The two existing RP2350 profiles retain their SIO/M33
encoder, memory budgets, factory options and DMA allocation.

## Build and factory wiring

`-DCOMPILE=M1P1HDMI` or `buildpicomite.bat M1P1HDMI`.
RP2040 has no SIO TMDS unit and only two PIO blocks, 12 DMA channels
and 264 KiB SRAM. The new profile uses the Stage 4 planar transport and
exact four-symbol component tables; the common production line scheduler
and statistics are retained. MODE 1 and MODE 2 are supported (the existing
RP2040 VGA ABI has MAXMODES=2). MODE 3 is not introduced.

| Function | GPIO |
| --- | --- |
| TMDS clock / blue / green / red | GP6/7, GP8/9, GP10/11, GP12/13 |
| PS/2 CLK / DATA | GP0 / GP1 |
| SD SCK / MOSI / MISO / CS | GP2 / GP3 / GP4 / GP5 |
| PWM audio L/R | GP26 / GP27 |

Factory clock 252 MHz. Optional `OPTION CPUSPEED 378000` saves and reboots
on boards that can sustain this overclock. TMDS timing is fixed 640x480,
25.2 MHz pixel clock and 252 MHz serial clock. No 504 MHz option on RP2040.
All eight video pins are boot-reserved and listed by OPTION LIST/LIST PINS.

## Renderer

MODE 1 uses the hardware-tested Stage 4 cached-attribute assembly loop.
Each job captures 80 OR-composed bitmap bytes and 80 packed FG/BG bytes;
all attributes are read on every job, so live changes invalidate the
pointer cache. Reuse requires an exact row match and identical mode.
MODE 2 captures 160 composed RGB121 bytes, then uses the same Stage 4
transition table with the fixed mask 12 (A,A,B,B). No additional TMDS
lookup table is allocated. Its new Thumb-1 loop emits two lane words per
source byte. Vertical repeat and the existing four-buffer lifetime rules
are unchanged. Separate stage timings are exposed by MM.INFO(HDMI STATS).

The Stage 4 standalone UAT at 252 MHz measured AVG 28 us, MAX 38 us,
MISS 0, N 450. That does not establish integrated MODE 1/2 timing; the
attribute snapshots, cache and real firmware contend for the same SRAM.
New MODE 2 planar encoding must be tested on RP2040 hardware.

## Hardware resources

| DMA | Owner |
| --- | --- |
| 0/1 | HDMI blue control/data |
| 3/6 | HDMI green control/data |
| 10/11 | HDMI red control/data |
| 2/7 | ADC |
| 4/5 | BASIC PIO TX |
| 8/9 | BASIC PIO RX |

All twelve channels are allocated. The unused third TX declaration and
MEMORY SHARE driver are excluded in this profile; MEMORY SHARE commands
return an error, not a conflicting DMA start. MEMORY PACK and other
MEMORY commands remain. Restoring SHARE requires explicit arbitration or
a different transport. ADC and existing BASIC/native PIO DMA TX/RX retain
their channel numbers. Raw native hardware access must obey this map.

HDMI uses all four PIO0 SMs. With PWM audio PIO1 remains available to BASIC.
For I2S, connect an external DAC (example BCLK GP20, LRCLK GP21, DATA GP22)
and enter separately, waiting for each automatic reboot:

```basic
OPTION AUDIO DISABLE
OPTION AUDIO I2S GP20,GP22
```

I2S moves to PIO1 SM1; the entire PIO1 block is then reserved by the
firmware, so no user PIO block is available while I2S is configured.
Return to PWM with `OPTION AUDIO DISABLE`, reboot, then
`OPTION AUDIO GP26,GP27`. The example needs free GPIOs and common ground.

## Provisional SRAM budget and flash

Seven 4800-byte lines: 33,600 bytes. Stage 4 encoder: 22,016 bytes on
32-bit target. Attribute cache: 960 bytes; attribute copy: 80 bytes;
input row pair: 320 bytes. Core1 stack: 2048 bytes. In addition there are
small scheduler/transport objects and RAM code. BASIC heap is reduced from
116 KiB (M1P1VGA) to 56 KiB pending the real ELF/MAP check. Program slots
remain 100 KiB and FLASH_TARGET_OFFSET stays 960 KiB. The profile has a
new MagicKey; changing firmware family may reset options/storage, so back
up A:, program slots and settings before flashing.

## UAT (pending)

At 252 MHz: cold boot, OPTION LIST, MODE 1 prompt and moving text with
colour attributes, MODE 2 moving graphics (not only cached uniform rows),
FM/SD/keyboard/PWM sound. Record HDMI STATS in each mode including miss,
overwritten and stall. Confirm ADC and PIO1 are usable with PWM. Test
I2S separately. If MODE 1 misses deadlines, repeat at 378 MHz on a board
known to tolerate that speed. Supply the MAP file for SRAM/flash audit.
Do not infer successful hardware timing or a completed SDK build from the
host test. Z0P1HDMI is not enabled by this stage.
