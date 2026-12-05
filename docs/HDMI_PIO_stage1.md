# PIO HDMI — stage 1 (independent transport test)

Base: PicoMite-V8.00.00-tcc-elf-RC7 (`9816ed0ae6eba2162211a49584c219b337e2d937`).
This stage deliberately does not modify the existing 24 PicoMite firmware
variants. The test is a standalone UF2, not an MMBasic firmware. Its purpose
is to establish a working physical transport before integrating the VGA
scanline renderer, peripheral reservations, or flash layout.

## Targets

| COMPILE | Data GPIOs in physical order | Clock | Invert data pairs |
|---|---|---|---|
| M1P1HDMI | B 8/9, G 10/11, R 12/13 | 6/7 | yes |
| M1P2HDMI | B 8/9, G 10/11, R 12/13 | 6/7 | yes |
| Z0P1HDMI | R 22/23, G 24/25, B 26/27 | 28/29 | no |
| Z0P2HDMI | R 32/33, G 34/35, B 36/37 | 38/39 | no |

Pin references: `murm386/src/board_config.h`, `murm386/drivers/hdmi/hdmi.h`,
`pico-nes/drivers/hdmi/hdmi.h` and `pico-bk/drivers/libdvi/common_dvi_pin_configs.h`.
Z0P2 uses the RP2350B GPIO window starting at GPIO16. M2 and PC are optional
future targets; C2 is out of scope.

## Transport

The topology is based on `murm386/drivers/hdmi/hdmi.c`: one PIO SM serializes
three differential data pairs plus clock, the second computes lookup addresses.
Four DMA channels transport indices, reload each scanline, fetch a table entry,
and reload the lookup address. The PIO programs occupy 10 + 4 instructions.
The source stream is changed from 8-bit to 9-bit indices (stored in halfwords),
so all 256 RGB121 pixel pairs can coexist with four distinct control indices.
Each entry is 16 bytes (two pixels, each encoded into two 30-bit words).
An 8192-byte aligned SRAM table holds 512 entries. No HSTX or frame buffer is
required. The test clock is 252 MHz (25.2 MHz pixels, 60 Hz nominal).
The diagnostic allocates 19 static 800-byte lines and the 8192-byte table;
these are diagnostic allocations, not the proposed production scanline budget.

This transport does not itself perform running-disparity encoding. The test
pattern builds correct TMDS symbols in advance: the top 32 active lines show
16 exact RGB121 colour bars (0/85/170/255) with running disparity; the remaining
448 lines show a 16 x 16 grid of all ordered RGB121 pixel pairs. To make the
static grid independently DC-balanced, its test levels are 16/85/170/239,
not full-range black/white. This limited-range grid is a diagnostic only;
production colour encoding is not yet selected. Control symbols use entries
256..259; the exact bars occupy entries 260..379. These exercise the ninth
address bit in both data and control periods.

## Build and hardware test

Use a shell with the existing Pico SDK 2.3.1 and ARM GCC/Ninja environment.
For example in Windows CMD from the repository root:

```
cmake -S tools/hdmi_pio_test -B build-hdmi-test/M1P1HDMI -G Ninja -DCOMPILE=M1P1HDMI -DCMAKE_BUILD_TYPE=Release
cmake --build build-hdmi-test/M1P1HDMI
```

Repeat with the other three COMPILE names (use separate build directories).
The output is `<COMPILE>-pio-test.uf2`. These are diagnostic images: back up
firmware and stored programs/settings before flashing, and restore the normal
firmware after the test. RP2040 uses 1.20 V at 252 MHz; RP2350 uses its existing
SDK voltage setting. Both are overclocked relative to nominal chip speeds.

Expected display: 640x480, 16 full-range bars at the top, 16 x 16 ordered
colour-pair grid below (alternating one-pixel stripes in each tile). Check
stable sync on cold boot and reset, lane colours (red/green/blue order),
correct grid, and several minutes without visible glitches. No keyboard,
BASIC, SD or audio is included in this diagnostic.

Host test (GCC or Clang, no Pico SDK):

```
cc -std=c11 -O2 -Wall -Wextra -Werror -Igraphics tools/hdmi_pio_test/pattern.c tools/hdmi_pio_test/test_pattern.c -o hdmi-pattern-test
./hdmi-pattern-test
```

This independently unpacks the data pairs and TMDS symbols for every pixel
position in a 525 x 800 frame, for all three physical pin layouts; checks
control timing, all 256 pair indices, decoded channel values and disparity.
It does not simulate PIO/DMA timing or prove physical signal integrity.

## Before MMBasic integration

- Reserve the extra two DMA channels alongside QVGA DMA 0/1. RC7 assigns ADC,
  PIO TX/RX and SHARE channels statically; standalone `dma_claim_unused_channel`
  is not a production reservation strategy. Verify conflicts in each build.
- PIO1/PIO0/PIO2 ownership, I2S instruction slots and GPIO base must be reviewed.
  In particular Z0P2 video needs the shifted GPIO window; do not put low-GPIO
  peripherals on that PIO without verifying their pins are in the same window.
- Reuse `graphics/vga_nextgen.c`'s renderer, QVgaCore/QVgaFrame/QVgaScanLine
  interface and buffer scheduling. Keep the HSTX `HDMI` macro out of the new
  RP2040 builds. Do not silently inherit the four lost palette pairs or the
  approximate disparity handling from the existing emulator palette path.
- Decide exact full-resolution colour encoding and measure DMA margin. A static
  pair LUT cannot encode arbitrary full-range pairs with correct running
  disparity by itself. The pattern's exact bar dictionary is not a general
  RGB121 encoder. The existing `pico-bk` libdvi full-resolution encoder is a
  separate candidate for comparison.
- Audit RP2040 SRAM, flash-write behaviour, IRQ/scanline deadlines, supported
  CPU speeds and option pin defaults; implement restart/stop and frame events
  before enabling the new backend in the main CMake matrix. No existing
  release configuration is changed by this stage.
