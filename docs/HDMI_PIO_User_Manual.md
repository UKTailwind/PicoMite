# PIO HDMI: Murmulator 1.x on RP2350 (M1P2HDMI)

This guide describes the integrated PIO HDMI firmware, starting with the
Stage 11 SIO/M33 renderer and the subsequent factory-clock change. It does
not describe the HSTX-based HDMI firmware or the RP2040 test images.

For `Z0P2HDMI` (Waveshare RP2350-PiZero), see the separate
[board pinout and setup guide](HDMI_PIO_stage12.md). The clock, modes,
PIO/DMA allocations and I2S command syntax below are shared; the factory
GPIO assignments in this guide apply only to M1P2HDMI.

## CPU clock and video modes

The factory CPU clock is **252 MHz**. The supported CPU clocks are 252,
378 and 504 MHz. The higher two are optional overclocks, not a requirement
for starting this firmware. The physical video timing is always 640x480,
with a 25.2 MHz pixel clock and a 252 MHz TMDS serial clock.

At the BASIC prompt:

```basic
OPTION CPUSPEED 252000
```

This saves the setting and restarts the firmware. For a board already
known to operate reliably at a higher clock, `OPTION CPUSPEED 378000` or
`OPTION CPUSPEED 504000` is available. `OPTION RESOLUTION 640` selects the
factory 252 MHz clock; `OPTION RESOLUTION 640,378000` or
`OPTION RESOLUTION 640,504000` explicitly selects a higher clock. The
resolution command also resets the display mode to MODE 1.

Updating the firmware does not automatically replace valid saved options.
An existing saved 504 MHz setting remains 504 MHz. Change the speed at the
prompt before moving to hardware that cannot run it. A clean factory
configuration uses 252 MHz. Do not use OPTION RESET casually to change
only the clock: it resets other options and the reset path can erase a
stored library. Back up important data and settings before a factory reset.

| BASIC mode | Logical resolution | Format |
| --- | --- | --- |
| MODE 1 | 640x480 | 1-bit bitmap with RGB121 tile colours |
| MODE 2 | 320x240 | RGB121, doubled horizontally and vertically |
| MODE 3 | 640x480 | RGB121 |

## HDMI pins and default audio

| GPIO | Function |
| --- | --- |
| GP6, GP7 | TMDS clock pair |
| GP8, GP9 | Blue pair |
| GP10, GP11 | Green pair |
| GP12, GP13 | Red pair |

All eight HDMI pins are reserved at boot. OPTION LIST, LIST PINS and
MM.INFO(PIN GP6) (and the other HDMI pins) identify the reservation.
They must not be used for other peripherals. The default audio output
remains PWM on GP26 and GP27. No I2S DAC is required for default operation.

## Enabling I2S audio

The BASIC command syntax has not changed. The firmware automatically
uses **PIO2 SM1** for I2S instead of the former PIO0 SM1. All four PIO0
state machines now belong to HDMI. There is no PIO or SM argument to the
I2S option, and no user PIO program is needed for audio.

The command takes two GPIO arguments: BCLK and DATA. LRCLK (also called
WS or LRC) is automatically assigned to the next GPIO after BCLK.
All three pins must be valid, distinct, free and within one RP2350 PIO
GPIO window (GP0..31 or GP16..47).

Example wiring for an external DAC (GPIO numbers, not physical header
pin numbers; this is an example, not a new Murmulator factory pinout):

| DAC signal | RP2350 GPIO |
| --- | --- |
| BCLK / BCK | GP20 |
| LRCLK / WS | GP21 |
| DATA / DIN | GP22 |

Connect the DAC ground to the board ground and power the DAC according to
its hardware requirements. The three GPIOs must be available on the actual
board and not assigned to other options. Do not connect the DAC to HDMI
GPIOs. This audio interface provides BCLK, LRCLK and DATA, not an additional
MCLK output.

From the BASIC prompt, first disable the existing PWM (or other audio)
configuration:

```basic
OPTION AUDIO DISABLE
```

After the automatic restart, for the example wiring above enter:

```basic
OPTION AUDIO I2S GP20,GP22
```

After the next restart, check the saved configuration:

```basic
OPTION LIST
PRINT MM.INFO(OPTION AUDIO)
```

The list should contain `OPTION AUDIO I2S GP20,GP22` (possibly with PWM
slice information); MM.INFO(OPTION AUDIO) should return `I2S`. The PWM
slice is used for audio timing and does not mean that the output is PWM.
If I2S is already configured in saved options, the firmware starts it on
PIO2 SM1 automatically; no change to the existing DAC wiring is required.

To return to the Murmulator factory PWM output, enter the following two
commands separately, waiting for the automatic restart after each one:

```basic
OPTION AUDIO DISABLE
OPTION AUDIO GP26,GP27
```

## PIO and DMA resources

| PIO | State machines | PWM audio | I2S audio |
| --- | --- | --- | --- |
| PIO0 | SM0 blue, SM1 green, SM2 red, SM3 clock | HDMI | HDMI |
| PIO1 | SM0..3 | Available to BASIC | Available to BASIC |
| PIO2 | SM0..3 | Available to BASIC | SM1 audio; entire block reserved by firmware |

With I2S enabled, BASIC cannot use PIO2 even though only SM1 runs audio.
This prevents user PIO commands from clearing the shared instruction
memory or stopping audio. Disable I2S and restart to release the block.
Native code must also respect these reservations. Programs previously
using PIO2 must move to PIO1 when I2S is enabled.

| DMA channels | Assignment |
| --- | --- |
| 0, 1 | HDMI blue (control/data) |
| 2, 3 | HDMI green (control/data) |
| 4..11 | Existing BASIC PIO/shared/ADC2 assignments |
| 12 | ADC |
| 13, 14 | HDMI red (control/data) |
| 15 | Not allocated by HDMI |

## Video status and validation

`PRINT MM.INFO(HDMI STATS)` reports the actual running renderer. `miss`
counts missed line selections (magenta fallback), `overwritten` counts
lost requests, and `stall` counts lines with a detected PIO FIFO stall.
`reuse` counts rows reused without TMDS encoding. The former isolated
benchmark `MM.INFO(HDMI SIO)` is no longer available.

User-reported M1P2HDMI UAT at 252 MHz confirms all three modes, the file
manager and PWM sound. MODE 3 with text reported 480 completed jobs,
311 reused rows, composition 8/10 us and encoding 18/19 us (average/max),
with zero misses, overwritten requests and stalls. Full-width distinct-row
stress testing and I2S playback on PIO2 remain to be validated on hardware.
