# A PicoCalc build: review

**3 December 2026.** The review came first. Peter's decisions and phase 1, which
is built and tested on both modules, are at the end.

The question: the loadable programs (Doom, Heretic, Hexen, the NES, MicroPython,
curl, SQL) run on the PicoMitePC3 and PicoMiteHDMIUSB builds. Many users have
LCD machines, the PicoCalc among them. Could a build for the PicoCalc, like the
PC3's, with WiFi, a fixed framebuffer and MMBasic's heap in SRAM and PSRAM
together, run them?

**In short: yes.** No build today has both WiFi and a buffered panel, and the
loader's screen services are written for HDMI. A new variant, PicoMitePicoCalc,
built the way the PC3's was, closes both gaps. Most of what an app needs is
already in the firmware.

## The PicoCalc on COM26

Read on 3 December 2026, without changing anything except what Peter set
himself (OPTION PSRAM PIN GP47):

| | |
|---|---|
| Firmware | WebMite V7.00.00RC5 (7.000055), RP2350B, 252 MHz |
| Board | Waveshare RP2350B-Plus-W: CYW43 on GP36-39, PSRAM CS on GP47, 16 MB flash |
| PSRAM | 8 MB part; with `OPTION PSRAM PIN GP47`, 6,291,456 bytes to BASIC (the 2 MB reserve off the top), heap 6.45 MB free |
| Panel | ST7365P 320×320, PORTRAIT, on the system SPI (GP10-12), DC GP14, RESET GP15, CS GP13, backlight through the keyboard controller |
| Keyboard | the PicoCalc's STM32 controller on the system I2C (GP6/7), `OPTION KEYBOARD PICOCALC` |
| SD | GP17, GP18, GP19, GP16 |
| Sound | PWM on GP26/27 |
| Console | USB CDC (native) |

PSRAM works on this board. A Waveshare RP2350B-Plus-W with Puya flash did not
boot at all with PSRAM enabled (8 October 2026), so a build must never probe
the PSRAM by itself: it stays an option the user sets.

## What the PC3 build is

| | PicoMitePC3 | Where |
|---|---|---|
| Display | full HDMI pipeline, a fixed 153,600-byte pool in SRAM (MODE 5 is 320×240 in 256 colours through MAP), scanned out by core 1 | `configuration.h` (PICOMITEPC3), `PicoMite.c` HDMICore |
| MMBasic heap | 108 KB SRAM first, then the PSRAM: a block over half the SRAM heap, or one it has no room for, goes to the PSRAM (`GetMemory`) | `core/Memory.c:2400` |
| PSRAM reserve | 2.5 MB: context save (384 KB), the RAM slots, the Route B stream | `configuration.h` PSRAM_RESERVE |
| Program | 256 KB; the editor's buffer (512 KB) in the PSRAM | `configuration.h` EDIT_BUFFER_SIZE |
| Flash | `FLASH_TARGET_OFFSET` 1808 KB on the 16 MB fixed map, ending under the 3 MB system top; A: above | `configuration.h:96` |
| Input | USB host (keyboard, mouse, gamepads); Bluetooth host | USB_HOST_VARIANTS, BTH_VARIANTS |
| Network | CYW43 WiFi, lwIP, TLS | WEB_VARIANTS |
| Apps | the loader: `misc/Loader.c` (13.6 KB of code), `User.c` (2.3 KB), `LoaderNet.c` (2.4 KB), `SQL.c` (7.3 KB) | LOADER_VARIANTS (PC3, HDMIUSB) |
| Threads | yes; stacks in SRAM, else the PSRAM | `core/Thread.c` |
| Boards | one firmware for the PC3, PC2 and Olimex RP2350pc, told apart at boot | |

Code sizes are the objects' text before the linker's garbage collection, from
the PC3 build in the session's private build directory.

## What the PicoCalc lacks for apps today

1. **No build has both WiFi and a buffered panel.** The buffered panels
   (`ST7365PBUFF`, type 81: an RGB332 framebuffer in SRAM, which core 1 copies
   to the panel through a 256-entry palette, `RGB332_LUT`) exist only where
   `PICOMITERP2350` is true: `PICOMITE && rp2350` (`configuration.h:1061`).
   WEBRP2350 is not in `PICOMITE_VARIANTS`, and it never starts core 1. The
   PicoMite builds start `UpdateCore` there (`PicoMite.c:4391`). So the
   PicoCalc can have WiFi (the WebMite, panel unbuffered) or a framebuffer
   (the PicoMite RP2350), not both. PICOBTRP2350 shows the radio and core 1's
   updater working together, for Bluetooth.
2. **The loader's screen services are HDMI's.** `ld_frame` reads
   `v_scanline`; the palette writes `map16pairs`, `map16quads` and `map256`;
   `video_mode` calls `setmode`. `docs/Loader_Buffered_Panel_Note.md`
   (24 November) designs the buffered-panel version. In outline, `video_mode(5,
   8)` gives the panel's framebuffer, the palette goes into `RGB332_LUT`, the
   20 ms refresh pushes the whole screen while an app has it, and `video_wait`
   waits for core 1's copy.
3. **The loader is in two builds only** (`LOADER_VARIANTS`: PC3, HDMIUSB).
4. **Keys.** The held-keys service `ld_keysheld` (`misc/Loader.c:789`) reads
   `KeyDown[7]`, the USB keyboard's KEYDOWN table. The PicoCalc driver
   (`io/I2C.c:4026`, `PICOCALC_KEYDOWN`) already keeps a held-key table in
   `PS2KeyDown[7]`, the same KEYDOWN codes: up to six keys and the modifiers,
   built from the controller's press and release events, polled every 20 ms
   (`KEYCHECKTIME`), about 2.5 ms of I2C an event. `ld_keysraw` (the USB
   report) has no equivalent and would report no keys. There is no mouse and
   no gamepad.

What needs nothing new:

- **Sound.** The apps' `AppSound*` (`io/Audio.c:700`) plays through the
  firmware's own audio, PWM included: the Olimex board runs the PC3 build with
  PWM audio.
- **PSRAM with SRAM for MMBasic.** `GetMemory`'s rule is the same on every
  RP2350 build with PSRAM. The WebMite on COM26 already has 6.45 MB of heap.
- **Files, the network (curl, the apps' sockets), SQL, threads, time and
  maths** are shared with the WebMite.

## The display for apps

| | |
|---|---|
| Framebuffer | 320×320 RGB332 (100 KB), fixed in SRAM from boot, as the buffered driver has it. BASIC's own graphics draw into it too. |
| Colours | a true 256-colour palette (`RGB332_LUT`): Doom's, Heretic's and the NES's exact colours |
| Copy to the panel | core 1, at the panel's clock (`ST7365PBUFF` asks 50 MHz, `graphics/SPI-LCD.c:137`) |
| Upper bound, whole screen | 204,800 bytes, about 33 ms: 30 fps |
| Upper bound, Doom's 320×200 | 128,000 bytes, about 20 ms: 48 fps |

These are upper bounds. The SPI's real clock is clk_peri divided by an even
number, and the copy's per-pixel calls cost more. They have not been measured.
Core 1 does the copying, so it costs the app none of core 0's time.

## The apps, one by one

| App | On a PicoCalc build |
|---|---|
| Doom, Heretic, Hexen | `video_mode(5, 8)`, 320×200 centred: letterboxed on 320×320. The keyboard's held keys suffice to move, fire and strafe. Speed: the PC3 runs Doom at 28 fps at 315 MHz; at the PicoCalc's 252 MHz about four fifths of that if it is CPU-bound, unmeasured. |
| NES | 256×240 centred; its keyboard controls (no gamepad) |
| curl, SQL | as they are |
| MicroPython | the REPL and everything but the screen as they are. Its display module (`ports/picomite`, `hdmi_pico.c`) knows the PC3's modes (640×480, 320×240); it needs a 320×320 mode for the panel. |
| ScummVM | refuses anything but 320×240 (`apps/scummvm/overlay/src/main.c:66-77`); a small change lets it centre 320×240 on 320×320, but the games need a mouse, which the PicoCalc has not. |
| BBC Micro | asks 640×480 in 16 colours: refused, as on any 320-wide screen |

The apps' binaries need not change for Doom, Heretic, Hexen, the NES, curl and
SQL: same SDK, same services.

## Options

**A. Add the loader and the buffered panels to WEBRP2350.**
Every WebMite RP2350 user then carries them. WEBRP2350 has about 9.6 KB of
flash left at b6, so its flash region would have to move, which resets every
such board at its next boot. Its RAM budget would change for everyone.

**B. A new variant, PicoMitePicoCalc (`COMPILE=PICOCALC`)** (recommended).
This is the PC3's approach: one build for one machine, which disturbs no other
build.

- **Base:** WEBRP2350, which brings WiFi, lwIP, TLS, the PicoCalc keyboard and
  the web commands.
- **From the PicoMite RP2350:** the dedicated LCD SPI, the buffered panels and
  core 1's `UpdateCore`, with its pause around flash writes (the PicoMite
  builds' existing lockout). That means a build-wide define, say
  `PICOMITEPICOCALC`, which `PICOMITERP2350` takes in for the display stack.
  It has 196 uses in 22 files to check, plus 65 of `defined(PICOMITE)`. The
  PC3 was made the same way from HDMIWEB and HDMIBTH.
- **The loader** (LOADER_VARIANTS), with:
  - the buffered-panel screen services from the 24 November note;
  - `ld_keysheld` reading `PS2KeyDown` (no raw report);
  - no mouse or pads.
- **Threads**, as every build has them.
- **Left out:** USB host (the PicoCalc's keyboard is I2C), VGA and HDMI.
- **Memory, a starting point to measure:**
  - **SRAM:** WEBRP2350's 312 KB heap less the 100 KB framebuffer, so about
    200 KB of SRAM heap, against the PC3's 108 KB. Then the PSRAM, about 6 MB
    with the 2 MB reserve, or 5.5 MB with the PC3's 2.5 MB.
  - **Program:** 256 KB like the PC3, with the editor's buffer in the PSRAM,
    or WEBRP2350's 208 KB.
  - **Flash:** its own `FLASH_TARGET_OFFSET`, about 1568 KB plus the loader
    (about 25 KB of objects before garbage collection) plus the display stack
    the WebMite lacks. Probably 1600 to 1616 KB, under the 3 MB system top of
    the 16 MB map. A new variant has no users to reset.
- **`OPTION RESET PICOCALC`'s settings built in:**
  - `ST7365PBUFF` on the dedicated SPI, the keyboard, the SD card, PWM sound;
  - the CYW43 pins for the board (GP36-39 on the RP2350B boards; the Pico 2 W
    has its own);
  - PSRAM left to `OPTION PSRAM PIN`, never probed (the Puya boards).
- **Without PSRAM** (a Pico 2 W) the build still runs BASIC from its SRAM
  heap, and `RUN "x.app"` says that programs need PSRAM, as the PC3's does.

**C. Bluetooth or a PicoMite RP2350 with WiFi added** comes to the same thing
as B by another route.

## A plan for B

Each step is measured before the next. The test board is COM26, with Peter's
word: a new variant's first boot resets the board's options, so they are saved
first (`OPTION DISK SAVE`).

1. **The variant builds and runs BASIC:** WebMite plus the buffered ST7365P on
   core 1, with WiFi joined, the keyboard, SD and sound. Measure the flash and
   RAM margins, and the panel's real copy rate (a full-screen BLIT, timed).
2. **The loader with the buffered-panel screen** (the 24 November design),
   and `ld_keysheld` on `PS2KeyDown`. Then `hello.app`, and Doom's timedemo
   for the frame rate.
3. **The other apps:** Heretic, Hexen, the NES, curl and SQL from the programs
   zip as they are; ScummVM's 320×240 check if wanted.
4. **MicroPython's 320×320 display mode** in `ports/picomite`.
5. **The manuals:**
   - the User Manual's builds table;
   - the App User Guide's firmware table, and the keys for the PicoCalc's
     keyboard;
   - the programs zip README;
   - the release notes.

## Peter's decisions

1. **B, a new variant:** `COMPILE=PICOCALC`, PicoMitePicoCalc.
2. **The modules:** RP2350B modules with 16 MB of flash and PSRAM. These are the
   Pimoroni Pico Plus 2 W and the Waveshare RP2350B-Plus-W, which wire their
   radios to different pins, so the firmware tells them apart by itself. As the
   PC3 firmware does for the PC2, it also runs on a module without WiFi.
3. **The program and the PSRAM reserve:** 256 KB and 2.5 MB, as on the PC3.
4. **The clock:** 378 MHz by default.
5. **USB:** a device build, with the console on the Pico's own USB. The
   PicoCalc never powers the Pico's USB connector (J301's VBUS is unconnected
   on the mainboard), so a USB host build could not power a keyboard or a
   mouse.
6. **ScummVM:** an on-screen cursor moved by the arrow keys stands in for the
   mouse.
7. **Testing:** prototypes go on COM26.

## Phase 1: the build

**What it is.** `COMPILE=PICOCALC` defines `PICOMITE`, `PICOMITEWEB` and
`PICOMITEPICOCALC`:

- WiFi and TLS from WEBRP2350;
- the PicoMite RP2350's display: the dedicated LCD SPI and the buffered panels,
  copied to the glass by core 1;
- Turtle, the raycaster and threads.

The flash offset is 1664 KB, which leaves about 67 KB of flash free; 2.3 KB of
RAM is free. The sign-on and `MM.DEVICE$` say PicoMitePicoCalc.

**The first boot.** With no platform set (a new install, or after
`OPTION RESET`), the build configures itself as a PicoCalc. There is no battery
test: this build only runs in a PicoCalc. It applies the PicoCalc preset plus
the build's fixed settings (see "Locked down" below).

The PSRAM is set, not probed, because the build is for modules that have it. A
module whose flash and PSRAM do not work together will not boot this build at
all. The Waveshare with Puya flash of 8 October was one.

**The radio.** The module is told by where the radio answers at boot:

| The radio was tried on | and did not answer, so |
|---|---|
| GP23, GP24, GP25, GP29 (the Pimoroni's, `OPTION CYW43 PINS DEFAULT`) | GP36-GP39 (the Waveshare's) are saved, and the audio moves from GP26/GP27 to GP40/GP41 (the Waveshare's header carries those where a Pico has GP26/GP27); one restart |
| any other pins | `OPTION RADIO NONE` is saved and the boot goes on: the four pins are ordinary I/O and the heartbeat is GP25. If the pins were GP36-GP39, the default pins are saved again |

`OPTION RADIO WEB | NONE` is the PC3's command for this build: WEB tries the
radio again at the next boot. With NONE, the WEB commands give "WiFi is off
(OPTION RADIO)".

**Fixed on the way:**

- **The banner's A/B letter** went into "MMBasic" ("MMBasBc"). It is now
  placed for the longer name.
- **`OPTION CYW43 PINS` refused GP25 under `OPTION RADIO NONE`.** NONE's
  heartbeat is on GP25, which is also one of the default radio pins. The PC3
  had the same fault.
- **A smear on every buffered SPI panel.** When a typed line reached the last
  column, ShowCursor widened the rectangle to be redrawn past the screen's
  right edge. Core 1 then sent each row at that width into the panel's window,
  which the panel clips at the edge, so every row landed further along and the
  rectangle was sheared. The frame buffer was right; only the glass was wrong.
  ShowCursor now clips its rectangle, and `copybuffertoscreen` keeps any
  rectangle within the screen. The same code is in V7.

**Tested:**

- **COM26, the Waveshare:**
  - from the default pins, the search found the radio on GP36-GP39, restarted
    once and joined WiFi;
  - pins with no radio gave `OPTION RADIO NONE`, and the WEB commands refused;
  - `OPTION CYW43 PINS DEFAULT` followed by `OPTION RADIO WEB` found the radio
    again;
  - Peter heard sound on GP40/GP41.
- **COM29, the Pimoroni, in the same PicoCalc:**
  - after `OPTION RESET` the build configured itself;
  - the radio answered on the default pins and WiFi joined;
  - Peter saw the display fix on the glass.

**Not yet:**

- the Waveshare's first boot with the audio move;
- a reset loop seen once on COM29 after `OPTION WIFI` with the Pico's USB
  connected. It stopped on battery power and did not happen again when the
  same steps were repeated.

`buildpicomite.bat` has the PICOCALC target (9a1a8d7).

## Phase 2: the loader

The build is in `LOADER_VARIANTS`. The loader's screen services keep their
HDMI code under `#ifdef HDMI`, and have a second version for a buffered panel:

- **`video_mode(5, 8)`** gives the frame buffer itself: 320×320, one RGB332
  byte a pixel, with ScrollStart at 0 so the lines are in order.
- **The palette** is the panel's 256-colour table, which core 1 applies during
  the copy (`RGB332SetColour`). BASIC's table is saved, and put back when the
  app ends.
- **Getting the picture to the glass.** The app draws into the buffer, and
  that marks nothing as changed. So while an app has the screen, the poll
  service sends the whole screen each time core 1 has finished the last copy:
  a copy (command 6), then command 8 with the loader's next mark, which core 1
  records once it gets there. `video_wait` waits for that mark, so wait, draw,
  poll gives frames without tearing. A frame not done in 200 ms counts as
  lost, so the screen can't stop. (Counting every push against every copy was
  tried first and failed: a push made before core 1 starts is swallowed by
  the boot ROM, and the counts never matched again.)
- **Keys.** `keys_held` reads the PicoCalc keyboard's table. `keys_raw` builds
  a USB report from it with a fixed table of MMBasic codes and HID usages. The
  PicoCalc's BIOS sends Shift+Up as Page Up and Shift+Down as Page Down, and
  those two codes come from nothing else on that keyboard, so with Shift held
  they reach apps as the arrows.

**Found on the way:** `copybuffertoscreen` rebuilt the colour table whenever
entry 255 was 0. That's white in the default table, but an app palette (or
`MAP 255 = 0 : MAP SET`) with black at 255 had its colours thrown away at every
copy. A flag now records that the table has been made.

**The keyboard poll.** Every 20 ms, `routinechecks` wrote the keyboard
controller's FIFO register, waited 2 ms (`sleep_ms(2)`), then read it: about
12% of core 0 standing still, under any BASIC program and any app. It's now two
steps at least 2 ms apart, and nothing waits. Between the two steps the poll
holds a lock on the controller (Peter's idea). Everything else that talks to
the controller takes the lock first, which makes the poll's pending read there
and then: the battery and BIOS reads, the backlight setters and syncs, the
blocking poll used at start-up, and BASIC's system-bus I2C commands. Peter:
"keyboard works fine, seems better than it has ever been". This is shared by
every PicoCalc-capable build.

**The apps on COM29 (the Pimoroni):** Doom, Heretic and Hexen run. Hexen
needs its WAD; the demo was copied to `B:/Hexen` for the test.
`joyb_speed 31` in each game's config makes the player always run, which suits
the PicoCalc's keyboard. The configs are `B:/Doom/.default.cfg` (Doom's
config folder is "." with no slash), `B:/Heretic/heretic/heretic.cfg` and
`B:/Hexen/idtech1/hexen.cfg`. That needs a line in the programs zip's README.

A Doom death looked like a hang: two frames alternating, and no response.
A debug build that printed the game state showed it was vanilla Doom. The
killer goes back to its two-frame idle animation, and Space (not Ctrl) starts
the level again. The CMM2 and the PC3 do the same.

## Speed

The panel's SPI clock is the peripheral clock (the CPU's) ÷ (2 × n), worked
out again at every copy (`SetCS`). A test firmware that let BASIC choose the
requested rate showed this panel is fine at 90 MHz and fails at 100 MHz. Once
it fails, its settings stay wrong until it's initialised again at boot. The
PSRAM's divider is ceil(CPU ÷ 109 MHz) for the AP Memory part.

| CPU | Panel SPI | PSRAM | Doom timedemo (full demo1) |
|---|---|---|---|
| 315 MHz (old keyboard poll) | 39.4 MHz | 105 MHz | 24.9 fps |
| 378 MHz | 47.25 MHz | 94.5 MHz | 26.1 fps |
| 420 MHz | 70 MHz | 105 MHz | 28.9 fps |
| **436 MHz** | **72.7 MHz** | **109 MHz** | **30.0 fps** |
| 440 MHz | 73.3 MHz | 88 MHz (divider 5) | 25.4 fps |

The PC3 manages 28 fps at 315 MHz. Most rows send the whole 320×320 screen,
although Doom only draws the middle 200 lines. Sending just the app's lines
would need a small new service.

## Locked down

Peter's decision: 436 MHz, and the PicoCalc's settings fixed.
`PicoCalcFixed()` (core/MM_Misc.c) sets them in the PICOCALC preset and at
every boot, after the options are loaded. That's in RAM, so an option set
loaded from elsewhere can't bring other values back. The settings:

- 436 MHz;
- the buffered ST7365P, portrait, on its own SPI (GP10-12), DC GP14, RESET
  GP15, CS GP13, asked for 75 MHz in this build only (72.7 MHz at 436);
- PSRAM on GP47;
- KEYBOARD PICOCALC on the system I2C (GP6, GP7) at 400 kHz;
- the SD card on GP17, GP18, GP19 and GP16.

`OPTION CPUSPEED`, `CPU SPEED`, `OPTION LCDPANEL` (but not CONSOLE and
NOCONSOLE), `OPTION LCD SPI`, `OPTION PSRAM PIN`, `OPTION KEYBOARD`,
`OPTION SYSTEM I2C` and `OPTION SDCARD` refuse: "Fixed on the PicoMitePicoCalc".
Tested on COM29 after a full flash wipe (`Clear_flash.uf2`). The build's
MagicKey, 0x51CA1C30, is unique in main and in V7.

**Next:** the NES (raw keys), MicroPython (a 320×320 display mode), ScummVM
(an arrow-key cursor, and its 320×240 check), curl and SQL.
