# Stage 12: Z0P2HDMI (Waveshare RP2350-PiZero)

Base: `pio-hdmi`, `e1f58b8c67046dfca60bb6950c215df7c93950d1`.
The Stage 11 SIO/M33 encoder, 640x480 timing, MODE 1/2/3, line cache,
statistics, 176 KiB heap, and DMA/PIO allocation are unchanged. No HSTX
or extra diagnostic encoder is linked. Factory CPU clock: 252 MHz.

## Build

`-DCOMPILE=Z0P2HDMI` selects RP2350B (the existing SDK PGA2350 profile,
48 GPIOs), not RP2350A. In Windows: `buildpicomite.bat Z0P2HDMI`.
The helper also includes M1P2HDMI. The two variants have distinct factory
option magic keys; back up flash files, program/library slots and options
before changing board firmware. A board-family change can reset storage.

## Pinout

On-board wiring verified against the [Waveshare schematic](https://files.waveshare.com/wiki/RP2350-PiZero/RP2350-PiZero.pdf).

| Function | GPIO |
| --- | --- |
| TMDS red | GP32, GP33 |
| TMDS green | GP34, GP35 |
| TMDS blue | GP36, GP37 |
| TMDS clock | GP38, GP39 |
| SD SCK / MOSI / MISO / CS | GP30 / GP31 / GP40 / GP43 |
| PSRAM CS (optional populated chip) | GP47 |
| External PS/2 keyboard CLK / DATA | GP2 / GP3 |
| External PWM audio L / R | GP10 / GP11 |

The SD pins are SPI1-capable; the dedicated SD configuration retains
PicoMite's existing software SPI path.

External keyboard and audio defaults follow the existing Z0 project
convention; these are not built-in peripherals. No built-in PWM DAC or
PS/2 connector is implied. There is no USB-host or PIO-USB support added
by this stage. The board's on-board PIO-USB wiring (GP28/29), SDIO D1/D2
(GP41/42), and DVI DDC/CEC (GP44..46) are not used by this driver; do not
repurpose these board-connected signals without checking the circuit.

All eight TMDS pins are boot-reserved. OPTION LIST shows
`OPTION HDMI PINS GP32,GP33,GP34,GP35,GP36,GP37,GP38,GP39`.
LIST PINS and MM.INFO(PIN GP32) report the correct channel names.
The read-only HDMI PINS option accepts exactly this ascending sequence.
The serializer uses red-first, non-inverted data pairs, and PIO0 GPIOBASE
16 (physical GP16..47); its DMA words and SIO colour coding are unchanged.
M1 remains blue-first, inverted data pairs, GPIOBASE 0.

## I2S

The board has no on-board audio DAC. For an external I2S DAC wired with
BCLK=GP10, LRCLK=GP11, DATA=GP12, enter separately at the prompt:

```basic
OPTION AUDIO DISABLE
OPTION AUDIO I2S GP10,GP12
```

Wait for the restart between commands. Connect common ground and supply
DAC power according to its specifications. I2S uses PIO2 SM1; all of PIO2
is unavailable to BASIC while enabled. Return to external PWM by disabling
audio, rebooting, then `OPTION AUDIO GP10,GP11`. With PWM both PIO1 and PIO2
are available to BASIC. DMA 0/1, 2/3, 13/14 remain HDMI; 4..12 retain their
BASIC/ADC assignments. See the [M1P2 guide](HDMI_PIO_User_Manual.md) for
common clock settings and diagnostic field meanings.

## Hardware UAT (pending)

1. Cold boot a new Z0P2HDMI configuration at 252 MHz; check OPTION LIST
   (SD, HDMI, keyboard, audio and PSRAM). The mini-HDMI screen must lock.
2. Check MODE 1/2/3, including red, green and blue colour bars; verify
   `PRINT MM.INFO(HDMI STATS)` reports zero miss/overwritten/stall.
3. Check the onboard microSD with FILES/FM, an external PS/2 keyboard,
   and PWM playback. With a populated PSRAM chip check its detected size.
4. Test the I2S wiring separately and the PIO2 reservation. Test unpopulated
   PSRAM as well; do not claim PSRAM/USB/I2S UAT from video alone.
5. Confirm SETPIN GP32,DOUT and SETPIN GP39,DOUT are rejected. Repeat an
   M1P2 smoke test to confirm the existing profile was not changed.

The patch changes board configuration, not the hot rendering loop. Both
profile compilation and hardware operation need SDK/build and board UAT.
