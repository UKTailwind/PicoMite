# Loadable programs without PSRAM: a plan for later decision

18 December 2026. Peter: "The build has the app loader. I think there are a small selection of apps that could run
without psram, git and some of the zip/tar/unzip set. These would be useful. They would probably have to be restricted to
command line only." Then: "write this up as a plan for later decision".

Nothing here is built yet. The sizes come from the apps' headers and link maps and from reading the source, by this
session and by the "PicoMite apps without PSRAM" session (its review: `docs/Apps_Without_PSRAM_Review.md` in the main
checkout, uncommitted). None was measured on a board. What this session checked in the code is marked *checked*.

## 1. The answer in short

- **GIT** can run on a board without PSRAM with **no firmware change**: only `git.mod` is rebuilt, with a smaller heap,
  and given a small certificate file of GitHub's roots.
- **unzip, gzip -d/-t/-l, tar (plain, or reading .tar.gz) and zip -0** fit after a **loader change** (programs placed
  in the SRAM heap) and a rebuild of each without `--psram`.
- **Compressing** (zip, gzip, `tar -cz`) **does not fit**: miniz's compressor alone needs 164-312 KB.
- They are command-line tools already: nothing has to be locked out beyond refusing programs that are flagged as
  needing PSRAM (curl, radio, the games).
- The target is the **PicoMiteHDMIUSBWEB** (HDMIUSBWIFI) on the original Pico Computer: RP2350A, 4 MB flash, no PSRAM, a
  BASIC heap of 177 KB at 640x480, TLS on the USB Wi-Fi adapter. The loader change would serve every LOADER_VARIANT, so a
  WebMiteRP2350USB on a plain Pico 2 W gains as well.

## 2. How it stands (*checked*)

- **Programs** (`RUN "x.app"`): `LoaderRun` refuses at once without PSRAM, "Loadable programs need PSRAM, enabled with
  OPTION PSRAM PIN" (misc/Loader.c, `if (!PSRAMsize)`). Seen on the Pico Computer, 18 December 2026. The program's
  area is claimed only from the PSRAM heap (`ld_claim`, less `LD_RESERVE`, 256 KB, kept for the services' own blocks).
  The stack is already taken from the SRAM heap when there is room (`GetSRAMMemoryNull`).
- **Modules** (`GIT`, `USER LOAD`): `LoaderModuleLoad` loads into the ordinary heap (`GetMemoryNull`), with no PSRAM
  check. `git.mod` fails only because it asks for a 1 MB heap.
- **Flags**: `PMIMG_FLAG_PSRAM` (0x01, `--psram`) is set on zip, unzip, gzip, tar, curl and the rest; not on `git.mod`
  or `nn.mod`. Every app is linked at 0x11000000 (the PSRAM) with plain address relocations, so it can be moved
  anywhere, the SRAM included.
- **The screen**: the loader saves only the palette and colours around a program (`ld_screensave`), not the picture,
  so a command-line program needs nothing of PSRAM for it. The HDMI framebuffer is outside the BASIC heap.
- **GIT's certificates**: `gitmod.c` reads `A:/git/cacert.pem` whole into its heap (`load_ca`), and `LoaderTlsCa`
  copies it again before giving it to TLS. With curl's bundle (200 KB) that is about 400 KB at once. On the
  PicoMiteHDMIUSBWEB the bundle then goes to the adapter, which parses every certificate in its own RAM: about 140 roots is
  too many for a Pico W (83 KB of C heap), and perhaps enough for a Pico 2 W (339 KB).

## 3. What fits

KB: the image, .bss and stack from each header; "total" adds the peak C heap and about 3 KB for the loader.

| Program | Image / bss / stack | Heap it asks now | Total without PSRAM | Fits in 177 KB |
|---|---|---|---|---|
| git.mod (GIT) | 30.6 / 3.5 / (MMBasic's) | 1024 | 80-100 for small repositories | yes |
| unzip | 34.4 / 32.4 / 32 | 256 | ~110 with the I/O buffer cut to 16 KB; more with many entries | yes, up to a few hundred entries |
| gzip -d, -t, -l | 35.0 / 32.7 / 32 | 1024 | ~160 | yes, tightly |
| tar -c, -t, -x | 39.4 / 33.0 / 32 | 1024 | ~108; ~165 reading .tar.gz | yes |
| zip -0 (store) | 50.4 / 1.3 / 32 | 1024 | ~170, ~120 with the I/O buffer cut | yes |
| zip, gzip, tar -cz (compress) | - | - | 275-450 | **no** |

Notes:
- GIT's TLS costs 70-80 KB of MMBasic's heap on a WebMite; on the PicoMiteHDMIUSBWEB it is on the adapter.
- unzip reads the central directory whole: about 55 KB for 20 entries, 220 KB for 1,000.
- newlib-nano's malloc never gives memory back, so the peak is what counts.
- The stacks are the default 32 KB each; how much they use was not measured.

## 4. The work

### 4.1 GIT (no firmware change)

1. Rebuild `git.mod` with `--heap` 64-128 KB (apps/git/make.py; now 1 MB).
2. Cut `INMEM_MAX` (gitmod.c, a file held whole in memory) from 256 KB to 16-32 KB; longer files already take the
   streaming path.
3. A small `A:/git/cacert.pem`: GitHub's current roots only (to be read from api.github.com's chain when it is made, a
   few KB), shipped in the programs zip beside `git.mod`. The full bundle stays usable on boards with PSRAM.
4. Optional, PicoMiteHDMIUSBWEB only: `LoaderTlsCa` need not copy the bundle there, as the adapter's stand-in sends it
   straight on.

### 4.2 The loader's SRAM placement (every LOADER_VARIANT)

1. `LoaderRun` no longer refuses without PSRAM. It refuses a program flagged `PMIMG_FLAG_PSRAM`: "This program needs
   PSRAM, enabled with OPTION PSRAM PIN".
2. Without PSRAM, the program's area (image, .bss, relocations, and its heap of `heap_min`) is one block of the SRAM
   heap, as a module's is; its stack another. Failing that: "Needs n KB of the heap in one block, m KB free".
3. A margin kept free for what the services allocate while it runs (open files, sockets, CA buffers): the SRAM-heap
   counterpart of `LD_RESERVE`, about 16-24 KB.
4. A version-2 program's SRAM part runs in place, not copied into a second block.
5. The same build with PSRAM behaves as today.

### 4.3 The zip set rebuilt (apps/zip/make.py)

1. Without `--psram`; `--heap` set to what each needs without PSRAM (unzip ~64 KB with `MZ_ZIP_MAX_IO_BUF_SIZE` cut
   from 64 to 16 KB; gzip ~64 KB; tar ~64 KB; zip -0 ~64 KB).
2. Compressing asks for its memory when it starts and, if it is not there, says so: "Compressing needs PSRAM: try
   zip -0" (zip -0 stores without compressing).
3. One set of files for every board: on a board with PSRAM the loader still gives them the large heap, so they
   compress there as now.

### 4.4 Documents

The App User Guide and the User Manual: which programs run without PSRAM, and what they cannot do there.

## 5. What to watch

- What counts is the largest free block of the heap when `RUN` or `GIT` starts, not `MM.INFO(HEAP)`. A BASIC
  program's variables cut it up; from the prompt it is nearly whole.
- At 720x576 the heap is about 50 KB smaller (HDMIUSB's framebuffer for it comes from the heap).
- Buffered LCD panels (on WebMite builds) take 75-150 KB of the heap.
- `audio_start` takes 2 x 4 KB of the heap (none of these tools uses it).
- Without PSRAM mbedTLS's own allocations come from MMBasic's heap; on the PicoMiteHDMIUSBWEB no TLS runs on the PicoMite.
- Threads and core 1 were not looked at.

## 6. Tests

On the Pico Computer (COM9 console, the Pico 2 W adapter), then a board with PSRAM for the same files:
1. GIT CLONE, STATUS, PULL, PUSH and LOG on a small repository (Peter's token in `A:/git/token`, made and copied by
   him), with the heap's largest block noted before and after.
2. unzip, gzip -d/-t, tar -t/-x and zip -0 on archives of a few to a few hundred files, each compared with the PC's.
3. zip and gzip compressing: refused with the message without PSRAM, working with PSRAM.
4. A PSRAM-flagged program (curl, radio): refused with the new message without PSRAM.
5. A BASIC program with large arrays loaded first: the "Needs n KB" refusal, and nothing left claimed after it.

## 7. Decisions for Peter

- **F1** Do GIT first (no firmware change), or everything together?
- **F2** The loader's SRAM placement for every LOADER_VARIANT, or the PicoMiteHDMIUSBWEB first?
- **F3** Compressing without PSRAM: refuse it with a message (as above), or try with miniz's smaller compressor
  (`TDEFL_LESS_MEMORY`, 164 KB) and accept that it fits only with almost nothing else in memory?
- **F4** GIT's certificates: a small GitHub-only `cacert.pem` for every board, or for boards without PSRAM only?
- **F5** Which repository and token for the GIT tests?
