# PicoMite V8.00.00 native C/TCC/ELF RC8 — release notes

**Firmware:** 8.00.00b6 (upstream MMBasic).
**Release tag:** `PicoMite-V8.00.00-tcc-elf-RC8`.
**Integration baseline:** `2b5ba5b`, merging fork `9ad2fc9` and upstream `7c78e5e`.
**Status:** release candidate; 30/30 builds and selected on-device tests passed on 4 December 2026.

## Highlights since RC7

- Synchronised with UKTailwind/PicoMite V8.00.00b6 through commit `7c78e5eb0e229472151198306896ad8eb201ee31`, preserving the fork's TinyCC, ELF, C CSUB, resident C services and typed C API.
- New `PICOCALC` firmware for PicoCalc with an RP2350B module, 16 MiB Flash and PSRAM. Integrates WiFi/TLS, the buffered 320×320 LCD, keyboard, SD, BASIC threads and the `.APP` loader. The upstream fixed board configuration uses 436 MHz CPU and PSRAM CS GP47. Hardware acceptance of this fork build is still pending.
- Four PIO HDMI variants added to the RC7 release matrix: `M1P1HDMI`, `Z0P1HDMI`, `M1P2HDMI`, `Z0P2HDMI`. These provide 640×480 physical output with MODE 1/2; the RP2040 MODE 1 encoder includes the dense-horizontal-line correction. The M1 variants use PS/2; PiZero variants use native USB host.
- APP loader support for buffered LCD output, held-key reporting for PS/2/PicoCalc, and synthesized raw keyboard reports on non-USB builds. USB-only gamepad services remain guarded.
- Upstream non-blocking PicoCalc keyboard polling, stricter pathname bounds, and RAM FILE LOAD runtime preservation integrated with the fork's flash, PIO/DMA and native C services.
- Build audit uses the configured toolchain's `nm`; missing Flash-limit verification fails the build. The audit also includes the RGB121 `M2P2VGA4` release alias in its own build directory.

## Download and installation

The 30 UF2 names follow `PicoMite-<variant>.uf2`. Select the exact board and display/input configuration. The new PicoCalc image is `PicoMite-PICOCALC.uf2`. `M2P2VGA` is RGB222 (6-bit output); `M2P2VGA4` is RGB121 (4-bit output).

**Back up files, saved programs, libraries and options before flashing.** A fixed A: start on 16 MiB RP2350 Flash does not guarantee that all options or program slots survive a change of firmware. The RC8 integration does not require additional Flash-offset migration for the existing RC7 variants. PicoCalc has its own layout, which differs from the upstream non-TCC build.

TinyCC onboard compilation is RP2350-only. Prebuilt compatible ELF objects can run on RP2040 and RP2350. Features such as APP, WiFi and threads depend on the selected build.

## Verification

- 29 named CMake configurations and the additional `M2P2VGA4` configuration built successfully, with no failed builds and all 30 linker-map audit entries reporting PASS.
- On-device RAM FILE LOAD regression: 8/8 checks passed, including local variables, SUB/GOSUB/FUNCTION return, DATA and open-file state. RAM RUN executed the loaded payload and the test slot was subsequently erased.
- Maxitrek ran successfully as BASIC, C (RUN C) and ELF. On-device TCC compilation of Maxitrek was also reported successful.

These are selected functional tests, not full hardware acceptance. Post-merge C CSUB/RAM LIBRARY, resident peripheral services, PIO HDMI regression, APP execution, threads, and PicoCalc hardware UAT have not been independently confirmed for this candidate. The exact hardware variant of the reported functional tests was not specified.

## Documentation

- [RC8 build matrix and Flash layout](PicoMite-V8-RC8-build-and-flash.md)
- [Native C / TCC / ELF user guide](PicoMite-native-C-support.md)
- [PicoCalc upstream design review](PicoCalc_Build_Review.md)
- [PIO HDMI guide](HDMI_PIO_User_Manual.md)
- [RC7 historical release notes](PicoMite-V8.00.00-tcc-elf-RC7.md)

This product includes software developed by Geoff Graham and Peter Mather. MMBasic remains subject to its original licence and copyright notices.
