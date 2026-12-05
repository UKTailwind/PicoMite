# PicoMite V8.00.00 native C/TCC/ELF RC7 — release notes

**Status:** build-verified integration candidate; hardware/UAT not yet confirmed.
**Branch:** `merge-upstream-v8` in `DnCraptor/pico-mm`.
**Upstream:** `UKTailwind/PicoMite` V8.00.00b5.
**Firmware version:** `8.00.00b5` (`Version.h`); **target tag:** `PicoMite-V8.00.00-tcc-elf-RC7` (not yet published).

## Scope

The fork integrates the upstream V8 MMBasic changes while retaining the fork's native C support: TinyCC (`TCC`, `RUN "file.c"`), ELF programs and related runtime services, C CSUBs, the resident C API, and the `<picomite/...>` headers. The earlier V7 RC6 feature notes remain at [PicoMite-V7.00.00-tcc-elf-RC6.md](PicoMite-V7.00.00-tcc-elf-RC6.md); usage guidance remains at [PicoMite-native-C-support.md](PicoMite-native-C-support.md).

Upstream V8 integration includes the BASIC thread implementation and loadable `.APP`/USER/SQL infrastructure where selected at build time. These facilities are **not** enabled on every firmware variant; see [Build and flash layout](PicoMite-V8-merge-build-and-flash.md) for the compile-time gates.

The merge also reconciles the fork's display/cursor handling, audio integration, flash-write/lockout path, memory management and help text with upstream changes. This describes the integration work; successful hardware behavior has not yet been established by the reported build audit.

## Build verification

A single full-matrix build and Flash-size audit was reported on **2 December 2026**:

- **24 variants succeeded; 0 failed** during the batch build.
- Each of the 24 entries in the Flash audit reported `PASS`.
- Image sizes were obtained from the linker map files, not estimated from the `.uf2` size.
- The measured images range from **804.43 KiB** (`PICOMIN`) to **2098.88 KiB** (`PC3`).
- The audit's `proposed` figure is a sizing recommendation (16 KiB reserve, 16 KiB alignment), **not necessarily the configured Flash limit**. In particular the M2P2 HDMI variants retain a configured 1600 KiB budget.

Full measurements and the flash-map constraints are recorded in [PicoMite-V8-merge-build-and-flash.md](PicoMite-V8-merge-build-and-flash.md).

## Flash layout changes and upgrade warning

All firmware variants were included in the Flash-offset migration, including variants that had already passed linking. The layout is not byte-for-byte compatible with earlier releases. **Back up user files, saved programs, options and configuration before installing the new `.uf2`.** In particular, changing `FLASH_TARGET_OFFSET` moves the options/program storage; RP2040 builds can also move the A: filesystem. `MagicKey` was changed where the integration moved or invalidated options.

RP2350 firmware preserves the fixed-map scheme: system regions below 3 MiB, MOD buffer at 3–4 MiB, and A: beginning at 4 MiB on the 16 MiB flash map. This does **not** guarantee that every saved option/program slot survives a firmware replacement. `PC3` reduces `MAX_PROG_SIZE` from **248 KiB to 228 KiB** so that its four program regions remain below the 3 MiB system boundary.

## What is not yet verified

The all-green build result is a link/size milestone, **not a completed release acceptance test**. No post-merge hardware UAT result was supplied for this candidate. In particular, normal boot, PS/2 and USB keyboard input, video modes, audio, A: read/write, saved options, `.APP` execution, TinyCC/ELF execution and BASIC threads still require appropriate on-device tests before declaring a public release stable.

For the non-USB `M2P2HDMI` loader, USB-only `keys_held` and gamepad HID services were guarded: those loader services cannot expose a USB device that is not present. Full PS/2 key-state support through that loader service is **not** established by this fix.

## Release publication

The intended GitHub release tag is `PicoMite-V8.00.00-tcc-elf-RC7`. This document does not claim that the tag, GitHub release or UF2 artifacts are published, or that hardware UAT is complete. Treat the 24/24 build result as a build milestone, not proof that every peripheral and application works on-device.
