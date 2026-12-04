# Stage 14: Z0P1HDMI (Waveshare RP2040-PiZero)

Base: `pio-hdmi` at `6d684dcbfd336ad6bc6746af7c8f1198343da08c`.
Stage 13.6 (cacheless MODE 1) was applied, hardware-tested and pushed by
the user: the magenta fallback lines are gone on M1P1HDMI. This stage
reuses that encoder, including `PM_HDMI_MODE1_FAST_RB=ON`, without changes
to its hot path, DMA transport, buffers or timing. MODE 1 and MODE 2 only.

## Build

`buildpicomite.bat Z0P1HDMI` or configure with `-DCOMPILE=Z0P1HDMI`.
Z0P1HDMI is also the default when COMPILE is not already defined; a cached
or explicit COMPILE continues to take precedence. The existing RP2040
VGA USB host path (`USBKEYBOARD`) and native USB controller are used.

## Factory wiring

Source: [Waveshare RP2040-PiZero schematic, page 1](https://files.waveshare.com/wiki/RP2040-PiZero/RP2040-PiZero-Schematic.pdf).

| Function | RP2040 GPIO / interface |
| --- | --- |
| TMDS red + / - | GP22 / GP23 |
| TMDS green + / - | GP24 / GP25 |
| TMDS blue + / - | GP26 / GP27 |
| TMDS clock + / - | GP28 / GP29 |
| microSD SCK / MOSI / MISO / CS | GP18 / GP19 / GP20 / GP21 |
| External PWM audio L / R | GP10 / GP11 |
| UART console TX / RX | GP8 / GP9 (existing VGA USB defaults) |
| USB keyboard / mouse | J1, native USB host, not PIO-USB |

The SD interface uses the existing dedicated SD SPI path. Pairs are
red-first and not inverted. J2 PIO-USB GP6/7, DVI DDC GP2/3 and CEC GP16
are not driven by the video or USB driver. These are board-connected pins.
Native USB host needs suitable host cabling and powered peripherals;
the schematic shows J1 CC pull-downs and no switched host VBUS source.
The standard RP2040 USB host configuration has MSC disabled.

Pico power-pin emulation and GPIO heartbeat are disabled: GP23/24/25/29
are TMDS pins. `OPTION PICO OFF` and `OPTION HEARTBEAT OFF` remain valid;
enabling either on Z0P1HDMI is rejected, and saved options are corrected
before peripheral setup. All eight differential pins are boot-reserved by
the existing PIO HDMI recovery path. There is no PSRAM setting on RP2040.

## Memory and resources

The new profile has its own MagicKey `0x5A315055`. Initial budgets:
1024 KiB firmware flash boundary, 100 KiB program slot, 48 KiB BASIC
heap. The latter is 8 KiB smaller than M1P1HDMI to provisionally allow
for the full TinyUSB host stack. C heap and stack settings are unchanged.
No host endpoint/queue limits have been reduced. Confirm SRAM and flash
usage on the linked MAP before treating this budget as final. Back up
internal files, program/library slots and options before switching variants;
the changed magic key may reset options and program slots.

Factory clock 252 MHz, optional 378 MHz. PIO0 remains entirely HDMI;
PIO1 remains available to BASIC unless I2S is configured. Six video DMA
channels, two ADC channels and four BASIC PIO DMA channels remain as in
M1P1HDMI. Native USB does not require an extra PIO SM or system DMA channel.

## First hardware UAT (pending)

1. Build, inspect MAP and cold boot at 252 MHz; check OPTION LIST and
   HDMI lock. Verify USB keyboard and mouse (including reconnect), SD/FM.
2. MODE 1: FM, F1 and BASIC editor; no magenta fallback lines. Run the
   existing `tools/hdmi_pio_test/stress_mode1_dense.bas` separately.
3. MODE 2: colour bars, graphics and external PWM audio playback.
4. Check that SETPIN GP22,DOUT, SETPIN GP29,DOUT, OPTION PICO ON and
   OPTION HEARTBEAT ON are rejected; the picture must remain stable.
5. Rebuild M1P1HDMI and Z0P2HDMI as regressions.

The port is configuration-only. Full SDK builds and board UAT are not
claimed by this patch.
