# V8 merge: build matrix and Flash layout

**Branch:** `DnCraptor/pico-mm`, `merge-upstream-v8`
**Firmware version:** `8.00.00b5`
**Target release tag:** `PicoMite-V8.00.00-tcc-elf-RC7`
**Measurement:** all-variant build audit reported on 2 December 2026.

## Build and measurement procedure

The V8 integration was built across the 24 named configurations using `build-v8-audit-all.bat` (which invokes `build-v8-merge.bat` for each variant). The map analyzer `audit_flash_offsets.py` reads `merge-v8/build/<variant>/PicoMite.elf.map` and writes `merge-v8/build/flash-offset-audit.csv`.

From the fork root on Windows:

```bat
build-v8-audit-all.bat
```

To reanalyze existing maps without rebuilding:

```bat
python audit_flash_offsets.py "merge-v8\build" 16
```

The `16` argument requests 16 KiB headroom; offsets are rounded to 16 KiB increments. The analyzer's `proposed` value is *calculated* (`align_up(image_size,16 KiB) + 16 KiB`); it does not read the actual configured `FLASH_TARGET_OFFSET` for every variant. The configured values are defined by preprocessor branches in `configuration.h` and should not be replaced indiscriminately with the analyzer's proposed numbers.

## Observed link and image sizes

All 24 variants completed the batch build. Every corresponding audit line reported `PASS`. Sizes below are the displayed `used KiB` values from that run; rounding is to two decimal places.

| Variant | Link | Firmware used (KiB) | Audit proposed (KiB) |
| --- | --- | ---: | ---: |
| HDMI | PASS | 1413.12 | 1440 |
| HDMIBTH | PASS | 1828.02 | 1856 |
| HDMIUSB | PASS | 1484.08 | 1504 |
| HDMIWEB | PASS | 1893.43 | 1920 |
| M1P1VGA | PASS | 924.23 | 944 |
| M1P2VGA | PASS | 1365.45 | 1392 |
| M2P1VGA | PASS | 924.31 | 944 |
| M2P2HDMI | PASS | 1437.12 | 1456 |
| M2P2HDMIUSB | PASS | 1484.17 | 1504 |
| M2P2VGA | PASS | 1365.46 | 1392 |
| PC3 | PASS | 2098.88 | 2128 |
| PICO | PASS | 1020.99 | 1040 |
| PICOBTHRP2350 | PASS | 1844.15 | 1872 |
| PICOBTRP2350 | PASS | 1762.01 | 1792 |
| PICOMIN | PASS | 804.43 | 832 |
| PICORP2350 | PASS | 1460.03 | 1488 |
| PICOUSB | PASS | 1053.07 | 1072 |
| PICOUSBRP2350 | PASS | 1494.94 | 1520 |
| VGA | PASS | 940.16 | 960 |
| VGARP2350 | PASS | 1381.05 | 1408 |
| VGAUSB | PASS | 978.59 | 1008 |
| VGAUSBRP2350 | PASS | 1426.26 | 1456 |
| WEB | PASS | 1418.20 | 1440 |
| WEBRP2350 | PASS | 1850.29 | 1872 |

The successful link is a structural check. It cannot establish that peripherals, filesystems or application services operate correctly on hardware.

## Flash allocation

`FLASH_TARGET_OFFSET` is the offset between the firmware Flash base and the beginning of reserved settings/program storage. `MAX_PROG_SIZE` controls the program and Flash-slot sizes. In the existing layout:

```c
PROGSTART = FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE
          + SAVEDVARS_FLASH_SIZE + MAXFLASHSLOTS * MAX_PROG_SIZE;
```

On RP2350, `MAXFLASHSLOTS` is 3. The system regions are constrained by `TOP_OF_SYSTEM_FLASH <= FIXED_MAP_SYSTEM_TOP`; `FIXED_MAP_SYSTEM_TOP` is **3072 KiB**. The 16 MiB fixed map reserves 3–4 MiB as the MOD buffer and places A: starting at **4 MiB**. The compiled Route B stream normally reserves three additional program-sized areas; `PC3` does not reserve a Flash Route B stream because it uses PSRAM. Some wireless variants grow their stream reserve to fill the space remaining below 3072 KiB.

`PC3` is the limiting case in this migration: `FLASH_TARGET_OFFSET = 2128 KiB`, `MAX_PROG_SIZE = 228 KiB` (previously 248 KiB), with four program-sized areas. Its reported calculated system-region end is **3060 KiB**, under the **3072 KiB** boundary. Increasing only its firmware offset without reducing the program areas would exceed that limit.

The M2P2 HDMI builds retain **1600 KiB** configured for the firmware, regardless of the smaller `proposed` value printed by the audit. This distinction prevents an apparent “optimization” from unintentionally moving storage backward.

On RP2040, changing the offset can change the position and available capacity of A:. The successful build does not mean existing on-device data will remain address-compatible after flashing.

## Feature gates and compatibility

`CMakeLists.txt` selects `LOADER` and `USE_THREADS` independently of whether a variant merely compiles and links:

- `LOADER_VARIANTS`: `PC3`, `HDMIUSB`, `M2P2HDMIUSB`, `M2P2HDMI`.
- `THREADS_VARIANTS`: all listed standard variants in the current CMake list except the Murmulator VGA variants not explicitly listed; `M2P2HDMI` and `M2P2HDMIUSB` are included. Consult `CMakeLists.txt` for the authoritative list, rather than inferring availability from the processor alone.

The fork continues to integrate TinyCC, native C/ELF support, resident services and the typed C headers. See [PicoMite-native-C-support.md](PicoMite-native-C-support.md) and the [V7 native C RC6 notes](PicoMite-V7.00.00-tcc-elf-RC6.md) for those APIs.

## Data migration and acceptance

Before flashing a board with existing data, export files and programs, and record the relevant options. Offset changes can invalidate saved settings and slots; even where A: begins at the same fixed RP2350 address, options and slot positions can change. Do not rely on `MagicKey` to migrate or recover old data.

The batch build establishes only that **24 variants linked** and their firmware-size checks passed. Hardware acceptance remains pending: boot, video, USB/PS2 input, audio, filesystem, settings persistence, TinyCC/ELF, `.APP` loader where enabled, and BASIC thread behavior where enabled.
