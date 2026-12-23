# Loadable programs on PICORP2350, WEBRP2350 and PICOBTHRP2350: a review

7 December 2026. Nothing has been built or changed for this review. The figures come from the code at f7a02e9 and from this morning's builds of all 19 variants, made for the COM `=n` work.

Peter asked for apps (`RUN "x.app"`) on PICORP2350 and WEBRP2350, with PSRAM mandatory and a buffered display allowed as a requirement, as on the PicoCalc. The aim: "a lovely little C64 box with an LCD screen, made with a standard Pico module, a screen, a Bluetooth keyboard and sound".

## 0. Update, the same day: PICOUSBRP2350 and a new WEBUSBRP2350

Peter's reply: the Bluetooth build won't do. The new internet radio is another app, and it can't run alongside Bluetooth. Instead:
- the standard **PICOUSBRP2350**, with a wireless USB keyboard;
- perhaps a new **WEBUSBRP2350**: "the same as the PC3 build but with TFT display capability rather than HDMI".

Sections 1-6 below are the first review and stand as written. This section replaces their recommendations.

### PICOUSBRP2350: the easiest of all

Every part the loader needs is already compiled for this build:
- **Screen.** It defines `PICOMITE` on the RP2350, so `PICOMITERP2350` is true and the PicoCalc's buffered-panel screen code compiles as it is.
- **Keyboard, mouse and pads.** It is a `USBKEYBOARD` build: the loader reads `KeyDown[]` and `LoaderKeyReport` as on the PC3 and HDMIUSB. A USB (or wireless USB) keyboard, mouse and gamepads all work as they do there.
- **Cores.** USB host runs on core 0 (`tuh_task()` in `routinechecks`, `PicoMite.c:1035`). Core 1 runs `UpdateCore`, the buffered panel's copies (`PicoMite.c:4461`). They don't compete.
- **Sound.** PWM or I2S, as on the PC3.

What's left:
- add it to `LOADER_VARIANTS`;
- the firmware's own message for an app refused the screen (4b);
- flash. Its offset is 1216 KB with 6.4 KB spare. The loader without networking is 23.4 KB plus the hooks. So **two 16 KB steps** (1248 KB), or **one** (1232 KB) with SQL.c left out. Either way A: is wiped on upgrade.

This was the build Peter wanted for apps on 24 November (`docs/Loader_Buffered_Panel_Note.md`). The PicoCalc work has since written the screen code that note described.

### WEBUSBRP2350: a new variant

This is PICOUSBRP2350 with WebMite's WiFi, lwIP and TLS, and the loader. As the PicoCalc build is to PICORP2350, so this would be to PICOUSBRP2350.

**Every pair of its parts already runs in a shipped build:**

| Combination | Already in |
|---|---|
| `PICOMITE` (TFT, buffered panels) + USB host | PICOUSBRP2350 |
| `PICOMITE` + WiFi | PicoCalc |
| USB host + WiFi, both on core 0 | PC3, HDMIWEB |
| The loader on buffered panels / with USB keys / with network services | PicoCalc / PC3, HDMIUSB / PC3, PicoCalc |

The radio app already supports a buffered panel. It asks for MODE 2 (HDMI) and falls back to MODE 5 at 8 bits, at 320x200 or more (`apps/radio/screen.c:41-45`).

**What it would take:**
1. **CMakeLists.txt.**
   - Put the new name in the variant lists PICOUSBRP2350 is in (RP2350, USB host, `PICOMITE`, GUI, UPNG, raycaster, threads, rand, subprofile), plus the WEB list and the loader list.
   - The board is `pimoroni_pico_plus2_w_rp2350`, as for WEBRP2350.
   - Its own block: `PICOMITE`, a marker such as `PICOMITEWEBUSB`, `GUICONTROLS`, `CYW43_HOST_NAME`, `CYW43_PIN_WL_DYNAMIC`.
   - It must be kept out of the plain `PICOMITE` block's heap and stack defines (`CMakeLists.txt:925`), as the PicoCalc is.
   - Turtle is kept, as on the PicoCalc.
2. **configuration.h.**
   - Skip the WebMite budget block for it.
   - Give it its own branch ahead of the `USBKEYBOARD` branch of the PicoMite block: MagicKey, MIN/MAX_CPU, flash offset, heap and MAX_PROG_SIZE.
3. **The places where "WiFi" means "the cut-down WebMite".** About 25 conditions in 15 files read `!defined(PICOMITEWEB) || defined(PICOMITEPICOCALC)` (or `... || defined(PICOMITEHDMIWEB)`): Commands.c, MMBasic.c, Stream.c, Editor.c, Draw.c, Draw3D.c, FrameBuffer.c, Blit.c, SDCard.c, Touch.c and others. Each needs the new marker as well. Alternatively, one shared macro, "a WiFi build with the full PicoMite", could replace them all. That is tidier, but it changes code the other WiFi builds use.
4. **Identity:** MES_SIGNON, MM.DEVICE$ and the firmware file's name.
5. **Releases and documents:**
   - `buildpicomite.bat` (Peter's file);
   - the manual: "twenty" firmware files, and a new row in the file-name list;
   - the App User Guide's list of builds that run apps;
   - the release's asset list.

**Size: estimates, until a build says otherwise.**
- **Flash:**
  - The PicoCalc build (`PICOMITE` + WiFi + loader) uses about 1,626 KB.
  - USB host adds about 34.5 KB: PICOUSBRP2350 uses 1,209.6 KB against PICORP2350's 1,175.1.
  - Together, about 1,661 KB, less the PicoCalc's own code. So a flash offset of **1680 KB** (about 19 KB spare), or possibly 1664.
- **SRAM heap:** the PicoCalc's 300 KB less USB host's 8 KB (PICORP2350 364 KB against PICOUSBRP2350 356). So about **292 KB**, set from the build's margin. The buffered frame buffer comes out of that: 75 KB at 320x240.

**Issues that could arise:**
- **The C stack and heap.**
  - HDMIWEB and the PC3 (WiFi + USB host) use 0x4000/0x4000. A trial at 0x2C00/0x3400 hung in a TLS handshake (CMakeLists.txt's HDMIWEB note).
  - The PicoCalc (WiFi, no USB host) uses 0x2800/0x2000.
  - I'd start from the PC3's 0x4000/0x4000. That costs some SRAM heap, and the first test should be a TLS fetch (curl https).
- **The program size and the PSRAM layout.**
  - Either PICOUSBRP2350's 208 KB program with the Route B flash stream,
  - or the PC3 and PicoCalc's 256 KB with a 2.5 MB PSRAM reserve. That layout assumes PSRAM is always there; a general build has to run without it as well.
- **CPU.** WiFi and USB host are both polled on core 0, between statements and in the loader's poll service. A radio stream, its decoding, USB and the app all share core 0; panel copies are on core 1. This is the PC3's arrangement, except that the PC3's core 1 does HDMI instead.
- **Test hardware.** It needs an RP2350B board with a CYW43 and PSRAM (a Pico Plus 2 W), USB host powered (5 V on VBUS), and a buffered panel. COM29 can't be that board: the PicoCalc doesn't power the Pico's USB (J301 VBUS is unconnected), so a USB keyboard would get no power.

### What becomes of the first review

- **PICOBTHRP2350:** dropped for the box. The KEYDOWN() suspicion in 4a still stands for PicoMiteBTH users, separately.
- **PICORP2350 and WEBRP2350:** no longer needed for the box or the radio. PICORP2350 has only a PS/2 keyboard, and WEBRP2350 has no buffered panels. I'd leave both without the loader unless Peter wants them.

### Decisions for Peter (replacing D1-D6)

- **E1** The loader on PICOUSBRP2350: two flash steps, or one with SQL.c left out?
- **E2** Make WEBUSBRP2350?
  - Its compile name, MM.DEVICE$ and file name.
  - The marker: one `|| defined(...)` per condition, about 25 of them, or a shared macro.
- **E3** WEBUSBRP2350's layout: PICOUSBRP2350's (208 KB program) or the PC3's (256 KB + 2.5 MB PSRAM reserve)?
- **E4** Drop PICORP2350, WEBRP2350 and PICOBTHRP2350 from this plan?
- **E5** Which board for the tests (USB host powered, PSRAM, a buffered panel, and a CYW43 for WEBUSBRP2350)?

## 1. The answer in short

| Build | What it would take | Size of the job |
|---|---|---|
| **PICORP2350** | It goes in `LOADER_VARIANTS` and its flash offset goes up. The loader's buffered-panel screen code (written for the PicoCalc) and its PS/2 keyboard code already compile for it, because it defines `PICOMITE`. Add one firmware message for an app refused the screen. | Small |
| **PICOBTHRP2350** (the Bluetooth-keyboard build, **the one the C64 box needs**) | As PICORP2350, plus: the loader must read the Bluetooth keyboard, mouse and pad, which land in tables it reads only on USB-host builds. Sound is I2S only: this build has no PWM audio, and a Bluetooth speaker is refused for apps today. | Moderate |
| **WEBRP2350** | It has no buffered panels. It is not a `PICOMITE` build and has no core 1 display copy, so `misc/Loader.c` stops at its `#error`. It could run console and network apps only, or take the PicoMite display stack. The second is in effect the PicoCalc build without its lock-down. It also cannot take a Bluetooth keyboard. | Small (console only) to large (display) |

**For the C64 box, the build is PICOBTHRP2350, not WEBRP2350.** Only the `PICOMITEBTH` builds have the Bluetooth HID host. WEBRP2350 is WiFi only.

**PSRAM is already mandatory.** Every loader build refuses RUN without it: "Loadable programs need PSRAM, enabled with OPTION PSRAM PIN" (`misc/Loader.c:2021`). Nothing new is needed.

**A buffered display: yes, require it, but for the screen, not for RUN.** The loader has screen services only for HDMI and for the buffered panels (`Option.DISPLAY_TYPE >= NEXTGEN`). On a plain SPI panel `video_mode` already returns -1 (`misc/Loader.c:872`).

Supporting a plain panel would take an 8-bit buffer converted to RGB565 and sent by the CPU. That is new work, and slow. So requiring a buffered panel is what makes this easy. But console programs never ask for the screen: MicroPython at its prompt, zip/unzip/gzip/tar, curl and SQL. Refusing RUN outright would lock those out of boards with no panel. I recommend refusing at `video_mode`, as now, with a firmware message (section 4b).

**The module.** A standard Pico 2 or Pico 2 W has no PSRAM, so RUN would refuse an app there. The Pico-sized module with PSRAM and a CYW43 is the Pimoroni Pico Plus 2 W (RP2350B, 8 MB PSRAM on GP47), the same board the PicoCalc build uses. The firmware targets for all three builds are RP2350B (`pimoroni_pga2350` or `pimoroni_pico_plus2_w_rp2350`), so GP47 is usable on all of them.

## 2. The three builds as they stand

| | PICORP2350 | PICOBTHRP2350 | WEBRP2350 |
|---|---|---|---|
| Defines | `PICOMITE` | `PICOMITE`, `PICOMITEBTH` | `PICOMITEWEB` (no `PICOMITE`) |
| `PICOMITERP2350` (the loader's panel code) | yes | yes | **no**: Loader.c `#error` |
| Buffered panels, core 1 copy | yes | yes | **no** (not in `PICOMITE_VARIANTS` or `PICO_MULTICORE_VARIANTS`) |
| Keyboard | PS/2, or the PicoCalc's (`PS2KeyDown`) | Bluetooth (`KeyDown`, via KeyboardMap.c), PS/2 | PS/2 |
| Pads an app would see | none (USB pads only) | none today; Bluetooth pads land in `nunstruct[3]` | none |
| Sound for an app | PWM or I2S | **I2S only** (`NOPWMAUDIO`); a Bluetooth speaker is refused | PWM or I2S |
| Network services (curl, radio) | no | no | yes (LoaderNet.c) |
| `FLASH_TARGET_OFFSET` | 1184 KB | 1568 KB | 1568 KB |
| Flash margin today | +8.9 KB | +8.2 KB | +1.3 KB |
| SRAM margin today | +2.9 KB | +2.6 KB | +1.1 KB |
| SRAM heap | 364 KB | 316 KB | 312 KB |

## 3. What the loader costs in flash

From this morning's link maps (kept sections only):

| | Loader.c | User.c | LoaderNet.c | SQL.c | Total | BSS |
|---|---|---|---|---|---|---|
| HDMIUSB (no network) | 13,682 | 2,332 | 94 | 7,321 | **23.4 KB** | 244 B |
| PicoCalc (network) | 14,106 | 2,332 | 2,430 | 7,321 | **26.2 KB** | 812 B |

On top of that come the hooks in Audio.c, FileIO.c, Commands.c, KeyboardMap.c and PicoMite.c. I estimate 1 to 2 KB, but haven't measured it.

- **PICORP2350 and PICOBTHRP2350** need about 24-25 KB against margins of 8.9 and 8.2 KB. One 16 KB step gives 24.9 and 24.2 KB: too close to call without a build. Two steps (32 KB) certainly fit. **Leaving SQL.c out of these two builds saves 7.3 KB, and one step then fits with about 7-8 KB to spare.** The SQL command would then be missing on those builds.
- **WEBRP2350** needs about 27-28 KB against 1.3 KB, so two steps. Its BSS cost (812 B) against a 1.1 KB SRAM margin leaves about 300 B. If the hooks take more, the heap gives up a 4 KB step.
- **A moved offset wipes A: and resets the options** on the first boot after the upgrade. Every user of those builds loses their drive going from RC1 to the release that moves it. That needs a line in the release notes, as before.
- If WEBRP2350 took the display stack (option b in D2), it would cost about 33 KB more again. That is estimated from the PicoCalc build, which is WEBRP2350 plus the display stack plus the loader, and uses about 1,626 KB. So an offset of about 1632 KB, four steps up from 1568, and a heap about 12 KB smaller (the PicoCalc's 300 KB against 312).

## 4. Issues that could arise

**a. Bluetooth keyboard keys are read from the wrong table on PICOBTHRP2350 (and probably KEYDOWN() too, today).**
- A Bluetooth keyboard's report goes through KeyboardMap.c `process_kbd_report`. That fills `KeyDown[]` and `LoaderKeyReport`.
- On a build without `USBKEYBOARD`, the loader reads `PS2KeyDown[]` (`LD_KEYDOWN`) and makes keys_raw from it (`ld_keysraw`). So an app would get the typed characters through the console, but no held keys and no raw report. A C64 or Doom needs both.
- `fun_keydown` (`core/MM_Misc.c:3722`) reads `PS2KeyDown[]` on the same builds. **From the code, KEYDOWN() on PicoMiteBTH can't see a Bluetooth keyboard's keys.** I haven't tried it on a board.
- On the PC3 and HDMIBTH this doesn't arise: they are `USBKEYBOARD` builds, where both keyboards fill `KeyDown[]`.
- The fix is the same for both: on the BTH build, read `KeyDown[]` and `LoaderKeyReport` while a Bluetooth keyboard is connected. Whether KEYDOWN() is fixed along with the loader is your call.

**b. The message an app gives when it can't have the screen is its own, and on a panel sometimes wrong.**
- Doom says "Doom needs MODE 5 with a palette: OPTION RESOLUTION 640x480" (HDMI advice).
- NES says "nes: cannot set MODE 5".
- The C64's set-up returns -1 and the app reports that itself.
- So the loader should print its own reason when it refuses `video_mode` for want of a buffered panel. For example, "This program needs a buffered display (OPTION LCDPANEL ...BUFF)", printed after the app ends. The app header's flags byte (`PMIMG_FLAG_PSRAM`) could also carry a "needs the screen" flag for a refusal at RUN, but apps already built would not have it.

**c. Frame rate on an SPI panel.** These figures are arithmetic, not measured:
- A whole 320x240 RGB565 frame at 50 MHz is 24.6 ms, so about 40 frames a second at most.
- 480x320 at 60 MHz is 41 ms, about 24 a second.
- The PicoCalc's 320x320 at 75 MHz is 21.8 ms.
- The C64 already copes: on the PicoCalc its 50 Hz is paced by the clock, and the panel shows what it can (74% spare at 436 MHz).
- An SPI panel has no frame sync, so tearing is possible. HDMI avoided it.

**d. SRAM.**
- The buffered frame buffer comes out of the SRAM heap: 75 KB at 320x240, 150 KB at 480x320.
- An app takes its 32 KB stack and its `.sram` sections from what is left.
- With PSRAM that is enough on all three builds (the PicoCalc does it with a 300 KB heap). But a 480x320 panel leaves PICOBTHRP2350 about 160 KB.

**e. Sound on PICOBTHRP2350: I2S, or nothing.**
- This build has no PWM audio, so the box needs an I2S DAC (a PCM5102 or similar).
- A Bluetooth speaker is refused for apps (`AppSoundStart`, `AUDIO_BLUETOOTH`). The other session's radio study puts the change at a few tens of lines: list `P_APP` in `bt_audio_playing`, and use 2048-frame buffers.
- But the speaker's own buffering adds 150-250 ms, noticeable in a game, and the SBC encoder takes 12-14% of the CPU at 200 MHz.
- For the C64 box, wired I2S is the better answer.

**f. Bluetooth while an app runs.**
- The poll service runs `CheckAbort`, so the Bluetooth stack is serviced only as often as the app polls. The C64, NES and Doom poll every frame.
- The PC3 already runs Bluetooth under apps this way. PICOBTHRP2350 differs only in the keyboard tables (4a).
- `MIN_CPU` is 200 MHz on this build. The C64 used about a third of 378 MHz on the PC3, so it should be comfortable, but that's unmeasured.

**g. Gamepads and the mouse.**
- On a build without USB host, `ld_padaxes` returns "no pad", and `ld_mouse` looks only at a PS/2 mouse (`mouse0`).
- On PICOBTHRP2350, a Bluetooth mouse writes `nunstruct[2]` and a Bluetooth pad `nunstruct[3]`. Both could be passed on with a few lines each.
- On PICORP2350 an app sees no pad unless the PicoMite's own pads are wired in: the Wii Classic on I2C, or the GPIO NES/SNES pads. That is optional; the C64 can be played from the keyboard.

**h. WEBRP2350's screen.** Without a display stack, Loader.c needs a third branch where `video_mode` and `video_palette` always refuse. That is a few lines. Only console and network apps would then run on it.

**i. The PicoCalc keyboard on the Bluetooth builds** has no held-key tracking (`PICOCALC_KEYDOWN` excludes BT and BTH). That only matters if someone runs PICOBTHRP2350 on a PicoCalc.

**j. Panels not yet tried with the loader.**
- Only the ST7365PBUFF has been tried (the PicoCalc).
- The ILI9341BUFF, ST7789_320BUFF, ST7796SBUFF and ILI9488 types use the same core 1 copy, so I expect them to work.
- The SSD1963 `...BUFF` types (400x240, parallel) would make a large C64 screen, but whether `ld_send`'s copy suits them is unchecked.
- The C64 needs at least 320x240 (`MIN_W`/`MIN_H`), which every buffered panel has.

**k. The apps themselves need no change.** The same `.app` files run (M33, softfp, the same services). Those already tried on more than one screen size are the C64, NES, Doom, ScummVM (centred picture) and MicroPython.

**l. Documentation.**
- The App User Guide and the manual name the builds that run apps (PC3, HDMIUSB, PicoCalc), so both need the new ones.
- The release notes need the offset moves.
- The number of firmware files stays at nineteen.

## 5. Suggested order

1. **PICORP2350.**
   - Add it to `LOADER_VARIANTS`.
   - Raise the offset: one step, or two (D4).
   - Add the loader's own message for a refused screen (4b).
   - Check all 19 margins.
   - Test on COM29 (the Pico Plus 2 W in the PicoCalc, ST7365PBUFF, PSRAM): C64, NES, Doom and MicroPython. Then put the PicoCalc firmware back on it.
2. **PICOBTHRP2350.**
   - As above, plus the Bluetooth keyboard, mouse and pad for the loader (4a, 4g).
   - Test with a Bluetooth keyboard. COM29's speaker is PWM, so the test is silent unless an I2S DAC is wired on.
3. **WEBRP2350**, as you decide in D2.

## 6. Decisions for Peter

- **D1** Add PICOBTHRP2350, the build that can make the C64 box?
- **D2** WEBRP2350:
  - (a) console and network apps only (small);
  - (b) the PicoMite display stack, making it the PicoCalc build without the lock-down (large, about 64 KB of flash offset, 12 KB less heap);
  - (c) leave it as it is.
- **D3** The screen rule: refuse at `video_mode` with a firmware message (recommended), or refuse RUN when there is no buffered panel.
- **D4** Flash for PICORP2350 and PICOBTHRP2350: two 16 KB steps each, or one step with SQL.c left out of those builds. Either way A: is wiped on upgrade.
- **D5** Fix KEYDOWN() with a Bluetooth keyboard on PicoMiteBTH along with the loader (4a)?
- **D6** May COM29 be flashed with these builds for the tests? It goes back to the PicoCalc firmware after.
