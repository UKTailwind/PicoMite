# PicoMite V8.00.00 native C/TCC/ELF RC9 — release notes

**Firmware:** 8.00.00RC7 (upstream MMBasic, `MM.VER` 8.000057).
**Release tag:** `PicoMite-V8.00.00-tcc-elf-RC9`.
**Integration:** fork `694c877` (RC8 and the licence file) merged with upstream `798ba96` of 23 December 2026, 163 commits after RC8's `7c78e5e`.
**Status:** release candidate; all 32 configurations build and pass the Flash, RAM and alignment checks. **Nothing in this candidate has been run on hardware yet.**

## Highlights since RC8

From upstream 8.00.00b7 to RC7 (details in the [upstream V8 release notes](V8.00.00_release_notes.md)):

- **`PicoMite-HDMIUSBWIFI.uf2`** (new; upstream's PicoMiteHDMIUSBWEB): HDMI and USB with WiFi through a Raspberry Pi Pico W or Pico 2 W plugged into the USB port as a Wi-Fi adapter. The adapter's own firmware is in [`usbwifi/release`](../usbwifi/release).
- **`PicoMite-WEBUSBRP2350.uf2`** (new; upstream's WebMiteRP2350USB): WiFi, USB keyboard and loadable programs without a video output.
- `PICOUSBRP2350` has WiFi through the same adapter; `PC3` can use an adapter, and a USB Bluetooth dongle, as `HDMIBTH` can.
- `OPTION SDCARD SDIO`: the SD card in 4-bit mode on RP2350 builds (exceptions below).
- `GIT` command on builds with both WiFi and loadable programs; `WEB TFTP GET` and `PUT`; quicker TLS connections.
- The clock is kept in UTC, with `OPTION TIMEZONE` and daylight saving rules.
- CPU clocks up to 472 MHz, and 496 MHz at 640x480 on the standard HDMI and VGA RP2350 builds.
- Core 1 is kept out of the Flash while it is written; many fixes to Bluetooth, USB host, audio, touch and file handling.
- `YMODEM` is removed: use `ZMODEM`.

The fork's TinyCC, ELF, C CSUB, resident C services, C API and Murmulator / PiZero builds are kept.

## Before you update

**Back up A:, the options, saved programs and libraries first.** Six existing builds have a different Flash layout. At the first boot their options return to the defaults and their saved variables, Flash slots and program memory are cleared. The A: drive is formatted too, except on an RP2350 board with 16 MiB of Flash, where it has a fixed place.

| Build | Flash offset, KiB | Reason |
| --- | --- | --- |
| PICOUSBRP2350 | 1520 to 1600 | WiFi through the USB adapter; new options |
| PICOUSB | 1072 to 1088 | the image had 7.9 KiB left |
| HDMIBTH | 1856 to 1872 | the image had 5.9 KiB left |
| HDMIUSB | 1504 to 1520 | the image had 1.5 KiB left |
| M2P2HDMIUSB | 1600 to 1520 | unused space returned |
| M2P2HDMI | 1600 to 1472 | unused space returned |

The layouts of the other builds are unchanged.

**PICOCALC and PICOUSBRP2350: load saved programs again from their `.bas` files**, then repeat `FLASH SAVE` or `LIBRARY SAVE`; make `.lib` files again too. Some of their commands have new token numbers, so a program tokenised by RC8 would run the wrong commands. The command and function tables of the other 28 builds were compared with RC8's: no token has moved.

## Fork-specific limits

- `OPTION SDCARD SDIO` is not in `PICOCALC`, the PIO HDMI builds or `M2P2VGA` / `M1P2VGA`. PIO HDMI uses the DMA channels SDIO needs. The two RGB222 builds have D0 and D3 of the card on GP4 and GP5, where SDIO needs D0 to D3 on consecutive GPIOs, and have no RAM for it.
- The 472 and 496 MHz settings for 640x480 are not in the PIO HDMI builds (252, 378 or 504 MHz) or `M2P2VGA` / `M1P2VGA` (378 MHz).
- `M2P2VGA`, `M1P2VGA` and `PICOUSB` have little spare RAM for the C heap; see the [build notes](PicoMite-V8-RC9-build-and-flash.md).

## Building from source

- **Recreate `../tinyusb-master`** with `tinyusb-patches/setup-tinyusb.sh` or `.bat`: two of the patches have changed since RC8.
- The firmware now also links on Linux: the step that moves the GPIO interrupt handler to RAM looked only for Windows `.obj` files.

## Verification

Builds, linker-map audits and the token comparison only. Hardware acceptance is pending for every build.

## Documentation

- [RC9 build matrix and Flash layout](PicoMite-V8-RC9-build-and-flash.md)
- [Native C / TCC / ELF user guide](PicoMite-native-C-support.md)
- [PIO HDMI guide](HDMI_PIO_User_Manual.md)
- [USB Wi-Fi adapter](../usbwifi/README.md)
- [RC8 historical release notes](PicoMite-V8.00.00-tcc-elf-RC8.md)

This product includes software developed by Geoff Graham and Peter Mather. MMBasic remains subject to its original licence and copyright notices; see [`LICENSE`](../LICENSE).
