# V8 RC9 — build matrix and Flash layout

**Integration baseline:** fork `694c877` merged with upstream `798ba96`.
**Firmware:** 8.00.00RC7.
**Measurements:** 23 December 2026, 31 named CMake configurations and the separate `M2P2VGA4` build, all from the same source tree.
**Tools:** arm-none-eabi GCC 13.3.1 (xPack, Linux), Pico SDK 2.3.1, TinyUSB efab607b8 with the five patches in `tinyusb-patches/`.

## Build procedure

```bat
tinyusb-patches\setup-tinyusb.bat
build-v8-audit-all.bat
python audit_flash_offsets.py merge-v8/build 16
```

Delete an older `../tinyusb-master` before the first command: two patches have changed since RC8. The second builds every variant in `VALID_COMPILE_VARIANTS` and `M2P2VGA4` (`COMPILE=M2P2VGA`, `M2P2_VGA_BITS=4`). The RC9 images were made with the equivalent CMake and Ninja commands on Linux.

## Results

Every build passes the four checks of `tools/GetHighestHexAddress.py`: Flash limit, RAM limit, BASIC heap alignment and LittleFS buffer alignment. "Flash spare" is the space between the image and the configured offset. "RAM spare" is what is left after the static data, the reserved C heap and the core 0 stack.

| Variant | Link | Image (KiB) | Offset (KiB) | Flash spare (KiB) | RAM spare (bytes) |
| --- | --- | ---: | ---: | ---: | ---: |
| HDMI | PASS | 1425.66 | 1440 | 14.3 | 5668 |
| HDMIBTH | PASS | 1850.12 | 1872 | 21.9 | 3828 |
| HDMIUSB | PASS | 1502.49 | 1520 | 17.5 | 4872 |
| HDMIUSBWIFI | PASS | 1563.24 | 1584 | 20.8 | 9528 |
| HDMIWEB | PASS | 1897.22 | 1920 | 22.8 | 8212 |
| M1P1HDMI | PASS | 930.44 | 960 | 29.6 | 6032 |
| M1P1VGA | PASS | 930.56 | 960 | 29.4 | 2128 |
| M1P2HDMI | PASS | 1370.66 | 1392 | 21.3 | 14068 |
| M1P2VGA | PASS | 1368.83 | 1392 | 23.2 | 288 |
| M2P1VGA | PASS | 930.62 | 960 | 29.4 | 2128 |
| M2P2HDMI | PASS | 1451.09 | 1472 | 20.9 | 5152 |
| M2P2HDMIUSB | PASS | 1502.56 | 1520 | 17.4 | 4872 |
| M2P2VGA | PASS | 1368.84 | 1392 | 23.2 | 288 |
| M2P2VGA4 | PASS | 1374.66 | 1392 | 17.3 | 5508 |
| PC3 | PASS | 2123.07 | 2128 | 4.9 | 3120 |
| PICO | PASS | 1029.07 | 1040 | 10.9 | 4428 |
| PICOBTHRP2350 | PASS | 1858.62 | 1872 | 13.4 | 4912 |
| PICOBTRP2350 | PASS | 1775.04 | 1792 | 17.0 | 3904 |
| PICOCALC | PASS | 1911.04 | 2016 | 105.0 | 3292 |
| PICOMIN | PASS | 811.54 | 832 | 20.5 | 3940 |
| PICORP2350 | PASS | 1473.16 | 1488 | 14.8 | 5248 |
| PICOUSB | PASS | 1064.09 | 1088 | 23.9 | 332 |
| PICOUSBRP2350 | PASS | 1570.31 | 1600 | 29.7 | 4948 |
| VGA | PASS | 946.64 | 960 | 13.4 | 2876 |
| VGARP2350 | PASS | 1392.30 | 1408 | 15.7 | 4524 |
| VGAUSB | PASS | 988.39 | 1008 | 19.6 | 2116 |
| VGAUSBRP2350 | PASS | 1442.59 | 1456 | 13.4 | 4252 |
| WEB | PASS | 1413.18 | 1440 | 26.8 | 712 |
| WEBRP2350 | PASS | 1848.92 | 1872 | 23.1 | 3380 |
| WEBUSBRP2350 | PASS | 1957.11 | 1984 | 26.9 | 6632 |
| Z0P1HDMI | PASS | 971.56 | 1024 | 52.4 | 9368 |
| Z0P2HDMI | PASS | 1420.92 | 1456 | 35.1 | 13796 |

## Layout changes since RC8

| Variant | RC8 offset (KiB) | RC9 offset (KiB) |
| --- | ---: | ---: |
| HDMIBTH | 1856 | 1872 |
| HDMIUSB | 1504 | 1520 |
| M2P2HDMI | 1600 | 1472 |
| M2P2HDMIUSB | 1600 | 1520 |
| PICOUSB | 1072 | 1088 |
| PICOUSBRP2350 | 1520 | 1600 |
| HDMIUSBWIFI | new | 1584 |
| WEBUSBRP2350 | new | 1984 |

`PC3` stays at 2128 KiB with 4.9 KiB spare. Its system area may end no higher than 3072 KiB (a static assertion), and one more 16 KiB step would end at 3076 KiB; the next growth has to take 4 KiB from its program size.

## RAM

BASIC heap sizes of the existing variants are RC8's, except `PICOUSBRP2350` (352 to 336 KiB, upstream's figure for the network). `M2P2VGA` and `M1P2VGA` did not link with upstream's 4-bit SD driver, which takes 0.9 KiB of RAM and cannot use the Murmulator card wiring; it is left out of both.

The C heap (`malloc`) has the reserved size plus the spare RAM above. Upstream's notes in `configuration.h` ask for at least 4096 bytes. `M2P2VGA` and `M1P2VGA` have 2336 and `PICOUSB` has 2380; RC8 rebuilt with the same tools gives 2384 for `M2P2VGA` and 3292 for `PICOUSB`. Reaching 4096 would take 4 KiB from the BASIC heap of each.

## Acceptance scope

Build results only. See the [RC9 release notes](PicoMite-V8.00.00-tcc-elf-RC9.md) for the upgrade steps and what is still to be tested on hardware.
