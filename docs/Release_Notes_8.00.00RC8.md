# PicoMite: MMBasic 8.00.00RC8 (release candidate) release notes

*24 December 2026. Compared with 8.00.00RC7, the last version released, as it was on 20 December.*

This is the seventh published release candidate of MMBasic 8.00 for the PicoMite (release candidate 4 was not published). Please report problems on the Back Shed forum.

**The firmware, the manuals and the programs:** https://github.com/UKTailwind/PicoMite/releases/tag/PicoMite-V8.00.00RC8

There are 21 firmware files, each as a .uf2 for the BOOTSEL drive and a .bin for a debug probe:

- **RP2040:** PicoMiteRP2040, PicoMiteRP2040MIN, PicoMiteRP2040USB, PicoMiteRP2040VGA, PicoMiteRP2040VGAUSB, WebMiteRP2040.
- **RP2350:** PicoMiteRP2350, PicoMiteRP2350USB, PicoMiteRP2350VGA, PicoMiteRP2350VGAUSB, PicoMiteRP2350BT, PicoMiteRP2350BTH, WebMiteRP2350, WebMiteRP2350USB, PicoMiteHDMI, PicoMiteHDMIUSB, PicoMiteHDMIWEB, PicoMiteHDMIUSBWEB, PicoMiteHDMIBTH, PicoMitePC3, PicoMitePicoCalc.

8.00.00RC8 brings:

- **A start-up that does not wait for the WiFi.** The command prompt, a USB keyboard or the program that OPTION AUTORUN starts is there at once, and the network is joined in the background for as long as it takes. If a program of yours restarts the board when it has no IP address, read Before you update.
- **FM asks before it replaces a file,** and comes back to the file it was on.
- **HELP can have its file on the SD card,** which saves the room on A:.
- **FIELD$ splits words:** a space can be a delimiter.
- **Pictures are drawn faster on SPI panels** that have no buffer.
- **640x480 at 496 MHz,** for monitors that do not accept a 75 Hz picture.
- **The programs:** the internet radio starts with a station playing, joins a station again when it drops, and dims its screen; the Apple //e types lower case on a PicoCalc; ScummVM plays past Full Throttle's motorcycle race.
- **Fixes:** OPTION CYW43 PINS on a Pico Computer 2 or an Olimex RP2350pc; XMODEM SEND and ZMODEM SEND on a Pico with little memory free; long lines that overran the memory when they were listed; SPI( with the port not open, which could stop the board; the screen's size in a CSUB.

## Before you update

**From 8.00.00RC7 nothing resets:** every build keeps its options, flash slots, saved variables, programs and A: drive.

**From 8.00.00RC5 or RC6, six builds reset at their first boot of this one,** as they did with 8.00.00RC7: the WebMiteRP2040, WebMiteRP2350, PicoMiteHDMIWEB, PicoMitePicoCalc, PicoMiteHDMIBTH and PicoMiteRP2350USB. Their options return to their defaults, and the flash slots, saved variables and program memory are cleared. The A: drive is cleared too, except on an RP2350 board with 16MB of flash. Save what you need first:

```
OPTION LIST
OPTION DISK SAVE "B:/myoptions"
```

and copy the files off A:. Then write the firmware, and, on a board with an SD card:

```
OPTION DISK LOAD "B:/myoptions"
```

On the PicoMiteRP2350USB, programs saved before 8.00.00RC7 must also be loaded again from their .bas files. The other builds keep everything.

**From earlier versions:** read the boxes at the top of V8.00.00_release_notes.md first, which is posted with this release: coming from release candidate 3 or earlier, programs saved on some builds must be loaded again, and coming from V7.00.00 every build resets.

**Take a CPU RESTART loop out of a program that starts by itself.** The User Manual used to suggest this for a program started by OPTION AUTORUN:

```
TIMER = 0
DO WHILE MM.INFO(IP ADDRESS) = "0.0.0.0"
  IF TIMER > 5000 THEN CPU RESTART
LOOP
```

Every restart now begins the joining again, so with a weak signal the network might never be joined. A program needs nothing in its place: see A start-up that does not wait for the WiFi.

**The USB Wi-Fi adapter's firmware is version 0.6.** With 0.5, a scan that a join had cut off stopped every later one, so WEB SCAN listed nothing until the adapter was unplugged. Load 0.6 on an adapter that you have already: hold down its BOOTSEL button while plugging it into a PC, and copy usbwifi_adapter_picow_v0.6.uf2 (a Pico W) or usbwifi_adapter_pico2w_v0.6.uf2 (a Pico 2 W) to the drive that appears.

## What is new

### A start-up that does not wait for the WiFi

With OPTION WIFI set, the start-up used to wait for the network, for up to half a minute, with no prompt and no USB keyboard. Now it starts the joining and goes on: on a Pico Computer 3 the prompt comes 2.7 seconds after a restart, where it took 6.1, and the network is joined about 6 seconds later.

- **At the prompt** "WiFi connected" and the address are printed when the network has been joined. After 30 seconds without it "WiFi not connected yet: still trying" is printed, and the joining goes on for as long as it takes. A failed try used to be the end of it. If the password is refused three times the console says so, and the joining stops until WEB CONNECT.
- **A program started by OPTION AUTORUN** starts at once. Its first WEB command, or the first time it uses MM.INFO(IP ADDRESS), MM.INFO(WIFI STATUS) or MM.INFO(TCPIP STATUS), waits until the network has been joined or 30 seconds have passed since the start. Ctrl-C ends the wait. After that a WEB command that needs the network stops with "WIFI not connected" while the joining goes on. Nothing about the WiFi is printed into a program's output.
- **To wait for as long as it takes,** use DO WHILE MM.INFO(TCPIP STATUS) <> 3 : PAUSE 1000 : LOOP.
- **Loadable programs** (curl and the internet radio among them) wait in the same way the first time they use the network.
- **WEB CONNECT** waits up to 30 seconds and says how it went. If there is no connection by then the joining goes on in the background.
- **The PicoMitePicoCalc and the WebMiteRP2350USB** set their clock from the network as they start, and still hold an OPTION AUTORUN program until that is done, or for 30 seconds, unless OPTION TIMEZONE is OFF or an RTC is configured.
- **On a Pico Computer 3** the wireless chip's own Bluetooth starts when the WiFi has been joined, or after 30 seconds, so a Bluetooth keyboard works only from then on. A USB Bluetooth dongle does not wait.

### WEB SCAN

Each access point has its own line, with its signal strength, channel and MAC address. A router and a repeater with the same network name showed as one, whichever answered first.

### The file manager

- **Copy, Duplicate and Move to another drive** replaced a file of the same name without a word. They now ask: Y replaces it, N leaves it and goes on, A replaces it and the rest without asking again, and Esc stops.
- **Rename, and Move on one drive,** replaced a file on A:. They now stop with "Target already exists", as they did on B:.
- **New File (N)** emptied a file that had the name already. It now highlights the file instead, ready for F4.
- **After a program** FM comes back to the file it was on by its name, where it had gone by its place in the list. The message after an error now says F4 for the line with the error; it said F2, which runs the program again.

### HELP from the SD card

HELP looks for A:/help.txt first, as before, and when that is not there for B:/PicoMite/help.txt. With neither, or with no SD card, it says "A:/help.txt not found", as it always has.

### FIELD$ splits words

A space can now be one of FIELD$'s delimiters. The fields are then words: a run of spaces is one delimiter, spaces at the start or end of the string are ignored, and spaces next to another delimiter are part of it. FIELD$("MOVE   3  4", 3, " ") is "4", and FIELD$("a, b c", 3, ", ") is "c". With no space among the delimiters the answers are as they were.

### Faster pictures on SPI panels

LOAD IMAGE, BLIT and the like sent a panel without a buffer one pixel at a time, and now send a block. On a Pico 2 with an ILI9341 a full screen LOAD IMAGE took 53 ms and not 76, and BLIT WRITE was 1.6 to 1.8 times faster. The ILI9488, ILI9488P, ILI9481IPS and GC9A01 use the same code and have not been tried.

### 640x480 at 496 MHz

- **OPTION RESOLUTION 640,496000,** and on HDMI RESOLUTION 640,496000, on the RP2350 VGA and HDMI builds (not the PicoMiteHDMIWEB or the PicoMiteHDMIBTH), give a 59 Hz picture for monitors that do not accept the 75 Hz one of 472 MHz. 496 MHz leaves very little margin, and whether a board runs at it can only be found by trying it.
- **472 and 496 MHz are no longer refused** on a Pico Computer 3 before version 3.4, so that boards made to its design with other modules can use them. A core supply fixed at 1.35V, as on those Pico Computer 3s, is not likely to be enough.

### Fixes

- **OPTION CYW43 PINS on a Pico Computer 2 or an Olimex RP2350pc** works again with the PicoMitePC3. 8.00.00RC7 took those boards to have no wireless chip whatever the option said, so one wired to them was never started.
- **XMODEM SEND and ZMODEM SEND** of the program in memory could stop with "Not enough memory" on a Pico, however small the program was. They now expand the program a line at a time as it is sent.
- **Long lines:** a program line is held in a short form, and listing it writes ? as Print and adds spaces, so a line that fitted when it was typed could be more than 255 characters when it was listed, and was written past the end of its memory by LIST, EDIT, SAVE and an error's report. Such a line is now listed in a short form, with ? for Print and without the spaces that are not needed, which is the same line.
- **A CSUB that reads HRes or VRes** could get the wrong size, or restart an RP2040. The fault was in PicoCFunctions.h: build such a CSUB again with the one in mmb2csub-8.00.00RC8.zip.
- **SPI( and SPI2(** with the port not open could stop the board until it was reset. They now give the error "Not open". V7.00.00 has the fault too.
- **FIELD$** with an opening quote as the string's last character returned one character too many.
- **SSD1963 panels with a 16-bit bus:** reading back a part of the screen across the place where its scrolling had wrapped round left the panel's data pins as inputs.
- **After a restart, a USB Wi-Fi adapter's old connection** is not taken for the new one. It had said "connected" at once, and then nothing answered for about three seconds.

## What behaves differently

- **The start-up's messages:** "WiFi connected" and the address come after the prompt. A program on a PC that waits for the old line before the prompt needs changing.
- **A program that has started by itself** may be running before the network is joined, as above.
- **FIELD$ with a space among its delimiters** gives other answers than before wherever two delimiters are side by side.
- **WEB SCAN** can list a network more than once.
- **FM** asks a question where it asked none.
- **640x480 at 504 MHz,** which 8.00.00RC5 had, comes back as 496 MHz where options are still saved with it.

## The programs

PicoMite_Programs-8.00.00RC8.zip is 8.00.00RC7's zip with:

- **radio:** -play and a station's name after the program's name opens its screen with that station playing, so with OPTION AUTORUN a board can be a radio: RUN "B:/radio/radio.app", "-play BBC Radio 4". A station that drops is joined again by itself, for as long as it takes. When nobody has touched the screen or pressed a key for a minute the picture goes dim, to spare the screen, and the next key or touch brings it back.
- **apple2:** on a PicoCalc, CapsLk changes between capitals and lower case. There was no way to type lower case there.
- **quest:** ScummVM no longer stops at the start of Full Throttle's motorcycle race, with those copies of the game whose videos of it are not compressed. When memory is short, any of its games now discards what it can load again and carries on, and when a game does end with an error, the error is shown on the screen for five seconds. Later fixes of ScummVM's own are in it too, most of them for Full Throttle. 8.00.00RC7's zip has had these since 22 December. **The programs zip was replaced on 27 December** with another ScummVM: once Full Throttle had played a video, the scene after it could be scrambled, as the car park is at the end of the opening, and in the motorcycle fights both riders stayed at the left of the road, on every display. If you have an earlier zip, quest/scummvm.app is all you need to copy for this.
- **README.txt** and **GETTING_STARTED.txt** for this version.

The other programs are the same files.

Posted with the firmware:

- **usbwifi_adapter_picow_v0.6.uf2** and **usbwifi_adapter_pico2w_v0.6.uf2:** the USB Wi-Fi adapter's firmware, for a Pico W and a Pico 2 W.
- **usbwifi_adapter_LICENCES.txt,** and Realtek's **rtl8761bu_fw.bin** and **rtl8761bu_config.bin** for a USB Bluetooth dongle with their licence, **LICENCE.rtlwifi-firmware.txt:** as with 8.00.00RC7.
- **SHA256SUMS.txt:** the checksums of those files.
- **V8.00.00_release_notes.md:** the full notes, with everything that has changed since V7.00.00.

## Tested

**The conformance suite** (https://github.com/UKTailwind/mmbasic-conformance) was run on 24 December on five boards. The PicoMiteRP2350VGA ran the firmware posted here. The other four ran a build of the same day whose one difference is the fix to SPI( and SPI2(, found by one of these tests. The network's modules (the loadable programs' sockets and curl, TFTP and the WEB client) passed through the WiFi of each board that has it:

- **Pico Computer 3 version 3.4, PicoMitePC3,** its own WiFi: 96 modules, 2,332 checks passed and none failed, 4 skipped. The test of SPI( was run here apart from these, and stopped the board.
- **Pico Computer 2, PicoMiteHDMIUSBWEB,** WiFi through a USB adapter: 94 modules, 2,290 checks passed and none failed, 5 skipped.
- **A WebMite RP2350B, WebMiteRP2350,** with an ILI9341 panel: 85 modules, 1,947 checks passed and none failed, 6 skipped. Two modules stopped in its first run, because the tests took for granted a free SPI port and font 1; with the tests put right they passed.
- **A Pico, PicoMiteRP2040,** with an ILI9341 panel: 78 modules, 1,872 checks passed and none failed.
- **A Pico 2 with VGA Design 2, PicoMiteRP2350VGA:** 83 modules, 1,917 checks passed and none failed, 2 skipped. The test of SPI( is one of them.

The checks skipped need wiring, or files on the SD card, that those boards do not have.

**The background joining** was tried on a Pico Computer 3 with its own WiFi and on a Pico Computer 2 with a USB Wi-Fi adapter.

**FM's questions** passed 150 checks on a Pico Computer 2, copying and moving on A:, on the SD card and between them; not tried with a USB drive. **FIELD$** gave the answers expected of it in 52 cases on a Pico Computer 3. **The panels' blocks** were timed on a Pico 2 with an ILI9341. **XMODEM SEND, ZMODEM SEND and the long lines** were tried on a PicoCalc with an RP2040.

**The radio** was tried on a Pico Computer 3: a favourite playing 7 seconds after a restart, a station that dropped joined again, and the dim screen. A real loss of the WiFi has not been tried.

## Known problems

- **Not tried on a board:** the PicoMiteRP2350USB with the USB Wi-Fi adapter; the PicoMiteHDMIBTH with a USB Bluetooth dongle; the clock at start-up on the PicoMitePicoCalc and the WebMiteRP2350USB; the fix for SSD1963 panels.
- **The USB Wi-Fi adapter** has not been pulled out and put back while in use.
- **The USB Bluetooth dongle** has been tried only with the TP-Link UB500: not with a Classic keyboard, a mouse, a game controller or a serial device.
- **The Bluetooth keyboard search** connects to any nearby device that offers the HID service. A speaker that offers HID for its buttons is connected to again every second or two, for as long as it is in range.
- **A speaker that reconnects by itself** at power-up drops that connection a moment later; the board's own reconnect then connects it, a few seconds later.
- **FRAMEBUFFER WARPH, WARPV, AFFINE and SPAN, MM.INFO(STACK FREE) and MM.INFO(THREAD FREE)** do not work in a compiled program as in the interpreter.
- The known problems of 8.00.00RC7 remain.

## The manuals

- **The User Manual** is for 8.00.00RC8 (PicoMite_User_ManualV8.00.00RC8.pdf). It describes the WiFi joined in the background, its messages and what waits for it, and no longer suggests the CPU RESTART loop. FIELD$'s spaces, WEB CONNECT and WEB SCAN, HELP on the SD card and the 472 and 496 MHz speeds are in it too, and YMODEM's entry says that it has been removed. The help files follow.
- **The FM manual** describes the questions before a file is replaced.
- **The App User Guide** has the radio's -play, the Apple //e's CapsLk on a PicoCalc, and which boards wait for the network before an OPTION AUTORUN program.
- **The Bluetooth manual** no longer mentions YMODEM, and **the Raycaster manual** has SPRITE SET TRANSPARENT.

## Licences

The firmware's own licence is unchanged, and no third-party component has been added since 8.00.00RC7.
