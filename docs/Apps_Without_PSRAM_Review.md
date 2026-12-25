# The Loadable Programs Without PSRAM

18 December 2026. A review of the programs in `PicoMite_Programs-8.00.00RC6.zip` (and Lanternfall, which is released on
its own): which could run on an RP2350 board with no PSRAM, and how much of MMBasic's heap (the SRAM heap) each would
need. Every figure comes from the headers of the built files, their link maps and a reading of the sources. Nothing
was measured on a board.

## The answer in short

- **Today none of them runs without PSRAM.** `LoaderRun` refuses every program with "Loadable programs need PSRAM"
  (`misc/Loader.c:2114`). The SRAM-only placement of the plan (`LoaderClaimSRAM`, Loader_Plan.md 4.1) was never
  built.
- **Modules are different.** `USER LOAD` and `GIT` load a module through `GetMemoryNull`, which takes the SRAM heap
  when there is no PSRAM, and neither command checks for PSRAM. `nn.mod` and `git.mod` are refused only because they
  ask for a 1 MB heap. Rebuilt with a smaller `--heap`, both would load on today's firmware.
- **Could run with the work below:**
  - `git.mod`, needing 175-240 KB;
  - `nn.mod` with the small models, 60-175 KB;
  - `unzip`, 160-250 KB;
  - `gzip -d`, `-t` and `-l`, 160 KB;
  - `tar`, 110 KB, or 165 KB with `z` when reading;
  - `zip -0`, about 170 KB;
  - Lanternfall, 165-190 KB.
- **Cannot:** everything else. Compressing (`zip`, `gzip`, `tar -cz`) needs miniz's 312 KB deflate state. The
  emulators need from 238 KB (the Electron at its prompt) to over 1 MB (the MSX). The rest are over 385 KB before
  their heap: curl, the radio, SQL, ScummVM, MicroPython, Doom, Heretic, Hexen, the NES, BBC, C64, Spectrum,
  Apple //e, TRS-80, Dragon, CP/M and The Maximite Orchestra.

## The budget

The SRAM heap is `HEAP_MEMORY_SIZE` (configuration.h). `MM.INFO(HEAP)` at the prompt shows a little less, and a BASIC
program's variables take more of it.

| Board and firmware, no PSRAM | SRAM heap |
|---|---|
| PicoMiteHDMIUSB (no Wi-Fi) | 208 KB at 640x480; about 155 KB at 720x576 (PicoMite.c:4349) |
| WebMiteRP2350USB on a Pico 2 W, no panel | 288 KB |
| The same with a buffered panel, which every program with a screen needs there; its framebuffer comes off the heap | 320x240: about 213 KB; 320x320: about 188 KB; 480x320: about 138 KB |
| PC3 and PicoCalc | always have PSRAM |
| Builds without the loader (PicoMiteRP2350 364 KB, others 208-356 KB) | would need the loader added (about 30 KB of flash, below) |

What a running program takes from it:

| Item | Size |
|---|---|
| The image, its .bss and its stack (header) | from the header |
| Its SRAM part | Copied out of the image today, so its bytes are held twice. A loader with no PSRAM should leave them in place. |
| Its C heap at its peak | newlib-nano never gives memory back, so the peak is what counts |
| The loader's state, argv and open files | about 3 KB |
| Sound, if the program plays any (`audio_start`) | 8 KB |
| mbedTLS, for programs that use the firmware's TLS | In MMBasic's heap through `CallocMemory`, in 256-byte pages (Memory.c:2454) |

## Program by program

Totals in KB. "Fixed" is image + bss + stack + SRAM part, as the loader places them today. "Total" adds the peak heap,
the loader's 3 KB and sound where used.

| Program | Fixed | Peak heap | Total | Verdict |
|---|---|---|---|---|
| git.mod (module, no stack) | 34 | 40-60 small repositories; 300 or more for 500 files and a 200 KB file. TLS adds 70-80 at its peak (estimated) in MMBasic's heap | 175-240 | **Yes**, on the WebMiteRP2350USB with a heap of 128-160 KB and `INMEM_MAX` cut to 16-32 KB. About 200 files then. |
| nn.mod (module) | 46 | Model file + `buf_size` + 2: mnist 5, cifar10 104, vww96 282, mbnet128 581. Inputs are FLOAT arrays in MMBasic's heap (6-384 KB) | mnist 57, cifar10 175 | **Yes for mnist and cifar10**, with a heap of 104-128 KB. No for vww96 and mbnet128. |
| unzip | 99 | 55 for 20 entries; 220 for 1,000 entries (the central directory is read whole) | 157-322 | **Yes**, for archives of a few hundred entries. A heap of 110-150 KB; built with 256. |
| gzip `-d`, `-t`, `-l` | 100 | 57 (the gzr struct) | 160 | **Yes** |
| gzip (compress) | 100 | 344 | 447 | No. About 275 with `TDEFL_LESS_MEMORY` and an 8 KB `obuf`: only with no panel on the WebMite. |
| tar `-c`, `-t`, `-x` / with z when reading | 104 | 1 / 58 | 108 / 165 | **Yes** |
| tar `-cz` | 104 | 345 | 452 | No |
| zip `-0` (store) | 84 | up to 64 + lists | about 170 | **Yes** |
| zip (deflate) | 84 | 315 for a 1 KB file; 500-570 for large ones | 400+ | No. About 290 with the cuts in the zip notes below. |
| Lanternfall | 174 (a 75 KB picture and a 32 KB stack) | 3 | 188 | **Yes**, and 164 with an 8 KB stack (it uses under 3 KB). |
| Acorn Electron | 193 | 34 at its prompt with OS and BASIC; 70 with all its ROMs; 125-160 with a tape | 238 / 274 / 330+ | No. About 205 at the prompt with every cut below, with no room for a tape. |
| Jupiter Ace | 324 (bss 186: tape image 64, machine 57) | about 1 | 336 | No. About 246 with the cuts below. |
| Acorn Atom | 178 | 306 (64 RAM, 240 ROM space) | 495 | No. About 251 with the ROM cuts. |
| MSX | 265 | 770 whichever model (RAM fixed at 512, VRAM 128, sound queue 128); cartridges and disks read whole | about 1,050 | No. About 300 even for an MSX1 cut down. |
| CP/M | 386 (fonts 121, Z80 RAM 64) | 345 (libvterm's two screens 135, scrollback 195) | 734 | No. About 320 with every cut. |
| The rest | 385-1,780 | MBs | | No |

### Notes

- **git.mod.**
  - It uses GitHub's REST API, so there is no inflate state.
  - Every reply is read whole. Files up to `INMEM_MAX` (256 KB) are held whole, though the streaming path exists.
  - The TLS figure is the agent's estimate and the one most worth measuring:
    - the 8 parsed roots, about 30 KB, held for the whole GIT statement;
    - the session, about 21 KB with the 16 KB receive buffer;
    - 20-28 KB more during the handshake.
  - Shipping only the two roots that api.github.com uses saves about 20 KB.
  - The 1 MB `--heap` (`apps/git/make.py`) was for "a file being sent", which now streams.
- **nn.mod.**
  - The model file is read whole and its weights are used in place.
  - The 1 MB heap was sized for MobileNet (`nnmod.c:31-34`).
  - Taking the input as bytes instead of a FLOAT array would cut its BASIC memory by 8.
- **zip, gzip, tar.**
  - The 312 KB state is miniz's `tdefl_compressor`.
  - `-DTDEFL_LESS_MEMORY=1` brings it to 164 KB, at a small cost in compression.
  - `MZ_ZIP_MAX_IO_BUF_SIZE` (an enum in miniz.h:1073), cut from 64 to 16 KB, saves 48 KB in zip and unzip.
  - All four are built with `--psram` (`apps/zip/make.py:57`).
- **Lanternfall.** Its picture (75 KB) is needed to draw without tearing, and it plays sound.
- **Electron.** The cuts:
  - don't load the tape a second time in `tape_is_code` (`electron_pico.c:392`);
  - mono sound (−16 KB of bss);
  - the ADFS and DFS ROMs only when a disc system is fitted;
  - the SRAM part left in place.

  Discs are read whole and cannot fit.
- **Ace.** Capping the machine at 19K saves 32 KB of `g_ace`, but drops the 51K option. A tape limit of 32 KB saves 32 KB.
- **Atom.** The cuts:
  - the GDOS 64 KB is never used;
  - ROM bytes 0x5000-0xBFFF are never read (28 KB);
  - the RAMROM's 128 KB only when `ramrom.rom` is present.

  CSW tapes take about 120 bytes per data byte.

## What would have to change

1. **Modules: no firmware change.** Rebuild `git.mod` with `--heap` 128-160 KB and `INMEM_MAX` 16-32 KB, and
   `nn.mod` with 104-128 KB. Then try them on a board without PSRAM.
2. **Programs: the loader.** Replace the refusal at `Loader.c:2114` with placement in the largest free run of the SRAM
   heap: image, .bss, relocations and heap in one block, and the stack in a second block or in the same one. Leave
   an SRAM part where it is rather than copying it. Then rebuild unzip, gzip, tar, zip and Lanternfall without
   `--psram` and with a realistic `--heap`. The header's `heap_min` is checked, so a 1 MB figure refuses them even
   then.

## What the loader costs in the firmware

From the link map of the WebMiteRP2350USB release build (`buildRP2350L`, 16 December 2026):

| Part | Flash | RAM (fixed) |
|---|---|---|
| Loader.c | 14.0 KB | 108 B |
| LoaderNet.c (network services; Wi-Fi builds only) | 2.6 KB | 560 B |
| Sound for programs (`AppSound*`, Audio.c) | 1.2 KB | 4 B |
| User.c (USER, GIT, NN) | 2.9 KB | 140 B |
| SQL.c | 7.1 KB | 24 B |
| Hooks elsewhere (RUN, CHAIN, the file manager, Memory.c and others: about 50 lines, not measured) | under 1 KB | |
| **Total** | **about 29-30 KB** | **about 0.8 KB** |

None of it runs from RAM. On the PC3 it moved the flash offset twice by 16 KB: for the loader's I/O on 22 November,
and for SQL on 24 November. Everything else a program uses is borrowed from the heap while it runs and given back.

## curl

curl.app is 774 KB of image and 30 KB of .bss, and asks for a 64 KB stack. By library:

| Part | Size |
|---|---|
| Its own mbedTLS | 230 KB |
| libcurl | 229 KB |
| String literals | about 105-130 KB |
| The `--manual` text | 85 KB |
| The tool | 81 KB |
| zlib | 16 KB |

A cut-down build would:
- use the firmware's TLS services, as git.mod does;
- leave out the manual;
- build libcurl for HTTP and HTTPS only;
- carry a small CA bundle in place of the 220 KB `cacert.pem`.

It would still need an estimated 280-330 KB: at or over the WebMiteRP2350USB's 288 KB. The WebMite already fetches
over HTTPS from BASIC (`WEB OPEN TLS CLIENT`, `WEB TLS CA`; `Bas/https_test.bas`).

## The internet radio

**Fixed memory.** radio.app is built on curl.app's libcurl, mbedTLS and zlib, plus the MP3 and Helix AAC decoders.
The RC6 zip's copy comes to about 1,015 KB: 710 KB of image, 187 KB of .bss, a 54 KB SRAM part and a 64 KB stack.
Today's build (100 podcast episodes) has 279 KB of .bss and comes to about 1,105 KB.

| Part | Size |
|---|---|
| mbedTLS | 230 KB |
| libcurl | 223 KB |
| String literals | about 100-145 KB |
| Decoders | 94 KB |
| zlib | 16 KB |
| Its own code | 40 KB |
| Its own tables (.bss): episodes `eps` 115 KB, the input buffer `inb` 32 KB, favourites and subscriptions 26 KB each, `work` 16 KB, search results 13 KB | 228 KB |
| The decoders' arena (the SRAM part's bss) | 52 KB |

**While it runs** (from its heap):

| Item | Size |
|---|---|
| Stream buffer | 192 KB; 512 KB when the heap is over 3 MB (radio.c:434) |
| Sound ring (`player.c:456`) | 256 KB at its smallest |
| An HLS playlist's text (`source.c:34`; the BBC's six-hour playlist is 217 KB) | up to 768 KB |
| A podcast feed's page (`library.c:15`) | 192 KB |
| curl's 200 KB CA bundle, parsed once and kept (`ca.c`) | a few hundred KB |

So it needs about 1.7 MB even at its smallest settings: **no**.

**A cut-down radio** would be a different program:
- MP3 over plain HTTP only;
- the firmware's sockets instead of libcurl;
- no TLS;
- buffers of a fraction of a second.

That might come to 150-200 KB, but it could not play the BBC, whose streams are HLS over HTTPS with AAC.
