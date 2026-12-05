# V8 RC8 — build matrix and Flash layout

**Integration baseline:** `2b5ba5b` (upstream `7c78e5e`).
**Firmware:** 8.00.00b6.
**Measurements:** 4 December 2026, 29 main builds and a separate M2P2VGA4 build.

## Build procedure

```bat
build-v8-audit-all.bat
```

The script builds 29 named CMake variants plus `M2P2VGA4`, which maps to `COMPILE=M2P2VGA` with `M2P2_VGA_BITS=4`. The default M2P2VGA explicitly uses 6 bits. Separate build directories and UF2 names avoid overwriting either build. Output: `merge-v8/uf2/`.

```bat
python audit_flash_offsets.py merge-v8/build 16
```

The audit reads linker maps, not UF2 file sizes. Its proposed offset is the image size plus 16 KiB of reserve, rounded up to a 16 KiB boundary. This is a recommendation, not the configured `FLASH_TARGET_OFFSET`. All entries below report PASS. The audit may include older maps when a build directory is reused; the reported measurements were matched to the successful current build cycle and the additional M2P2VGA4 run.

| Variant | Link | Image (KiB) | Minimum (KiB) | Proposed (KiB) |
| --- | --- | ---: | ---: | ---: |
| HDMI | PASS | 1414.12 | 1424 | 1440 |
| HDMIBTH | PASS | 1829.00 | 1840 | 1856 |
| HDMIUSB | PASS | 1485.20 | 1488 | 1504 |
| HDMIWEB | PASS | 1896.33 | 1904 | 1920 |
| M1P1HDMI | PASS | 924.08 | 928 | 944 |
| M1P1VGA | PASS | 924.23 | 928 | 944 |
| M1P2HDMI | PASS | 1367.72 | 1376 | 1392 |
| M1P2VGA | PASS | 1365.77 | 1376 | 1392 |
| M2P1VGA | PASS | 924.30 | 928 | 944 |
| M2P2HDMI | PASS | 1438.88 | 1440 | 1456 |
| M2P2HDMIUSB | PASS | 1485.28 | 1488 | 1504 |
| M2P2VGA | PASS | 1365.78 | 1376 | 1392 |
| M2P2VGA4 | PASS | 1364.38 | 1376 | 1392 |
| PC3 | PASS | 2101.80 | 2112 | 2128 |
| PICO | PASS | 1021.61 | 1024 | 1040 |
| PICOBTHRP2350 | PASS | 1845.75 | 1856 | 1872 |
| PICOBTRP2350 | PASS | 1763.67 | 1776 | 1792 |
| PICOCALC | PASS | 1919.89 | 1920 | 1936 |
| PICOMIN | PASS | 804.62 | 816 | 832 |
| PICORP2350 | PASS | 1461.69 | 1472 | 1488 |
| PICOUSB | PASS | 1053.21 | 1056 | 1072 |
| PICOUSBRP2350 | PASS | 1496.26 | 1504 | 1520 |
| VGA | PASS | 940.30 | 944 | 960 |
| VGARP2350 | PASS | 1382.02 | 1392 | 1408 |
| VGAUSB | PASS | 978.74 | 992 | 1008 |
| VGAUSBRP2350 | PASS | 1427.30 | 1440 | 1456 |
| WEB | PASS | 1420.29 | 1424 | 1440 |
| WEBRP2350 | PASS | 1853.63 | 1856 | 1872 |
| Z0P1HDMI | PASS | 961.93 | 976 | 992 |
| Z0P2HDMI | PASS | 1412.92 | 1424 | 1440 |

## PicoCalc memory budget

The fork keeps a 2016 KiB firmware allocation, 256 KiB maximum program, 300 KiB BASIC heap and 2560 KiB PSRAM reserve. There is no Route B Flash stream. The measured firmware ends at 0x101DFF90 (1919.89 KiB); remaining firmware space is 98,416 bytes. The reported static RAM margin is 3636 bytes, with BASIC heap and LittleFS alignment checks passing.

| Region | Offset (KiB) | Size (KiB) |
| --- | ---: | ---: |
| Firmware allocation | 0 | 2016 |
| Options | 2016 | 4 |
| Saved variables | 2020 | 16 |
| Three Flash slots | 2036 | 768 |
| Main program | 2804 | 256 |
| Unallocated system space | 3060 | 12 |
| MOD buffer | 3072 | 1024 |
| A: on 16 MiB Flash | 4096 | 12288 |

The 3072 KiB system-top static assertion is preserved. PC3 retains its existing 2128 KiB firmware offset and 228 KiB program limit. Existing layouts must not be reduced to the audit's proposed offsets merely to reclaim spare Flash.

## Feature gates

APP loader: PC3, HDMIUSB, M2P2HDMIUSB, M2P2HDMI, PICOCALC. BASIC threads: consult THREADS_VARIANTS in CMakeLists.txt; not all variants include threads. TinyCC is RP2350-only. The RP2350 fixed Flash map and native C integration are described in the historical RC7 [build notes](PicoMite-V8-merge-build-and-flash.md).

## Acceptance scope

See [RC8 release notes](PicoMite-V8.00.00-tcc-elf-RC8.md) for the reported on-device results and remaining UAT limitations. No further offset changes were needed to complete the matrix. Build PASS does not certify all peripheral or application behaviour.
