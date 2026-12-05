# PIO HDMI integration: first M1P2 firmware

Base: `pio-hdmi` at `a28dca5aeaf6762f5eea1e510d1ec7e0decd6c9e`.

Stage 4 M1P1 UAT: 252 MHz, AVG 28 us, MAX 38 us, MISS 0, N 450;
FIFO indicator green. The RP2040 MODE 1/2 standalone tests remain unchanged.

This first integration is `-DCOMPILE=M1P2HDMI` only. It retains the
PicoMiteVGA RGB121 drawing/framebuffer ABI, including live MODE changes.
The new scanout uses the tested RP2350 direct TMDS transport, PIO0 SM0,
DMA 0/1, with PIO0 SM1 and the I2S program left available for audio.
M1 pin defaults: TMDS clock GP6/7, B/G/R GP8..13 (inverted data pairs).
No HSTX macro or source is selected. No other firmware variant is changed.

* MODE 1: 640x480, tile colours and OR of the two one-bit layers.
* MODE 2: 320x240, packed RGB121 with existing overlay/remap semantics;
  encode once per two physical lines, repeat each pixel horizontally.
* MODE 3: 640x480, packed RGB121 and overlay, as in vga_nextgen.
* Raw lines: four live slots, two control-line templates and one visible
  magenta fallback line. A missed preparation deadline selects the latter
  rather than a partially written line. Vertical blank preserves sync.
* Heap pool initially reduced from 228 to 180 KiB to reserve SRAM for
  seven 6400-byte lines plus the encoder. Program-slot and flash offsets
  remain unchanged. Revisit after inspecting the real ELF/map.

`OPTION CPUSPEED 504000` and `OPTION RESOLUTION 640,504000` save and reboot.
The PIO HDMI allow-list is 252000, 378000 and (RP2350 only) 504000 kHz.
The fixed output timing is 640x480, 25.2 MHz pixel clock, 252 MHz TMDS bit
clock; corresponding PIO divisors are 1, 1.5, 2. No live clock change while
DMA/PIO are running. RP2350 factory clock is 504000 kHz, 1.60 V by the
existing boot voltage policy; the clock-failure recovery remains 252000.
The QMI read clock is limited to 84 MHz with conservative RXDELAY.

UAT: cold boot on M1P2; check prompt, keyboard, MODE 1/2/3 drawing,
SD directory and PWM audio, settings persistence after clock changes.
A magenta line means a missed render deadline. Full-speed integrated
rendering, especially MODE 3 at 252/378 MHz, is not yet validated.

RP2040 integration still needs explicit arbitration for the four/six-DMA
MODE 2/1 transports against existing fixed BASIC PIO/ADC DMA assignments.
Z0P1/Z0P2 pin profiles and I2S/GPIO-base constraints are not enabled here.
