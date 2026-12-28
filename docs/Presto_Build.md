# The PicoMitePresto build (`COMPILE=PRESTO`)

MMBasic for the Pimoroni Presto: an RP2350B with 16 MB of flash, 8 MB of PSRAM, a CYW43439 radio (the RM2 module) and a
480 x 480 touch screen. It is the PicoMitePicoCalc's shape, WebMite networking with the PicoMite RP2350's display stack,
with a panel driver of its own.

**State, 28 December 2026: it builds and fits, and has never been run on a Presto.** Everything below about the hardware
comes from Pimoroni's schematic and drivers. The tests at the end are still to do.

## Building

    buildpicomite.bat PRESTO

The output is `PicoMitePresto.uf2`. Use pico-sdk 2.3.1 and GCC 13.3, as the README says: GCC 14.2 and 15.2 ran out of RAM on
the PicoCalc build, which has the same memory layout.

| | Used | Available |
|---|---|---|
| Flash | 1586.1 KB | 1616 KB (`FLASH_TARGET_OFFSET`) |
| RAM beyond the heap and stacks | | 3.8 KB spare |
| MMBasic heap | | 300 KB, which includes the frame buffer |

## The screen

The ST7701 panel has no memory, so the picture has to be sent to it all the time. `graphics/ST7701.c` does this from
MMBasic's frame buffer, one RGB332 byte a pixel, with PIO0, four DMA channels and two interrupts on core 1. A byte becomes
an 18-bit colour through the 256-entry table that `MAP` changes.

| `OPTION LCDPANEL` | Size | Frame buffer | SRAM heap left |
|---|---|---|---|
| `PRESTO480` (default) | 480 x 480 | 225 KB | 75 KB |
| `PRESTO240` | 240 x 240, each pixel doubled | 56.25 KB | 243.75 KB |

BASIC uses the PSRAM when the SRAM heap is full. The refresh rate at 480 x 480 is calculated as 47 Hz at 200 MHz and 60 Hz
at 252 MHz, the default. `OPTION CPUSPEED` therefore starts at 200000, and `CPU SPEED` in a program is refused.

Differences from the other buffered panels:

- A drawing is on the glass at the next refresh, so `OPTION AUTOREFRESH OFF` hides nothing. To draw out of sight, use
  `FRAMEBUFFER`.
- The display types are 78 and 79 and, in this build only, `NEXTGEN` is 77. `restorepanel` (FrameBuffer.c) tests
  `> NEXTGEN`, so a type equal to it does not get its drawing routines back.

## The board

`PrestoFixed` (core/MM_Misc.c) sets these at every boot, and the `OPTION` commands that would change them answer "Fixed on
the PicoMitePresto". The `PRESTO` preset is applied on the first boot and after `OPTION RESET`.

| Part | Pins (GP) |
|---|---|
| Panel data, HSYNC, VSYNC, DE, clock | 1-18, 19, 20, 21, 22 |
| Panel setup SPI (CLK, data, CS), reset, backlight | 26, 27, 28, 44, 45 |
| Touch: system I2C SDA and SCL, INT, reset | 30, 31, 32, 42 |
| SD card, SPI mode: CLK, MOSI, MISO, CS (D1 and D2 pulled up) | 34, 35, 36, 39 (37, 38) |
| Piezo | 43 |
| Radio | 23, 24, 25, 29 |
| PSRAM | 47 |
| **Free for BASIC** | 0, 33 (the 7 WS2812 LEDs), 40 and 41 (the Qw/ST connector, I2C0), 46 (the user button) |

- **Touch.** The controller is at I2C address 0x48 with an FT6236's registers. Nothing is written to it, as in Pimoroni's
  driver. Its coordinates are the panel's, so it needs no calibration; `GUI CALIBRATE` still works.
- **Sound.** One piezo on PWM 9B, so left and right are mixed. After `OPTION AUDIO DISABLE`, `OPTION AUDIO GP43, GP43`
  brings it back.
- **PIO and DMA.** PIO0 is the panel's and PIO2 the radio's, which leaves PIO1 for BASIC. The panel has DMA channels 2, 3, 6
  and 15, chosen so that the radio's driver takes 0 and 1 and none of BASIC's.

## Left out of this version

- **Loadable programs** (`RUN "name.app"`): not in `LOADER_VARIANTS`.
- **4-bit SD cards** (`OPTION SDCARD SDIO`): the pins are wired for it, and DMA channels 13 and 14 are kept free.
- **A keyboard.** The console is USB serial or telnet. Whether the USB-C port can power a USB keyboard is not known.
- **The other panel orientations.**

## To test on a Presto

1. The console over USB, `OPTION LIST`, `MM.DEVICE$`, and `MM.INFO(PSRAM SIZE)`.
2. The picture: steady, whole, and with the right colours (`CLS RGB(RED)`, `GREEN`, `BLUE`), then `BACKLIGHT 20`.
3. The console on the screen, scrolling a long listing, and `EDIT`.
4. The picture while a program is saved and files are written to `A:`, which stop core 0 from reading the flash.
5. `TOUCH(X)` and `TOUCH(Y)` in the four corners, and that `TOUCH(DOWN)` ends when the finger lifts.
6. The SD card, `PLAY TONE`, then WiFi, then all of them together for some hours.
7. The same with `OPTION LCDPANEL PRESTO240`, and at `OPTION CPUSPEED 200000`.

## Licence

The PIO programs (`graphics/presto`), the panel's timing and its initialisation are from
https://github.com/pimoroni/presto, MIT licence, (c) 2024 Pimoroni Ltd: `graphics/presto/LICENSE`.
