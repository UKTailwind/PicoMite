# PicoMite App User Guide

## Introduction

Your PicoComputer, PicoCalc or other RP2350 board with PSRAM can run much more than MMBasic. This guide covers the programs that come with the firmware: MicroPython, Doom, Heretic, Hexen, a NES emulator, a Game Boy and Game Boy Color emulator, a BBC Micro emulator, a ZX Spectrum emulator, a ZX81 and ZX80 emulator, a Commodore 64 emulator, an Apple //e emulator, a TRS-80 emulator, a Jupiter Ace emulator, a Dragon 32 and Dragon 64 emulator, an MSX and MSX2 emulator, an Acorn Atom emulator, an Acorn Electron emulator, a player for your own Amiga 500 disks, CP/M on an emulated Z80, ScummVM for the LucasArts adventures, curl for fetching from the internet, an internet radio that also plays podcasts, a band that plays your songs, text to speech in six voices, printing on a network printer, TrueType fonts for MMBasic, zip, unzip, gzip and tar for archives, the SQLite engine of MMBasic's SQL command, neural networks that name handwritten digits and what is in a picture, and the module of MMBasic's GIT command, which keeps a folder in step with GitHub. It tells you how to install each one, start it, use it and leave it.

You do not need to be a programmer to use any of them, apart from MicroPython. Most of them are built from the same sources as the Colour Maximite 2's programs, and the firmware lends them its files, display, keyboard, gamepads, mouse, sound, I/O pins and network, so they behave as they do there. The release notes (*New in V8: loadable programs on the PicoMitePC3*) and `tools/sdk/README.md` in the firmware's repository describe how to write programs of this kind yourself.

### What Is Here

<!-- widths: 22,56,22 -->
| Program | What it does | Folder |
|---|---|---|
| MicroPython | Python, with the screen, sound, files, I/O pins and the network | B:/ |
| Doom | The classic game, with the free Freedoom game data | B:/Doom |
| Heretic | Raven's dark fantasy game on the Doom engine, with its free shareware episode | B:/Heretic |
| Hexen | Heretic's sequel, with three classes of hero and hubs of linked levels (bring its game data: the free 4-level demo, or the full game) | B:/Hexen |
| NES | A Nintendo Entertainment System emulator, with two free games | B:/nes |
| Game Boy | The Game Boy and Game Boy Color emulator pico-gameboy (bring the games) | B:/gameboy |
| BBC Micro | The BBC Model B and BBC Master 128 emulator B-em | B:/bbc |
| ZX Spectrum | The Sinclair ZX Spectrum 48K and 128K emulator pico-spec | B:/spectrum |
| ZX81 and ZX80 | The Sinclair ZX81 and ZX80 emulator picozx81 (roms.bas fetches its ROMs) | B:/zx81 |
| Commodore 64 | The Commodore 64 emulator frank-c64, with its 1541 disk drive | B:/c64 |
| Apple //e | The Apple //e emulator frank-apple, with two disk drives and two hard disks | B:/apple2 |
| TRS-80 | The TRS-80 Model I, III, 4 and 4P emulator sdltrs (bring a system disk or Tandy's ROMs) | B:/trs80 |
| Jupiter Ace | Jupiter Cantab's Forth computer of 1982: the emulator pico-jupiter-ace, with tapes and snapshots | B:/ace |
| Dragon 32 and Dragon 64 | Dragon Data's computers of 1982 and 1983: the emulator XRoar, with DragonDOS, tapes and disks (bring the Dragon's ROMs) | B:/dragon |
| Acorn Atom | Acorn's first home computer, of 1980: the emulator Atomulator, with AtoMMC's SD card, tapes and discs (bring the Atom's ROMs) | B:/atom |
| Acorn Electron | Acorn's smaller brother of the BBC Micro, of 1983: the emulator esp32electron, with tapes, discs and cartridges (bring the Electron's ROMs) | B:/electron |
| MSX | The MSX and the MSX2, the home computers many makers built to one standard from 1983: the emulator esp32msx, with cartridges and disks, and a free BIOS built in | B:/msx |
| Amiga Player | Plays your own Amiga 500 game disks, .ipf and .adf, on a PicoComputer 3 (bring a Kickstart 1.3 and the disks) | B:/amigaplay |
| CP/M | CP/M 2.2 on RunCPM, with CP/M's tools, Microsoft BASIC and assemblers | B:/cpm |
| ScummVM | The LucasArts adventures, from Monkey Island to Full Throttle (bring your own games) | B:/quest |
| curl | Fetches files and pages from the internet, and sends forms and data, over HTTP and HTTPS | B:/curl |
| Internet Radio | Plays internet radio stations and podcasts through the board's own sound | B:/radio |
| Internet Radio for the PicoCalc | The same stations and podcasts, with screens made for the PicoCalc's panel and keyboard | B:/radiocalc |
| The Maximite Orchestra | Plays your songs with a band: you touch the chords and choose a style | B:/orchestra |
| Text to Speech | Says what you type, or a text file, in six voices, and MMBasic's PLAY TTS command does it from your program | B:/tts |
| Printing | Prints text, listings and pictures on a network printer, and is what MMBasic's `OPEN "LPT1:"` prints with | B:/printer |
| TrueType Fonts | The module and four fonts for MMBasic's LOAD FONT, TEXT and FONT commands | B:/ttf |
| Archives | zip, unzip, gzip and tar: .zip, .gz and .tar files made, listed and extracted | B:/zip |
| SQL | SQLite, the database engine of MMBasic's SQL command, with a sample database | B:/sql |
| Neural Networks | Networks that name a handwritten digit or what is in a picture, and one that learns while you watch | B:/nn |
| GIT | GitHub from MMBasic: the GIT command's module and GitHub's root certificates | A:/git |

### Which Boards Run Them

The programs run on five builds of the firmware, each with PSRAM:

<!-- widths: 27,34,39 -->
| Firmware | Boards | What runs |
|---|---|---|
| PicoMitePC3 | The PicoComputer 3, the PicoComputer 2 and the Olimex RP2350pc | All of them but radiocalc.app, which is for the PicoCalc only. The Wi-Fi is the PicoComputer 3's module, or a USB Wi-Fi adapter on the PicoComputer 2 and the RP2350pc, which have no module |
| PicoMiteHDMIUSB | A board with HDMI and PSRAM, once the PSRAM is enabled with `OPTION PSRAM PIN` | All but those that need Wi-Fi: curl, the internet radio, printer.app, roms.bas and GIT. The Amiga Player has not been tried |
| PicoMiteHDMIUSBWEB | The PicoComputer 2, or another board with HDMI and PSRAM, with a USB Wi-Fi adapter | All of them but radiocalc.app: it is the PicoMiteHDMIUSB with Wi-Fi, from V8.00.00RC7. The Amiga Player has not been tried |
| PicoMitePicoCalc | The PicoCalc | All but the BBC Micro, CP/M, the TRS-80 and The Maximite Orchestra (see *The PicoCalc*). The Amiga Player has not been tried |
| WebMiteRP2350USB | An RP2350B board with Wi-Fi and PSRAM, an LCD panel and a USB keyboard | As the PicoCalc, but not radiocalc.app, with a buffered panel (see below) |

The programs that need Wi-Fi, curl, the internet radio, printer.app, roms.bas and GIT, need `OPTION WIFI` set too. A USB Wi-Fi adapter is a Raspberry Pi Pico W or Pico 2 W running the adapter's firmware, which comes with the PicoMite's, plugged into the board's USB host port: the PicoMite User Manual's *The USB Wi-Fi Adapter* says how to make one. To a program it is the same as the module. curl and the internet radio have been run through one on a PicoComputer 2, with the PicoMiteHDMIUSBWEB and with the PicoMitePC3. The PicoMiteHDMIUSBWEB finds a PicoComputer 2's PSRAM at its first start and enables it; on the original PicoComputer, which has none, it has Wi-Fi but cannot run the programs.

The **WebMiteRP2350USB** firmware, new in V8.00.00RC2, is for an RP2350B board with Wi-Fi and PSRAM, such as the Pimoroni Pico Plus 2 W, with an LCD panel in place of HDMI and a USB keyboard. A program that has a screen needs a buffered panel there: an `OPTION LCDPANEL` type whose name ends in `BUFF`. The internet radio and the Commodore 64 have been run on it; this guide's other chapters were written on the other boards. With firmware newer than V8.00.00RC2 it sets its clock by NTP as it starts, as the PicoCalc does (see *The Clock* in the PicoCalc chapter). Like the PicoCalc, it cannot run the BBC Micro, CP/M, the TRS-80 or The Maximite Orchestra, which need MODE 3, 640 pixels across.

The speeds in this guide were measured on a PicoComputer 3 at 315 MHz, unless they say otherwise.

<!-- widths: 50,50 -->
| Program | Needs firmware |
|---|---|
| MicroPython, Doom, NES | V8.00.00b1 or later |
| Heretic, Hexen | V8.00.00b1 or later, from the programs zip after V8.00.00b5 |
| BBC Micro, ScummVM | V8.00.00b2 or later |
| SQL | V8.00.00b3 or later |
| curl | V8.00.00b5 or later, PicoMitePC3, PicoMitePicoCalc or WebMiteRP2350USB; PicoMiteHDMIUSBWEB from V8.00.00RC7 |
| zip, unzip, gzip, tar, ZX Spectrum | V8.00.00b6 or later |
| CP/M, Commodore 64 | V8.00.00b7 or later |
| Internet Radio | V8.00.00RC2 or later, PicoMitePC3, PicoMitePicoCalc or WebMiteRP2350USB; PicoMiteHDMIUSBWEB from V8.00.00RC7 |
| Internet Radio for the PicoCalc | V8.00.00RC8 or later, PicoMitePicoCalc. It has not been tried with earlier firmware |
| The Maximite Orchestra | V8.00.00RC6 or later, PicoMitePC3 (PicoMiteHDMIUSB and PicoMiteHDMIUSBWEB not tried) |
| Apple //e, TRS-80 | V8.00.00RC2 or later |
| Jupiter Ace | V8.00.00RC5 or later |
| Dragon 32 and Dragon 64 | V8.00.00RC5 or later |
| Acorn Atom | V8.00.00RC6 or later |
| Acorn Electron | V8.00.00RC5 or later |
| MSX | V8.00.00RC5 or later |
| Amiga Player | V8.00.00RC8 or later, PicoMitePC3. It has not been tried with earlier firmware or on the other builds |
| Neural Networks | V8.00.00RC5 or later (nn_digits.bas: any V8.00.00 with PSRAM) |
| GIT | V8.00.00RC6 or later, PicoMitePC3, PicoMitePicoCalc or WebMiteRP2350USB; PicoMiteHDMIUSBWEB from V8.00.00RC7 |
| Text to Speech | V8.00.00RC9 or later. It has been tried on the PicoMitePC3 and the PicoMitePicoCalc |
| Printing | V8.00.00RC9 or later, and V8.00.00RC10 or later for `OPEN "LPT1:"`. It has been tried on the PicoMitePC3, the PicoMitePicoCalc and the PicoMiteHDMIUSBWEB |
| TrueType Fonts | V8.00.00RC10 or later. They have been tried on the PicoMitePC3, the PicoMitePicoCalc and the PicoMiteHDMIUSBWEB |
| ZX81 and ZX80 | V8.00.00RC9 or later, tried on the PicoMitePC3, the PicoMitePicoCalc and the PicoMiteHDMIUSBWEB. It has not been tried with earlier firmware |
| Game Boy | V8.00.00RC9 or later, tried on the PicoMitePC3, the PicoMitePicoCalc and the PicoMiteHDMIUSBWEB. It has not been tried with earlier firmware |
| All but the BBC Micro, CP/M, the TRS-80 and The Maximite Orchestra, on the PicoCalc | PicoMitePicoCalc (the Back Shed forum's, or a release after V8.00.00b6) |
| All of them, on the PicoMiteHDMIUSBWEB | V8.00.00RC7 or later |

### Installing the Programs

The programs are in the programs zip posted with each release of the firmware, named after the firmware's version, such as `PicoMite_Programs-8.00.00RC11.zip`.

1. Update the firmware first. Some of these programs need the firmware of the same release.
2. Unzip the file on a PC.
3. Copy everything in it to the root of the SD card, keeping the folders. Use a card reader: Doom's game data alone is 28 MB.

4. Start roms.bas, in the root of the card, if the Wi-Fi is set up (see below):

```
RUN "B:/roms.bas"
```

You need only copy the folders you want. Keep the `licences` folder with the programs if you pass them on to anyone else.

A program can also be on the A: drive or a USB flash drive (C:), except Doom, Heretic and Hexen, whose game data is too big for A:. Copy a program to the board only with a transfer that keeps its exact size, such as TFTP. XMODEM pads a file to a whole number of blocks, and `RUN` then refuses it.

### The ROMs and Game Data That Are Not in the Zip

Some of the emulators need files that cannot come with them, as they are still copyright. The program roms.bas, in the root of the zip, fetches them with curl, from the places that each emulator's chapter names, and puts each in its folder. It needs the firmware to have Wi-Fi, and `OPTION WIFI` set. It says which files are there and which are not, so it can be run again at any time, and asks first whether you may have them: use it at your own risk.

<!-- widths: 28,72 -->
| For | What it fetches |
|---|---|
| Dragon 32 and 64 | The BASIC ROMs and DragonDOS |
| Acorn Atom | ramrom.rom and dosrom.rom |
| Acorn Electron | The operating system, BASIC, both disc systems, the Plus 1 and the Welcome disc |
| TRS-80 | The Model I and Model III ROMs, and the LDOS and LS-DOS system disks, which may be copied freely |
| Hexen | The game data of its demo, with four levels |
| MSX | The BIOS and BASIC of an MSX and of an MSX2, and a disk ROM. The emulator then starts in MSX BASIC |
| ZX81 and ZX80 | The ZX81's and the ZX80's ROMs, and the Big Bang ROM, whose BASIC is faster |

It also copies the GIT command's files to `A:/git`, if they are not there, as GIT looks for its certificates on that drive. An emulator whose folder is not on the card is left out. It does not fetch games for the Game Boy or ScummVM, nor the Kickstart and the disks that the Amiga Player needs: its chapter says where to get them.

### Starting a Program

A program is a file ending `.app`, and MMBasic runs it with `RUN`. Change to its folder first, as most of them look there for their files and keep their settings there:

```
DRIVE "B:" : CHDIR "/nes"
RUN "nes.app"
```

A string after a comma is passed to the program. Each chapter says what its program accepts:

```
RUN "bbc.app", "disk/elite.ssd"
```

The program runs at full speed from the PSRAM and returns to MMBasic when it ends. A BASIC program can start one too: when it ends, the BASIC program carries on with its next statement, with its variables as they were. A program's threads wait while it runs.

### Starting a Program at Switch-On

The board can start one of these programs by itself every time it is switched on or restarted. A short BASIC program that runs it goes into one of the board's three flash slots, and `OPTION AUTORUN` has that slot run as the board starts.

Setting this up clears the BASIC program in memory, so save it first if you want to keep it. Then type `NEW`, followed by `EDIT`, and type the commands you would use to start the program. For the internet radio they are:

```
DRIVE "B:" : CHDIR "/radio"
RUN "radio.app"
```

Press F1 to save them and leave the editor, then type:

```
FLASH SAVE 1
OPTION AUTORUN 1
CPU RESTART
```

The board restarts and starts the program. When you leave the program you are at the MMBasic command prompt, and you can load, write and run BASIC programs as usual: they do not change what is in the flash slot.

**With Wi-Fi.** If `OPTION WIFI` is set, the board joins your network as it starts. From V8.00.00RC8 it does not wait for that: the program starts at once, and the board goes on trying to join in the background for as long as it takes. A program that needs the network waits for it where it first asks, for up to half a minute from the start, so the programs in this guide need nothing added. The PicoMitePicoCalc and the WebMiteRP2350USB are different: they set their clock from the network as they start, and the program waits for that, for up to half a minute, unless `OPTION TIMEZONE` is OFF or `OPTION RTC AUTO ENABLE` is set. With V8.00.00RC7 and older every board joins first, which takes a few seconds, or up to half a minute if the network cannot be found, and then starts the program.

- **To turn it off**, type `OPTION AUTORUN OFF`.
- **To start a different program**, do the same again with `FLASH OVERWRITE 1` in place of `FLASH SAVE 1`.
- **If slot 1 is already in use**, use slot 2 instead, in both commands. `FLASH LIST` shows what is in each slot.
- **If the program crashes**, the board restarts and turns autorun off, so that you are back at the command prompt. `OPTION AUTORUN 1` turns it on again.
- **If the program hangs** and you cannot leave it, restart the board and press Ctrl-C on the serial console several times as it starts, from its first line on. The program is then not started. There are about two seconds to do it in; with V8.00.00RC7 and older, and Wi-Fi, there is also the time that it says it is connecting to Wi-Fi.
- **After a firmware update**, you may need to set it up again, as an update can erase the flash slots.

### Leaving a Program

Programs differ in how you leave them, as an emulator has to pass most keys on to the machine it is emulating:

<!-- widths: 25,75 -->
| Program | How to leave it |
|---|---|
| MicroPython | `machine.reset()` at its prompt |
| Doom, Heretic, Hexen | Ctrl-C |
| NES | Ctrl+Alt+End, or Ctrl-C |
| Game Boy | F12, LEAVE TO MMBASIC in its menu (Esc), Ctrl+Alt+End, or Ctrl-] on the serial console. Ctrl-C does not end it |
| BBC Micro | Ctrl+Alt+End, or Ctrl-] on the serial console. Ctrl-C is a key of the BBC |
| ZX Spectrum | Ctrl+Alt+End, or Ctrl-] on the serial console. Ctrl-C is a key of the Spectrum |
| ZX81 and ZX80 | F8 or F12 and then Enter; Ctrl+Alt+End at once, or Ctrl-] on the serial console. Ctrl-C does not end it |
| Commodore 64 | Ctrl+Alt+End, or Ctrl-] on the serial console. Ctrl-C is a key of the C64 |
| Apple //e | Ctrl+Alt+End, or Ctrl-] on the serial console. Ctrl-C is a key of the Apple |
| TRS-80 | F8, after asking; Shift+F8 or Ctrl+Alt+End at once, or Ctrl-] on the serial console. Ctrl-C is a key of the TRS-80 |
| Jupiter Ace | Ctrl+Alt+End, Exit to MMBasic in its menu (Alt+M), or Ctrl-] on the serial console. Ctrl-C is a key of the Ace |
| Dragon 32 and Dragon 64 | Ctrl+Alt+End, Exit to MMBasic in its menu (F1), or Ctrl-] on the serial console. Ctrl-C does not end it |
| Acorn Atom | Ctrl+Alt+End, Exit to MMBasic in its menu (F12), or Ctrl-] on the serial console. Ctrl-C is a key of the Atom |
| Acorn Electron | Ctrl+Alt+End, Exit to MMBasic in its menu (F12), or Ctrl-] on the serial console. Ctrl-C is a key of the Electron |
| MSX | Ctrl+Alt+End, Exit to MMBasic in its menu (F12), or Ctrl-] on the serial console. Ctrl-C is a key of the MSX |
| Amiga Player | F12 or Ctrl+Alt+End, or Ctrl-] on the serial console. Ctrl-C is a key of the Amiga |
| CP/M | EXIT at its A0> prompt, or F12 then Q. Ctrl-C is CP/M's |
| ScummVM | Ctrl-C. In a game, Ctrl+Alt+Del goes back to the list of games |
| curl | It ends when it has finished. Ctrl-C stops it, and a BASIC program that ran it |
| Internet Radio, and its version for the PicoCalc | Q, or Ctrl-C |
| The Maximite Orchestra | Its Quit button, which asks first if anything is not saved, or Ctrl-C, which does not |
| tts.app | It ends when it has said its text. When you type what it says, Esc with nothing being said, `/quit`, or Ctrl-C at any time |
| printer.app | It ends when the printer has everything. Ctrl-C stops it |
| sql.app | It ends when it has run its statements |
| zip, unzip, gzip, tar | They end when they have finished. Ctrl-C stops them, and leaves nothing half written |
| nn_digits.bas, nn_xor.bas | Q, or Ctrl-C; nn_xor.bas waits for a key at the end |
| GIT | Each GIT command ends when it has finished. Ctrl-C stops one |

When a program ends, MMBasic tidies up after it: its files and directories are closed, its sound is stopped, its I/O pins, PWM, buses and serial ports are released, its network connections are closed, its memory is freed, and BASIC's display mode, colours and font are put back.

### What the Programs Use

**The keyboard and mouse.** All the programs use a USB keyboard, or the PicoCalc's own. ScummVM, MicroPython, the Commodore 64 and the Amiga Player use a USB mouse. Without one, ScummVM's pointer moves with the arrow keys. The Maximite Orchestra is worked with a mouse or a USB touch screen and needs no keyboard, and the internet radio can be worked by touch too (see *With a Touch Screen* in its chapter).

**USB gamepads.** The NES, Game Boy, BBC Micro, ZX Spectrum, ZX81, Commodore 64, Acorn Atom, Acorn Electron and MSX emulators and the Amiga Player use them, and MicroPython reads them. A generic pad is usually a low speed device: if it gives no response after a restart, unplug it and plug it in again.

**The screen.** A program sets the display mode it needs, and MMBasic puts yours back when it ends. Eleven of them need the 640x480 resolution, and the Commodore 64 has been tried only there. Five have pictures of 320x240 or 640x480, and at 720x576 the display modes are other sizes, which they say; the ZX Spectrum, the ZX81, the Game Boy, CP/M and the Amiga Player need it for their memory:

<!-- widths: 25,75 -->
| Program | Resolution |
|---|---|
| MicroPython | `OPTION RESOLUTION 640x480` for its display modes |
| Doom, Heretic, Hexen | `OPTION RESOLUTION 640x480` (they use MODE 5 with a palette) |
| ScummVM | `OPTION RESOLUTION 640x480` (it shows its games in MODE 5, 320x240) |
| BBC Micro | Either. At `OPTION RESOLUTION 720x576` (with the CPU at 404 MHz) each of the BBC's lines is shown twice |
| ZX Spectrum | `OPTION RESOLUTION 640x480`. At 720x576 the SRAM heap is too small for it (see *Memory* below) |
| ZX81 and ZX80 | `OPTION RESOLUTION 640x480`, where it shows its 320x240 picture in MODE 5. At 720x576 the SRAM heap is too small for it |
| Game Boy | `OPTION RESOLUTION 640x480`, where it shows its picture in MODE 4, 320x240 in 32,768 colours. At 720x576 the SRAM heap is too small for it |
| CP/M | `OPTION RESOLUTION 640x480`, for the same reason. Its terminal is in MODE 3, 640x480 in 16 colours |
| Commodore 64 | `OPTION RESOLUTION 640x480`, where it shows the C64's screen in MODE 5 with 20 lines of its border above and below. It has not been tried at 720x576 |
| Internet Radio | `OPTION RESOLUTION 640x480`, where its screen is MODE 2, 320x240 in 16 colours. It has not been tried at 720x576 |
| The Maximite Orchestra | `OPTION RESOLUTION 640x480`: its screen is MODE 3, 640x480 in 16 colours |
| Jupiter Ace | `OPTION RESOLUTION 640x480`, where it shows the Ace's 256x192 screen in MODE 5. It has not been tried at 720x576 |
| Dragon 32 and Dragon 64 | `OPTION RESOLUTION 640x480`, where it shows the Dragon's screen in MODE 5, with the CPU at 378 MHz or more to draw every frame (see *The Dragon 32 and Dragon 64*). It has not been tried at 720x576 |
| Acorn Atom | `OPTION RESOLUTION 640x480`, where it shows the Atom's screen in MODE 5. It has not been tried at 720x576 |
| Acorn Electron | Either. At 640x480 its 256 lines are spread over the screen's 480; at `OPTION RESOLUTION 720x576` (with the CPU at 404 MHz) each is shown twice |
| MSX | Either. Its screens are shown in MODE 5, 320x240, and those with 512 dots a line or 80 columns in MODE 3, 640 across, with each line twice |
| Amiga Player | `OPTION RESOLUTION 640,378000`: 640x480 with the CPU at 378 MHz, for its speed. Its picture is MODE 5, 320x240 |

`OPTION RESOLUTION` restarts the board, and its setting is kept. The PicoCalc has no `OPTION RESOLUTION`: its screen is 320x320 (see *The PicoCalc*).

**Sound.** The programs play their sound through `OPTION AUDIO`'s output, as MMBasic does: PWM, an SPI DAC or I2S, and on the PicoMitePC3, from V8.00.00RC7, a Bluetooth speaker (`OPTION AUDIO BLUETOOTH`). A program's sound does not go to a VS1053. Nor does `PLAY TTS`. The PicoComputer 3's module shares one radio between the Wi-Fi and Bluetooth, so a program that plays from the internet, such as the internet radio, needs a USB Bluetooth dongle for the speaker (the PicoMite User Manual's *A USB Bluetooth Dongle*); the internet radio has been played that way on a PicoComputer 2.

**The network.** curl, the internet radio, printer.app and MicroPython's network modules use the PicoMite's Wi-Fi, the board's module or a USB Wi-Fi adapter, once `OPTION WIFI` has joined it to your network: `MM.INFO(IP ADDRESS)` shows whether it has.

**Memory.** A program is loaded into the PSRAM, and its working memory comes from the PSRAM's part of MMBasic's heap. The BBC Micro also copies its 6502 emulation into the processor's own memory (the SRAM) for speed, so it needs a free block of the SRAM heap, and the ZX Spectrum does the same with its Z80 emulation and its picture's code, which with its stack take about 70 KB. The ZX81 puts its Z80 emulation there, which with its stack takes about 58 KB, and its sound needs 8 KB more. The Game Boy puts its processor, its screen and their memory there, which with its stack take about 78 KB, and its sound needs 8 KB more. CP/M puts its Z80 emulation and the Z80's 64 KB of memory there, which with its stack take about 104 KB. The Commodore 64 puts the code that draws its picture there, and the line it is drawing, which with its stack take about 23 KB. The internet radio keeps its decoder's working memory there, about 55 KB, and its sound needs 8 KB more. The Maximite Orchestra keeps its mixer there, and the mixer's memory, which with its stack take about 64 KB, and its sound needs 8 KB more. The Jupiter Ace puts its Z80 emulation there, which with its stack take about 40 KB. The Dragon puts its 6809 emulation, its video chip and the rest of the machine there, which with its stack take about 52 KB, and its sound needs 8 KB more. The Acorn Atom puts its 6502 emulation there, which with its stack take about 36 KB, and its sound needs 8 KB more. The Acorn Electron puts its 6502 emulation and its picture's code there, which with its stack take about 25 KB, and its sound needs 8 KB more. The MSX puts its Z80 emulation and its video chip there, which with its stack take about 22 KB, and its sound needs 8 KB more. The Amiga Player puts its 68000 emulation there, and what draws its picture, which with its stack take about 77 KB, and its sound needs 8 KB more. Text to speech keeps the fastest part of its engine there, which with its stack and its sound takes about 88 KB. At 720x576 the PicoComputer 3's SRAM heap is 51.5 KB rather than 104 KB, as the screen's framebuffer is larger.

### If a Program Will Not Start

<!-- widths: 38,62 -->
| Message | What it means |
|---|---|
| Loadable programs need PSRAM, enabled with OPTION PSRAM PIN | A PicoMiteHDMIUSB or PicoMiteHDMIUSBWEB without its PSRAM enabled. Enable it with `OPTION PSRAM PIN`. |
| This firmware cannot run loadable programs (.app) | This build of the firmware has no loader. Use the PicoMitePC3, PicoMiteHDMIUSB, PicoMiteHDMIUSBWEB, PicoMitePicoCalc or WebMiteRP2350USB firmware. |
| Needs a newer firmware | The program needs a later version of the firmware than you have. Update it. |
| Not a loadable program | The file is not a program, or is not the one you meant. |
| This program is for the CMM2, not the PicoMite | The file is the Colour Maximite 2's copy of the program, as when an SD card is moved from one to the other. Use the copy from the PicoMite's programs zip. A module, such as sql.mod, is refused in the same way. Firmware 8.00.00RC8 and earlier said "Not a loadable program". |
| Not a program this firmware can load | The file is a program, but not one built for this firmware. Use the copy from the PicoMite's programs zip. |
| The program file is damaged | Copy it to the card again, with a card reader or TFTP (not XMODEM). |
| Cannot read the program | The file could not be read. Check the card, and copy the file again. |
| Needs n KB, n KB free in one block | There is not enough memory. Restart the board and start the program from the command prompt, not from inside a BASIC program. |
| Needs n KB of the SRAM heap in one block | The same, for the SRAM part of the BBC Micro, the ZX Spectrum, the ZX81, the Game Boy, the Commodore 64, the Jupiter Ace, the Dragon, the Acorn Atom, the Acorn Electron, the MSX, the Amiga Player, CP/M, the internet radio or The Maximite Orchestra. At 720x576 the SRAM heap is smaller: try it at 640x480, which the ZX Spectrum, the ZX81, the Game Boy, CP/M and the Amiga Player need. |

If a program cannot find its files, you have probably started it from the wrong folder. `CHDIR` to its folder and try again. A fault in a program restarts the board.

## The PicoCalc

The PicoCalc is ClockworkPi's handheld computer, with a 320x320 screen, a keyboard and an SD card. With the **PicoMitePicoCalc** firmware it runs all of these programs but the BBC Micro, CP/M, the TRS-80 and The Maximite Orchestra. The firmware was first posted on the Back Shed forum, with these programs, and is in the firmware's releases after V8.00.00b6.

### The Firmware

It is for a PicoCalc fitted with a Pimoroni Pico Plus 2 W or a Waveshare RP2350B-Plus-W, RP2350B modules with 16 MB of flash and 8 MB of PSRAM, and it tells the two apart by itself. On a module without Wi-Fi it finds no radio, sets `OPTION RADIO NONE` and goes on: everything then runs but curl and MicroPython's network.

The firmware sets the PicoCalc up by itself, and these settings are fixed: the CPU at 436 MHz, the screen, the PSRAM, the keyboard, the SD card and the system I2C. `OPTION CPUSPEED`, `CPU SPEED` and the options for the others refuse, with *Fixed on the PicoMitePicoCalc*. `OPTION LCDPANEL CONSOLE` and `NOCONSOLE` still work.

So there is nothing to set before running the programs: copy them to the SD card (B:) and start them as the Introduction says.

### What Runs

<!-- widths: 25,75 -->
| Program | On the PicoCalc |
|---|---|
| MicroPython | Yes, with a display mode for the 320x320 screen, RGB320S_8 (see *MicroPython*) |
| Doom, Heretic, Hexen | Yes, their 320x200 picture in the middle of the screen |
| NES | Yes, its 256x240 picture in the middle of the screen. Its menu is on F12: Ctrl+Shift+F2 (see *The NES Emulator*) |
| Game Boy | Yes, its picture at twice its size, 320x288, in the middle of the screen. The game runs at its full speed, and every second picture is shown. F12, which leaves it, is Ctrl+Shift+F2 (see *The Game Boy*) |
| BBC Micro | No: it needs a screen 640 pixels across |
| ZX Spectrum | Yes, its 320x240 picture in the middle of the screen. Leave it with Ctrl+Alt+Shift+Del. F11 and F12 cannot be typed: its F1 menu has the resets (see *The ZX Spectrum*) |
| ZX81 and ZX80 | Yes, its 320x240 picture in the middle of the screen, with its border's colour above and below, and 60% of its time to spare. Shift+F3 leaves it (see *The ZX81 and ZX80*) |
| Commodore 64 | Yes, its 320x272 picture, all of the C64's border above and below, in the middle of the screen. F10 is Shift+F5; RUN/STOP and RESTORE cannot be pressed together (see *The Commodore 64*) |
| Apple //e | Yes, its picture 280 dots across in the middle of the screen: 80 columns and double hi-res keep the brighter of each two dots. F11, the disks, is Ctrl+Shift+F1 (see *The Apple //e*) |
| TRS-80 | No: it needs a screen 640 pixels across |
| Jupiter Ace | Yes, its 256x192 picture in the middle of the screen, with its two lines above and below it, as in pico-jupiter-ace's own firmware for the PicoCalc (see *The Jupiter Ace*) |
| Dragon 32 and Dragon 64 | Yes, its 320x240 picture in the middle of the screen, every frame drawn, with 18% of its time to spare at the PicoCalc's 436 MHz (see *The Dragon 32 and Dragon 64*) |
| Acorn Atom | Yes, its 256x192 picture in the middle of the screen, with two thirds of its time to spare (see *The Acorn Atom*) |
| Acorn Electron | Yes, its modes 1, 2 and 4 to 6 whole, in the middle of the screen, and modes 0 and 3, 640 pixels across, at half their width, which makes 80 columns hard to read (see *The Acorn Electron*) |
| MSX | Yes, its 320x240 picture in the middle of the screen. The screens of 512 dots a line or 80 columns are shown at half their width, which makes 80 columns hard to read. F11 and F12 are Ctrl+Shift+F1 and Ctrl+Shift+F2 (see *The MSX*) |
| Amiga Player | Not tried |
| CP/M | No: its terminal's 80 columns need a screen 640 pixels across |
| ScummVM | Yes, its 320x240 picture in the middle of the screen. The arrow keys move the pointer, and Ctrl and Alt are the buttons (see *ScummVM*) |
| curl | Yes, with Wi-Fi. The clock is set as the PicoCalc starts (see *The Clock*) |
| Internet Radio | Yes, with Wi-Fi. Its screen fills the 320x320 panel, with a longer list (see *Internet Radio*) |
| Internet Radio for the PicoCalc | Yes, with Wi-Fi: it is made for it, with larger text and the F keys' uses shown above them (see *Internet Radio for the PicoCalc*) |
| The Maximite Orchestra | No: it needs a screen 640 pixels across, and a touch screen or a mouse |
| Text to Speech | Yes, both `PLAY TTS` and tts.app |
| Printing | Yes, with Wi-Fi |
| TrueType Fonts | Yes |
| SQL | Yes |
| zip, unzip, gzip, tar | Yes |
| Neural Networks | Not tried: the programs were written for a 640x480 screen |
| GIT | Yes, with Wi-Fi |

### The Screen

A program has one display mode here, MODE 5: the whole 320x320 screen in 256 colours. A smaller picture is shown in the middle, with black above and below. There is no `OPTION RESOLUTION` to set.

### The Keyboard

The PicoMitePicoCalc firmware has no USB host, so there is no USB keyboard, mouse or gamepad: the programs use the PicoCalc's own keyboard. Its letters, F1 to F5, the arrows, Esc, Tab, Del, Ctrl, Alt and Shift are as on a PC's keyboard. The other keys a program may ask for are typed like this:

<!-- widths: 35,65 -->
| Key | On the PicoCalc |
|---|---|
| F6 to F10 | Shift with F1 to F5 |
| Home | Shift+Tab |
| End | Shift+Del |
| Insert | Alt+I |
| Page Up, Page Down | Shift+Up, Shift+Down |
| F11, F12 | Ctrl+Shift+F1, Ctrl+Shift+F2 |
| Pause, Print Screen | Not on the keyboard |

To a program that reads which keys are held down, as the games do, Shift with Up or Down is that arrow with Shift held, so that Shift runs in Doom, Heretic and Hexen: Page Up and Page Down cannot be pressed there. The keyboard sends nothing for Shift with Left or Right, so you cannot turn while you run.

Ctrl-C leaves a program, as on the other boards, except the ZX Spectrum, the Commodore 64, the Jupiter Ace, the Acorn Atom, the Acorn Electron and the MSX, where it is a key of the machine, and the Dragon, the ZX81 and the Game Boy, where it does nothing: Ctrl+Alt+Shift+Del (Ctrl+Alt+End) leaves them.

### Sound

The programs' sound comes from the PicoCalc's speakers.

### The Clock

The PicoCalc has no real-time clock, and HTTPS needs the right date (see *curl*). So the PicoMitePicoCalc sets its clock by NTP each time it starts, once its Wi-Fi has joined your network. The clock is set to UTC, and `OPTION TIMEZONE` gives your local time's hours from it: from -12 to 14, in whole quarters of an hour, such as 1, -3.5 or 5.75, with a daylight saving rule after it if you want one (`OPTION TIMEZONE 1, EU`). It is kept, and is 0 (UTC) until you set it:

```
OPTION TIMEZONE 1
```

`OPTION TIMEZONE OFF` leaves the clock alone: it then starts at 1 January 2024 each time, and curl and the internet radio are refused by every HTTPS site, as a certificate's dates are checked against the clock. The clock is not set by NTP either when a real-time clock is configured.

If the NTP fails, the PicoCalc says *NTP at boot:* and why, and goes on starting. `WEB NTP` sets the same clock, and takes no time offset of its own.

### Speed

At 436 MHz Doom runs at 30 frames a second in its timedemo, against the PicoComputer 3's 28 at 315 MHz. MicroPython is a little slower than on a PicoComputer 3: the solar eclipse benchmark takes 13.4 seconds, against 12.1. Its interpreter and its memory are in the PSRAM, which runs at the same speed on both, so the faster CPU gains it little.

## MicroPython

MicroPython is the Python language for small computers. This is MicroPython 1.29 of the Pico Computer 3, with the same modules as its own MicroPython firmware, so programs written for that run here too.

The book *Programming the Pico Computer 3*, a course in Python from the first keystroke to games, graphics and real applications, works here: every one of its example programs runs, except those for the RGB512 and RGB1024 display modes, which the PicoMite cannot show at 640x480. On the PicoCalc the examples for the 640x480 modes do not run either (see *The Display*). The book, its examples and their source are in the pico-computer-3 branch of github.com/UKTailwind/micropython (ports/rp2/boards/PICO_COMPUTER_3/book).

### Starting It

`micropython.app` goes in the root of the card. At the MMBasic prompt:

```
RUN "B:/micropython.app"
```

It runs `boot.py` and `main.py` if they are in the root of the A: drive, and then shows its `>>>` prompt. To run one program and go straight back to MMBasic, name it:

```
RUN "B:/micropython.app", "myprog.py"
```

Python's current folder starts as MMBasic's, so the program is found as MMBasic would find it.

### Using It

The prompt appears on the screen and on the serial console. Type Python at it:

```
>>> print("Hello", 6 * 7)
Hello 42
```

These are ready at the prompt as it starts:

<!-- widths: 40,60 -->
| Name | What it does |
|---|---|
| ls(), cd(), pwd(), cat() | List a folder, change folder, show the folder, show a file |
| cp(), mv(), rm(), mkdir(), rmdir() | Copy, rename and delete files, make and delete folders |
| edit(), run() | The editor; run a program |
| fm() | The file manager |
| plot(), Turtle() | Drawing and turtle graphics |
| play(), tone(), beep() | Sound: WAV, MP3, FLAC and MOD files, tones and beeps |
| draw_jpg(), draw_bmp(), draw_png() | Show a picture |
| keydown(), mouse(), gamepad() | Read the keyboard, the mouse and the gamepads |
| settime(), gettime() | Set and read the clock |
| wifi(), ntpsync() | Join a Wi-Fi network; set the clock from the internet |

### The Keys

<!-- widths: 25,75 -->
| Keys | What they do |
|---|---|
| Ctrl-C | Cancels a line, or stops a running program |
| Ctrl-D | A soft reset, which starts MicroPython again |

To leave MicroPython and go back to MMBasic, type:

```
import machine
machine.reset()
```

### Your Files

The A: drive is at `/`, the SD card at `/sd`, and a USB flash drive at `/usb` when one is plugged in. Modules of your own can go in `/lib`.

### What It Has

- The Pico Computer 3's modules for the display (`hdmi`), the keyboard, the mouse, sound and pictures, and its libraries for sprites, tile maps, a GUI and games.
- SQLite, the database, and ulab, for arrays and fast numerical work.
- The `machine` module for the I/O pins, by the PicoMite's GP numbers: `Pin`, `ADC`, `PWM`, `UART`, `I2C`, `SPI`, `RTC` and `WDT`.
- `asyncio`.
- With the Wi-Fi (the module or a USB Wi-Fi adapter) and `OPTION WIFI`: sockets, `requests` (HTTPS too), MQTT, `ntptime` and `mip`.

### The Display

The display modes of 640x480 and 320x240 need `OPTION RESOLUTION 640x480`. RGB640 (640x480 in 256 colours) is shown with 16 colours chosen from the picture: exactly, when it has 16 colours or fewer, as most of the book's programs do. A mode that the PicoMite cannot show at its resolution gives an OSError.

On the PicoCalc the screen is 320x320, and MicroPython has a mode for it: `hdmi.RGB320S_8`, 320x320 in 256 colours, with a layer and an F buffer as RGB320_8 has. The first time MicroPython starts there, it finds that its saved mode (RGB640 at first) cannot be shown, so it starts in RGB320S_8 and saves that: from then on the console is 40 characters by 26 lines. RGB320_8 and RGB320 are shown in the middle of the screen, RGB320 in 256 colours. The 640x480 and 1024x600 modes give an OSError. `screen()` changes the mode and saves it:

```
>>> screen(hdmi.RGB320_8)
```

## Doom

The original game, through doomgeneric, playing Freedoom Phase 1, a free replacement for Doom's game data. It runs at 28 frames a second in its timedemo.

### Starting It

```
DRIVE "B:" : CHDIR "/Doom"
RUN "doom.app"
```

Run it from its folder, so that its settings and saved games are kept there. It takes about 30 seconds to start. It needs `OPTION RESOLUTION 640x480`, except on the PicoCalc.

### The Keys

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| The arrows | Move and turn |
| Ctrl | Fire |
| Space | Open doors, use switches |
| Shift | Run |
| Alt with the arrows, or , and . | Strafe |
| Esc | The menu |
| Ctrl-C | Back to MMBasic |

### Sound

It has the game's sound effects, through `OPTION AUDIO`'s output, but no music: the PicoMite has no FM synthesiser.

### Your Own Game Data

To play with a WAD file of your own, copy it into the folder as `doom.wad` or `doom1.wad` and remove `freedoom1.wad`, or name it when you start the game:

```
RUN "doom.app", "-iwad x.wad"
```

To measure its speed, run its timedemo:

```
RUN "doom.app", "-timedemo demo1"
```

## Heretic

Raven Software's Heretic, on the Doom engine: a fantasy world of magic weapons, artifacts to collect and use, and flight. It is Chocolate Heretic through frank-heretic (by Mikhail Matveev, for the RP2350), as on the Colour Maximite 2. It runs at 28 frames a second in its timedemo, with its sound effects.

### Starting It

```
DRIVE "B:" : CHDIR "/Heretic"
RUN "heretic.app"
```

Run it from its folder: its settings and saved games are kept in the `heretic` folder there. It takes a few seconds to start. It needs `OPTION RESOLUTION 640x480`, except on the PicoCalc.

### The Game Data

The programs zip's `Heretic` folder has the shareware episode's game data, `heretic1.wad` (*City of the Damned*), from Raven's shareware release, `idstuff/heretic/htic_v12.zip` in the idgames archive (www.doomworld.com/idgames).

For the full game, *Heretic: Shadow of the Serpent Riders* (from Steam or GOG), copy its `heretic.wad` into `B:/Heretic`: it is taken before `heretic1.wad`. Or name a WAD when you start the game:

```
RUN "heretic.app", "-iwad x.wad"
```

### The Keys

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| The arrows | Move and turn |
| Ctrl | Fire |
| Space | Open doors, use switches |
| Shift | Run |
| Alt with the arrows, or , and . | Strafe |
| 1 to 7 | Choose a weapon |
| [ and ] | Choose an artifact |
| Enter | Use the artifact chosen |
| Page Up, Insert, Home | Fly up, down, level (with the Wings of Wrath) |
| Page Down, Delete, End | Look up, down, ahead |
| Tab | The map |
| Esc | The menu |
| Ctrl-C | Back to MMBasic |

On the PicoCalc, Page Up and Page Down cannot be pressed in the game (see *The PicoCalc*).

### Sound

It has the game's sound effects, through `OPTION AUDIO`'s output, but no music: the PicoMite has no FM synthesiser.

To measure its speed, run its timedemo:

```
RUN "heretic.app", "-timedemo demo1"
```

## Hexen

Raven Software's Hexen, Heretic's sequel: choose to be a fighter, a cleric or a mage, and cross hubs of levels linked together, whose switches and puzzles change the levels around them. It is Chocolate Hexen through frank-idtech1 (by Mikhail Matveev, for the RP2350). It runs at 25 frames a second in the 4-level demo's timedemo, with its sound effects.

### Starting It

```
DRIVE "B:" : CHDIR "/Hexen"
RUN "hexen.app"
```

Run it from its folder: its settings and saved games are kept in the `idtech1` folder there. It takes about 15 seconds to start. It needs `OPTION RESOLUTION 640x480`, except on the PicoCalc.

### The Game Data

The game data is not in the programs zip: copy `hexen.wad` into `B:/Hexen` yourself. It can be either:

- The 4-level demo's, a free download: `idstuff/hexen/hexndemo.zip` in the idgames archive (www.doomworld.com/idgames). It has no licence to pass it on, which is why it is not in the programs zip. `roms.bas`, in the root of the programs zip, fetches it.
- The full game's, *Hexen: Beyond Heretic*, from Steam or GOG.

Or name a WAD when you start the game:

```
RUN "hexen.app", "-iwad x.wad"
```

### The Keys

As Heretic's, with these:

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| / | Jump |
| 1 to 4 | Choose a weapon |
| Page Down, Delete, End | Look up, down, ahead |
| Page Up, Insert, Home | Fly up, down, level (with the Wings of Wrath) |

### Sound

It has the game's sound effects, through `OPTION AUDIO`'s output, but no music: the PicoMite has no FM synthesiser.

To measure its speed, run its timedemo:

```
RUN "hexen.app", "-timedemo demo1"
```

## The NES Emulator

This is frank-nes, Mikhail Matveev's NES emulator, on the QuickNES core by Shay Green. It runs in MODE 5 at about 55 frames a second.

### Starting It

```
DRIVE "B:" : CHDIR "/nes"
RUN "nes.app"
```

Its cartridges are the `.nes` files in its folder. It comes with two free games, Nova the Squirrel and Thwaite. To add more, copy their `.nes` files into the folder.

The welcome screen moves on by itself after 10 seconds, whether or not a button has worked.

### The Controls

It uses USB gamepads and the USB keyboard, or the PicoCalc's keyboard.

<!-- widths: 34,33,33 -->
| Pad | Keyboard | NES |
|---|---|---|
| D-pad or stick | The arrows or WASD | D-pad |
| Circle, Triangle | X | A |
| Cross, Square | Z | B |
| Start | Enter | Start |
| Select | Space | Select |

These work at any time:

<!-- widths: 45,55 -->
| Keys | What they do |
|---|---|
| Start and Select together, or F12 | The menu |
| F11 | Back to the cartridges |
| Ctrl+Alt+End, or Ctrl-C | Back to MMBasic |

On the PicoCalc, which takes no gamepad, F12 is Ctrl+Shift+F2 and F11 is Ctrl+Shift+F1 (see *The PicoCalc*).

### If a Gamepad Does Nothing

A generic pad is usually a low speed device. If it gives no response after a restart, unplug it and plug it in again.

## The Game Boy

This is pico-gameboy, DnCraptor's emulator of the Game Boy for the Raspberry Pi Pico, which began as xrip's and has Mahyar Koshkouei's Peanut-GB in it. It plays the games of the Game Boy, of 1989, and of the Game Boy Color, of 1998. A Game Boy game can have the colours that a Game Boy Color or a Super Game Boy gave it, or others.

It saves games as the cartridge's battery did, keeps the clock that some cartridges have, and has eight saved states a game, Game Genie codes and gamepads.

It runs at the Game Boy's own speed, 59.7 pictures a second, on both boards it has been tried on. How much time it has to spare depends on the game:

<!-- widths: 34,24,42 -->
| Board | Time to spare | Pictures shown |
|---|---|---|
| PicoComputer 3, 315 MHz | 14% to 63% | All |
| PicoCalc, 436 MHz | 25% to 54% | Every second one, as its screen takes that long to fill |

### Installing It

The `gameboy` folder is in the programs zip from V8.00.00RC10 on. Copy it to the root of the SD card, so that the program is `B:/gameboy/gameboy.app`. If you have the emulator from Game_Boy_Emulator.zip, on the Back Shed forum, it is the same program.

The Colour Maximite 2's gameboy.app is not the same, and is refused.

On HDMI it needs `OPTION RESOLUTION 640x480`.

No game comes with it, and it needs no boot ROM. Copy your games to `B:/gameboy`: .gb, .gbc and .sgb files, or .zip files with one of those in each. Homebrew Hub, hh.gbdev.io, has hundreds of newer ones for both machines, free to download: a game's page has a Download ROM button.

### Starting It

```
DRIVE "B:" : CHDIR "/gameboy"
RUN "gameboy.app"
```

It lists the files: choose a game with the arrows, and Enter starts it. To start one straight away, give its name, which may have spaces in it. A name without a folder is looked for in the current folder and then in the program's:

```
RUN "gameboy.app", "mygame.gb"
RUN "gameboy.app", "My Game (Europe).zip -size 5"
```

<!-- widths: 25,75 -->
| Words | What they do |
|---|---|
| -size 1 | The picture's size, from 1 to 5: see *The Picture* below |
| -nosound | No sound |
| -stats | Prints the speed, the time to spare and the sound's reserve every 5 seconds, on the serial console |

### The Controls

<!-- widths: 34,33,33 -->
| Gamepad | Keyboard | Game Boy |
|---|---|---|
| D-pad or left stick | The arrows or WASD | The direction pad |
| A or X (Circle, Triangle) | Z or O | A |
| B or Y (Cross, Square) | X or P | B |
| Start | Enter | START |
| Select | Backspace or the right Shift | SELECT |

These work at any time:

<!-- widths: 45,55 -->
| Keys | What they do |
|---|---|
| Esc, or Start and Select together, or the pad's home button | The menu |
| Tab, held down | Fast forward |
| Ctrl with F1 to F8 | Save state 1 to 8 |
| Alt with F1 to F8 | Load it |
| Select and the right shoulder button | Save the state whose number is in the menu |
| Select and the left shoulder button | Load it |
| F5 | The picture's next size |
| F10 | Another game |
| F12 | Back to MMBasic |
| Ctrl+Alt+End | Back to MMBasic at once (or Ctrl-] on the serial console) |

Ctrl-C does not end the program.

On the PicoCalc, F6 to F10 are Shift with F1 to F5, F12 is Ctrl+Shift+F2, and Ctrl+Alt+End is Ctrl+Alt+Shift+Del. States 6 to 8 are saved and loaded from the menu.

### The Menu

Up and down choose a line, left and right change it, and Enter or the Game Boy's A does it. Esc or B goes back to the game.

<!-- widths: 34,66 -->
| Line | What it does |
|---|---|
| SAVE STATE, LOAD STATE | One of eight, chosen with left and right |
| COLOURS, 16 SHADES | A Game Boy game's colours (see below) |
| LCD GHOSTING | A Game Boy's screen was slow to change, and games used that: something shown in every second picture looked half transparent. ON shows it that way, and OFF makes it flicker |
| PICTURE | Its size |
| VOLUME | How loud it is |
| A AND B | Swaps the two buttons |
| GAME GENIE | Codes such as ABC-DEF or ABC-DEF-GHI, each of them on or off |
| RESET, ANOTHER GAME | Starts the game again, or goes back to the list |
| LEAVE TO MMBASIC | The same as F12 |

### The Picture

The Game Boy's screen has 160 by 144 dots. The program starts with MEDIUM on HDMI and LARGE on the PicoCalc. The sizes that fit your screen are in the menu, and the one you choose is remembered:

<!-- widths: 10,20,40,15,15 -->
| -size | Name | What it is | HDMI | PicoCalc |
|---|---|---|---|---|
| 1 | LARGE | Twice the size | No | Yes |
| 2 | WIDE | For the Colour Maximite 2's screen | No | No |
| 3 | FULL | All of the 320x240 screen | Yes | No |
| 4 | MEDIUM | One and a half times | Yes | Yes |
| 5 | SMALL | Dot for dot | Yes | Yes |

If the picture is suddenly small, F5 has been pressed: press it again until it is as you want it.

### A Game Boy Game's Colours

A Game Boy had four greys. The program starts with the colours that a Game Boy Color gives the game, by its name. The menu has the Game Boy Color's twelve sets and many more, and these keys make new ones as you play. A Game Boy Color game has its own colours, so they do nothing there:

<!-- widths: 25,75 -->
| Keys | What they do |
|---|---|
| F1, F2, F3 | New random colours for the background, the first sprites, or the second sprites |
| F6 | New random colours for all three |
| F7 | Keep these colours for this game |
| F8 | Forget them, and use every game's colours again |
| F9 | The colours that a Game Boy Color gives the game |

### What It Saves

The files are beside the game, with its name:

<!-- widths: 25,75 -->
| File | What is in it |
|---|---|
| .sav | What the cartridge's battery kept: saved games and high scores, as other emulators have it. It is written two seconds after the game last changed it, and when you leave |
| .s1 to .s8 | The saved states. Only this program can read them |
| .cht | The Game Genie codes |
| .ini | The colours kept with F7 |

`gameboy.ini`, beside the program, has the menu's settings. The CUSTOM colours are changed there: `custom=` has twelve, four each for the background, the first sprites and the second sprites, and `custom16=` has the sixteen of 16 SHADES, each as RRGGBB.

A cartridge's clock goes on while the board is off, by the board's own clock, so set `TIME$` and `DATE$` first, or let the board set them (*The Clock* in the PicoCalc chapter, and `OPTION RTC` in the PicoMite User Manual).

### The Sound

It comes through `OPTION AUDIO`'s output. If it says *gameboy: no sound* on the serial console as it starts, either no `OPTION AUDIO` is set (the code it gives is -1), or there was no room for its sound in the SRAM heap (-3). The variables of a BASIC program that has run before it can take that room: type `CLEAR` at the command prompt and start it again.

### The Serial Console

The same keys work there, except Tab, the right Shift, and Ctrl or Alt with a function key. The space bar is A too. Each press is a short one. Ctrl-T saves the screen as gb00.png, gb01.png and so on in the current folder.

### What Has Been Tried

On a PicoComputer 3 and a PicoCalc, with V8.00.00RC9, worked from the serial console: two Game Boy games and two Game Boy Color games, the menu, the colours, the sizes, saved games and saved states. The sound has been listened to on the PicoCalc, and has no gaps in it there. On the PicoComputer 3 a single short gap can come now and then with firmware before V8.00.00RC11. With V8.00.00RC10 one game has been run on the PicoMiteHDMIUSBWEB, at 315 MHz: full speed, with 20% to 38% to spare. The program in the zip from V8.00.00RC11 on is pico-gameboy 3.4.9, where the earlier ones were 3.4.7. It has been run on a PicoComputer 3 with the same four games: it is as fast, and loads the states that the earlier one saved.

Not yet tried here: the PicoMiteHDMIUSB and the WebMiteRP2350USB.

pico-gameboy's picture frames, its demo, its recording of a game and its palette editor are not in this version.

## The BBC Micro

This is frank-micro, rh1tech's port of Tom Walker's B-em by way of Graham Sanderson's B-em for the Pico: the BBC Micro Model B and the BBC Master 128, at the BBC's own 50 frames a second, with its sound, disc images and sideways ROMs. The BBC's ROMs are built in.

It does not run on the PicoCalc, whose screen is too small for it: it needs MODE 3, 640 pixels across, and stops with *bbc: cannot set MODE 3 at 640 across*.

### Starting It

```
DRIVE "B:" : CHDIR "/bbc"
RUN "bbc.app"
```

It starts as a Master 128; F12 changes the model.

With `OPTION RESOLUTION 720x576` (the CPU at 404 MHz) each of the BBC's 256 lines is shown twice, as on the Colour Maximite 2; at 640x480 its lines are spread over the screen's 480. At 720x576 it has a third of its time to spare at MODE 7's prompt.

### Discs

Put disc images (`.ssd`, `.dsd`, `.adf`, `.adl`) in `B:/bbc/disk` and open them with F11, or name one when you start it, which puts it in drive 0 and starts it:

```
RUN "bbc.app", "disk/elite.ssd"
```

What the BBC writes goes into the image on the card. To keep the discs as they are, add `-ro`.

### Sideways ROMs

Sideways ROM images (`.rom` or `.bin`) in `B:/bbc/roms` go into its sideways RAM as it starts, on either model. `*SRLOAD` loads one from a disc; then press Ctrl+Pause (CTRL-BREAK) for the BBC to find it.

### The Keys

<!-- widths: 35,65 -->
| Keys | The BBC's key |
|---|---|
| F1 to F10 | f0 to f9 |
| Pause | BREAK (Shift+Pause is SHIFT-BREAK, Ctrl+Pause CTRL-BREAK) |
| End | COPY |
| F11 | The discs |
| F12 | The settings |
| Ctrl+Alt+End | Back to MMBasic (or Ctrl-] on the serial console) |

The other keys give what is printed on them. The first USB gamepad presses Z, X, : and / for its d-pad, and RETURN and SPACE for its buttons.

## The ZX Spectrum

This is pico-spec, DnCraptor's port of the ESPectrum emulator by Víctor Iborra and David Crespo: the Sinclair ZX Spectrum 48K and 128K, at the Spectrum's own 50 frames a second, with its sound, tapes and snapshots. The ROMs are built in, so it needs nothing else on the card.

### Starting It

```
DRIVE "B:" : CHDIR "/spectrum"
RUN "spectrum.app"
```

On the PicoComputer 3, the PicoMiteHDMIUSB and the PicoMiteHDMIUSBWEB it needs `OPTION RESOLUTION 640x480`, as at 720x576 the SRAM heap is too small for it (see *What the Programs Use*). On the PicoCalc there is nothing to set.

It starts as a 48K Spectrum. The F1 menu chooses another machine, and it starts as that one from then on. The 48K and 128K have been tried here; the others in its menu are as pico-spec has them.

On a PicoComputer 3 at 315 MHz it has 28% of its time to spare, and on the PicoCalc at 436 MHz 39%. `RUN "spectrum.app", "-stats"` prints its frames a second and its time to spare every 5 seconds.

### Tapes and Snapshots

Put tapes and snapshots in `B:/spectrum` and open them with F5, which starts a tape by itself. You can also choose a tape and type LOAD "" as you would on a real Spectrum.

The program calls its folder SD:/, and its file browser goes no higher. It keeps its settings there, in `.config`, and makes the folders `spec` and `tmp` there for its own use. Started from another folder, as `RUN "B:/spectrum/spectrum.app"`, it still uses its own.

Snapshots are how you save your place in a game: F4 saves one and F3 loads it.

### The Keys

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| F1 | The menu |
| F3, F4 | Load and save a snapshot, in numbered slots |
| F5 | Open a file |
| F6 | Start or stop the tape |
| F9, F10 | Volume down and up |
| F11 | Reset the Spectrum |
| F12 | Restart the emulator. It asks first, with No chosen |
| Shift | Caps Shift |
| Ctrl | Symbol Shift |
| Ctrl+Alt+End | Back to MMBasic (or Ctrl-] on the serial console) |

Ctrl-C is a Spectrum key here, Symbol Shift and C, so it does not end the program.

USB gamepads step through the emulator's menus, and are the Spectrum's joysticks. They are Kempston joysticks unless the menu says otherwise.

On the PicoCalc, Ctrl+Alt+End is Ctrl+Alt+Shift+Del, and F6 to F10 are Shift with F1 to F5. F11 and F12 cannot be typed there: Ctrl+Shift+F1 and F2 come with Ctrl held, and the emulator then does not take them as F11 and F12. Reset or restart it from the F1 menu.

### Sound

Its sound, the Spectrum's beeper and the 128K's AY chip, comes through `OPTION AUDIO`'s output. If it says *spectrum: no sound* as it starts, there was no room for its sound in the SRAM heap: restart the board and start it from the command prompt.

## The ZX81 and ZX80

This is picozx81, Ian Jordan's emulator of the Sinclair ZX81 and ZX80 for the Raspberry Pi Pico, which he made from sz81 and z81. The ZX80, of 1980, and the ZX81, of 1981, were Sinclair's home computers before the ZX Spectrum. They have a Z80 processor at 3.25 MHz, a black and white screen of 32 by 24 characters, and 1 KB of memory as they were sold.

The emulator has up to 48 KB, and what people added to their ZX81s: high resolution graphics, characters that a program draws for itself, the ZonX and QuickSilva sound boards, and Chroma's colours. Its programs are the .p and .o files that other ZX81 and ZX80 emulators use.

It runs at the ZX81's own speed, 50 pictures a second, on both boards it has been tried on:

<!-- widths: 40,30,30 -->
| Board | Time to spare | With Chroma's colours |
|---|---|---|
| PicoComputer 3, 315 MHz | 49% | 33% |
| PicoCalc, 436 MHz | 60% | 45% |

### Installing It

The `zx81` folder is in the programs zip from V8.00.00RC10 on. Copy it to the root of the SD card, so that the program is `B:/zx81/zx81.app`. It is newer than the test versions in ZX81_Emulator_Test.zip, on the Back Shed forum.

The ZX81's ROM does not come with it, as it is still copyright. `roms.bas`, in the root of the programs zip, fetches it for you, with the two other ROMs below (see *The ROMs and Game Data That Are Not in the Zip*). picozx81 has it in its source, and the emulator reads that file as it is, so there is nothing to convert. You download and use it at your own risk. To do it by hand:

1. On a PC, open raw.githubusercontent.com/ikjordan/picozx81/main/src/zx81rom.h
2. Save the page as `zx81rom.h` in the `zx81` folder of the SD card. If the PC adds .txt to the name, `zx81rom.h.txt` will do.

Or, with Wi-Fi, curl can fetch it straight to the card (see *curl*; the clock must be right, and `WEB NTP` sets it):

```
u$ = "https://raw.githubusercontent.com/ikjordan/picozx81/main/src/"
RUN "B:/curl/curl.app", "-L -o B:/zx81/zx81rom.h " + u$ + "zx81rom.h"
```

Two more files are in the same place:

<!-- widths: 25,75 -->
| File | What it is |
|---|---|
| zx81rom.h | The ZX81's ROM. Needed |
| zx80rom.h | The ZX80's ROM. Only for a ZX80 |
| zx81x2rom.h | The "Big Bang" ROM, a ZX81 whose BASIC is up to twice as fast |

If you have the ROMs as plain files, they work too: zx81.rom (8,192 bytes), zx80.rom (4,096) and zx81x2.rom (8,192). Without the ZX81's ROM the program says so, and goes back to MMBasic.

Put your programs in `B:/zx81`, or in folders inside it: .p, .81 and .p81 files for the ZX81, .o and .80 files for the ZX80. www.zx81stuff.org.uk has a large collection of ZX81 tapes.

### Starting It

```
RUN "B:/zx81/zx81.app"
```

To load and run a program as it starts, name it after the comma:

```
RUN "B:/zx81/zx81.app", "maze.p"
```

The words after the comma, all in one string, can also be:

<!-- widths: 25,75 -->
| Words | What they do |
|---|---|
| name | A program to load and run, such as `games/maze.p`. The name must have no spaces in it here. The F2 list takes any name |
| -zx80 | A ZX80 |
| -zx80-8k | A ZX80 with the ZX81's ROM, as many were given |
| -x2 | A ZX81 with the Big Bang ROM |
| -ram n | The memory in KB: 1, 2, 3, 4, 16, 32 or 48. It is 16 if you do not say |
| -sound name | zonx, qs (QuickSilva), tv, chroma or none |
| -wrx | High resolution graphics from the memory (see *Graphics, Sound and Colour*) |
| -nosound | No sound at all |
| -stats | Its speed and its time to spare, printed on the serial console every 5 seconds |

They take the place of what `config.ini` says.

### Typing on a ZX81

The ZX81 types whole words. While its cursor is a K, one key is a command: P is PRINT, G is GOTO, R is RUN and J is LOAD. **F5** shows them all on a picture of its keyboard, over the screen, and Esc puts it away. For this program:

```
10 PRINT "HELLO"
20 GOTO 10
```

type 10, P, "HELLO" (its " is Shift+P) and Enter, then 20, G, 10 and Enter. R and Enter runs it, until the screen is full.

The words printed below the keys, such as SIN, are functions: press Shift+Enter, and then the key. The graphics characters come after Shift+9, which also ends them. Shift with 1 is EDIT, which brings the line with the > down to be changed.

### The Keys

Letters, digits, Shift and the space bar are the ZX81's own, and Enter is its NEW LINE. The others:

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| Backspace or Delete | RUBOUT |
| The arrows | The cursor keys: Shift with 5, 6, 7 and 8 |
| The punctuation keys | Type the character on them, if the ZX81 has it |
| Shift with P, I, O, B and U | " ( ) * and $, as on the ZX81. Shift with a digit is always one of its own keys: on a keyboard whose " is over the 2, type " with Shift+P |
| Space | BREAK, which stops a program |
| F1 | Reset |
| F2 | The list of programs (see *Loading and Saving*) |
| F3 | Shows the settings |
| F4 | Pause. S then saves the picture in the folder `B:/zx81/screenshots`. Esc carries on |
| F5 | The picture of the keyboard |
| F6, F7 | Change the settings (see *The Settings*) |
| F8 or F12 | Leave: Enter then goes back to MMBasic, and Esc stays |
| F9 | Save a snapshot |
| Ctrl+Alt+End | Back to MMBasic at once (or Ctrl-] on the serial console) |

Ctrl-C does not end the program.

On the PicoCalc, F6 to F9 are Shift with F1 to F4, so Shift+F3 is the one that leaves, and Ctrl+Alt+End is Ctrl+Alt+Shift+Del.

### Loading and Saving

**F2** lists the programs in `B:/zx81` and its folders. An arrow moves one row for each press, and repeats when it is held; left and right turn the page. Enter opens a folder, or loads and runs a program. A lists every file, and P the programs again. Esc goes back.

`LOAD ""` opens the same list, and `LOAD "MAZE"` loads maze.p from the folder that you last chose from. On the ZX80, `LOAD` alone opens the list.

`SAVE "NAME"` writes NAME.p there, and **replaces a file of that name without asking**. The ZX80's `SAVE` asks for the name.

A **snapshot** is the whole machine as it is, to carry on with later: F9 asks for its name and saves it as a .s file, and F2 loads it.

### The Settings

F6 changes these as the machine runs:

<!-- widths: 25,75 -->
| Setting | What it is |
|---|---|
| Em TV Type | PAL, for 50 pictures a second, or NTSC, for 60 |
| Centre | The picture in the middle. Choose NO if a program's picture is cut off at the top |
| Vert Tol | How far out, in lines, a picture may be before it rolls, as on a television. It is 25 |
| WRX RAM | High resolution graphics from the memory. It is on by itself with 1 or 2 KB |
| Sound, Stereo | The sound board, and the ZonX's three voices spread between left and right |

F7 has those that restart it: the computer, its memory and the boards of the next section. A program that is there is lost, so save it first.

Both last until you leave. To keep a setting, put it in `config.ini`, in the `zx81` folder. `[Default]` is for every program, and a section with a program's name is for that one alone:

```
[Default]
Computer = ZX81
Memory = 16
Sound = ZonX

[galaxy.p]
WRX = On
Memory = 32
```

A folder of programs can have a `config.ini` of its own.

### Graphics, Sound and Colour

Most programs need nothing set. For one that was written for a board, its notes say which:

<!-- widths: 40,60 -->
| The program was written for | Set |
|---|---|
| WRX high resolution | WRX RAM on (`-wrx`) |
| Characters of its own, at 8K to 16K | LowRAM on, and WRX RAM off |
| The CHR$128 board | CHR$128 on |
| The QuickSilva character board | QS UDG on |
| ZonX or QuickSilva sound | Sound: ZonX, or QuickSilva |
| Sound through the television | Sound: TV |
| Chroma's colours | Memory 48, and LowRAM on |
| Machine code above 32K | Memory 32 or 48, and M1NOT on |

The sound comes through `OPTION AUDIO`'s output. On a ZX81 it came from boards such as these, so many programs have none.

### Gamepads

The first USB gamepad presses keys: 5, 6, 7 and 8 for left, down, up and right, and 0 for any of its buttons. Many games use those. `config.ini` changes them, for all programs or for one:

```
[Default]
Left = O
Right = P
Button = M
```

### The Serial Console

What is typed on the serial console is typed on the ZX81. A program can be pasted there too, as the keys that type it: each key waits until the ZX81 is ready for it. A few control characters are the emulator's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| Ctrl-E, Ctrl-F, Ctrl-G | EDIT, FUNCTION and GRAPHICS |
| Ctrl-\ (FS, 28) | Prints the text on the ZX81's screen on the console, with inverse letters as small ones |
| Ctrl-T (DC4, 20) | Saves the screen as zx8100.bmp, zx8101.bmp and so on in the program's folder |
| Ctrl-] (GS, 29) | Back to MMBasic |

### What Has Been Tried

On a PicoComputer 3 and a PicoCalc, with V8.00.00RC9, worked from the serial console: BASIC, the menus, loading and saving, snapshots, the ZX80, the Big Bang ROM, 16 KB and 48 KB of memory, and Chroma's colours. Its first testers, on the Back Shed forum, have used it too. A smooth scroll is slightly uneven, as the ZX81 makes 50 pictures a second and the display shows more. With V8.00.00RC10 it has been run briefly on the PicoMiteHDMIUSBWEB, at 315 MHz: full speed, with 46% to spare.

Not yet tried here: the PicoMiteHDMIUSB and the WebMiteRP2350USB.

## The Commodore 64

This is frank-c64, rh1tech's port of Christian Bauer's Frodo emulator: a PAL Commodore 64 with a 1541 disk drive, at the C64's own 50 frames a second, with its SID sound, joysticks and mouse. The C64's ROMs are built in, so it needs nothing else on the card.

### Starting It

```
DRIVE "B:" : CHDIR "/c64"
RUN "c64.app"
```

On the PicoComputer 3 and the PicoMiteHDMIUSB it has been tried at `OPTION RESOLUTION 640x480`, where it shows the C64's 320x200 screen with 20 lines of its border above and below, in MODE 5. On the PicoCalc there is nothing to set: its picture is 320x272, with all of the C64's border above and below. On the WebMiteRP2350USB it needs a buffered LCD panel (an `OPTION LCDPANEL` type whose name ends in `BUFF`) at least 320x240: on a 320x240 panel it shows the C64's 320x200 screen with 20 lines of its border above and below, as at 640x480. On the PicoCalc and the WebMiteRP2350USB the C64 keeps its 50 frames a second by its own clock, as a panel has no frame of its own to start with. Each C64 frame starts as the display starts one and is drawn faster than the display shows it, so a frame is never seen half drawn. The display shows 60 frames a second and the C64 makes 50: it makes one at five of every six.

A start screen shows for five seconds, and then the C64's BASIC is ready. On a PicoComputer 3 at 378 MHz it has about 64% of its time to spare at the BASIC prompt, and 55% with all eight sprites on the screen together; on the PicoCalc at 436 MHz, 74%; on the WebMiteRP2350USB, on a Pico Plus 2 W at 200 MHz with an ILI9341BUFF panel, 57% with no sound output and 48% with its sound. `RUN "c64.app", "-stats"` prints its frames a second and its time to spare every 5 seconds.

The program calls its folder /c64. Started from another folder, as `RUN "B:/c64/c64.app"`, it still uses its own.

### Loading Programs

Put programs (.prg), disk images (.d64, .g64, .d81) and cartridges (.crt) in `B:/c64`, and press **F10**. Choose one with the arrows and Enter, and then:

- **Load (Run)** runs a program or a cartridge. For a disk, it puts the disk in drive 8 and loads the first program on it, with LOAD"*",8,1: type RUN when READY. appears.
- **Mount (Insert)** puts a disk in drive 8 and goes back to BASIC, so that you can type LOAD"$",8 and LIST to see what is on it, then LOAD"NAME",8 and RUN.

Esc goes back a step. Folders inside `B:/c64` are listed too, and Enter opens one.

SAVE"NAME",8 saves a BASIC program to the disk in drive 8, and the disk image on the card is changed as it is written. Cartridges have not been tried yet. Tapes (.tap, .t64) are listed, but cannot be loaded.

Two examples come with it. `hello.prg` prints a line. `test.d64` is a disk of three BASIC programs: DISKTEST counts to five; CTEST shows joystick ports 2 and 1 as U, D, L, R and F, sounds a note while a fire button is held, and RUN 1000 plays a scale on each of the SID's four waveforms and then a chord through its filter; MOUSE moves a square with the mouse. Mount the disk, then LOAD"CTEST",8 and RUN.

### The Keys

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| F1 to F8 | The C64's F1 to F8 (its F2, F4, F6 and F8 are Shift with F1, F3, F5 and F7) |
| F9 | Swaps the joystick ports |
| F10 | Programs, disks and cartridges |
| F11 | RESTORE |
| Ctrl+Alt+Del | Reset the C64 |
| Ctrl+Alt+End | Back to MMBasic (or Ctrl-] on the serial console) |
| Esc | RUN/STOP |
| Left Ctrl, Tab | CTRL |
| Left Alt | The Commodore key |
| Home | CLR/HOME |
| Insert | INST |
| Backspace, Delete | DEL |
| Caps Lock | SHIFT LOCK |
| The arrows | The cursor keys |

The other keys give what is printed on them, following `OPTION KEYBOARD`, so the symbols are where your keyboard has them. Shift with a letter gives the C64's graphics characters, as on a real C64, or its capitals once Shift and the Commodore key have switched it to lower case. The C64 has keys of its own for some characters: ^ gives its up arrow, _ its left arrow, and \ or £ its pound sign.

Ctrl-C is a C64 key here, so it does not end the program, nor stop a BASIC program on the C64: Esc, its RUN/STOP, does that.

What is typed on the serial console is typed on the C64 too, a key at a time.

On the PicoCalc, Ctrl+Alt+End is Ctrl+Alt+Shift+Del, F6 to F10 are Shift with F1 to F5 (so F10, the disk menu, is Shift+F5), and F11, RESTORE, is Ctrl+Shift+F1. RUN/STOP and RESTORE cannot be pressed together there, as Shift with Esc is the PicoCalc's Break key: Esc alone stops a BASIC program, and Ctrl+Alt+Del resets the C64. With the V8.00.00RC1 firmware, two keys held together other than Shift, Ctrl and Alt (a letter while an arrow is held, say), or Alt with a letter, can reach the C64 as the wrong keys; the firmware after it gives each its own.

### Joysticks and the Mouse

The first USB gamepad is joystick port 2, where most games look, and the second is port 1. **F9** swaps them. The d-pad or the left stick steers, and any of the four face buttons fires.

The arrow keys are joystick port 2 as well, with the right Ctrl or right Alt as its fire button.

A mouse is a Commodore 1351 mouse in port 1, for GEOS and the other programs written for one. Its left button is the fire button, and its right button is up.

### Sound

The SID's three voices and its filter come through `OPTION AUDIO`'s output. If it says *c64: no sound* as it starts, either no `OPTION AUDIO` is set (the code it gives is -1), or there was no room for its sound in the SRAM heap (-3): restart the board and start it from the command prompt.

## The Apple //e

This is frank-apple, rh1tech's port of Michel Pollet's MII emulator: an enhanced Apple //e with 128K, an 80-column card, two Disk II drives and two hard disks, at the Apple's own 60 frames a second, with its speaker's sound and a joystick. The Apple //e's ROMs are built in, so it needs nothing else on the card to start.

### Starting It

```
DRIVE "B:" : CHDIR "/apple2"
RUN "apple2.app"
```

A start screen shows for a few seconds, and then the Apple starts. With no disk in a drive it goes to Applesoft BASIC's ] prompt.

On HDMI at `OPTION RESOLUTION 640x480`, as on the PicoComputer 3, the Apple's screen is shown at its full resolution in MODE 3, in 16 colours: 80 columns and double hi-res keep all 560 of their dots across, and each of the Apple's 192 lines is shown twice. On a buffered LCD panel, as on the PicoCalc and the WebMiteRP2350USB (an `OPTION LCDPANEL` type whose name ends in `BUFF`, at least 320x240), it uses MODE 5. The picture is then 280 dots across: 40 columns, lo-res and hi-res are whole, and 80 columns and double hi-res keep the brighter of each two dots, as frank-apple does on its own RP2350 boards.

When the display runs at 60 frames a second, each Apple frame is drawn as the display starts one, so it is never seen half drawn. Otherwise the Apple keeps its 60 frames a second by its own clock. That is so on a panel, which has no frames of its own, and on the PicoComputer 3, whose 640x480 runs at 75. Something moving fast may then show a tear.

On a PicoComputer 3 at 315 MHz it has 37% of its time to spare, and on the PicoCalc at 436 MHz 56%. `RUN "apple2.app", "-stats"` prints its frames a second and its time to spare every 5 seconds.

The program calls its own folder /apple. Started from another folder, as `RUN "B:/apple2/apple2.app"`, it still uses its own.

### Disks

Put disk images (.dsk, .do, .po, .nib, .woz) in `B:/apple2`, and press **F11**:

1. Choose drive 1 or 2 with the arrows (or press 1 or 2), and press Enter.
2. Choose a disk image with the arrows, Page Up and Page Down, and press Enter. Folders are listed too, and Enter opens one.
3. Choose **Boot** to put the disk in and start the Apple from it, or **Insert** to change the disk without starting again, for a program that asks for its next disk. **Cancel** goes back.

Esc goes back a step. In the first step, D takes the disk out of the drive chosen.

The first time a disk image is chosen, a copy of it in the drive's own form is made beside it, with .bdsk added to its name (DISK.DSK.BDSK), and that copy is what the drive uses from then on: the image itself is never changed. A disk is read-only at first, so that a program's changes to it are not kept. Space, in the third step, makes it writable, and the changes then go to its .bdsk file. Tick *Recreate .bdsk* with D, in the third step, to start again from the image.

Take care in the list of disks: D deletes the file chosen from the card, without asking.

Hard disk images in ProDOS order, up to 32 MB, can be put in `B:/apple2` as `drive0.img` and `drive1.img`. They are the two drives of a SmartPort card in slot 5, which the Apple starts from when there is no disk in the Disk II drives.

The disk code is the Colour Maximite 2's, where disks have been loaded. On the PicoMite, disks, saving to them and the hard disks have not been tried yet.

### The Keys

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| F11 | The disks |
| F12 | Runs as fast as it can while held |
| Scroll Lock | Runs as fast as it can, until pressed again |
| F9 | Shows the speed, at the top of the screen |
| F10 | Changes the colours: NTSC, a second NTSC set, the Apple IIGS's, and a green or amber monitor |
| Ctrl+Pause | Ctrl+Reset. With the left Alt (Open Apple) as well, the //e starts again from cold |
| Ctrl+Alt+Del | Starts the Apple again from cold |
| Ctrl+Alt+End | Back to MMBasic (or Ctrl-] on the serial console) |
| Left Alt, left Windows key | Open Apple, the first joystick button |
| Right Alt, right Windows key | Closed Apple, the second joystick button |
| Backspace, left arrow | The left arrow |
| Delete | DELETE |
| Caps Lock | The //e's Caps Lock |

The other keys give what is printed on them, following `OPTION KEYBOARD`. The //e's Caps Lock is down at the start, as most programs of the time want capitals: Applesoft and DOS 3.3 do not understand their commands in lower case. Caps Lock lets it up, and then Shift gives the capitals. A key held down repeats, as on the //e.

Ctrl-C is an Apple key here, so it does not end the program: in Applesoft it stops a program.

On the PicoCalc, F11 (the disks) is Ctrl+Shift+F1, F12 is Ctrl+Shift+F2, F9 and F10 are Shift with F4 and F5, and Ctrl+Alt+End is Ctrl+Alt+Shift+Del. Its CapsLk is the //e's Caps Lock: press it for lower case, with Shift for a capital, and again to go back to capitals. After CapsLk, type a letter without Shift first: the PicoCalc's keyboard forgets CapsLk if Shift comes straight after it. The Apple always starts in capitals, whether CapsLk was on or off. It has no Pause key: Ctrl+Reset is Ctrl-F then r on the serial console.

### Joysticks

The first USB gamepad is the Apple's joystick. Its left stick moves it, and the d-pad moves it too, gradually, for the paddle games. Its a and x buttons (circle and triangle on a PlayStation pad) are the first joystick button, b and y (cross and square) the second, and Start the third.

Select opens the disks, where the d-pad moves about, a is Enter and b is Esc. Start, a and b together start the Apple again from cold.

The keypad's 8, 2 (or 5), 4, 6, and 7, 9, 1 and 3 for the diagonals, are the joystick as well, and its 0 the third button.

### The Serial Console

The serial console types into the Apple too, so that a program can be pasted. Return is Return, Backspace is the left arrow, and the Apple's own control keys are its arrows: Ctrl-H left, Ctrl-U right, Ctrl-K up, Ctrl-J down. Ctrl-F then 1 to 9, a, b or c is F1 to F12, so Ctrl-F b gives the disks. Ctrl-F then r is Ctrl+Reset, and Ctrl-] goes back to MMBasic.

### Sound

The Apple's speaker comes through `OPTION AUDIO`'s output, each click at the moment the Apple made it. With no `OPTION AUDIO` set, the Apple runs silent.

## The TRS-80

This is the Tandy Radio Shack TRS-80: the Model I, the Model III, the Model 4 and the Model 4P. It is sdltrs, Mark Grebe's and Jens Guenther's emulator, which grew from Tim Mann's xtrs. It has floppy and hard disks, cassettes, sound, the hi-res graphics boards, a joystick, a mouse and a serial port, and its own menu for all of them.

It needs HDMI at `OPTION RESOLUTION 640x480`, as on the PicoComputer 3 and the PicoMiteHDMIUSB or PicoMiteHDMIUSBWEB with its PSRAM. It shows the TRS-80 in MODE 3, where the Model 4's 80 columns and 24 lines fill the screen exactly; the 64 by 16 screen of the Models I and III is shown in the middle of it. It does not run on the PicoCalc or the WebMiteRP2350USB, whose panels are too small for it.

It runs at the TRS-80's own speed. On a PicoComputer 3 at 315 MHz it has 70% to 90% of its time to spare.

### What You Need

No Tandy ROM comes with the emulator, as they are still copyright. What you need depends on the model:

<!-- widths: 30,70 -->
| Model | What it needs |
|---|---|
| Model 4P | Nothing but a Model 4 system disk. The emulator has a free boot ROM built in (Peter Cervasio's), which starts a Model 4 disk such as LS-DOS 6.3.1 |
| Model I | The Level II BASIC ROM, as a file named level2.rom |
| Model III and Model 4 | The Model III ROM, as a file named model3.rom |
| Model 4P, with its own ROM | Optional: model4p.rom. With it the 4P can start Model III disks as well |

Put the ROM files in `B:/trs80` with the program. If you have a TRS-80, its ROMs can be read out with the usual tools; other TRS-80 emulators use the same files.

`roms.bas`, in the root of the programs zip, fetches the first two for you, and the system disks below (see *The ROMs and Game Data That Are Not in the Zip*).

If you do not have them, copies are in the repository https://github.com/asig/xtrs-roms, which you download and use at your own risk: level2rom.hex is the Model I's Level II ROM and romimage.m3 the Model III's. Copy them to `B:/trs80` and rename them level2.rom and model3.rom. The emulator reads them as they are.

**System disks.** LDOS 5.3.1 (for the Models I and III) and LS-DOS 6.3.1 (for the Models 4 and 4P) may be copied freely, by permission of their owners. Tim Mann keeps them on his Misosys page (www.tim-mann.org/misosys.html) as ld1-531.zip, ld3-531.zip and ld4-631.zip. Unzip them and put the .dsk files in `B:/trs80`.

So the quickest way to see it work, with nothing of Tandy's at all, is the Model 4P with LS-DOS:

```
DRIVE "B:" : CHDIR "/trs80"
RUN "trs80.app", "-model 4p -disk0 ld4-631.dsk"
```

LS-DOS starts, and leaves you at its *LS-DOS Ready* prompt. Type DIR to list the disk, and BASIC for Model 4 BASIC.

### Starting It

```
DRIVE "B:" : CHDIR "/trs80"
RUN "trs80.app"
```

Start it from its folder: it looks for the ROM files in the current folder, and keeps its settings there, in the file sdltrs.t8c, which it makes the first time. Its menu can change and save them.

With nothing after the name it starts the Model I if level2.rom is there, otherwise the Model III if model3.rom is there, otherwise the Model 4P. With no disk in the first drive, a Model I, III or 4 goes straight to its ROM BASIC and its READY prompt. The 4P's free boot ROM has no BASIC: with no disk it says *Boot sector not found on disk*.

The words after the comma, all in one string, choose the rest. These are the ones most used; sdltrs has many more, and they work here too:

<!-- widths: 35,65 -->
| Words | What they do |
|---|---|
| -model 1, -model 3, -model 4, -model 4p | The model |
| -disk0 file to -disk7 file | That disk image in a drive at the start. The TRS-80 starts from the disk in drive 0 |
| -cassette file | That cassette |
| name.cmd | A TRS-80 machine language program (a /CMD file) loaded and run as soon as the TRS-80 has started |
| -himem 32000 | BASIC is given the memory up to that address only, leaving the rest for machine code (see below) |
| -ask | The TRS-80's questions as it starts are left for you to answer |
| -serial COM1 | The TRS-80's RS-232 port on a serial port of the PicoMite: COM1 or COM2, or COM3 to COM6 for a USB serial device |
| -fdc, -nofdc | The disk controller always there, or never (see below) |
| -stats | How much of its time the emulator has to spare, printed every 5 seconds |

### The Questions a TRS-80 Asks

A real TRS-80 asks questions each time it starts, and the emulator answers them for you:

- **MEMORY SIZE?** (and **Cass?** on a Model III or 4) from the ROM. The answer given is Enter, which gives BASIC all the memory, and the screen is then cleared. -himem gives a different answer, for a program that needs memory kept free above BASIC.
- **Date** and **Time** from a disk operating system. A TRS-80 has no clock that keeps the time, so LDOS and the others ask. They are answered from the PicoMite's clock. LS-DOS 6.3.1 knows no year after 2011, so it is given the year 28 years earlier, whose calendar is the same day for day: 2026 is entered as 1998, and the day of the week is right.

With -ask, nothing is answered and the TRS-80 starts exactly as a real one does.

### With No Disk in the Drive

A real Model I with a disk drive and no disk in it shows a blank screen for ever, waiting for the disk. So that this does not happen, the emulator takes the disk controller away whenever the first drive is empty at a reset, and the TRS-80 goes to its ROM BASIC. Put a disk in from the menu, press F10 to reset, and the TRS-80 starts from it. -fdc keeps the controller there whatever is in the drive, as on the real machine.

### The Menu

**F7** opens sdltrs's menu, over the TRS-80's screen. The arrows move, Enter chooses, and Esc or F7 goes back.

<!-- widths: 35,65 -->
| Entry | What it is for |
|---|---|
| Floppy Disk Management | Putting disk images in the eight drives and taking them out, making a blank disk, and saving a set of disks to load together later |
| Hard Disk Management | Hard disk images |
| Cassette/Tape Management | Choosing a cassette file, and where on the tape it is |
| Emulator Settings | The model, the speed, the memory expansions, the graphics board |
| Display Settings | Colours, the character set, the drive lights |
| Miscellaneous/Printer | Sound, the keyboard, the printer's file, the serial port |
| Configuration/State Files | Saving and loading the settings, and the whole state of the TRS-80 |
| Joystick Settings | Giving gamepad buttons a key or a menu each, and a test of the buttons |
| ROM File Selection | Other names for the ROM files |
| TRS-80 Power Reset | Off and on again |

In the list of files, Enter opens a folder or chooses a file. <..> at the top goes up a folder.

Disk images in the usual formats work: JV1, JV3 and DMK (.dsk, .dmk, .jv1, .jv3). What the TRS-80 writes to a disk goes into its file on the card, so your programs and files last.

### The Keys

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| F7 | The menu. Shift+F7: the emulator's settings |
| F8 | Leaves, after asking. Shift+F8, or Ctrl+Alt+End: leaves at once |
| F10 | Reset. Shift+F10: a reset as from switching on |
| F11 | Shows sdltrs's keys on the screen |
| F12 | Turbo: full speed, until pressed again |
| Pause | Stops the TRS-80 until pressed again |
| Esc | BREAK |
| Home, Delete | CLEAR |
| Backspace, left arrow | The left arrow |
| Tab, right arrow | The right arrow |
| Up and down arrows | The up arrow (^ in BASIC) and the down arrow |
| End | Shift and the down arrow, which some programs use as a Control key |
| Left Ctrl | The Model 4's CTRL |
| F1, F2, F3 | The Model 4's F1, F2 and F3 |
| F4, Caps Lock | The Model 4's CAPS |
| F5, Scroll Lock | The @ key |
| Alt+D, Alt+T, Alt+H | The menu's pages for disks, cassettes and hard disks |

The other keys give what is printed on them, following `OPTION KEYBOARD`. Alt+B puts the drive lights under the picture; with the Model 4's 80 x 24 screen they fall below the 480 lines of MODE 3, and are not seen.

**Capitals.** A Model I types capitals without Shift, and Level II BASIC shows nothing else. With a disk operating system such as LDOS, Shift with a letter gives lower case, and Shift+0 swaps the two. It has no Caps Lock key, so Caps Lock does nothing on it. This is the Model I itself, not a fault. The Models III and 4 start in capitals too, and Shift+0 or the CAPS key changes that.

**The LS-DOS prompt.** LS-DOS shows no prompt character: its cursor, a blinking underscore, waits on the line under *LS-DOS Ready*. Enter on an empty line shows *LS-DOS Ready* again, three lines further down, as on a real Model 4.

Ctrl-C is a TRS-80 key here, so it does not end the program.

The serial console types too, a key at a time: Enter, Esc, Tab and Backspace as they are, and the terminal's arrow keys. Ctrl-F then 1 to 9, a, b or c is F1 to F12 (with S first, shifted: Ctrl-F S a is Shift+F10), and Ctrl-] goes back to MMBasic.

### Joystick, Mouse and Sound

The first USB gamepad is the TRS-80's joystick, the Alpha Products one that most games know. The d-pad or the left stick moves it, and a face button fires. In the menu the d-pad moves about. The numeric keypad is the joystick as well: 8, 2, 4 and 6 the directions, and 0 or 5 the fire button.

The mouse's right button opens the menu, where the left button chooses and the right goes back. The Model 4's mouse driver, for programs that use a mouse, is on sdltrs's utility disk.

Sound through the cassette port, which is how nearly all TRS-80 games make it, comes out of `OPTION AUDIO`'s output, as do the Model 4's sound port and the Orchestra 85 and 90 music boards.

### What Has Been Tried

On a PicoComputer 3: the Models I, III and 4P as they start with no ROM files, and LS-DOS 6.3.1 started on the Model 4P with the free boot ROM, typed at, with its cursor. Everything else is the Colour Maximite 2's emulator as it is, where Level II BASIC, Model III BASIC, LDOS 5.3.1, the menu, the sound, the mouse and a gamepad have been tried; the Tandy ROMs, the disk menu, cassettes and the rest have not yet been tried on the PicoMite.

## The Jupiter Ace

This is pico-jupiter-ace, Blair Leduc's emulator of the Jupiter Ace for the ClockworkPi PicoCalc. The Ace was Jupiter Cantab's computer of 1982, from Richard Altwasser and Steven Vickers, two of the ZX Spectrum's designers. Unlike the other home computers of its day it runs Forth, not BASIC. It has a Z80 at 3.25 MHz, a 32 x 24 character screen whose characters can all be redefined, and a one-bit speaker. The emulator runs it at its own 50 frames a second, with its sound, tapes and snapshots. The Ace's ROM is built in, so it needs nothing else on the card.

### Starting It

```
DRIVE "B:" : CHDIR "/ace"
RUN "ace.app"
```

It has been tried on a PicoComputer 3 at `OPTION RESOLUTION 640x480`. There it shows the Ace's 256 x 192 screen in MODE 5, in the middle of the screen, with a line of the emulator's own above and below it. It runs on the PicoCalc too. It should run as it is on the WebMiteRP2350USB with a buffered panel of at least 320 x 240, but it has not been tried there yet.

On a PicoComputer 3 at 315 MHz it has 83% of its time to spare. `RUN "ace.app", "-stats"` prints its frames a second and its time to spare every 5 seconds.

The Ace starts with a blank screen and its cursor at the bottom. It prints OK only after a line has run: type `2 2 + .` and Enter, and it prints `4  OK`. `VLIST` lists every word it knows. **Jupiter Ace FORTH Programming** by Steven Vickers, the manual that came with the Ace, teaches Forth from the first line, and the Jupiter Ace Archive (www.jupiter-ace.co.uk) has it, with the Ace's programs, books and magazines.

The program calls its folder /ace, and keeps its files there. Started from another folder, as `RUN "B:/ace/ace.app"`, it still uses its own.

### The Keys

The keys type what is printed on them, following `OPTION KEYBOARD`, and the emulator presses the Ace keys that give the same character. The ones that differ:

<!-- widths: 40,60 -->
| On the Ace | On the PicoMite |
|---|---|
| SHIFT | Shift |
| SYMBOL SHIFT | Ctrl, held with a key |
| DELETE | Backspace or Delete |
| The cursor: left, right, up and down | The arrow keys |
| BREAK, which stops a running word | Esc |
| CAPS LOCK | Alt+L |
| GRAPHICS | Alt+G |
| INVERSE VIDEO (on, then off) | Alt+V |
| DELETE LINE | Alt+X |
| The pound sign | ` |
| The copyright sign | Ctrl+I |

These keys are the emulator's own:

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| Alt+M | The menu |
| F1, F3, F4, F5 | The menu's Tapes, Snapshots, Setup and Machine pages, then back to the Ace |
| F10 | The About page |
| Alt+H | A list of these keys |
| F6 | A screenshot, to `B:/ace/shots` |
| Alt+P | Pause: any key carries on |
| Alt+K | Reset the Ace, keeping its memory |
| Ctrl+Alt+End | Back to MMBasic (or Ctrl-] on the serial console) |

Ctrl-C is an Ace key here, SYMBOL SHIFT and C, which types a question mark, so it does not end the program.

On the PicoCalc, F6 to F10 are Shift with F1 to F5, and Ctrl+Alt+End is Ctrl+Alt+Shift+Del. The emulator was written for the PicoCalc's keyboard, so its keys are as pico-jupiter-ace's own firmware has them there.

### The Menu

In the menu the arrows move, Enter chooses, left and right change a value, and Esc goes back a page, or to the Ace from the first page. A page opened with a function key or Alt+H goes back to the Ace when you leave it. The row at the bottom names the first problem the emulator has found, if there is one.

<!-- widths: 30,70 -->
| Entry | What it is for |
|---|---|
| Tapes | Putting a tape in the deck, playing it, rewinding it, taking it out, and starting a blank one |
| Snapshots | Loading an .ace file, and saving and loading the whole machine in four slots |
| Setup | The status line and the perf line, the volume, the game layout of the keys, and fast tape |
| Machine | The 3K, 19K or 51K Ace |
| Reset | Resets the Ace, keeping its memory |
| Save settings | Keeps the settings in force for the next time (see *Settings* below) |
| Exit to MMBasic | Back to MMBasic |
| About | The emulator's version, the processor's clock, the machine and the ROM's SHA-1 |

The line under the Ace's screen, the status line, shows the tape in the deck. The line above it, the perf line, shows the emulator's own figures: how much of the processor the Ace takes, how many times real time it could run, and the sound's underruns. The Setup page turns each on or off; the status line starts on and the perf line off.

### Tapes

Tapes are `.tap` files in `B:/ace/tapes`. `LOAD NAME` loads `NAME.tap`, or failing that the first tape whose first file is called NAME. `SAVE NAME` writes `NAME.tap`, adding to it if it is there. `BLOAD`, `BSAVE` and `VERIFY` work the same way.

To use a tape whose file names do not match the program's, put it in the deck on the Tapes page, which shows each tape's first file. With a tape in the deck, `LOAD` reads it from where it stands, as a cassette would, unless the card has a file of the name asked for, and `SAVE` adds to the end of it. *Rewind* takes it back to the start, and *Eject* goes back to finding files by name. *New tape* makes `TAPE01.tap` (or the next free number) and puts it in the deck, and every `SAVE` adds to it.

**Fast tape** is on unless you turn it off on the Setup page. With it on, a load or save takes a fraction of a second. With it off, the Ace reads and writes the tape's signal, as a real one does, and the emulator runs the Ace as fast as it can while the tape plays, without sound. A few programs load through a loader of their own, and need fast tape off and *Play* on the Tapes page.

If `LOAD` asks for a name that is on no tape, the Ace waits for the tape's signal, as a real one does: Esc, its BREAK, stops it.

### Snapshots and Saved States

The Snapshots page loads `.ace` files from `B:/ace/snaps`, the snapshot format of the Ace's other emulators. A file saved on a 35K Ace loads into the 51K. A file for another machine is refused, and the page names the machine it needs: change it on the Machine page first.

The same page saves the whole machine to one of four slots in `B:/ace/states`, and loads it back. These are the emulator's own files, and load only into the machine that saved them.

### The Machine

The Ace was sold with 1 KB of RAM for programs, and is called the 3K after its total memory. RAM packs made it the 19K and the 51K. The emulator starts as the **19K**, which most programs need. The Machine page changes it: left and right choose, and *Apply and restart* turns the Ace off and on again as the new machine. The program in memory is lost, so save it first. To start as another machine every time, choose *Save settings* afterwards.

### Game Layouts

Ace games read the keyboard themselves, and many move on keys that are awkward to reach. A game layout changes a few keys, and every other key types as before. The Keys row of the Setup page chooses one. Two are built in:

<!-- widths: 16,14,14,14,14,28 -->
| Layout | Left | Up | Down | Right | ] |
|---|---|---|---|---|---|
| CURSOR | 5 | 6 | 7 | 8 | 0 |
| QAOP | O | Q | A | P | SPACE |

CURSOR is for games that move on the keys the Ace's own cursor arrows are on, and QAOP for games that use those letters. Fire is ], away from the arrows.

Further layouts are text files in `B:/ace/keymaps`, one key a line, as pico-jupiter-ace's README describes:

```
# Invaders: move on the arrows, fire on the space bar
name  = INVADERS
left  = Z
right = X
space = M
tapes = invaders, invade2
```

On the left is a key: left, right, up, down, space, enter, backspace, tab, del, esc, or any single character. On the right is an Ace key: A to Z, 0 to 9, SPACE, ENTER, SHIFT or SYMBOL. `name` is what the menu shows, at most 16 characters. The `tapes` line names up to four files, without their `.tap` or `.ace`: putting one of them in the deck, or loading it on the Snapshots page, chooses the layout.

### Settings

The emulator reads `B:/ace/pico-ace.cfg` as it starts, if there is one. Each line sets one thing, and anything the file leaves out keeps its default. This file sets everything to its default:

```
ram       = 19k        # 3k, 19k or 51k
volume    = 8          # 0-8
layout    = standard   # or a layout's name, as the Setup page shows it
boot_tape =            # a tape in tapes, in the deck at the start
perf_line = off        # the emulator's own figures along the top
status    = on         # the tape along the bottom
fast_tape = on         # off: the Ace reads and writes the tape's signal
```

*Save settings* on the menu's first page writes what is in force. It edits the file rather than replacing it, and makes one if there is none. A line that is wrong is skipped, and the menu's bottom row and the About page name the first problem. The PicoCalc's `backlight` setting is ignored.

### The Serial Console

What is typed on the serial console is typed on the Ace too, a character at a time. A few control characters are the emulator's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| Ctrl-^ (RS, 30) | The menu. In the menu, Ctrl-P, Ctrl-N, Ctrl-B and Ctrl-F are the arrows, and Esc goes back |
| Ctrl-_ (US, 31) | Pause |
| Ctrl-\ (FS, 28) | Prints the Ace's screen on the console as text |
| Ctrl-] (GS, 29) | Back to MMBasic |

While a key of the keyboard is held, what it types reaches the serial console as well, and is left out there.

`RUN "ace.app", "-log"` prints the emulator's own log on the serial console: the tapes, the snapshots, the menu and the settings.

### Sound

The Ace's speaker comes through `OPTION AUDIO`'s output, at the volume the Setup page sets. If it says *ace: no sound* as it starts, either no `OPTION AUDIO` is set (the code it gives is -1), or there was no room for its sound in the SRAM heap (-3): restart the board and start it from the command prompt.

### Its Files

<!-- widths: 35,65 -->
| In B:/ace | What it holds |
|---|---|
| ace.app | The emulator |
| tapes | Tapes, `.tap` files |
| snaps | Snapshots, `.ace` files |
| states | The four saved states, `slot1.sav` to `slot4.sav` |
| keymaps | Game layouts, `.map` files |
| shots | Screenshots, `SHOT0001.bmp` onwards: 320 x 320, the PicoCalc's screen |
| pico-ace.cfg | The settings |

The emulator makes tapes, states and shots when it first writes to them. Make snaps and keymaps yourself, for the files you bring.

## The Dragon 32 and Dragon 64

This is XRoar, Ciaran Anscomb's emulator of the Dragon 32 and Dragon 64, the Welsh home computers that Dragon Data made in 1982 and 1983. Each has a Motorola 6809 at 0.89 MHz, the 6847 video chip with its green text screen and its graphics up to 256 x 192, Microsoft's Extended BASIC and a cassette port. The Dragon 64 has 64 KB of memory, with a second BASIC that uses all of it, and a serial port. XRoar emulates them cycle by cycle, with the DragonDOS disk controller, tapes, disks and the Dragon's sound, and the program has a menu for its tapes, disks and settings.

It needs HDMI at `OPTION RESOLUTION 640x480`, as on the PicoComputer 3 and the PicoMiteHDMIUSB or PicoMiteHDMIUSBWEB with its PSRAM. It shows the Dragon's 256 x 192 screen in MODE 5, in the middle of a 320 x 240 picture with the Dragon's own border around it.

XRoar follows every cycle of the Dragon's processor and every line of its video chip, which is more work than the other emulators here, so the CPU speed matters:

<!-- widths: 40,60 -->
| CPU speed | On a PicoComputer 3 |
|---|---|
| 496 MHz: `OPTION RESOLUTION 640,496000` | The Dragon's full speed, every frame drawn, with 29% to 31% of the time to spare. For monitors that do not accept 75 Hz; it leaves the board very little margin. Firmware V8.00.00RC8 or later |
| 472 MHz: `OPTION RESOLUTION 640,472000` | The Dragon's full speed, every frame drawn, with 23% of the time to spare. Firmware V8.00.00RC6 or later |
| 378 MHz: `OPTION RESOLUTION 640,378000` | The Dragon's full speed, every frame drawn, with 4% to 9% to spare |
| 315 MHz, the usual 640x480 | The Dragon's full speed, but only about two frames in three are drawn, so movement is less smooth |

When it falls behind, it leaves out drawing a frame, never two in a row, so that the Dragon keeps its speed and its sound stays smooth. Do not run it at 504 MHz, the fastest 640x480 of V8.00.00RC5: there it stopped with a fault within a minute. V8.00.00RC6 has 472 MHz in its place, and V8.00.00RC8 has 496 MHz as well.

### What You Need

No Dragon ROM comes with the emulator, as they are still copyright: Dragon Data's, with Microsoft's BASIC. It needs these files in `B:/dragon`, beside the program:

<!-- widths: 35,65 -->
| Machine | ROM files |
|---|---|
| Dragon 64 | d64rom1.rom (its 32K BASIC) and d64rom2.rom (its 64K BASIC) |
| Dragon 32 | d32.rom |
| DragonDOS, for disks | ddos10.rom (DragonDOS 1.0). It also takes ddos12a.rom, ddos12.rom, ddos40.rom or ddos15.rom |

If you have a Dragon, its ROMs can be read out with the usual tools, and other Dragon emulators use the same files. If you do not, the Color Computer Archive has copies in its folder for XRoar, which you download and use at your own risk:

`roms.bas`, in the root of the programs zip, fetches these files for you (see *The ROMs and Game Data That Are Not in the Zip*). To do it by hand:

1. From colorcomputerarchive.com/repo/ROMs/XRoar/Dragon/BASIC_OS/ download d64rom1.rom, d64rom2.rom and d32.rom.
2. From colorcomputerarchive.com/repo/ROMs/XRoar/Dragon/DOS/ download ddos10.rom.
3. Copy the four files to the `dragon` folder of the SD card, keeping their names, with a card reader, or to `B:/dragon` with TFTP or ZMODEM.

XRoar also knows the names other Dragon emulators use, such as d64_1.rom and d64_2.rom, so ROMs with those names need not be renamed. Without its BASIC ROM the program says which files it needs, and goes back to MMBasic. Without DragonDOS the Dragon starts as well, with no disk drives.

### Starting It

```
DRIVE "B:" : CHDIR "/dragon"
RUN "dragon.app"
```

Start it from its folder: it looks for the ROMs in the current folder, and finds tapes and disks there. It starts as a Dragon 64 with DragonDOS, at BASIC's OK prompt. `EXEC 48000` restarts a Dragon 64 in its 64K mode.

The words after the comma, all in one string, choose the rest. These are the ones most used. XRoar has many more, which its manual at www.6809.org.uk/xroar describes, and most of them work here too:

<!-- widths: 35,65 -->
| Words | What they do |
|---|---|
| -machine dragon32 | A Dragon 32 in place of the Dragon 64 |
| name | A tape (.cas or .wav), a disk (.vdk, .dsk, .dmk or .jvc), a program (.bin or .hex), a snapshot (.sna) or a cartridge (.rom), loaded as it starts and run |
| -load name | The same, loaded but not run |
| -load-fd0 name to -load-fd3 name | That disk in DragonDOS's drive 1 to 4 |
| -tape-write name.cas | The tape file that CSAVE writes to |
| -no-tape-fast | Tapes load as slowly as from a real cassette |
| -nodos | No DragonDOS |
| -kbd-translate | The keys type what is printed on them (see *The Keys*) |
| -joy-right kjoy0 | The arrow keys are the right joystick, with Left Alt its button |
| -stats | Its speed, the frames drawn and its time to spare, printed on the serial console every 5 seconds |
| -noskip | Every frame drawn, however far behind it is |

So, to start a Dragon 32 and run a tape:

```
RUN "dragon.app", "-machine dragon32 game.cas"
```

### The Menu

**F1**, or Alt+M, opens the menu over the Dragon's picture. The Dragon stops, silent, until it is closed. The arrows move, Enter chooses, left and right change a value, and Esc goes back, or closes the menu from its first page. F1 closes it too.

<!-- widths: 32,68 -->
| Entry | What it is for |
|---|---|
| Run a tape, disk or program | A list of the tapes, disks and programs in `B:/dragon`: the one chosen is loaded and run, as if named after RUN's comma |
| CLOAD tape | The tape that `CLOAD` and `CLOADM` read, from a list of the .cas and .wav files |
| Rewind it, Take it out | That tape back to its start, or out of the cassette player |
| CSAVE tape | The tape that `CSAVE` writes to: a .cas file, to which it adds, or *(a new tape)*, which makes TAPE01.cas (or the next free number), or *(none)* |
| Drive 1 to Drive 4 | The disk in each of DragonDOS's drives, from a list of the .vdk, .dsk, .dmk and .jvc files; *(empty the drive)*; or *(a new blank disk)*, which makes DISK01.vdk (or the next free number) for `DSKINIT` to format |
| Machine | The Dragon 64 or the Dragon 32. Changing it restarts the Dragon as the other machine, if its ROM is in the folder |
| Keys | By place, or as printed (see *The Keys*) |
| Joystick | None, or the arrow keys as the right or the left joystick, with Left Alt its button |
| Reset | The Dragon's reset button |
| Switch off and on | The Dragon started again from cold |
| Exit to MMBasic | Back to MMBasic, with the disks written back |

A tape can be read or written, not both at once: choosing the CSAVE tape as the CLOAD tape, or the other way round, takes it from the other side first, as a real tape comes out of the recorder. The row at the bottom says what has happened, such as *CLOAD reads it*.

### Tapes

A tape named after the comma is run as the Dragon starts: XRoar types CLOAD and RUN, or CLOADM and EXEC, for you. With -load it is only put in the cassette player, and `CLOAD` or `CLOADM` loads it. Tapes load fast unless -no-tape-fast is given.

`CSAVE` writes to the file that -tape-write names, or the menu's CSAVE tape, adding to it. Without either, what CSAVE writes is not kept. The menu's CLOAD tape puts a tape in the cassette player, and rewinds it.

### Disks

DragonDOS's drives 1 to 4 are -load-fd0 to -load-fd3. A disk named alone after the comma goes in drive 1, and XRoar types `BOOT` for you: a disk with no program to start that way answers ?BT ERROR, and `DIR` then lists it. DragonDOS's own commands work as on a real Dragon: `DIR`, `LOAD "name"`, `SAVE "name"`, `RUN "name"` and `DSKINIT` among them.

What the Dragon writes to a disk goes back into its file on the card when you leave the program with Ctrl+Alt+End or Ctrl-]. XRoar keeps the file as it was as name.vdk.bak. A restart of the board loses what was written since the program started.

For a disk of your own, choose *(a new blank disk)* for a drive in the menu, or copy `blank.vdk`, which comes with the program, to a name of your choice. Either is a blank single-sided 40-track disk. Put it in a drive, and `DSKINIT` formats it:

```
RUN "dragon.app", "-load-fd0 mydisk.vdk"
DSKINIT 1
```

### The Keys

The keys are mapped by their place on the keyboard, as XRoar does on a PC: the letters and the numbers are as printed, but some symbols are where the Dragon has them, not where a PC does. With -kbd-translate the keys type what is printed on them instead; XRoar's manual says that this works in BASIC, not in every program.

<!-- widths: 40,60 -->
| On the Dragon | On the PicoMite |
|---|---|
| BREAK | Esc |
| CLEAR | Home |
| The arrows | The arrow keys |
| ENTER | Enter |
| The menu | F1, or Alt+M |
| Leave the program | Ctrl+Alt+End (or Ctrl-] on the serial console) |

The Dragon has no Ctrl key. Ctrl with a key is one of XRoar's own commands, as on a PC, and Ctrl-C does nothing:

<!-- widths: 30,70 -->
| Keys | What they do |
|---|---|
| Ctrl+R | Reset. Shift+Ctrl+R: switch off and on |
| Ctrl+Z | The keys by place, or as printed |
| Ctrl+J | The arrow keys as the right joystick, then the left, then neither |
| Shift+Ctrl+H | Pause, until pressed again |
| Ctrl+Q | Back to MMBasic, with the disks written back |

On the PicoCalc, Ctrl+Alt+End is Ctrl+Alt+Shift+Del.

### The Serial Console

What is typed on the serial console is typed on the Dragon, as XRoar's -type does. This works in BASIC on the Dragon 32 and in the Dragon 64's 32K mode, but not in its 64K mode after `EXEC 48000`: use the keyboard there. A few control characters are the program's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| Ctrl-^ (RS, 30) | The menu. In the menu, Ctrl-P, Ctrl-N, Ctrl-B and Ctrl-F are the arrows, and Enter and Esc as on the keyboard |
| Ctrl-\ (FS, 28) | Prints the Dragon's text screen on the console, or the menu while it is open |
| Ctrl-T (DC4, 20) | Saves the screen as `dragon.bmp` in the program's folder |
| Ctrl-] (GS, 29) | Back to MMBasic, with the disks written back |

XRoar's own messages, such as the ROMs it found, go to the serial console as it starts.

### Sound

The Dragon's sound, from its 6-bit sound output, its single-bit beeper and its cassette, comes through `OPTION AUDIO`'s output. If it says *dragon: no sound* as it starts, either no `OPTION AUDIO` is set (the code it gives is -1), or there was no room for its sound in the SRAM heap (-3): restart the board and start it from the command prompt. Without sound it keeps time by the clock.

### What Has Been Tried

On a PicoComputer 3 at 315, 378 and 472 MHz: the Dragon 64 and Dragon 32 starting with their ROMs and DragonDOS 1.0, BASIC, PMODE 4 graphics, the 64K mode starting, a tape saved with CSAVE and run back from the command line, a blank disk formatted with DSKINIT, a program saved to it, and loaded back from it after leaving the program and starting it again, the messages when a ROM is missing, and every entry of the menu. By hand with a USB keyboard: typing, the menu and the sound. On a PicoCalc, from the serial console: BASIC and PMODE 4 graphics. Not yet tried: XRoar's Ctrl keys, joysticks, the PicoCalc's own keyboard, the WebMiteRP2350USB and 720x576.

## The Acorn Atom

This is Atomulator, Tom Walker's emulator of the Acorn Atom, which David Banks (hoglet67) now looks after. The Atom, of 1980, was Acorn's first home computer, and the BBC Micro followed it. It has a 6502 processor at 1 MHz, a screen of 32 by 16 characters with graphics up to 256 x 192, and a BASIC of its own, small and fast, with a 6502 assembler built in.

The emulator has tapes, two disc drives, and two boards that many Atoms have today: AtoMMC, which gives the Atom an SD card, and the RAM and ROM board that goes with it. On the PicoMite the Atom's SD card is a folder, so a program copied there is a program the Atom can load.

It runs at the Atom's own speed, 59.9 fields a second, with every field drawn:

<!-- widths: 62,38 -->
| Board | Time to spare |
|---|---|
| PicoComputer 3, `OPTION RESOLUTION 640,378000`, at 378 MHz | 59% to 68% |
| PicoCalc, at 436 MHz | 65% to 74% |

### What You Need

The `atom` folder joined the programs zip of V8.00.00RC6 on 16 December 2026. If you downloaded the zip before then, download it again and copy that folder to the root of the SD card, so that the program is `B:/atom/atom.app`.

No Acorn ROM comes with the emulator, as they are still copyright. It needs two files, which you download and use at your own risk. Put them in `B:/atom/roms`, or beside the program:

<!-- widths: 22,78 -->
| ROM file | What it is for |
|---|---|
| ramrom.rom | The Atom's BASIC, its operating system, AtoMMC and the BBC BASIC mode, 128 KB in one file. Needed |
| dosrom.rom | AtomDOS, 4 KB. Only for disc images |

Both are in Atomulator's own repository:

`roms.bas`, in the root of the programs zip, fetches these files for you (see *The ROMs and Game Data That Are Not in the Zip*). To do it by hand:

1. On a PC, download github.com/hoglet67/Atomulator/raw/master/roms/ramrom.rom and github.com/hoglet67/Atomulator/raw/master/roms/dosrom.rom
2. Copy them to the `atom/roms` folder of the SD card, keeping their names, with a card reader, or to `B:/atom/roms` with TFTP or ZMODEM.

An Atom with no such board needs akernel.rom and abasic.rom in place of ramrom.rom, with afloat.rom for its floating point. They are in the same place. They give the tape and disc machine alone.

Without its ROMs the program says which files it needs, and goes back to MMBasic.

### Starting It

```
RUN "B:/atom/atom.app"
```

The Atom says *ACORN ATOM + ATOMMC2*, and is ready at its `>` prompt. Try `PRINT 6*7`, or `PRINT $7`, which beeps.

To load and run a tape as it starts, or to put a disc in drive 0 and list it, name the file after the comma:

```
RUN "B:/atom/atom.app", "chuckie.uef"
```

The words after the comma, all in one string, can also be:

<!-- widths: 22,78 -->
| Words | What they do |
|---|---|
| name | A tape (.uef or .csw) or a disc (.ssd, .dsd, .dsk or .40t). The name must have no spaces in it here. The menu takes any name |
| -disc | Start as the tape and disc machine |
| -bbc | Start in the BBC BASIC mode |
| -real | Tapes play at the Atom's own speed |
| -place | The keys by place (see *The Keys*) |
| -mono | An Atom with no colour board |
| -pad keys | A gamepad is the keyboard's joystick, not AtoMMC's |
| -stats | Its speed and its time to spare, printed on the serial console every 5 seconds |

### The Three Machines

The menu's Machine row chooses which Atom you have. Changing it switches the Atom off and on, so save your program first.

<!-- widths: 28,72 -->
| Machine | What it is |
|---|---|
| SD card, AtoMMC | The one it starts as. `LOAD "NAME"` and `SAVE "NAME"` use the files in `B:/atom/mmc` |
| Tape and disc | The Atom as it was sold. `LOAD "NAME"` reads the cassette, and `*DOS` starts the disc system |
| BBC BASIC | The RAM and ROM board's other mode: a BBC-like operating system with BBC BASIC |

### Programs on the SD Card

The folder `B:/atom/mmc` is the Atom's SD card. File names there must be short: 8 characters, with no extension or one of up to 3. `*CAT` lists them, `*CWD NAME` goes into a folder, and `*CWD ..` comes back out.

There are two kinds of program, and they start differently:

<!-- widths: 30,30,40 -->
| Kind | To start it | If you get it wrong |
|---|---|---|
| Machine code | `*NAME` | |
| BASIC | `LOAD "NAME"`, then `RUN` | `*NAME` gives *ERROR 85*, or does nothing useful |

For a BASIC program use `LOAD "NAME"`, not `*LOAD NAME`. `*LOAD` does not tell BASIC where the program ends, and a program that then assembles machine code writes it over itself and stops with *ERROR 174*. *NOT FOUND* and *ERROR 161* mean there is no file of that name in the folder you are in. A real Atom does the same. Its own manual, *Atomic Theory and Practice*, teaches its BASIC and its assembler from the first line: archive.org/details/atomic_theory_and_practice

`SAVE "NAME"` saves your own program there, ready to be copied off the card on a PC.

### The Atom Software Archive

Almost everything written for the Atom is in the Atom Software Archive, which hoglet67 looks after. It has over a thousand titles, laid out for AtoMMC, with a menu of its own:

1. On a PC, open github.com/hoglet67/AtomSoftwareArchive/releases and download the zip whose name ends with the version and nothing more, such as AtomSoftwareArchive_20250717_1734_V13.01.zip, the one tried here (17 MB).
2. Unzip it into the `atom/mmc` folder of the SD card, so that its MENU file is `B:/atom/mmc/MENU`. It is nearly 6,000 small files, so use a card reader. Or copy the zip itself to the card, and let the unzip program unpack it there, which took 8 minutes on a PicoCalc (see *Archives: zip, unzip, gzip and tar*).
3. Start the Atom, and type `*MENU`

<!-- widths: 24,76 -->
| Key in its menu | What it does |
|---|---|
| A to G | On the first page, chooses a list: commercial programs, modern ones, utilities, or all of them |
| A to M | In a list, starts that program. Enter starts the one under the bar |
| . and , | The next page, and the one before |
| Ctrl and Shift | Move the bar down and up |
| / | Shows its other keys, with a search |

To come back from a program, press BREAK and type `*MENU` again. A few of the programs need hardware this Atom does not have, such as the SID sound chip.

### Tapes

Tapes are .uef files, compressed or not, or .csw files (version 2). Put them in `B:/atom`, or in `B:/atom/tapes`. When you run one, from the menu or after the comma, the Atom is switched to the tape and disc machine, the name of the tape's first file is typed for you, and the program is run when it has loaded.

A tape chosen on the menu's Tape row is only put in the recorder. Type `LOAD "NAME"` and, at *PLAY TAPE*, press the space bar. An Atom needs the name: `LOAD ""` does not mean the next file.

While the Atom reads a tape the emulator runs as fast as it can, with no sound: about 6 times as fast on a PicoComputer 3. `-real`, or Tape speed in the menu, plays tapes at the Atom's own speed. The emulator cannot save on tape: save to the SD card or a disc.

### Discs

Disc images are .ssd, .dsd, .dsk and .40t files, in `B:/atom` or `B:/atom/discs`. They need dosrom.rom and the tape and disc machine. As on a real Atom, the disc system waits to be started:

```
*DOS
*CAT
LOAD "NAME"
RUN
```

When you run a disc from the menu or after the comma, `*DOS` and `*CAT` are typed for you. `SAVE "NAME"` saves on the disc, and `*DRIVE 1` goes to the other drive. The menu makes a new, empty disc of 100 KB, already formatted. What the Atom writes goes into the disc's file within a second. A disc file that is read only is write protected.

### The Menu

**F12**, or Alt+M, opens the menu over the Atom's picture. The Atom stops, silent, until it is closed. The arrows move, Enter chooses, left and right change a value, and Esc goes back, or closes the menu from its first page.

<!-- widths: 32,68 -->
| Entry | What it is for |
|---|---|
| Run a tape or disc | A list of those in `B:/atom`, and in its `tapes` and `discs` folders: the one chosen is run |
| Tape | The tape in the cassette recorder |
| Rewind it, Take it out | That tape back to its start, or out of the recorder |
| Tape speed | Fast, or the Atom's own |
| Drive 0, Drive 1 | The disc in each drive, from a list; none; or a new one, DISC01.dsk (or the next free number) |
| Machine | Which of the three Atoms it is. Changing it switches the Atom off and on |
| Screen | Colour, or mono: an Atom with no colour board |
| Keys | As printed, or by place (see *The Keys*) |
| Gamepad | AtoMMC's joystick, or the keyboard's |
| Press BREAK | The Atom's BREAK key |
| Switch off and on | The Atom started again from cold |
| Exit to MMBasic | Back to MMBasic, with what was written to discs saved |

The settings are not kept: each time it starts they are as the words after the comma have them.

### The Keys

The keys type what is printed on them, in any `OPTION KEYBOARD` layout. Letters are capitals without Shift, as BASIC wants them, and Shift with a letter types it in inverse.

For a game that cares where keys are rather than what is on them, choose *by place* on the menu's Keys row, or start with `-place`: ' is then the Atom's : key, = its @ key, and the key left of 1 its ^ key.

<!-- widths: 30,35,35 -->
| On the Atom | On a USB keyboard | On the PicoCalc |
|---|---|---|
| REPT | Alt, or Tab | Tab, or Alt |
| COPY | End, or Insert | Shift+Del, or Alt+I |
| DELETE | Backspace, or Delete | Backspace, or Del |
| LOCK | Caps Lock | Caps Lock |
| BREAK | F11, or Pause | Ctrl+Shift+F1 |
| ESC, CTRL, SHIFT, RETURN | Esc, Ctrl, Shift, Enter | The same |
| The arrows | The arrow keys | The arrow keys |
| The menu | F12, or Alt+M | Alt+M |
| Leave the program | Ctrl+Alt+End | Ctrl+Alt+Shift+Del |

REPT repeats the key held with it, and many games fire with it. Acornsoft's Space Invaders, for one, moves with Ctrl and Shift and fires with REPT.

Ctrl-C is a key of the Atom here, so it does not end the program.

### The Assembler

Atom BASIC assembles 6502 code written between `[` and `]` in a program. This one prints a message. It is assembled twice, as its first line uses the label LL3 before it is reached:

```
10 DIM LL(3);FOR I=0 TO 3;LL(I)=#FFFF;NEXT
20 FOR N=1 TO 2;DIM P(-1);IF N=1 PRINT $21
30 [
40 :LL0 LDX @0
50 :LL1 LDA LL3,X;BEQ LL2
60 JSR #FFF4;INX;BNE LL1
70 :LL2 RTS
80 :LL3
90 ]
100 PRINT $6;NEXT N
110 $LL3="ASSEMBLED";?(LL3+9)=0
120 LINK LL0;PRINT'
130 END
```

`@` marks a number, where other assemblers have `#`, and `#` marks hexadecimal, where BBC BASIC has `&`. `PRINT $21` turns the listing off and `PRINT $6` turns it on again.

### A Gamepad

The first USB gamepad is the joystick of AtoMMC, for the programs that read one. The menu's Gamepad row, or `-pad keys`, makes it the joystick that some programs read on the keyboard instead.

### The Serial Console

What is typed on the serial console is typed on the Atom, with small letters as capitals. Long text typed or pasted there goes in faster than the Atom's own speed, and each line waits until the Atom is ready for it. A few control characters are the program's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| Ctrl-^ (RS, 30) | The menu. In the menu, the arrows or Ctrl-P, Ctrl-N, Ctrl-B and Ctrl-F move, and Enter and Esc as on the keyboard |
| Ctrl-_ (US, 31) | BREAK |
| Ctrl-\ (FS, 28) | Prints the text on the Atom's screen on the console, or the menu while it is open |
| Ctrl-T (DC4, 20) | Saves the screen as atom00.png, atom01.png and so on in the program's folder |
| Ctrl-] (GS, 29) | Back to MMBasic, with what was written to discs saved |

### Sound

The Atom's sound is its loudspeaker's, which programs click on and off, and it comes through `OPTION AUDIO`'s output. Some games have none. If it says *atom: no sound* on the serial console as it starts, either no `OPTION AUDIO` is set (the code it gives is -1), or there was no room for its sound in the SRAM heap (-3): restart the board and start it from the command prompt.

### What It Does Not Do

- It does not save on tape.
- It has no SID sound chip, which some recent Atom programs use.
- The border round the picture is always black. A real Atom's is green or buff in its graphics modes.
- It has no printer.

### What Has Been Tried

On a PicoComputer 3 version 3.4 and a PicoCalc, with V8.00.00RC6: every display mode in both sets of colours, compared pixel for pixel with a drawing made from the rules of the Atom's video chip; the assembler; tapes, with compressed and .csw ones; a new disc, written and read back; the menu; and Space Invaders and Galaxian. On the PicoCalc also its keyboard and its sound by hand, Snapper, Pinball, the Software Archive's menu and the BBC BASIC mode. On a Colour Maximite 2 the same program passed Klaus Dormann's test of the 6502's instructions. Not yet tried: a USB keyboard, gamepads, 720x576, the PicoMiteHDMIUSB and the WebMiteRP2350USB.

## The Acorn Electron

This is esp32electron, Robert Lucencic's emulator of the Acorn Electron, the smaller brother of the BBC Micro that Acorn made in 1983. The Electron has a 6502 processor, 32 KB of memory, BBC BASIC II in ROM, and one custom chip, the ULA, for its display, sound, cassette and keyboard. It has the BBC Micro's display modes 0 to 6, up to 640 x 256 in 2 colours and 160 x 256 in 16, but not the teletext mode 7. The emulator follows the ULA's timing, with the waits it makes the processor take in modes 0 to 3, and its author has matched its BASIC speed to two real Electrons in every mode. It has tapes, the Acorn Plus 1 with its cartridges and joystick port, Acorn's ADFS discs of the Plus 3, and ACP's DFS discs, and the program has a menu for them.

It runs at the Electron's full speed, 50 fields a second, with every field drawn, at any of the PicoComputer 3's usual settings:

<!-- widths: 46,27,27 -->
| Setting | Time to spare | A tape loads |
|---|---|---|
| `OPTION RESOLUTION 640x480`, at 315 MHz | 51% to 55% | 3 times as fast |
| `OPTION RESOLUTION 640,378000`, at 378 MHz | 55% to 58% | 3.6 times as fast |
| `OPTION RESOLUTION 720x576`, at 404 MHz | 58% to 60% | 3.8 times as fast |

At 640x480 the Electron's 256 lines are spread over the screen's 480, so some are shown twice and some once. At 720x576 each is shown twice, and letters look more even.

### What You Need

No Electron ROM comes with the emulator, as they are still copyright: Acorn's, and ACP's for its DFS. It needs the first two of these files in `B:/electron`, beside the program. The others are each for what the table says:

<!-- widths: 25,75 -->
| ROM file | What it is for |
|---|---|
| os | The Electron's operating system, 16 KB. It can also be named os.rom |
| basic.rom | BBC BASIC II, 16 KB |
| adfs.rom | Acorn's ADFS, 16 KB, for ADFS discs (.adf, .adl, .adm, .ads) |
| dfs.rom | ACP's Advanced Electron DFS, 16 KB, for DFS discs (.ssd, .dsd). It can also be named acpdfs.rom |
| plus1.rom | The Plus 1's own ROM, 4 KB, for its joystick port |

`os_basic.ic2`, a single 32 KB file with BASIC and the operating system, as other emulators have it, does in place of os and basic.rom.

`roms.bas`, in the root of the programs zip, fetches them all for you (see *The ROMs and Game Data That Are Not in the Zip*).

If you have an Electron, its ROMs can be read out with the usual tools. If you do not, the Elkulator emulator's version 1.0 for Linux has all five in it, which you download and use at your own risk:

1. Download elkulator.acornelectron.co.uk/ElkulatorV1.0Linux.tar.gz, and unpack it on a PC. Windows 11 opens it like a folder, and 7-Zip opens it on any Windows.
2. From its `roms` folder copy os, basic.rom, adfs.rom, dfs.rom and plus1.rom to the `electron` folder of the SD card, keeping their names, with a card reader, or to `B:/electron` with TFTP or ZMODEM.
3. Its `discs` folder has WelcomeDisc.adf, Acorn's introduction to the Electron. Copy it there too, as a first disc to try.

Without os and basic.rom the program says which files it needs, and goes back to MMBasic.

### Starting It

```
RUN "B:/electron/electron.app"
```

It looks for its ROMs, tapes and discs in its own folder, so you can start it from any folder. It starts at BASIC's `>` prompt. To run a tape, a disc or a cartridge as it starts, name it after the comma:

```
RUN "B:/electron/electron.app", "WelcomeDisc.adf"
```

The words after the comma, all in one string, can also be:

<!-- widths: 25,75 -->
| Words | What they do |
|---|---|
| name | A tape (.uef), a disc (.ssd, .dsd, .adf, .adl, .adm or .ads) or a cartridge (.rom or .bin), run as the Electron starts |
| -adfs | Start with Acorn's ADFS fitted |
| -dfs | Start with ACP's DFS fitted |
| -real | Tapes play at the Electron's own speed |
| -place | The keys by place (see *The Keys*) |
| -pad cursor | A gamepad is the cursor keys, not Z X : / |
| -pad plus1 | A gamepad is the Plus 1's joystick |
| -stats | Its speed and its time to spare, printed on the serial console every 5 seconds |

### The Menu

**F12**, or Alt+M, opens the menu over the Electron's picture. The Electron stops, silent, until it is closed. The arrows move, Enter chooses, left and right change a value, and Esc goes back, or closes the menu from its first page. F12 closes it too.

<!-- widths: 32,68 -->
| Entry | What it is for |
|---|---|
| Run a tape, disc or cartridge | A list of those in `B:/electron`: the one chosen is run, as if named after RUN's comma |
| Tape | The tape in the cassette recorder, from a list of the .uef files |
| Rewind it, Take it out | That tape back to its start, or out of the recorder |
| A new tape, to record on | Makes TAPE01.rec.uef (or the next free number) and puts it in the recorder, for `SAVE` |
| Tape speed | Fast, or the Electron's own |
| Drive 0, Drive 1 | The disc in each drive, from a list; *(empty the drive)*; or a new ADFS or DFS disc, DISC01.adl or DISC01.ssd (or the next free number), already formatted |
| Disc system | None, Acorn ADFS or ACP DFS. Changing it switches the Electron off and on |
| Cartridge 1, Cartridge 2 | The cartridge in each of the Plus 1's sockets, from a list of the .rom and .bin files. Changing one switches the Electron off and on |
| Keys | As printed, or by place (see *The Keys*) |
| Gamepad | Z X : / and RETURN, the cursor keys, or the Plus 1's joystick |
| Press BREAK | The Electron's BREAK key |
| Switch off and on | The Electron started again from cold |
| Exit to MMBasic | Back to MMBasic, with what was written to tapes and discs saved |

The row at the bottom says what has happened, such as *SAVE records on TAPE01.rec.uef*.

### Tapes

Tapes are .uef files, as the Electron archives on the internet have them, compressed or not. A tape that is run starts on an Electron with no disc system, as that gives a program the most memory, and the program types `CHAIN ""` for you, or `*RUN` if the tape starts with machine code. A tape chosen on the menu's Tape row is only put in the recorder: `LOAD "name"`, `CHAIN "name"` and `*CAT` read it.

While the Electron reads a tape the emulator runs as fast as it can, with no sound, and goes back to the Electron's speed when the tape stops. The program on the tape cannot tell the difference. `-real`, or Tape speed in the menu, plays tapes at the Electron's own speed.

To save on tape, choose *A new tape, to record on*, close the menu, type `SAVE "name"` and press Enter at *RECORD then RETURN*. Only tapes the program made, whose names end in .rec.uef, can be recorded on: what is saved goes after what is there, and nothing on them is lost. What is recorded is written to the card about a second after the recording ends.

### Discs

A disc that is run has its disc system fitted, and is started as SHIFT and BREAK start one: a disc with no !BOOT file just leaves you at the `>` prompt, where `*CAT` lists it. A disc chosen for a drive in the menu fits its disc system too, if another is fitted, or none, which switches the Electron off and on: a program in its memory is lost.

<!-- widths: 22,39,39 -->
| | Acorn ADFS | ACP DFS |
|---|---|---|
| Disc files | .adf, .adl, .adm, .ads | .ssd, .dsd |
| A new disc | 640 KB, with folders | 200 KB |
| Start with | `*MOUNT`, then `*CAT` | `*CAT` |

With ADFS, type `*MOUNT` before the first `SAVE` on a disc, or it says *No directory*, as a real Electron does.

What the Electron writes to a disc goes into its file about a second after it stops writing, and as you leave the program. Keep discs you write to on the SD card: on the A: drive each save stops the Electron for a few seconds, as the whole file is rewritten. A disc file that is read only is write protected.

Discs for the BBC Micro are .ssd and .dsd files too, and BASIC programs on them often run, but many BBC games use hardware that the Electron does not have. Run those with *The BBC Micro*.

### The Keys

The keys type what is printed on them, in any `OPTION KEYBOARD` layout. The Electron starts with CAPS LK on, so letters are capitals, as BASIC wants them, and Shift with a letter types a small one, the other way round from a PC.

Games care about where keys are, not what is on them. Many use Z and X for left and right, and : and / for up and down, beside each other on the Electron. For these choose *by place* on the menu's Keys row, or start with `-place`: each key is then the Electron's key in the same place, so : is the key to the right of ; whatever is printed on it.

<!-- widths: 35,65 -->
| On the Electron | On the PicoMite |
|---|---|
| CAPS LK / FUNC | Tab, held with another key for FUNC: Tab+P and the other letters type a BASIC word |
| CAPS LK (SHIFT with that key) | Caps Lock |
| f1 to f9, and f0 | F1 to F9, and F10 |
| COPY | End, or Insert |
| DELETE | Backspace, or Delete |
| ESCAPE | Esc |
| BREAK | F11, or Pause. Shift with it starts the disc in drive 0, and Ctrl with it is a hard reset |
| CTRL, SHIFT, RETURN, the cursor keys | Ctrl, Shift, Enter, the arrows |
| The menu | F12, or Alt+M |
| Leave the program | Ctrl+Alt+End (or Ctrl-] on the serial console) |

On the PicoCalc, Ctrl+Alt+End is Ctrl+Alt+Shift+Del, the menu is Alt+M, and BREAK is in the menu.

### A Gamepad

The first USB gamepad presses the keys most games use: its directions are Z, X, : and /, buttons A, B and Start are RETURN, and X, Y and Select are SPACE. The menu's Gamepad row, or `-pad cursor`, makes the directions the cursor keys.

With *Plus 1 stick*, or `-pad plus1`, it is the joystick in the Plus 1's port, for the games that use one and for BASIC's `ADVAL(1)` and `ADVAL(2)`. This needs plus1.rom.

### The Serial Console

What is typed on the serial console is typed on the Electron, ten characters a second. A few control characters are the program's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| Ctrl-^ (RS, 30) | The menu. In the menu, the arrows or Ctrl-P, Ctrl-N, Ctrl-B and Ctrl-F move, and Enter and Esc as on the keyboard |
| Ctrl-_ (US, 31) | BREAK |
| Ctrl-\ (FS, 28) | Prints the text on the Electron's screen on the console, or the menu while it is open |
| Ctrl-T (DC4, 20) | Saves the screen as `electron.bmp` in the program's folder |
| Ctrl-] (GS, 29) | Back to MMBasic, with what was written to tapes and discs saved |

### Sound

The Electron's sound comes through `OPTION AUDIO`'s output. If it says *electron: no sound* on the serial console as it starts, either no `OPTION AUDIO` is set (the code it gives is -1), or there was no room for its sound in the SRAM heap (-3): restart the board and start it from the command prompt.

### What Has Been Tried

On a PicoComputer 3 version 3.4 with V8.00.00RC5, at 315 and 378 MHz and at 720x576: BASIC, the Welcome disc, a tape loaded and run, and a program saved on a new DFS disc and loaded back after starting the emulator again. The other parts were tried with the same source built for a PC: every display mode, recording on a tape, a new ADFS disc, a cartridge, the keys of a UK keyboard, a gamepad and the Plus 1's joystick. On a PicoCalc, from the serial console: BASIC and the Welcome disc, with 60% of its time to spare. Not yet tried: a keyboard, a gamepad and the sound by hand, games, the PicoMiteHDMIUSB and the WebMiteRP2350USB.

## The MSX

This is esp32msx, Robert Lucencic's emulator of the MSX and the MSX2, the home computers that Sony, Philips, Panasonic, Toshiba and many others made to one standard from 1983. It has the Z80, the video chips of both machines with all their screens, the PSG sound chip, Konami's SCC in the cartridges that have one, two floppy disk drives, a hard disk, and cartridges of the common kinds. The Colour Maximite 2 has the same emulator.

A free BIOS, C-BIOS, is built in, so MSX cartridge games run with nothing else on the card. MSX BASIC and most disks need an MSX's own BIOS, which you provide.

It runs at the MSX's own speed, 59.9 frames a second, with every frame that changes drawn. In the games it has been tried with, a PicoComputer 3 has from 30% to two thirds of its time to spare at 315 MHz, the usual 640x480, and more at 378 MHz or at 720x576.

### Starting It

Put the cartridges (.rom files) and disks (.dsk files) in `B:/msx` with the program, and name one to start with it:

```
RUN "B:/msx/msx.app", "game.rom"
```

It looks for them, and for an MSX's BIOS, in its own folder, so you can start it from any folder. With nothing after the name it starts with no cartridge, and you choose one from the menu. The words after the comma, all in one string, can also be:

<!-- widths: 25,75 -->
| Words | What they do |
|---|---|
| name.rom | That cartridge. Its kind is found from the program in it |
| name.dsk | That disk in drive A, and a second one in drive B |
| -msx1, -msx2 | The machine. Without either it is an MSX2 |
| -50, -60 | 50 Hz or 60 Hz video, in place of the BIOS's own |
| -joy | The arrow keys are joystick 1 (as F11) |
| -nodisk | No disk drives, which leaves an MSX with more memory for BASIC |
| -hd name | A hard disk image (needs nextor.rom) |
| -cbios | The built-in C-BIOS, even if your own BIOS is there |
| -stats | Its speed and its time to spare, printed on the serial console every 5 seconds |

Many games are free to download from their authors. www.msxdev.org has the entries of the MSXdev competitions, which are a good place to begin.

### Your Own BIOS

With C-BIOS there is no MSX BASIC. For BASIC, and for nearly all disks, copy an MSX's own ROMs to `B:/msx`, with these names:

<!-- widths: 30,70 -->
| File | What it is |
|---|---|
| msx.rom | An MSX's BIOS and BASIC, 32 KB |
| msx2.rom, msx2ext.rom | An MSX2's BIOS and BASIC, 32 KB, and its extension ROM, 16 KB. Both are needed |
| disk.rom | A disk drive's ROM, 16 KB, for an interface of the kind Philips and Sony made |
| nextor.rom | Nextor for the Sunrise IDE, 128 KB, for a hard disk. Nextor is free, at github.com/Konamiman/Nextor |

They are still copyright, and none comes with the emulator. `roms.bas`, in the root of the programs zip, fetches the first four for you, from the repository of the fMSX emulator (see *The ROMs and Game Data That Are Not in the Zip*).

If you have an MSX, its ROMs can be read out with the usual tools, and other MSX emulators use the same files. If you do not, the MSX archive at download.file-hunter.com has them by maker, under *System ROMs*, *machines*, which you download, with a web browser, and use at your own risk. These, from its `philips` folder, are of the kinds that the emulator takes, but they have not been tried here:

<!-- widths: 50,50 -->
| From the site | Name in B:/msx |
|---|---|
| vg8020_basic-bios1.rom | msx.rom |
| nms8250_basic-bios2.rom | msx2.rom |
| nms8250_msx2sub.rom | msx2ext.rom |
| nms8250_disk.rom | disk.rom |

The emulator uses the MSX2's if they are there, otherwise the MSX's, otherwise C-BIOS as an MSX2. What an MSX does as it starts, its keyboard layout and 50 or 60 Hz, is the BIOS's.

### Other Versions of C-BIOS

The C-BIOS built in is version 0.34, for a US MSX at 60 Hz. Versions for European, Japanese and Brazilian machines, of the older C-BIOS 0.29, are free to download from the same archive, under *System ROMs*, *machines*, *cbios*. They go in `B:/msx` under the same names as an MSX's own:

<!-- widths: 50,50 -->
| From the site | Name in B:/msx |
|---|---|
| cbios_main_msx1_eu.rom (or _jp, _br) | msx.rom |
| cbios_main_msx2_eu.rom (or _jp, _br) | msx2.rom |
| cbios_sub.rom | msx2ext.rom, which goes with msx2.rom |

The European ones run at 50 Hz, as European games expect. These too start cartridges only: they have no MSX BASIC, and cbios_basic.rom from the same place is an unfinished experiment, not a BASIC you can use. Leave cbios_disk.rom out as well. With the files in place, -cbios starts the built-in one.

### Disks with C-BIOS

The built-in C-BIOS has a disk ROM of its own that starts MSX-DOS 1 disks. With no cartridge and no disk it first asks *Enter date (M-D-Y):*. Press Enter to go on, or start with -nodisk. A disk whose program is in BASIC makes it start again and again: that disk needs your own BIOS.

### The Menu

**F12** opens the menu over the MSX's picture. The MSX stops, silent, until it is closed. The arrows move, Enter chooses, left and right change a value, and Esc goes back, or closes the menu from its first page. F12 closes it too.

<!-- widths: 28,72 -->
| Entry | What it is for |
|---|---|
| Cartridge | A list of the .rom files. The one chosen goes in, and the MSX starts again with it |
| Drive A, Drive B | A list of the .dsk files; *(empty the drive)*; or *(a new blank disk)*, which makes DISK01.dsk (or the next free number), 720 KB and ready to use |
| Machine | The MSX2 or the MSX. Changing it starts the other one |
| Video | The BIOS's own, 50 Hz or 60 Hz |
| Arrow keys | The cursor keys, or joystick 1 |
| Reset | The MSX started again |
| Exit to MMBasic | Back to MMBasic |

In the lists, the names in < > are folders, and <..> goes back up.

What an MSX program writes to a disk goes into its file a few seconds after it has finished, and when you open the menu or leave. Keep the disks on the SD card: on the A: drive writing one back stops the MSX for a moment.

### The Keys

The keys type what is printed on them, in any `OPTION KEYBOARD` layout. The MSX's own keys:

<!-- widths: 35,65 -->
| On the MSX | On the PicoMite |
|---|---|
| F1 to F5 | F1 to F5. F6 to F10 are F6 to F10 |
| STOP | End, or Pause. CTRL+STOP, which stops a BASIC program, is Ctrl with it |
| SELECT | Page Up |
| CLS/HOME, INS, DEL | Home, Insert, Delete |
| BS | Backspace |
| CAPS | Caps Lock |
| GRAPH | The left Alt |
| CODE | The right Alt |
| The arrows | The arrow keys |
| The menu | F12 |
| Leave the program | Ctrl+Alt+End (or Ctrl-] on the serial console) |

F11 makes the arrow keys joystick 1, with the space bar and the left Alt its two buttons, and F11 again makes them the cursor keys.

### Joysticks

The first two USB gamepads are the MSX's joysticks 1 and 2. The d-pad or the left stick moves, A and B (circle and cross) are the first button, X and Y (triangle and square) the second. Start is the space bar, which starts most games, and Select is Esc.

### The Screen

Each of the MSX2's 512 colours is shown as it is, and a program can change its colours up to 14 times down the screen. SCREEN 6, SCREEN 7 and SCREEN 0 at WIDTH 80 are shown in MODE 3, which has 16 colours at once: the MSX has no more in them, but if a program changes one part of the way down the screen, the whole screen shows its last one.

### The Serial Console

What is typed on the serial console is typed on the MSX. A few control characters are the program's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| Ctrl-C | CTRL+STOP |
| Ctrl-^ (RS, 30) | The menu. In the menu, the arrows or Ctrl-P, Ctrl-N, Ctrl-B and Ctrl-F move, and Enter and Esc are as on the keyboard |
| Ctrl-\ (FS, 28) | Prints the MSX's text screen on the console, or the menu while it is open |
| Ctrl-T (DC4, 20) | Saves the screen as `msx.bmp` in the program's folder |
| Ctrl-] (GS, 29) | Back to MMBasic, with the disks written back |

### What Is Not There

Cassettes, the MSX2+ and the turbo R, and the FM music of MSX-MUSIC cartridges: a game with FM music plays its PSG sounds alone.

### What Has Been Tried

On a PicoComputer 3 version 3.4 with V8.00.00RC5, at 315 and 378 MHz and at 720x576, with C-BIOS: the games Tales of Popolon and The Menace from Triton, the MSX2 game Lilly's Saga on its 1.2 MB MegaROM cartridge, and the MSX2's screens from SCREEN 5 to SCREEN 8 and 80 columns. The same source, built for a PC, was tried with the keys of a UK keyboard, the menu, a new blank disk and the American and European versions of C-BIOS 0.29 as the user's own BIOS, and its pictures were compared with those of the original emulator's own drawing, and were the same. On a PicoCalc, from the serial console: Lilly's Saga, with 60% of its time to spare. Not yet tried: an MSX maker's own BIOS with its BASIC and disks, a USB keyboard and gamepads by hand, cartridges with the SCC, a hard disk, the PicoMiteHDMIUSB and the WebMiteRP2350USB.

## The Amiga Player

This plays your own Amiga 500 game disks on the PicoComputer 3: a PAL Amiga with 1 MB of memory (512 KB of chip RAM and 512 KB of slow RAM), its picture, its sound, and a USB mouse, keyboard and gamepads. It reads .ipf files, which hold a disk as it was sold, copy protection included, and .adf files.

It is made from pico-amiga, drewpo28's Amiga for the RP2350, with Karl Stenerud's Musashi 68000. pico-amiga asks for 504 MHz. The player has its own code for the picture and keeps the busiest parts in the processor's own memory, so that most games run at full speed at 378 MHz.

### What You Need

- **A PicoComputer 3 at 378 MHz.** Type `OPTION RESOLUTION 640,378000` once: the board restarts and keeps the setting. The screen is then 640x480 at 75 Hz, so your monitor must accept that.
- **Firmware V8.00.00RC8 or later.** The player has not been tried with earlier firmware, nor on the other builds in this guide.
- **A Kickstart ROM of your own**, the Amiga's operating system. Use Kickstart 1.3, the Amiga 500's, a file of 256 KB. It is still copyright, so it is not in the zip, and roms.bas does not fetch it.
- **Your disks**, as .ipf or .adf files.
- **A mouse, a gamepad or both**, as the game needs. The mouse is the Amiga's own, and a gamepad is a joystick. The arrow keys can stand in for the joystick (`-joy`, below).

If you do not have a Kickstart, Amiga Forever from Cloanto (www.amigaforever.com) is the legal way to get one, and it comes with games too. Install it on a Windows PC, and its files are in `C:\Users\Public\Documents\Amiga Files`:

- **The Kickstart** is `Shared\rom\amiga-os-130.rom`. Keep its name: the player looks for it. It takes `kick13.rom` as well.
- **The games** are in `Titles\Games`, one .rp9 file each. An .rp9 file is a zip file: rename it to end .zip, or open it with 7-Zip, and take out the .adf files. Leave the titles for the Amiga 1200 or 4000, and those with a .hdf file, as they will not run.

Dream17 (dream17.abime.net), a site about Team17's Amiga games, has many of those games to download as .ipf files.

### Setting It Up

1. Copy the folder `amigaplay` from the programs zip to the root of the SD card.
2. Copy your Kickstart into it, as `amiga-os-130.rom` or `kick13.rom`.
3. Copy your .ipf and .adf files into it. If yours came in .zip files, take them out first: the player does not look inside a .zip, or in other folders.

The folder is not called amiga because the Colour Maximite 2's programs have a folder of that name, with an amiga.app that a PicoMite cannot run.

### Starting It

```
DRIVE "B:" : CHDIR "/amigaplay"
RUN "amiga.app"
```

The disks in the folder are listed. Choose one with the arrow keys, or a gamepad, and press Enter, or the gamepad's fire. The Amiga starts with that disk in its drive.

To start a game straight away, name its disks after the comma, all in one string, the first one first:

```
RUN "amiga.app", "lemm1.ipf lemm2.ipf"
```

A name with spaces in it needs double quotes round it, which are `CHR$(34)` in MMBasic. It is easier to give the file a short name.

With firmware V8.00.00RC8 the firmware's own messages, such as the one when you plug in a USB device, are drawn over the game. From V8.00.00RC9 they go to the serial console only. To keep them off the screen with V8.00.00RC8, start the player like this:

```
OPTION CONSOLE SERIAL : RUN "amiga.app" : OPTION CONSOLE BOTH
```

These words can go in the string too, after the disks:

<!-- widths: 25,75 -->
| Words | What they do |
|---|---|
| -df1 name | A second drive, with that disk in it |
| -joy | The arrow keys and the right Ctrl key are the joystick, for when you have no gamepad |
| -kick name | Another Kickstart |
| -nosound | No sound |
| -wp | Every disk write-protected, so that nothing is written to the card |
| -slowdisk | The disk read at a real drive's speed. Without it, it is read four times as fast |
| -stats | The time a frame takes, printed on the serial console every 5 seconds |

### Changing Disks

When a game asks for its next disk, press F11, choose the disk and press Enter. The Amiga stops while the list is up, and sees the disk change when it closes. The list starts at the disk after the one in the drive, which is usually the one you want.

Change the disk only when the game asks for it. Lemmings, for one, stops with a striped screen if its disk goes while it is still reading, as it does on an Amiga.

**With two drives there may be nothing to change.** Lemmings and F17 Challenge look for their second disk in a second drive, and then never ask for it:

```
RUN "amiga.app", "lemm1.ipf -df1 lemm2.ipf"
```

In the list:

<!-- widths: 35,65 -->
| Key | What it does |
|---|---|
| Up, Down, Page Up, Page Down, Home, End | Move through the list |
| Enter, or a gamepad's fire | Changes to that disk |
| B | Starts the Amiga again with that disk, to change to another game |
| 2 | Puts that disk in the second drive |
| Esc, F11 | Back to the game as it was |
| F12 | Back to MMBasic |

### The Keys

The keys are taken by their place on the keyboard, as on an Amiga's. These are different:

<!-- widths: 35,65 -->
| Key | What it does |
|---|---|
| F11 | The list of disks |
| F12, or Ctrl+Alt+End | Back to MMBasic |
| Ctrl+Alt+Del | Resets the Amiga, which starts again from the disk in the drive |
| Left Windows | The left Amiga key |
| Right Windows, Menu | The right Amiga key |
| Insert | HELP |

Ctrl-C is the Amiga's, and does not end the player.

### The Mouse and Joysticks

A USB mouse is the Amiga's mouse. The first USB gamepad is the joystick in port 2, where nearly all games look for it, and a second one is the joystick in port 1. The d-pad or the left stick steers, and any of the four face buttons is fire: an Amiga's joystick has one.

With `-joy` the arrow keys steer and the right Ctrl key is fire. A gamepad is then the joystick in port 1.

Games differ in which they use and in how they start. A game that seems to do nothing may be waiting for a key or the other one. In Arkanoid F1 starts a game, the mouse moves the bat and the space bar pauses. In Test Drive hold fire and push up for first gear. In F17 Challenge fire is the accelerator.

### Saved Games

What a game writes to an .adf disk goes into its file on the card, so its saved positions and high scores last. Keep a copy of the file if you want the disk as it came, or use `-wp`.

An .ipf disk is always write-protected. A game on one plays, but cannot save to it.

### The Picture and the Speed

The picture is MODE 5, 320x240, with one dot for each of the Amiga's low resolution dots, and up to 256 colours at once, more than most games show. A high resolution screen, such as Workbench's, shows every other dot. A PAL picture can have 256 lines: one that uses them all loses eight at the top and eight at the bottom.

The Amiga runs at its own 50 frames a second whatever the monitor's rate. If a frame takes too long to work out, the next one is not drawn, so the game and its music keep their speed. Of the games below, only F17 Challenge needs that, in a race.

### The Serial Console

Letters, digits, Enter, Esc and the space bar typed on the serial console are typed on the Amiga. These are the player's own:

<!-- widths: 35,65 -->
| Character | What it does |
|---|---|
| The arrows, Tab, ` | Move the mouse, and press its left and right buttons. With `-joy`, they push the joystick, press fire, and hold fire down until pressed again |
| Ctrl-D | The list of disks |
| Ctrl-N | The next disk of those named when it was started |
| Ctrl-P | Saves the screen as `picture.bmp` in the folder |
| Ctrl-] | Back to MMBasic |

### What Is Not There

NTSC Amigas, the later Amigas (the A1200 and A4000) and their games, hard disks, and making a blank disk.

### What Has Been Tried

On a PicoComputer 3 at 378 MHz with V8.00.00RC8:

- **Played by hand, from .ipf files,** with a USB mouse, keyboard and gamepad: Lemmings, Lotus Turbo Challenge 2, Turrican, Superfrog, Bubble Bobble, Arkanoid, Test Drive and F17 Challenge. All but F17 Challenge draw every frame, or nearly every one.
- **Started, from the .adf files of Amiga Forever,** and left to run for a minute or less: Blasteroids, Datastorm, Exile, Pac-Mania, Toobin and Zoom! All ran at full speed.
- **On a PC,** with the same emulation: Statix, X-Balls, Kid Pool and Mega Motion run. Satan stops at its menu, and Tie Break shows only a black screen.
- **Writing to a disk:** a test disk that writes to itself, whose .adf file then had what was written in the right place. With `-wp` the file was unchanged. No game has yet been seen to save to its .adf.

Not yet tried: .ipf files made with the newer SPS encoder, and disks with weak bits, a rarer kind of protection.

## CP/M

CP/M 2.2, the operating system of most 8-bit business computers of the late 1970s and early 1980s, with thousands of programs written for it: WordStar, dBase II, SuperCalc, Turbo Pascal, Microsoft BASIC, assemblers, compilers and the Infocom games among them. The PicoMite runs it with RunCPM, which emulates a Z80 processor and gives CP/M's programs what they ask of the system. The screen is an 80 x 24 terminal. It is the Colour Maximite 2's CP/M, built for the PicoMite.

RunCPM's disks are folders on the SD card, not disk images: a CP/M program is a .COM file copied into a folder with a card reader, and a file a CP/M program writes can be read on a PC.

### Installing It

Copy the `cpm` folder to the root of the SD card, so that the program is `B:/cpm/cpm.app`. The folder `B:/cpm/A/0` inside it is drive A, with CP/M's own tools and a set of other programs (see below).

### Starting It

```
RUN "B:/cpm/cpm.app"
```

On the PicoComputer 3, the PicoMiteHDMIUSB and the PicoMiteHDMIUSBWEB it needs `OPTION RESOLUTION 640x480`, as at 720x576 the SRAM heap is too small for it (see *What the Programs Use*). It works in its own folder wherever it is started from. The screen clears and CP/M's prompt appears:

```
A0>
```

The prompt is the drive, A, and the user number, 0. Type a program's name, without .COM, to run it:

```
A0>MBASIC
```

### Drives and Users

The folders beside `cpm.app` are the drives: `B:/cpm/A` is drive A, `B:/cpm/B` is drive B, and so on up to P. Each drive has a folder for each user number in use, 0 to 9 and A to F for users 10 to 15: `B:/cpm/A/0` is drive A, user 0. To make drive B, make the folders `B:/cpm/B` and `B:/cpm/B/0` (FORMAT B: does it from CP/M).

Programs and files go into those folders. CP/M's names are 8 letters and a 3-letter extension, in capitals: give files names of that kind on the card. Files written by CP/M show on the card at once, as they are written out every half second and whenever CP/M waits for a key.

A drive is shown as an 8 MB disk with room for 1024 files, whatever the card holds.

### The CCP's Commands

The command line (the CCP) has these commands of its own:

<!-- widths: 27,73 -->
| Command | What it does |
|---|---|
| DIR | Lists the files: DIR *.COM lists the programs |
| TYPE name | Shows a text file |
| LDIR | Lists the files with their sizes |
| ERA name, DEL name | Deletes files: ERA *.BAK |
| REN new=old | Renames a file |
| COPY old new | Copies a file: COPY TEST.TXT B:TEST.TXT |
| SAVE n name | Saves n pages (256 bytes each) of memory from 100H as a file |
| USER n | Changes to user n |
| B: | Changes to drive B |
| CLS | Clears the screen |
| PAGE n | Makes TYPE and LDIR stop after n lines, for a key (PAGE 0: no stops) |
| EXIT | Leaves CP/M, back to MMBasic |
| ? | Lists all of these, and the others RunCPM adds |

SUBMIT runs a file of commands (a .SUB file), as on a real CP/M machine.

### The Programs on Drive A

Drive A comes with CP/M 2.2's own programs, from Digital Research, and others collected with RunCPM:

<!-- widths: 27,73 -->
| Program | What it is |
|---|---|
| STAT | The space left, and the files' sizes |
| PIP | Copies files: PIP B:=A:*.TXT |
| ED | CP/M's line editor |
| TE | A full-screen text editor |
| ASM, MAC, LOAD | Digital Research's 8080 assemblers, and LOAD, which makes a .COM from a .HEX |
| Z80ASM, SLRASM | SLR Systems' Z80 assemblers |
| DDT, ZSID | Debuggers, for the 8080 and the Z80 |
| DUMP | Shows a file in hexadecimal |
| SUBMIT, XSUB | Run a file of commands |
| MBASIC | Microsoft BASIC-85 5.29 |
| UNARC, UNCR, USQ, LU | Unpack the archives CP/M's software was passed round in |
| ZEXDOC, ZEXALL | Test the Z80's instructions, at length: ZEXDOC takes about 14 minutes |
| INFO | Shows RunCPM's setup |

`1STREAD.ME` on drive A lists the programs with their authors (TYPE 1STREAD.ME).

### The Keyboard

Ctrl-C belongs to CP/M: it stops a program, as on a real machine.

The terminals of CP/M's day had no arrow keys, or none a program could count on, so CP/M's programs mostly move with control keys, as WordStar does. The arrow and editing keys send those:

<!-- widths: 35,65 -->
| Key | Sends |
|---|---|
| Up, Down, Left, Right | Ctrl-E, Ctrl-X, Ctrl-S, Ctrl-D |
| Page Up, Page Down | Ctrl-R, Ctrl-C |
| Home, End | Ctrl-Q S, Ctrl-Q D |
| Insert | Ctrl-V |
| Delete | Ctrl-G |
| Backspace | Ctrl-H |

`-keys vt100` makes them send a VT100's codes instead, for a program installed for one, and `-keys adm3a` an ADM-3A's (a Kaypro's), whose arrows were Ctrl-K, Ctrl-J, Ctrl-H and Ctrl-L.

F12 opens the program's own menu, from the keyboard or from a terminal on the serial console: Q leaves CP/M, W stops the program that is running and goes back to the CCP, and R resets the screen. Any other key goes back to CP/M. It is the way out of a program that has stopped answering.

### The Screen

The screen is a VT100 terminal, 80 characters by 24 lines, in the middle of a 640x480 screen in MODE 3's 16 colours. A program asking for one of the 256 colours of a later terminal gets the nearest of the 16. `-mode 1` shows it in MODE 1, in one colour.

Many CP/M programs have to be told which terminal they are on, by an install program (WordStar's INSTALL, Turbo Pascal's TINST) or a setting: choose VT100 or ANSI. Some programs only came for one machine, and many were written for the Kaypro, whose screen was an ADM-3A's. For those, start it with `-term adm3a`. `-term vt52` makes it a VT52.

What CP/M prints goes to the serial console as well, as it is, so CP/M can be used from a terminal program on a PC too. Keys typed there go to CP/M as the terminal sends them.

### Options

Options come after the program's name:

```
RUN "B:/cpm/cpm.app", "-term adm3a -colour green"
```

<!-- widths: 30,70 -->
| Option | What it does |
|---|---|
| -mode n | The display mode: 3, 640x480 in 16 colours (if not given), or 1, 640x480 in one colour |
| -font n | The size of the characters: 0 to 5 for 5x8, 6x12, 8x14, 8x16, 12x24 and 16x32. If not given, the largest that fits: 8x16. MODE 3 draws them 6 or more wide, MODE 1 8 or 16 wide |
| -cols n, -rows n | The terminal's size (80 x 24 if not given) |
| -term vt100, adm3a or vt52 | The terminal the screen is |
| -keys ws, vt100 or adm3a | What the arrows and editing keys send |
| -colour white, green or amber | The colour of the text, in MODE 3 |
| -serial 0 | Stops the copy to the serial console |
| -help | Lists the options |

The same options can go in a file `cpm.cfg` beside `cpm.app`, which is read first: one or more to a line.

### The Printer

What a program prints through CP/M's printer device, LST: (PIP LST:=FILE.TXT, say), goes to the file `B:/cpm/A/0/LST.TXT`, and what goes to the punch, PUN:, to `PUN.TXT` beside it. Each is started afresh when CP/M first prints to it. Microsoft BASIC's LPRINT prints nothing: it goes straight to the BIOS's printer routine, which RunCPM leaves empty.

### Speed

The Z80 runs as fast as it can: on a PicoComputer 3 at 378 MHz RunCPM puts it at about 64 MHz, where a CP/M machine had 2 to 6 MHz. CP/M had no clock of its own, so few programs mind, but a game timed by loops will run too fast.

### Leaving It

EXIT at the A0> prompt, or F12 then Q. What was written is on the card, and MMBasic's screen comes back.

### What It Does Not Do

- It is CP/M 2.2. Programs that need CP/M 3 (CP/M Plus) or MP/M will not run.
- It does not read disk images (.DSK, .IMD and the like). Files have to be taken out of an image first, on a PC (cpmtools does this) or with the emulator they came from.
- There is no emulated hardware beyond the console, the printer and the disks: a program written for one machine's ports, graphics or sound will not run.

## ScummVM

The interpreter for the LucasArts adventures, from FRANK Quest, rh1tech's port of ScummVM to the RP2350: ScummVM's SCUMM engine, versions 1 to 7. It has the games' speech, music and sound effects, and takes the USB mouse. No games are included.

### Starting It

It shows the games in MODE 5, 320x240 in 256 colours, so it needs `OPTION RESOLUTION 640x480`. On the PicoCalc it needs nothing: the picture is in the middle of the 320x320 screen.

```
DRIVE "B:" : CHDIR "/quest"
RUN "scummvm.app"
```

It lists the games it finds in folders of `/quest` on the current drive: choose one with the arrow keys and Enter. A game can also be started at once by its folder's name:

```
DRIVE "B:" : CHDIR "/quest" : RUN "scummvm.app", "dott"
```

### Without a Mouse

With no mouse (the PicoCalc has none), the arrow keys move the pointer, faster the longer they are held, Ctrl is the left button and Alt the right. The arrows still choose in the list of games and in the menus. As Ctrl and Alt are the buttons, Alt-1 to Alt-9 and Ctrl-1 to Ctrl-9 (see *Saving*) also press a button where the pointer is.

### Your Games

Games you own go in folders of `/quest`. The folder's name tells ScummVM which game it is, so it must be one of these (in any case); a folder of any other name is not listed. Copy the game's data files only, not its `.EXE` files.

<!-- widths: 22,50,28 -->
| Folder | Game | It needs |
|---|---|---|
| mi1 | The Secret of Monkey Island, VGA floppy | 000.LFL |
| mi1ega | The Secret of Monkey Island, EGA floppy | 000.LFL |
| monkey, mi1cd | The Secret of Monkey Island, CD | monkey.000 |
| monkey2, mi2 | Monkey Island 2: LeChuck's Revenge | monkey2.000 |
| loom | Loom, VGA | 000.LFL |
| indy4, atlantis | Indiana Jones and the Fate of Atlantis | atlantis.000 |
| dott, tentacle | Day of the Tentacle | tentacle.000 |
| samnmax, sam | Sam & Max Hit the Road | its data files |
| ft, fulltp | Full Throttle | ft.la0 |

Day of the Tentacle (CD) has been played on a PicoComputer 3 with its speech, music and the mouse, and on a PicoCalc with the keys. Full Throttle's tunes are up to 3 MB each, too big to load, so they are played from the SD card as they are needed: leave the card in while it runs. Its opening, the start of the motorcycle race and a short look at each of its rooms have been tried; it has not been played through. If a game runs out of memory or stops with an error, ScummVM shows the reason on the screen (*there is no memory left*, with how much more it needed, for example) and goes back to MMBasic after 5 seconds, or at once with Ctrl-C. The Dig (SCUMM v7, which FRANK Quest does not build in) and The Curse of Monkey Island (SCUMM v8) are not supported, nor are the other engines of the Colour Maximite 2's ScummVM (Sierra's, Gobliiins and Kyrandia), which are left out to leave the PSRAM to the games.

### Saving

Saved games are kept in `/quest/saves`. You cannot save during a cutscene.

<!-- widths: 35,65 -->
| Keys | What they do |
|---|---|
| F5 | A menu of nine slots: Up, Down or 1 to 9 choose one, S saves, R restores, Esc goes back |
| Alt-1 to Alt-9 | Save at once, in that slot |
| Ctrl-1 to Ctrl-9 | Restore at once, from that slot |
| Ctrl+Alt+Del | Back to the list of games |
| Ctrl-C | Back to MMBasic |

## curl

curl fetches files and pages from the internet over HTTP and HTTPS, and sends forms and data to web servers. It is the same curl that is on almost every other computer, version 8.23.0, with the same options, so the examples you find on the web work here too.

It runs on the builds that have both loadable programs and Wi-Fi: the PicoMitePC3 with firmware V8.00.00b5 or later, the PicoMitePicoCalc, the WebMiteRP2350USB and, from V8.00.00RC7, the PicoMiteHDMIUSBWEB. It needs the PSRAM enabled (OPTION PSRAM PIN on the PicoMitePC3, the PicoMiteHDMIUSBWEB and the WebMiteRP2350USB), the Wi-Fi: the module's (a Pico 2 W or RM2 on the PicoComputer 3), or a USB Wi-Fi adapter's (on the PicoMiteHDMIUSBWEB, and on the PicoMitePC3 on a PicoComputer 2 or RP2350pc), and OPTION WIFI set so that the PicoMite has joined your network. MM.INFO(IP ADDRESS) shows whether it has. On a build without Wi-Fi curl says so and stops.

### Installing It

Copy the curl folder from the programs zip to the root of the SD card (B:/curl) or of the A: drive (A:/curl). It holds curl.app and cacert.pem, the list of the certificate authorities that HTTPS sites are checked against.

### Starting It

```
RUN "B:/curl/curl.app", "-o page.html https://example.com/"
```

After the program's name comes a string: curl's options and the address, separated by spaces, as on any other computer.

A file curl saves goes in the current folder unless you give a path. The A: drive is in the PicoMite's flash, which is small and slow to write, so save downloads to the SD card: DRIVE "B:" makes it the current drive, or give curl a path such as -o B:/page.html. CHDIR only moves within the current drive.

A word with a space in it goes in double quotes. In a BASIC string a double quote is Chr$(34):

```
q$ = Chr$(34)
RUN "B:/curl/curl.app", "-H " + q$ + "Accept: text/plain" + q$ + " https://example.com/"
```

The whole RUN line can be at most 255 characters. For anything longer, put the options in a file and use -K (see Options in a File, below).

Because the options are a string, a program can make them. RUN of curl.app is one of the program's statements: when curl has finished, the program goes on with the next one.

```
url$ = "https://example.com/"
RUN "B:/curl/curl.app", "-s -o B:/page.html " + url$
PRINT "Fetched"; MM.INFO(FILESIZE "B:/page.html"); " bytes"
```

### Leaving It

curl ends by itself when it has finished. **Ctrl-C** stops it, in the middle of a transfer or while it prints. A program that ran it then stops too.

### Some Examples

<!-- widths: 26,26 -->
| The string after RUN "B:/curl/curl.app", | What it does |
|---|---|
| "https://example.com/" | Shows the page on the screen |
| "-o page.html https://example.com/" | Saves it as page.html |
| "-O https://example.com/files/data.zip" | Saves it under its own name, data.zip |
| "-L -O https://example.com/latest" | Follows redirections to the file itself |
| "-C - -O https://example.com/files/big.zip" | Carries on with a download that was stopped |
| "-I https://example.com/" | Shows only the headers |
| "-d name=Fred&town=Leeds https://example.com/form" | Sends a form (POST) |
| "-F file=@photo.jpg https://example.com/upload" | Sends a file as a form does |
| "-H @json.txt -d @data.json https://example.com/api" | Sends JSON from a file, with the header from json.txt (its line: Content-Type: application/json) |
| "-u user:password https://example.com/private/" | Logs in with a user name and password |
| "-c cookies.txt -b cookies.txt https://example.com/" | Keeps cookies from one run to the next |
| "-sS --compressed -o page.html https://example.com/" | Quietly, with the page sent compressed |

-s turns off the progress meter, and -S still shows errors when -s is on. --compressed asks the server to send gzip, which is often less than a third of the size.

-H @file reads headers from a file, one to a line, so a header with spaces in it can go in a file instead of in quotes.

### Options in a File

-K reads options from a file, one to a line, without the leading dashes. Quotes, long headers and lists of files all go in it. Make it with the editor, or have a program write it with PRINT #:

```
# B:/fetch.cfg
silent
show-error
header = "User-Agent: PicoMite"
url = "https://example.com/one.txt"
output = "one.txt"
url = "https://example.com/two.txt"
output = "two.txt"
```

```
RUN "B:/curl/curl.app", "-K B:/fetch.cfg"
```

Add the line parallel to fetch the files at the same time, which is quicker when there are several. A line that starts with # is a comment.

### Help

-h shows the commonest options. --help all lists every one, and --manual shows curl's whole manual (it is long: Ctrl-C stops it). curl's manual on the web, https://curl.se/docs/manpage.html, is the same.

### Certificates and the Clock

For an HTTPS address curl checks that the site's certificate was signed by one of the authorities in cacert.pem, and refuses the site if not. It looks for cacert.pem in the folder curl.app is in, then for A:/cacert.pem. --cacert gives another file.

**The clock must be right.** A certificate is valid only between two dates, so with the wrong date every HTTPS site is refused. curl then says what date the PicoMite thinks it is:

```
The clock says 2020-01-01, and certificates are checked against it: WEB NTP sets it.
```

Without a real-time clock the PicoMite's date is wrong until something sets it. WEB NTP sets it from the internet, and a real-time clock keeps it (OPTION RTC AUTO ENABLE sets the clock from it when the PicoMite starts). The PicoMitePicoCalc sets its clock by NTP itself as it starts (see *The PicoCalc*).

cacert.pem goes out of date as authorities come and go. curl can fetch a new one itself, from the people who make curl:

```
RUN "B:/curl/curl.app", "-o B:/curl/cacert.new https://curl.se/ca/cacert.pem"
```

then RENAME it over the old one when it has arrived. -k turns the checking off, for a site with a home-made certificate on your own network: never use it for anything that matters.

### Files on the PicoMite: file: Addresses

curl reads a file on the PicoMite with a file: address, such as file:///curl/notes.txt. It must not have a drive letter (curl accepts those only on Windows, and refuses file:///B:/notes.txt with code 3): the file is on the current drive.

### When It Fails

If curl stops with an error, it says why, and MMBasic gives its number: B:/curl/curl.app ended with code n. A program that ran it goes on with its next statement, but cannot read the number. The commonest are:

<!-- widths: 10,42 -->
| Code | What it means |
|---|---|
| 3 | The address is not one curl can use, such as a file: address with a drive letter |
| 6 | The site's name was not found. Check the spelling and that Wi-Fi is up |
| 7 | The site did not answer |
| 22 | The server said no (with -f), such as 404, not found |
| 23 | The file could not be written: a wrong folder, or the card is full |
| 26 | A file to send (-F or -T) could not be read |
| 28 | It took too long |
| 35 | The secure connection could not be made |
| 60 | The site's certificate was refused: see Certificates and the Clock |
| 77 | cacert.pem could not be read: it is not beside curl.app or in A:/ |
| 130 | Ctrl-C was pressed |

Some sites refuse anything that is not a full web browser, and send a page saying so, or 403. curl cannot get past those.

### What It Does Not Do

- Only HTTP, HTTPS and file: addresses. FTP, SFTP, SCP, email and the other protocols curl has elsewhere are left out.
- HTTP/1.1 only, which every web server still speaks. Not HTTP/2 or HTTP/3.
- No IPv6, and no international domain names (names with letters other than a to z).
- Compression: gzip and deflate, not Brotli or zstd. Servers send gzip when that is all curl asks for.
- No .curlrc file read at the start, and --remote-time cannot set a file's date.
- No drive letter in a file: address.

### Speed

On a PicoComputer 3, saving to the SD card, curl downloads at about 400 to 500KB a second over plain HTTP from a computer on the same network, and about 300KB a second over HTTPS. From the internet it goes as fast as the site and the Wi-Fi allow: a 200KB file from curl.se came at 70 to 90KB a second. Connecting to a new site over HTTPS takes about 1.7 seconds.

While it runs curl takes about 1.3MB of the PSRAM: the program itself (800KB) and up to 470KB of memory for its work. It gives it all back when it ends.

## Internet Radio

radio.app plays internet radio stations and podcasts through the board's own sound. It finds stations in the radio-browser directory and podcasts in Apple's, keeps your favourites, and plays a podcast's episode while it downloads it to the card.

It runs on the PicoMitePC3, the PicoMitePicoCalc and the WebMiteRP2350USB, with firmware V8.00.00RC2 or later, and on the PicoMiteHDMIUSBWEB from V8.00.00RC7. It needs the PSRAM enabled (OPTION PSRAM PIN on the PicoMitePC3, the PicoMiteHDMIUSBWEB and the WebMiteRP2350USB), the Wi-Fi (the module's, or a USB Wi-Fi adapter's) with OPTION WIFI set so that the PicoMite has joined your network, and OPTION AUDIO set to PWM, an SPI DAC or I2S, or on the PicoMitePC3, from V8.00.00RC7, a Bluetooth speaker (see *Sound* in *What the Programs Use*). It has been run on a PicoComputer 2 with a Pico W as the Wi-Fi adapter, with the PicoMiteHDMIUSBWEB and with the PicoMitePC3, there through a Bluetooth speaker on a USB Bluetooth dongle too. On a PicoCalc there is nothing to set. On the WebMiteRP2350USB its screen needs a buffered LCD panel at least 320 pixels wide (an OPTION LCDPANEL type whose name ends in BUFF): it has been run there with a 320x240 ILI9341 panel, from a USB keyboard and from the panel's own touch.

With firmware newer than V8.00.00RC2 it can be worked from a touch screen, with no keyboard: see *With a Touch Screen* below.

The PicoCalc has a version of its own too, radiocalc.app: see *Internet Radio for the PicoCalc*, the next chapter.

### Installing It

Copy the radio folder from the programs zip to the root of the SD card (B:/radio). It holds radio.app and cacert.pem, the list of the certificate authorities that HTTPS stations are checked against. The radio keeps its lists in the same folder, and the episodes it downloads in a folder pod inside it, so the SD card is the place for it.

### Starting It

```
RUN "B:/radio/radio.app"
```

shows its screen. Run it from any folder.

A station's address in a string after a comma plays that station at once, without the screen: what it is doing is printed at the console, and the keys in *The Keys* below that deal with playing still work.

```
RUN "B:/radio/radio.app", "http://stream.example.com/live.mp3"
```

From V8.00.00RC8, `-play` and a station's name opens the screen with that station playing:

```
RUN "B:/radio/radio.app", "-play BBC Radio 4"
```

A favourite of that name is taken first. Capitals do not matter, nor does anything in brackets after the favourite's name, so "BBC Radio 3" plays a favourite called BBC Radio 3 (128k), and "BBC Radio 4" never plays BBC Radio 4 Extra. If none of your favourites fits, the directory is searched, and the station of that name is played, or else the first one it gives, the most listened to. An address can be given in place of a name. If the Wi-Fi has not joined your network yet, the radio waits for it and then plays, so this is the way to have a station playing at switch-on (see *Starting a Program at Switch-On* in the Introduction). A favourite is the surer choice there, as it does not need the directory to answer.

### The Screen

The screen is the same on every board, 53 characters across where it is 320 pixels wide. On a PicoComputer 3 it is shown in MODE 2 (320x240), so the monitor shows it large; on a PicoCalc it fills the 320x320 panel and the list is longer; on the WebMiteRP2350USB with a 320x240 panel it is the same picture as on a PicoComputer 3, at the panel's own size. It is worked from the keyboard, from a terminal on the serial console, or by touching it.

- **The top line** has Stations and Podcasts, with the one you are in picked out. Tab changes between them. After it comes where you are: what a search was for, or the podcast whose episodes are listed. The time of day is at its right, or --:-- if the clock has not been set.
- **The list** is the favourite stations, the stations a search found, the podcasts you follow or a search found, or a podcast's episodes. The arrows move the bar, and Enter plays the line or opens the podcast.
- **What is playing** is below the list: Playing, Buffering, Opening, Rejoining, No network or Paused, then its name; the title the station sends, or how far through an episode you are; its format; and two bars, for the sound in hand and the volume.
- **A line for messages**, which is also where you type a search.
- **The keys** that do something where you are.

What is playing goes on playing while you look through the lists, search, or read a podcast's episodes.

From V8.00.00RC8, the screen goes dim when nobody has touched it or pressed a key for a minute, to spare it: the same picture in darker colours, with the sound as it was. The next key or touch brings the colours back. A key also does what it always does. A touch only brings the colours back, so that a finger put anywhere to wake the screen does not stop the radio.

### Stations

Press S, type some words of a station's name and press Enter. The radio lists up to 20 stations from the directory, the most listened to first, each with its kind, its bit rate and its country. Enter plays the one on the bar. F keeps it as a favourite, and Esc goes back to your favourites.

A plays an address that you type: a station's stream, a .m3u or .pls playlist that leads to one, or an MP3 or AAC file on a web server or on the card. F then keeps it.

D drops the favourite on the bar. The favourites are in stations.txt in the radio's folder, a line each of the name, a | and the address: you can edit it.

### Podcasts

Tab goes to the podcasts you follow. S searches Apple's podcast directory; on a podcast it has found, F follows it and Enter lists its episodes. D drops one you follow.

Enter on a podcast lists its newest 100 episodes, with their dates and lengths, and Enter on an episode plays it. The episode is downloaded to the card and played as it arrives, so it starts within a few seconds. Space pauses it, and the comma and full stop keys go back and on 30 seconds within what has arrived.

If you stop an episode before its end, the radio remembers the place: the next time you play it, it goes on from there, and the download carries on from where it stopped. The episodes are kept in B:/radio/pod, about 1 MB for each minute, and the radio does not delete them: delete them from there when the card fills.

### The Keys

<!-- widths: 40,60 -->
| Key | What it does |
|---|---|
| Up, Down, Page Up, Page Down, Home, End | Move the bar in the list |
| Enter | Plays the station or the episode; opens the podcast |
| Tab, Left, Right | Stations or Podcasts |
| Esc | Back from a search's results, or from a podcast's episodes |
| S | Searches, for stations or for podcasts |
| A | Plays an address that you type |
| F | Keeps the station as a favourite; follows the podcast |
| D | Drops the favourite, or the podcast, on the bar |
| X | Stops what is playing |
| + and - | The volume, up and down |
| M | Mute |
| Space | Pauses an episode or a file |
| , and . | Back and on 30 seconds in an episode, or in a station that keeps what it has sent |
| B, [ and ], L | Go back in such a station (see *Going Back* below) |
| F12, or Ctrl-P | Saves the screen as a picture, shotNN.bmp in the radio's folder |
| Q, or Ctrl-C | Leaves the radio |

The volume is remembered from one run to the next. It is 50 the first time.

### With a Touch Screen

With firmware newer than V8.00.00RC2 the radio looks for a touch screen as it starts, and if it finds one it lays its screen out for a finger: the list's lines are taller (7 of them on 320x240, where a keyboard has 11), and two rows of buttons take the place of the two lines of keys. Everything can then be done by touch, and the keys still work as well. The touch screen can be:

- a USB touch screen, on the PicoMitePC3 or the PicoMiteHDMIUSBWEB. One plugged in after the radio has started is found too;
- an LCD panel's own touch, on the WebMiteRP2350USB: set it up with `OPTION TOUCH` and calibrate it with `GUI CALIBRATE` first. If it is not calibrated the radio says *Touch not calibrated: Quit, then GUI CALIBRATE*.

<!-- widths: 30,70 -->
| Touch | What it does |
|---|---|
| Stations or Podcasts, in the top line | Changes to it |
| A line of the list | Chooses it. Touching the chosen line plays it, or opens the podcast |
| A finger drawn up or down the list | Moves the list. A mark at the right shows where you are in a long one |
| The volume's bar | Sets the volume there; a finger drawn along it follows |
| A button | Does what its key does |

The top row of buttons changes with the list on the screen, and the bottom row is always the same. A button that would do nothing now is dim. The volume's buttons, Up and Down repeat while they are held.

<!-- widths: 30,70 -->
| List | Top row |
|---|---|
| Favourite stations | Play, Search, Address, Keep, Drop, Up, Down |
| Stations found | Play, Keep, Search, Close, Up, Down |
| Podcasts followed | Open, Search, Drop, Up, Down |
| Podcasts found | Open, Follow, Search, Close, Up, Down |
| A podcast's episodes | Play, Pause, -30 s, +30 s, Close, Up, Down |

The bottom row is Stop, Vol -, Vol +, Mute, Rewind, Live and Quit. Rewind is the B key and Live the L key (see *Going Back*); Close is Esc; Keep is F and Drop is D.

Search, Address and Rewind ask for something to be typed, and a keyboard then comes up on the screen in place of what is playing and the buttons, with what you type in a line above it. It has the letters; **123** changes it to the figures and signs, and **abc** back; **Sh** gives one capital, or the other sign on a key. **Bsp** deletes a character, and goes on deleting while it is held; **Clr** clears the line. **Ent** finishes, and **Cancel** gives up. A key acts as your finger leaves it, and not at all if your finger has slid off it first. Rewind's keyboard starts on its figures, for a time such as 19:00.

If you press S, A or B on a real keyboard instead, the keyboard on the screen stays away and you type in the line for messages, as without a touch screen. Touching the screen while you type brings it up.

`-keys` (see *Options*) gives the keyboard's screen, with its longer list, even though there is a touch screen.

### What It Plays

- **Stations** in MP3 and AAC (AAC-LC and HE-AAC), sent as a plain stream over HTTP or HTTPS, with or without titles, or as HLS, which the BBC and many others use.
- **Podcasts** whose episodes are MP3, as nearly all are.
- **Not** Ogg, Opus or FLAC, HLS in fragmented MP4, encrypted HLS, or anything behind a sign-in. A station in HE-AAC v2, which a few low bit rate stations use, plays in mono.

About nine in ten of the directory's stations play. Most of the rest have gone, or refuse the request: the radio says which, with the web server's answer, such as *the server answered 404*.

**The best sound a station has.** A station on HLS often offers several bit rates. The radio takes the highest of them, and if your link proves too slow for it (the sound runs dry twice in a minute and a half) it takes the next one down, and says so. The BBC's stations are always opened this way, whichever of their entries in the directory you choose, so BBC Radio 3 plays at its best rate, 320 kbit/s in stereo, where your link allows.

**When a station drops.** Many stations end a listener's connection after some hours, often after a day, and a network can fail for a while. The radio then joins the station again by itself, from the address you chose it by, so a station that gave out an address for one listen gives a new one. It tries after 1 second, then after 2, 4, 8, 15 and 30 seconds, and then every 30 seconds for as long as it takes. It says *Lost it (and why): trying again in 8 s*, and *Joined again* once it has. It does the same when a station goes quiet without dropping: nothing has come for 10 seconds, or there has been no sound for 15. While the Wi-Fi is down it shows *No network*, and tries again when the network is back. A station that has never played is given up after eight tries. If the Wi-Fi does not come back by itself, leave the radio (Q) and type `WEB CONNECT`.

### Going Back: a Concert from Its Start

Some stations keep what they have sent for a while, and the radio can play any of it. The BBC's stations keep about six hours. So if a concert on BBC Radio 3 began at 19:00 and you sit down at 19:30, you can hear it from its start, at the same quality as the live broadcast, whether or not the radio was on at 19:00.

While the station plays, press **B** and type how far back to go: a number of minutes, such as 30, or a time of day, such as 19:00, which the radio works out from the PicoMite's clock. The line under the station's name then shows how far behind the live broadcast you are, and how much the station keeps. The station goes on from there, staying that far behind.

<!-- widths: 25,75 -->
| Key | What it does |
|---|---|
| B | Asks how far back to go: minutes, or a time of day |
| , and . | Back and on 30 seconds |
| [ and ] | Back and on five minutes |
| L | The live broadcast again |

Most other stations keep less than a minute, and plain streams keep nothing: there B says so, or goes back as far as there is. Of the directory's 76 most listened-to HLS stations, the ten that kept an hour or more were all the BBC's.

To start a station already behind, give -back and the minutes after its address:

```
RUN "B:/radio/radio.app", "http://stream.example.com/station.m3u8 -back 30"
```

### Certificates and the Clock

Stations over HTTPS are checked as curl checks a web site (see *Certificates and the Clock* in the curl chapter): cacert.pem must be beside radio.app, or in A:/ or B:/ or their curl folders, and the PicoMite's clock must be right. With no cacert.pem to be found the radio plays without checking, and says so on the console.

The clock matters to *Going Back* too, when you give a time of day. So with firmware newer than V8.00.00RC2 the radio sets the clock by NTP as it starts, and the time it shows and works from is local time by `OPTION TIMEZONE` (see *The Clock* in the PicoCalc chapter). It leaves the clock alone if `OPTION TIMEZONE` is `OFF` or a real-time clock is configured. If the NTP fails, it says why on the console and goes on. If the clock has never been set, the radio says so as it starts: its searches and the HTTPS stations then fail on their certificates' dates.

### If It Will Not Play

<!-- widths: 40,60 -->
| What happens | What to do |
|---|---|
| Buffering, again and again | The link is too slow for the station, or the Wi-Fi is weak. Try a station with a lower bit rate |
| The same, on a PicoMitePC3 | Turn the radio chip's Bluetooth half off with `OPTION RADIO WEB` (it restarts the board). With it on, the Wi-Fi of the test board brought a small part of what it does with it off, and nothing for seconds at a time |
| *Cannot play it: the server answered 403* (or 401, 404) | The station refuses, or has gone. Search for it again: the directory often has another address for it |
| *The sound could not start* | There is not enough of the SRAM heap left for the sound. Start the radio from the command prompt, after NEW or CLEAR |
| *No sound output for a program* | `OPTION AUDIO` is not set, or is a VS1053, or a Bluetooth speaker with firmware V8.00.00RC6 or earlier |
| *Clock not set, so HTTPS will fail*, and --:-- for the time | The clock has never been set: a board with no real-time clock and `OPTION TIMEZONE OFF`. Give it a time zone, such as `OPTION TIMEZONE 0`, and restart it (see *Certificates and the Clock*) |
| *The search failed: mbedTLS: The certificate validity starts in the future* | The same: the clock is wrong |
| *The search failed: the server answered 502* (or 503) | The directory of stations is not answering. Try again in a minute: your favourites still play |
| *Touch not calibrated: Quit, then GUI CALIBRATE* | An LCD panel's touch is set up and has not been calibrated. Leave the radio (Q) and type `GUI CALIBRATE` |

### Options

After the address, or in place of it, the string can have:

<!-- widths: 25,75 -->
| Option | What it does |
|---|---|
| -play name | The screen, with the station of that name playing (see *Starting It*). The name is every word up to the next option |
| -vol n | The volume, 0 to 100 |
| -bw n | The highest bit rate, in bits a second, taken from an HLS station that offers several. It is 400000 unless you give it |
| -back n | Starts a station n minutes behind its live broadcast, if it keeps that much (see *Going Back*) |
| -text | Questions and answers at the console in place of the screen |
| -keys | The screen as it is for a keyboard, though there is a touch screen |
| -k | HTTPS stations are not checked against cacert.pem |

```
RUN "B:/radio/radio.app", "-play BBC Radio 4 -vol 30"
```

### Speed

On a PicoComputer 3 at 315 MHz an MP3 station takes about 15% of the processor, AAC about 20%, and HE-AAC about 40%. BBC Radio 3 at 320 kbit/s takes 24%.

## Internet Radio for the PicoCalc

radiocalc.app is the internet radio with screens made for the PicoCalc: larger text on its 320x320 panel, the F keys' uses shown just above them, a battery gauge, and a player that fills the screen, with a clock. It plays the same stations and podcasts as radio.app, in the same way, so *Stations*, *Podcasts*, *What It Plays*, *Going Back* and *If It Will Not Play* in the chapter before this one hold for it too. This chapter has what is different.

It runs only on the PicoMitePicoCalc firmware, with `OPTION WIFI` set so that the PicoCalc has joined your network. It was made and tested with V8.00.00RC8. radio.app runs on the PicoCalc as well: use whichever you like better.

### Installing It

Copy the radiocalc folder from the programs zip to the root of the SD card (B:/radiocalc). It holds radiocalc.app and cacert.pem. The radio keeps its lists in this folder, and the episodes it downloads in a folder pod inside it, apart from radio.app's in B:/radio.

To start with the favourites and podcasts you have in radio.app, copy its lists across before you run it for the first time. radio.app's volume comes with them, so put it back to 100% with F5 afterwards (see *The Volume* below):

```
COPY "B:/radio/stations.txt" TO "B:/radiocalc/stations.txt"
COPY "B:/radio/podcasts.txt" TO "B:/radiocalc/podcasts.txt"
```

### Starting It

```
RUN "B:/radiocalc/radiocalc.app"
```

shows the lists. With `-play` and a station's name, that station plays and the player is on the screen:

```
RUN "B:/radiocalc/radiocalc.app", "-play BBC Radio 4"
```

The name is looked for as radio.app does it, among your favourites first and then in the directory, and the radio waits for the Wi-Fi if it has not joined your network yet. So this is the way to make the PicoCalc play a station when it is switched on (see *Starting a Program at Switch-On* in the Introduction).

### The Lists

The top line has Stations and Podcasts, the battery and the time of day. Below it is the list, nine lines at a time, and then what is playing: its name, the title the station sends or how far through an episode you are, its format, and two bars, for the sound in hand and the volume. The last line of the screen is the F keys.

Accented letters in the names of stations are shown. A small triangle marks the one that is playing.

### The Player

F3 gives the whole screen to what is playing, with a large clock over it. Up and Down change the station: they go through your favourites, or through the stations a search found if you opened the player from those. F3 again, Enter or Esc goes back to the lists.

### The Keys

The last line of the screen says what F1 to F5 do at the moment. While Shift is held it says what F6 to F10 do, which on the PicoCalc are Shift with F1 to F5. One drawn dim would do nothing now.

<!-- widths: 20,80 -->
| Key | What it does |
|---|---|
| F1 | Search, for a station or a podcast |
| F2 | Keep the station as a favourite, or Follow the podcast; Pause or Resume an episode |
| F3 | Player, and back to the List |
| F4, F5 | The volume, down and up |
| F6 | Address: plays a station's address that you type |
| F7 | Drop the favourite, or the podcast, on the bar. It asks first: Y drops it |
| F8 | Rewind: goes back in a station that keeps what it has sent, by minutes or to a time of day |
| F9 | Live: the live broadcast again |
| F10 | Stop, and Start again |

The other keys depend on the screen:

<!-- widths: 30,35,35 -->
| Key | In the lists | In the player |
|---|---|---|
| Up, Down | Move the bar | The station before or after |
| Shift+Up, Shift+Down | A page up or down | Nothing |
| Shift+Tab, Shift+Del | The top or the end of the list | Nothing |
| Left, Right | Stations or Podcasts | Back or on 30 seconds |
| Tab | Stations or Podcasts | Back to the lists |
| Enter | Plays the line, or opens the podcast | Back to the lists |
| Esc, Backspace | Back from a search's results, or from a podcast's episodes | Back to the lists |

On both, Space pauses an episode, and stops a station or starts it again; M mutes; the comma and full stop go back and on 30 seconds, and [ and ] five minutes; Ctrl-P saves the screen as a picture, shotNN.bmp in the radio's folder; and Q or Ctrl-C leaves the radio. The letters of radio.app (S, A, F, D, X, B, L, + and -) work here too, and P is the player.

### The Volume

Use the PicoCalc's volume wheel, and leave the radio's own volume at 100%, which it is the first time you run it. The wheel comes after the sound is made, so turning it down loses nothing; F4 makes the sound itself smaller, with fewer steps to it, and so rougher. The radio remembers the volume from one run to the next.

MMBasic's `PLAY VOLUME` applies to the radio's sound too. It is 100 when the PicoCalc starts: if you have changed it, type `PLAY VOLUME 100,100` before you run the radio.

### The Screen and the Battery

The screen goes dim when no key has been pressed for a minute: the same picture in darker colours, with the sound as it was. The next key brings the colours back, and does what it always does. The panel's light itself stays as you have set it with `OPTION BACKLIGHT LCD` or from the keyboard. To save the battery, turn it down yourself.

## The Maximite Orchestra

orchestra.app plays your songs with a band. You touch the chords, and a tune if you have one, choose a style such as a bossa nova, a waltz or a blues, and sampled drums, bass, guitar, piano, strings and others play it, with an introduction, fills and an ending. It needs no knowledge of music: the buttons offer the chords that fit the song's key.

This chapter gets you started. Everything else is in its own manual, *The Maximite Orchestra User Manual, PicoMite Edition*, a PDF in its folder: the four screens, a way of working that gets the best out of it, and how to change its styles and write your own.

It is worked with a USB touch screen or a mouse, and needs no keyboard. It needs firmware V8.00.00RC6 or later, `OPTION RESOLUTION 640x480` and `OPTION AUDIO`. It has been run on a PicoComputer 3 with I2S sound, and has not been tried on the PicoComputer 2, the Olimex RP2350pc, the PicoMiteHDMIUSB firmware or with PWM sound. It does not run on the PicoCalc, or with an LCD panel.

### Installing It

The orchestra folder joined the programs zip of V8.00.00RC6 on 17 December 2026. Copy it to the root of the SD card, so that the card has B:/orchestra. It is also a download of its own, PicoMite_Maximite_Orchestra.zip, about 7.5 MB, from:

```
https://github.com/UKTailwind/CMM2V1.5/releases/tag/orchestra
```

Keep it on the SD card and not on A:, as the sound stops while A: is written to.

### Starting It

```
RUN "B:/orchestra/orchestra.app"
```

To see what it can do, touch **Song** at the top right and then **Demo**, which takes about three and a half minutes. Touch the screen, click or press a key to stop it. For a show, this plays the demonstration again and again until it is touched:

```
RUN "B:/orchestra/orchestra.app", "-demo"
```

If a touch presses the wrong place, use **Line up touch...** on the Song screen.

### A Song in a Minute

1. Touch the song's title, at the top left, and then **New**.
2. Touch four of the large coloured buttons, such as C, Am, F and G. Each chord is heard and goes into a bar.
3. Touch **Play**.
4. While it plays, touch **Band** and then another style. The new band comes in at a bar line.
5. Touch **Song** and then **Save** to keep it, or **WAV file** to make a sound file of it, which is put in B:/orchestra/export and can be played with `PLAY WAV`.

Songs and styles are text files, the same as the Colour Maximite 2's, so yours can go from one machine to the other.

### Leaving It

Touch **Quit**, which asks first if the song is not saved. Ctrl-C leaves at once, without asking.

### Speed

On a PicoComputer 3 at 378 MHz a whole band takes about a fifth of the processor. It has not been tried at other speeds.

## Text to Speech

The PicoMite speaks, in UK or US English, German, French, Spanish or Italian. Everything is done on the board, with SVOX PicoTTS, whose voices were Android's until 2013, so it needs no network. There are two ways to use it:

- **`PLAY TTS`** is a command of MMBasic's, which speaks while your program goes on.
- **`tts.app`** is a program to run. It says what you type, reads out a text file, or writes the speech to a WAV file.

### What You Need

- **Firmware V8.00.00RC9**, and the `tts` folder of its programs zip.
- **PSRAM**, as for all the programs in this guide.
- **A sound output**, set with `OPTION AUDIO`. It cannot be a VS1053.

It was made and tested on a PicoComputer 3 at 378 MHz, and the figures in this chapter are from that. It works on the PicoCalc too, where the first `PLAY TTS` takes 1.2 seconds. The other builds of the firmware that run programs have the command as well, but it has not been tried on them.

### Installing It

Copy the `tts` folder to the root of the SD card (`B:/tts`). `PLAY TTS` looks for it on A: as well, and looks there first; the whole folder is 6.6 MB.

Each voice is two files, whose names start with its language. You can leave out the voices that you do not want:

<!-- widths: 15,30,55 -->
| Voice | Language | Files |
|---|---|---|
| gb | UK English | en-GB_ta.bin, en-GB_kh0_sg.bin |
| us | US English | en-US_ta.bin, en-US_lh0_sg.bin |
| de | German | de-DE_ta.bin, de-DE_gl0_sg.bin |
| fr | French | fr-FR_ta.bin, fr-FR_nk0_sg.bin |
| es | Spanish | es-ES_ta.bin, es-ES_zl0_sg.bin |
| it | Italian | it-IT_ta.bin, it-IT_cm0_sg.bin |

### Speaking from a BASIC Program

```
PLAY TTS "Hello from the PicoMite."
PLAY TTS "This is said after it."
DO WHILE MM.INFO$(SOUND) = "TTS" : LOOP
```

Each `PLAY TTS` returns at once, and its text waits its turn behind the ones before it. The speech stops when the program ends, so the last line waits for it.

<!-- widths: 46,54 -->
| Command | What it does |
|---|---|
| PLAY TTS text$ [, interrupt] | Says a text. `interrupt` is a SUB that is called when this text has been said |
| PLAY TTS text%() [, interrupt] | Says a LONGSTRING, for a text of more than 255 characters |
| PLAY TTS FILE file$ [, interrupt] | Reads out a text file, in UTF-8 or Windows-1252 |
| PLAY TTS VOICE voice$ [, speed [, pitch]] | The voice for the texts that follow. The speed (20 to 500) and the pitch (50 to 200) are in per cent, and are 100 if you leave them out. `""` keeps the voice there is |
| PLAY TTS CLOSE | Stops the speech and gives its memory back. `RUN` and `NEW` do the same |

`PLAY STOP`, `PLAY PAUSE`, `PLAY RESUME` and `PLAY VOLUME` work as they do for a WAV file. `PLAY STOP` also forgets the texts that are waiting. Only one sound plays at a time, so stop a WAV file or a tune before you use `PLAY TTS`.

**To know when everything has been said,** give the interrupt with the last text. With several texts waiting, the interrupt of the first comes while the second is being said.

**A text that is waiting keeps the voice it was given with.** So a program can hold a conversation:

```
PLAY TTS VOICE "gb" : PLAY TTS "How do you say good morning in German?"
PLAY TTS VOICE "de" : PLAY TTS "Guten Morgen."
```

### tts.app

```
RUN "B:/tts/tts.app", "Hello, this is the PicoMite."
RUN "B:/tts/tts.app", "-l de -s 120 Guten Tag."
RUN "B:/tts/tts.app", "-f B:/story.txt"
RUN "B:/tts/tts.app", "-w B:/hello.wav Hello."
RUN "B:/tts/tts.app"
```

The first says a text, the second says it in German a little faster, the third reads out a file, and the fourth writes a WAV file, which `PLAY WAV` can then play without any of this in memory. A BASIC program can run it too, and goes on with its next statement when the speech is over.

These go before the text:

<!-- widths: 25,75 -->
| Option | What it does |
|---|---|
| -l voice | The voice: gb (if you leave it out), us, de, fr, es or it |
| -s speed | 20 to 500. 100 is the voice's own speed |
| -p pitch | 50 to 200. 100 is the voice's own pitch |
| -v volume | 0 to 400. 100 is as loud as the voice goes without distorting |
| -f file | Reads out a text file |
| -w file | Writes a WAV file (16 kHz, 16 bits, mono) and plays nothing |
| -stats | Prints the times it took |
| -- | What follows is the text, for one that starts with a - |

The last example, with nothing after the name, says each line that you type. The up arrow brings back the line before, to change it or say it again. These are its commands:

<!-- widths: 25,75 -->
| Type | What it does |
|---|---|
| /voice name | Another voice |
| /speed n, /pitch n, /volume n | As -s, -p and -v above |
| /file name | Reads out a text file |
| /help | The list of these, with their settings now |
| /quit | Back to MMBasic |

Esc stops the speech, or ends the program when nothing is being said. Ctrl-C ends the program at any time.

### What It Makes of a Text

A full stop, a question mark or an exclamation mark ends a sentence, and so does an empty line. The end of a line by itself is a space. Numbers, times, dates, sums of money and many abbreviations are read out as you would say them.

Tags in the text change how what follows is said, up to the closing tag:

<!-- widths: 45,55 -->
| Tag | What it does |
|---|---|
| `<speed level='150'>` ... `</speed>` | Faster or slower. `<pitch>` and `<volume>` are used in the same way |
| `<break time='500ms'/>` | A pause, of up to 4 seconds |
| `<spell>PSRAM</spell>` | Says it letter by letter |
| `<p>` ... `</p>`, `<s>` ... `</s>` | A paragraph, a sentence |

```
PLAY TTS "It has <spell>PSRAM</spell>.<break time='1s'/> Plenty of it."
```

**Accented letters.** MMBasic does not keep a letter such as an e with an accent in a program's text. Put the text in a file, or give the letter by its number in Windows-1252: `CHR$(233)` is e acute, and with `OPTION ESCAPE` so is `\233` in a string. In tts.app you can type them, at a terminal or on a keyboard set to a language that has them.

### Speed and Memory

<!-- widths: 40,60 -->
| What | On a PicoComputer 3 at 378 MHz |
|---|---|
| The first PLAY TTS | Half a second, to load the module and the voice. The later ones take a few milliseconds |
| Before a text is heard | 0.1 to 0.3 seconds for a short sentence, about a second for a long one, as the whole of a sentence is read before it is spoken |
| Changing to another voice | Holds the program up for about 0.2 seconds, when that voice's turn comes |
| The BASIC program while it speaks | About 70% of its speed, and about 50% while a single short text is said |
| Memory for PLAY TTS | 3.4 MB of the heap, of which 84 KB is in the SRAM |

The memory stays taken until `PLAY TTS CLOSE`, `RUN` or `NEW`. With less than about 90 KB of the SRAM heap free it still speaks, but the BASIC program is then much slower, at about a fifth of its speed.

**With a database.** `SQL OPEN` normally takes 2 MB for its cache, which does not fit beside the speech. `SQL OPEN file$, 1024` does.

### If It Does Not Speak

<!-- widths: 42,58 -->
| Message | What to do |
|---|---|
| /tts/tts.mod is not on A: or B: | Copy the `tts` folder of the programs zip to the root of the SD card |
| Cannot open B:/tts/en-GB_ta.bin | That voice's files are not in the `tts` folder. Copy them, or choose a voice whose files are there |
| Audio not enabled, or There is no sound output to speak through | Set `OPTION AUDIO` |
| Not available with VS1053 audio | The speech needs another kind of sound output |
| Sound output in use for ... | Another sound is playing. `PLAY STOP` ends it |
| Not enough memory | Type `NEW` and try again. In a program, use `PLAY TTS` before the program takes most of the memory for its arrays |
| Too much is waiting to be said | Wait until some of it has been said, or give a long text as a file |

## Printing

`printer.app` prints text files, BASIC listings and pictures (JPG, PNG and BMP) on a printer that is on your network, on plain paper, A4 or US letter. MMBasic's `OPEN "LPT1:"` prints with it from your own program. Text has 80 columns and is printed in black, with 62 lines on an A4 page or 58 on a letter one. Pictures are printed in colour, except on a laser printer that takes PCL.

It needs a firmware that runs programs and has Wi-Fi, with `OPTION WIFI` set: the PicoMitePC3, PicoMiteHDMIUSBWEB, PicoMitePicoCalc or WebMiteRP2350USB. It has printed from a PicoComputer 3 and a PicoCalc. The `printer` folder is in the programs zip from V8.00.00RC10 on: copy it to the root of the SD card, as `B:/printer`, or to `A:/printer`.

These printers have printed with it so far:

<!-- widths: 45,55 -->
| Printer | Printed |
|---|---|
| Epson Stylus Photo PX720WD | Text and pictures; by LPR too; text on both sides with `-p escp2` |
| Epson ET-7700 | Text and pictures; by LPR and AirPrint too; both sides |
| Epson Expression Home XP-3100 | Text and pictures |
| HP Color LaserJet Pro M252n | Text and pictures: in colour by AirPrint, in black by PCL |
| HP ENVY 6400 series | Text and pictures, by AirPrint |
| Canon PIXMA TS8351a | Text and pictures, by AirPrint; both sides |
| Lexmark C431adw | Text and pictures in colour; both sides |

### Setting the Printer

Copy the `printer` folder to the root of the SD card (`B:/printer`), or to `A:/printer`. Then give the printer's address, once. It is kept in `printer.cfg` beside the program:

```
RUN "B:/printer/printer.app", "-a 192.168.1.20"
```

The address is in the printer's network settings menu, or in your router's list of devices. It is best to have the router always give the printer the same one. What to put before it depends on the printer:

<!-- widths: 60,40 -->
| Your printer | What to give the program |
|---|---|
| An Epson inkjet that takes ESC/P-R | `-a 192.168.1.20` |
| Any make that has AirPrint or IPP Everywhere (most sold since about 2012) | `-a ipp:192.168.1.20` |
| A laser printer that takes PCL 5e, as most that say PCL 6 do: HP LaserJet 4 and later, and many others | `-p pcl -a 192.168.1.20` |
| An older LaserJet, a 4L, or one with little memory: it prints at 300 dpi instead of 600 | `-p pcl300 -a 192.168.1.20` |
| One that takes LPR. If its queue has a name, put it after the address, as in `lpr:192.168.1.20/auto` | `-a lpr:192.168.1.20` |

For US letter paper type `RUN "B:/printer/printer.app", "-s letter"` once as well. `-s a4` puts A4 back.

**AirPrint.** The program asks the printer what it takes before each job, and says the printer's name, the kind of page and the resolution it has chosen. A printer that takes only encrypted connections cannot be used, and the program says so. Look in the printer's own web page for a setting that allows others. On an Epson it is "Allow Non-secure Communication", with the IPP settings. An Epson inkjet can usually be used without `ipp:` instead.

**LPR** has to be told how long a job is before it starts, so the program works through the job twice, and says it is measuring it the first time.

### Printing a File

```
RUN "B:/printer/printer.app", "listing.bas"
RUN "B:/printer/printer.app", "photo.jpg"
RUN "B:/printer/printer.app", "-w 100 photo.jpg"
```

What a file holds decides how it is printed, not its name. Several files can be given, with spaces between. They are printed as one job, each starting on a new page, and text and pictures can be mixed. Options go before the names, inside the same quotes:

<!-- widths: 20,80 -->
| Option | Meaning |
|---|---|
| -a ADDRESS | The printer's address or name, kept for the next time. `ipp:ADDRESS` for AirPrint, `lpr:ADDRESS` for LPR |
| -s SIZE | The paper: `a4` or `letter`. Kept for the next time |
| -d | On both sides of the paper, turned over like a book |
| -ds | On both sides, turned over at the short edge like a notepad |
| -p pcl | A laser printer that takes PCL, at 600 dpi (`-p pcl300`: at 300 dpi). Kept for the next time |
| -p escp2 | An Epson that turns the paper over only for ESC/P2: see below. Kept for the next time |
| -p escpr | Any other Epson, as at first |
| -w MM | Pictures are printed this many millimetres wide (5 or more) |
| -l | Pictures are turned a quarter, so that a wide one fills the page |
| -b | Pictures are printed in black ink only |
| -o FILE | The job is written to FILE and nothing is printed |
| -t TITLE | The files are text, whatever is in them, with TITLE in the heading instead of the file's name. One word, but with `LPT1:` it can have spaces |
| -q | Quiet: a message only if something is wrong |
| -h | Help |

Ctrl-C stops. The page being printed ends where it is and is let out; an AirPrint printer may give up the whole job.

**Both sides of the paper.** `-d` needs a printer that can turn the paper over by itself. Some Epsons do it only for ESC/P2, the language that Epson's own Windows driver uses; the Stylus Photo PX720WD is one. If `-d` gives you separate sheets, type `RUN "B:/printer/printer.app", "-p escp2"` once. After that `-d` and `-ds` print text only, in black, and jobs on one side are printed as before. `-p escpr` puts it back.

### Printing from a BASIC Program

This needs firmware V8.00.00RC10 or later. Open the printer as you would a file. Everything written to it is printed when it is closed:

```
OPEN "LPT1:" FOR OUTPUT AS #1
PRINT #1, "Temperature: "; t
LIST PINS #1
CLOSE #1
```

- **Options** go after the colon: `OPEN "LPT1:-d" FOR OUTPUT AS #1` prints on both sides of the paper.
- **The heading** of each page has the program's name, or `MMBasic` if it is done at the prompt. From V8.00.00RC11 a job with `LIST ALL` in it has the name of the file listed, or of the program in memory if no file is given (the first, if there are several). For another use `-t`: `OPEN "LPT1:-t My results" FOR OUTPUT AS #1`. All the words up to the next option are the title, and its first 38 characters are printed.
- **The comma** in `PRINT #1, a, b` goes to the next column of `OPTION TAB`, as it does on the screen and the serial console, from V8.00.00RC11. Before that every tab went to a fourth column on the paper, whatever the option was.
- **A new page** is started by `CHR$(12)`.
- **CLOSE** waits until the printer has everything, and stops any sound that is playing. The rest of the program then goes on.
- **If it cannot be printed** the reason is shown, `CLOSE` gives an error, and the text stays in `printout.txt`, beside `printer.app`.
- **Nothing is printed** if the program ends without `CLOSE`.

These listings can be sent to it, each with the file number after its name: `LIST ALL`, `LIST PINS`, `LIST OPTIONS`, `LIST VARIABLES`, `LIST TYPE`, `LIST COMMANDS`, `LIST FUNCTIONS`, `LIST COLLISIONS`, `LIST SYSTEM I2C`, `MEMORY`, `OPTION LIST`, `FLASH LIST`, `LIBRARY LIST ALL` and, at the prompt only, `FILES`. `FILES #1` ends the line it is on, so type `CLOSE #1` on the next one.

`LPT1:` takes only text. For a picture, run the program with the picture's name; yours goes on afterwards with its variables kept. This prints the screen:

```
SAVE IMAGE "B:/screen.bmp"
RUN "B:/printer/printer.app", "-q -w 150 B:/screen.bmp"
```

### How It Is Laid Out

- Each page of text has a heading: the file's name, the date and time (if the clock is set), and the page number.
- A line longer than 80 characters goes on to the next line. It is broken at a space where there is one in its second half. Tabs in a file go to every fourth column. On `LPT1:` it is `OPTION TAB` that says where they go: see above.
- Accented letters are printed from files in Latin-1 or UTF-8. A character the font does not have is printed as `?`.
- Each picture has a page to itself, in the middle, with no heading. It is as big as fits with its shape kept, unless `-w` says how wide it is to be. The biggest is 204 x 291 mm on A4, and 210 x 273 mm (8.3 x 10.8 inches) on letter; it is a little smaller on a laser printer, and on an AirPrint printer that says it needs wider margins.
- A photo that the camera marked as taken sideways or upside down is turned the right way up.
- Any size of picture can be printed: one much larger than memory is read a part at a time. A small one is made bigger by repeating its dots, so a screen shot keeps its sharp edges. Only an interlaced PNG and a compressed BMP have to be held whole, so a very large one may be refused for want of memory.

### If It Does Not Print

<!-- widths: 38,62 -->
| Message | What to do |
|---|---|
| no Wi-Fi network is joined | Set the network with `OPTION WIFI` |
| no answer, or nothing there | The printer is off, asleep, or has another address. Try once more, then switch the printer off and on: some lose the Wi-Fi in their sleep. If its address has changed, use `-a` again |
| it is this computer's own address | Give the printer's address, not the one that the board says is its own when it joins the Wi-Fi |
| refused | That address is not a printer that takes jobs that way, or it is busy. Try `ipp:` or `lpr:` before the address |
| it takes only encrypted connections | See *AirPrint* above |
| it did not answer as an AirPrint printer does | Leave out `ipp:`, or try `lpr:` |
| will not take a job for a queue called lp | The printer's queue has another name: `-a lpr:ADDRESS/NAME` |
| the printer has taken nothing for a minute | Look at the printer: paper, ink or a jam. It goes on when that is put right |
| it took the job, but did not finish its answer | Most likely everything is printed: look whether the last page is there |
| it took the job, but broke the connection, or the printer broke it at the end of the job | The last part may be missing, or all of a short job: look at the paper, and print it again if so |

With a plain address (port 9100) the printer does not say that it has the job. If it is switched off, or loses its network, just as the last part is sent, the program cannot tell, and says that the job was sent. With `ipp:` or `lpr:` the printer answers for it.

## TrueType Fonts

MMBasic can write with TrueType fonts, the .ttf files that a PC uses: any size from 6 to 250 pixels, with smooth edges, in any colour and over any picture. LOAD FONT, TEXT, FONT and PRINT do it; there are no new commands to learn but FONT CLOSE.

```
LOAD FONT "DejaVuSans"
TEXT 160, 100, "Hello", "CM", 8, 60, RGB(yellow), -1
```

### What It Needs

Firmware V8.00.00RC10 or later (PicoMitePC3, PicoMiteHDMIUSB, PicoMiteHDMIUSBWEB, PicoMitePicoCalc or WebMiteRP2350USB), and the folder `ttf` of the programs zip that comes with it, copied to the SD card as `B:/ttf` (or to `A:/ttf`, where the module is looked for first). It holds the module `ttf.mod`, which draws the letters, and four free fonts:

<!-- widths: 35,65 -->
| File | What it is |
|---|---|
| `DejaVuSans.ttf` | Plain letters, each of its own width |
| `DejaVuSans-Bold.ttf` | The same, bold |
| `DejaVuSerif.ttf` | Letters with serifs, each of its own width |
| `DejaVuSansMono.ttf` | Letters all of one width |

Other .ttf files can be put there too, if their licence lets you. OpenType fonts whose files end in .otf cannot be used.

`RUN "B:/ttf/ttfdemo.bas"` shows what can be done. A key goes on to the next page, and so do 10 seconds. On HDMI it uses MODE 4, and `RUN "B:/ttf/ttfdemo.bas", "3"` shows it in MODE 3, 640x480 in 16 colours (2 and 5 can be given too).

### Loading a Font

```
LOAD FONT file$ [, [#]font [, size [, smooth]]]
```

- `file$`: a name with no folder is looked for in the current folder, then in `A:/ttf`, then in `B:/ttf`. The `.ttf` can be left out.
- `font`: its number, 2 to 5 or 8 to 16. It is 8 if none is given. A built-in font with that number comes back when the TrueType one is closed.
- `size`: the height of its lines in pixels, 6 to 250. It is 20 if none is given.
- `smooth`: 1 (the default) for smooth edges, 0 for sharp ones.

A font file in MMBasic's own form (.fnt) still loads into font 8 with `LOAD FONT file$`, in place of the one loaded there before.

A font that cannot be loaded leaves the one that had its number. A TrueType font stays loaded until FONT CLOSE, the next RUN, CHAIN or NEW, or EDIT or FILES at the prompt. That is the same for one loaded in a program and one loaded at the command prompt.

**Fixed or proportional letters.** There is no setting for this: it is how the font is made. Load `DejaVuSansMono` for letters that are all of one width, or one of the others for letters that each have their own.

### Writing with It

```
TEXT x, y, text$ [, align$] [, font] [, size] [, colour] [, background]
FONT [#]font [, size]
```

- `font` can be the font's name in quotes in place of its number: `TEXT 160, 20, t$, "CT", "DejaVuSerif", 48`. If the font is not loaded yet, this loads it, as the first free number from 10 to 16.
- `size` from 1 to 5 multiplies the size that the font was loaded with, and 6 to 250 is the height in pixels. Left out, it is the size it was loaded with (in TEXT, the size that FONT gave if it is the current font).
- `background` of -1 draws only the letters, over what is on the screen, their edges mixed with it. (A panel that cannot be read back gets a black background, as with the built-in fonts.)
- The alignments and turns of TEXT (`"CM"`, `"LTU"` and so on) work as they do with the built-in fonts.

After FONT, PRINT writes with the font too, and so do the GUI controls that are made after it:

- A comma goes to the next stop. The stops are eight widths of "0" apart, so columns line up.
- TAB(n) and spaces do not make columns with a proportional font, as they count characters. Use commas, PRINT @ or DejaVuSansMono.
- A line that is too long goes on to the next one, before the character that does not fit.
- FILES in a program goes back to font 1, as it does from a built-in font. The TrueType font is still loaded.
- What is typed to INPUT and LINE INPUT appears in the prompt's font.

FONT at the command prompt takes built-in fonts only. TEXT works there with any.

### How Wide Is It?

```
MM.INFO(TEXT WIDTH text$ [, font [, size]])
MM.INFO(TEXT FIT text$, pixels [, font [, size]])
```

The first is the width of the text in pixels. The second is how many of its characters go into that many pixels, up to the end of a word if there is one. They work with the built-in fonts too. This sets a paragraph:

```
DO WHILE t$ <> ""
  n = MM.INFO(TEXT FIT t$, 300, 8, 24)
  TEXT 20, y, LEFT$(t$, n), "LT", 8, 24, RGB(white), -1
  t$ = MID$(t$, n + 1)
  y = y + 24
LOOP
```

### Accents and Other Letters

MMBasic keeps only the plain characters of a program's own text, so é or ° between quotes in a program does not arrive as it was typed. Give its number instead, with CHR$ or, after OPTION ESCAPE, with a backslash and three figures:

```
TEXT 10, 10, "21.5" + CHR$(176) + "C", "LT", 8
OPTION ESCAPE
TEXT 10, 50, "21.5\176C, 4.50 \128, caf\233", "LT", 8
```

<!-- widths: 17,17,17,17,16,16 -->
| Sign and number | | | | | |
|---|---|---|---|---|---|
| ° 176 | euro 128 | £ 163 | © 169 | ± 177 | µ 181 |
| é 233 | è 232 | ê 234 | à 224 | ç 231 | ñ 241 |
| ä 228 | ö 246 | ü 252 | ß 223 | å 229 | ø 248 |
| ½ 189 | ² 178 | × 215 | ÷ 247 | dash 150 | bullet 149 |

These are the numbers of Windows-1252. Text that a program reads from a file or gets from the network may be in UTF-8 too: a string whose bytes are all valid UTF-8 is shown as that, with every letter that the font has.

### If Something Is Wrong

- */ttf/ttf.mod is not on A: or B:*: the `ttf` folder of the programs zip is not on either drive.
- *TrueType fonts need PSRAM*: the board has none, or it is not enabled (OPTION PSRAM PIN).
- *That font number is the prompt's*: it is the font of the command prompt. Give the TrueType font another number.

### Closing a Font

```
FONT CLOSE [#]font | name$ | ALL
```

This gives its memory back.

### Memory

All of it is in the PSRAM: none of the memory inside the chip, which fast programs need, is used. A font takes the size of its file (340 to 760 KB for the four here), and the same file loaded under two numbers takes it once. The module takes about 400 KB with the memory that it works in.

LOAD CONTEXT leaves the fonts as they are.

### Colours

The more colours a mode has, the smoother the edges. On HDMI they are sharp in MODE 1 (two colours) and MODEs 2 and 3 (16 colours), a little smooth in MODE 5 (256) and smooth in MODE 4 (32768). A panel shows them as smooth as its own colours let it.

In a layer (FRAMEBUFFER LAYER) the edges of the letters are not mixed with the colour that is clear.

### Speed

The time to write a line of 30 letters, 16 pixels high, in milliseconds (a PC3 at 315 MHz with 640x480 HDMI, and a PicoCalc at 436 MHz):

<!-- widths: 25,28,25,22 -->
| Screen | TrueType, on a colour | Over a picture (-1) | Built-in font 4 |
|---|---|---|---|
| MODE 1 | 1.2 | 0.6 | 0.9 |
| MODEs 2 and 3 | 1.2 | 0.6 | 0.9 |
| MODE 4 | 0.7 | 0.7 | 0.8 |
| MODE 5 | 0.6 | 0.7 | 0.8 |
| PicoCalc | 2.0 | 1.9 | 0.3 |

The first use of each letter at a size takes longer. Letters over 64 pixels high are drawn afresh each time.

## Archives: zip, unzip, gzip and tar

Four programs for archives and compressed files, named after the tools they copy and taking the commonest of those tools' options: zip and unzip for .zip files, gzip for .gz, and tar for .tar and .tar.gz (or .tgz). With them you can unpack a .zip or .tar.gz you have downloaded (with curl, say), put a whole drive into one file as a backup, or squeeze a big log file.

### Installing Them

Copy the zip folder from the programs zip to the root of the SD card (B:/zip), or to A:. It holds zip.app, unzip.app, gzip.app and tar.app.

### Starting Them

As with curl, the options and the names come after the program's name, in one string:

```
RUN "B:/zip/unzip.app", "-l B:/games.zip"
```

A name may have * and ? in its last part, as FILES takes them: `B:/progs/*.bas`. A name with a space in it goes in double quotes, which in BASIC is Chr$(34). The programs work in the current folder, as MMBasic's own commands do: CHDIR first, or give whole names. `-h` lists a program's options.

### zip

```
RUN "B:/zip/zip.app", "-r B:/backup.zip A:/*"
```

makes B:/backup.zip of everything on A:, folders and all. If the archive is there already, the files are added to it, and any with the same name replaced.

<!-- widths: 20,80 -->
| Option | What it does |
|---|---|
| -r | Goes into folders, and everything in them |
| -j | Keeps only the files' names, not their folders |
| -0 | Stores the files without compressing them |
| -1 to -9 | Compresses faster, or smaller (-6 if none is given) |
| -u | Updates: only files that are new, or newer than the archive's copies |
| -d | Deletes the names given (with * and ?) from the archive |
| -x | Leaves out the files that match the names after it |
| -D | Makes no entries for folders |
| -q | Quiet |

The names are kept without their drive: A:/progs/x.bas is progs/x.bas in the archive. The new archive is written as backup.zip.tmp and put in place of the old one only when it is complete, so an error or Ctrl-C leaves the old one as it was. A small file that compressing would make bigger, such as a short BASIC program, is stored as it is.

### unzip

```
RUN "B:/zip/unzip.app", "B:/games.zip -d B:/games"
```

extracts everything in B:/games.zip into B:/games, making the folders it needs.

<!-- widths: 20,80 -->
| Option | What it does |
|---|---|
| -l | Lists the archive |
| -v | Lists it in detail: each file's method, compressed size and CRC |
| -t | Tests it: checks every file's CRC |
| -p | Shows the files on the screen, writing nothing: for a text file |
| -d folder | Extracts into that folder |
| -o | Overwrites files without asking |
| -n | Never overwrites a file |
| -j | Puts every file in the one folder, without the archive's folders |
| -x | Leaves out the names after it |
| -q | Quiet |

Names after the archive's choose what is extracted, or listed: `RUN "B:/zip/unzip.app", "games.zip *.bas"`. Here * matches across folders, as in unzip elsewhere, so *.bas is every .bas file in the archive.

Before it overwrites a file unzip asks: y (yes), n (no), A (all of them) or N (none of them). A name in the archive that would go outside the folder, such as ../x or /x, is skipped, as a protection against a harmful archive. Encrypted archives, and files compressed other than by deflate (bzip2, LZMA and the like) are not supported: those files are skipped, with a message.

### gzip

```
RUN "B:/zip/gzip.app", "B:/log.txt"
RUN "B:/zip/gzip.app", "-d B:/log.txt.gz"
```

The first makes B:/log.txt.gz, the second B:/log.txt again. As gzip does elsewhere, it deletes the file it has compressed or decompressed, unless -k is given. A .tgz becomes a .tar.

<!-- widths: 20,80 -->
| Option | What it does |
|---|---|
| -d | Decompresses |
| -k | Keeps the files given |
| -c | Decompresses to the screen (with -d), keeping the file |
| -f | Overwrites without asking, and compresses a .gz again |
| -t | Tests each file's CRC |
| -l | Lists each .gz's sizes and how much it saves |
| -1 to -9 | Compresses faster, or smaller (-6) |
| -v | Says how much each file saves |
| -q | Quiet |

### tar

```
RUN "B:/zip/tar.app", "-xzvf B:/project.tar.gz -C B:/project"
RUN "B:/zip/tar.app", "-czf B:/progs.tgz -C B:/ progs"
```

The first extracts a .tar.gz into B:/project; the second puts the folder B:/progs, and everything in it, into B:/progs.tgz. The letters may also be given without the dash, as `czvf`.

<!-- widths: 20,80 -->
| Option | What it does |
|---|---|
| -c | Creates an archive from the names given: folders and everything in them |
| -t | Lists an archive |
| -x | Extracts an archive |
| -f archive | The archive: always needed |
| -z | Compresses what -c writes with gzip. A name ending .tgz or .gz is compressed anyway, and -t and -x find out for themselves |
| -C folder | -c: the names are in that folder, and are kept without it. -x: extracts into it |
| -v | Each name as it goes; with -t, in detail |
| -k | Keeps the files that are there already, when extracting |

With -t and -x, names after the archive's choose the members, and a folder's name chooses all in it. tar writes the POSIX ustar format, with GNU's record for a long name, as GNU tar does, and reads those and the pax format of GitHub's downloads. Symbolic links and devices in an archive are skipped, as FAT has neither; a hard link is extracted as a copy of its file.

### What They Do Not Do

- **Dates.** Extracted files have the date and time they were written, not the archive's, and files on A: go into an archive with the current time: the firmware cannot yet set a file's date, nor give an A: file's to a program.
- No passwords or encryption; no bzip2, xz, LZMA or zstd; no .7z or .rar.
- A name with a character FAT cannot hold (such as : * ? " < > |) cannot be extracted.
- A path, its folders and name together, can have at most 127 characters, as in BASIC: extract an archive with very long names into a folder near the root.

### When They End

Each ends by itself. Ctrl-C stops it, and nothing half written is left: zip leaves the old archive as it was, and unzip, gzip and tar remove the file they were writing. A non-zero code is reported by MMBasic, as `B:/zip/unzip.app ended with code 1`:

<!-- widths: 15,85 -->
| Code | What it means |
|---|---|
| 0 | All was done |
| 1 | Done, with warnings: a name that matched nothing, a file skipped |
| 2 | An error: what was asked for was not done |
| 130 | Ctrl-C was pressed |

### Speed

On a PicoComputer 3, 1.3 MB of files of all kinds took 4.4 seconds to zip and 3.1 to unzip, 4.4 to put into a .tar.gz and 3.0 to take out. gzip -9 compresses a 1 MB text file in 2.8 seconds, and decompresses it in 1.5.

## SQL Databases

`sql.mod` is SQLite 3.47.0, the database engine of MMBasic's `SQL` command and `SQL(` function, which give BASIC programs SQL databases on the SD card (B:) or a USB flash drive (C:); a database on A: is refused. It is not a program to `RUN`: `SQL OPEN` loads it from `A:/sql`, or else from `B:/sql`, and `SQL CLOSE` unloads it. So the `sql` folder must be on A: or B: for SQL to work. While a database is open SQLite takes about 2.6 MB of the heap in the PSRAM, and a stack of its own of 16 KB.

```
SQL OPEN "B:/data/club.db"
```

The manual *SQL Databases in PicoMite MMBasic* (`SQL_Databases.pdf`, in the supplementary manuals) describes it all.

### The Example

`computers.db` is a sample database, a table of home computers, and `computers.bas` the manual's example program for it, which reads its rows into a TYPE:

```
RUN "B:/sql/computers.bas"
```

### sql.app

`sql.app` runs SQL statements on a database at the command prompt, each row a line:

```
RUN "B:/sql/sql.app", "B:/sql/computers.db SELECT name, year FROM computer"
```

`-h` lists the columns' names first, and `@` and a file's name runs the statements in the file.

## Neural Networks

A neural network is a program that has learned to do something from examples, rather than being told how step by step. The networks here have learned to name a handwritten digit, to say what is in a photograph, and to say whether there is a person in it. The `nn` folder has two BASIC programs to try them with, four networks ready to use, and `nn.mod`, the engine that runs them, which your own programs can use too. They come from the Colour Maximite 2, where they were written first.

`nn_xor.bas` and the networks need V8.00.00RC5 or later, which has the MATH commands for neural networks; `nn_digits.bas` runs on any V8.00.00, but its network takes about 400 KB, so it needs a board with PSRAM. `nn.mod` is a USER module: it runs on the boards that run the other programs in this guide. The programs were written for a 640x480 screen and have been tried on a PicoComputer 3; on a VGA or HDMI screen they use MODE 3, with 16 colours.

### Installing It

Copy the `nn` folder to the root of the SD card, so that its module is `B:/nn/nn.mod`.

<!-- widths: 22,78 -->
| File | What it is |
|---|---|
| nn.mod | TinyMaix, the engine that runs the networks, as a USER module. |
| nn_digits.bas | Draw a digit, and a network says which it is. `nn_digits.bin` holds its network, and `nn_dtest.bin` and `nn_dtest.txt` its test. |
| nn_xor.bas | A small network learns while you watch. |
| models | Four networks for `nn.mod` (`.tmdl` files), and the names of the things two of them recognise (`cifar10.txt` and `mbnet128.txt`, a name a line). |

### Drawing a Digit

```
DRIVE "B:" : CHDIR "/nn"
RUN "nn_digits.bas"
```

Draw a digit in the grid with the left button of a USB mouse, or move the cross with the cursor keys and draw with SPACE. As you draw, the bars on the right show how sure the network is of each digit, and its answer is written below them.

<!-- widths: 30,70 -->
| Key or button | What it does |
|---|---|
| Left button, or SPACE | Draws |
| Cursor keys | Move the cross |
| Right button, or C | Clears the grid |
| S | Saves the screen as nn_digits.bmp |
| Q | Ends the program |

Draw the digit any size, anywhere in the grid: the program makes it the size and puts it in the place that the digits the network learned from had, before the network sees it. Its network was trained on the MNIST digits, written by hand on paper, so a digit drawn as you would write it does best. Each drawing takes about 0.2 seconds to recognise on a PicoComputer 3.

`RUN "nn_digits.bas", "TEST"` checks the network on 200 of MNIST's test digits instead, and says how many it gets right: 197.

### Watching a Network Learn

```
DRIVE "B:" : CHDIR "/nn"
RUN "nn_xor.bas"
```

A network with two inputs, four hidden units and one output learns XOR, which is 1 when exactly one of two inputs is 1. The square on the left is its answer for every pair of inputs from 0 to 1: blue for 0 and yellow for 1, its four corners the examples it learns from. On the right, its error falls as it learns. It takes about 16 seconds; press a key at the end. If the firmware is too old for it, it says so and ends.

### Naming What Is in a Picture

`nn.mod` gives MMBasic the USER commands below. This program shows a photograph, reads its pixels into an array, and has mbnet128, which knows 1,000 kinds of object, name what is in it:

```
DIM INTEGER w, h, c, n, best, i, px, py, v
DIM p, s$
MODE 4
USER LOAD "B:/nn/nn"
USER MODEL "B:/nn/models/mbnet128.tmdl"
USER INFO w, h, c, n
DIM x(c - 1, w - 1, h - 1), y(n - 1)
LOAD PNG "B:/photos/cat.png"
FOR py = 0 TO h - 1
  FOR px = 0 TO w - 1
    v = PIXEL(px, py)
    x(0, px, py) = (v >> 16) / 255
    x(1, px, py) = ((v >> 8) AND 255) / 255
    x(2, px, py) = (v AND 255) / 255
  NEXT
NEXT
USER RUN x(), y()
p = MATH(MAX y(), best)
OPEN "B:/nn/models/mbnet128.txt" FOR INPUT AS #1
FOR i = 0 TO best : LINE INPUT #1, s$ : NEXT
CLOSE #1
PRINT s$; ","; INT(p * 100); "% sure"
USER CLOSE
```

The picture should be the size the network takes, 128 by 128 pixels for mbnet128, and does best when the object fills most of it. `LOAD JPG` works as well as `LOAD PNG`. On a VGA or HDMI screen MODE 4 shows the picture in full colour: in MODE 1, 2 or 3 its colours would be too few for the network. Reading the pixels takes about a second in BASIC on a PicoComputer 3. On the Colour Maximite 2 the NN command reads a picture or the screen by itself; `nn.mod` on the PicoMite takes its input only in an array.

<!-- widths: 36,64 -->
| Command | What it does |
|---|---|
| USER LOAD "B:/nn/nn" | Loads `nn.mod` |
| USER MODEL file$ | Reads a network (a `.tmdl` file) |
| USER INFO w, h, c, n | Gives the width, height and colours (1 or 3) of the picture the network takes, and its number of outputs |
| USER RUN in(), out() | Runs the network on `in()`, w x h x c numbers from 0 to 1 in an array dimensioned (c - 1, w - 1, h - 1), and puts its outputs in `out()`: for these networks, how likely each answer is |
| USER READ file$, a() [, type [, offset]] | Reads a file of numbers into an array: FLOAT (32-bit, the default), DOUBLE (64-bit) or BYTE (0 to 255), from byte `offset` (0) |
| USER STAT | Prints the network's layers |
| USER TIME t, or USER(TIME) | The last USER RUN's time in mS: the network alone |
| USER FREE | Lets the network go |
| USER CLOSE | Unloads `nn.mod`, and the network with it |

The four networks, and the time USER RUN takes for each on a PicoComputer 3 at 315 MHz:

<!-- widths: 14,46,22,18 -->
| Network | What it does | Picture | Time |
|---|---|---|---|
| mnist | Names a handwritten digit | 28 x 28 grey | 0.6 mS |
| cifar10 | Names one of ten kinds of thing: an aeroplane, a car, a bird, a cat, a deer, a dog, a frog, a horse, a ship or a lorry (`cifar10.txt`) | 32 x 32 colour | 113 mS |
| vww96 | Says whether there is a person in the picture: output 1 is a person, 0 none | 96 x 96 colour | 217 mS |
| mbnet128 | Names one of 1,000 kinds of object (`mbnet128.txt`) | 128 x 128 colour | 357 mS |

`nn.mod` takes 1 MB of the heap in the PSRAM when USER LOAD loads it, which holds even mbnet128 (485 KB) and its working memory; USER CLOSE gives it back. RUN, NEW, LOAD and CHAIN take it with the heap; the next USER command loads it again by itself, but without its network, so a program reads its network with USER MODEL each time it runs. One network is open at a time.

### Networks of Your Own

The MATH commands SIGMOID, TANH, SOFTMAX, V_OUTER, CONV2D and POOL, in the User Manual, let a BASIC program write and even train small networks, as `nn_xor.bas` does.

To run a network of your own with `nn.mod`, train it on a PC with Keras (TensorFlow 2.14 or earlier), convert it to an INT8 `.tflite` file with some of its inputs as samples, and convert that to a `.tmdl` file with TinyMaix's tool tflite2tmdl (github.com/sipeed/TinyMaix). `nn_digits.bas`'s network was trained by `train_digits.py`, in the firmware's source (`apps/nn`), which needs Python and numpy and fetches the MNIST digits itself.

### If Something Goes Wrong

<!-- widths: 40,60 -->
| Message | What to do |
|---|---|
| Could not find the file (USER LOAD) | Copy the `nn` folder to the root of the SD card. |
| No model: USER MODEL first | Read a network with USER MODEL before USER RUN. RUN and NEW let the network go. |
| ... is not a TinyMaix model | USER MODEL takes `.tmdl` files only. |
| ... is not an INT8 model | `nn.mod` runs TinyMaix's INT8 networks only, not its FP32 or FP16 ones. |
| The model needs n KB: more than the module has free | The network is bigger than `nn.mod`'s 1 MB. |
| The model's input is n numbers; the array has m | Dimension the input array as USER INFO says. |
| RUN SCREEN and PICTURE are not on the PicoMite | Read the picture into an array, as above. |
| Working memory needs n KB: more than the module has | The network needs more than `nn.mod`'s 1 MB to run. |
| nn_xor needs MATH SIGMOID and MATH V_OUTER | Update the firmware. |

## GitHub

GitHub (github.com) keeps programs safe on the internet, with every version that has been saved, and lets you work on them from a PC as well. MMBasic's GIT command keeps a folder of the SD card in step with a repository on GitHub: GIT CLONE copies one to the card, GIT PUSH sends your changes back as a new version, and GIT PULL brings in changes made elsewhere. GIT is part of MMBasic; the git folder holds the module it loads and the certificates it checks GitHub with. The User Manual's chapter GitHub has the commands in full, and the setting up step by step. GIT is the Colour Maximite 2's, and a folder works the same way on both.

GIT is in the PicoMitePC3, PicoMitePicoCalc and WebMiteRP2350USB firmware from V8.00.00RC6, and in the PicoMiteHDMIUSBWEB from V8.00.00RC7, and needs the Wi-Fi (`OPTION WIFI`).

### Installing It

Copy the git folder to the SD card. `roms.bas`, in the root of the programs zip, then copies it to the A: drive, or you can do it at the command prompt:

```
MKDIR "A:/git"
COPY "B:/git/*" TO "A:/git"
```

<!-- widths: 22,78 -->
| File | What it is |
|---|---|
| git.mod | GIT's side of GitHub, which GIT loads by itself (it may stay in `B:/git` instead) |
| cacert.pem | The root certificates GitHub's identity is checked against: it must be in `A:/git` |
| README.txt | A short version of this chapter |

GIT also needs the clock to be right, as GitHub's certificate is valid only between two dates. The PicoMitePicoCalc and the WebMiteRP2350USB set it by NTP as they start. On a PicoComputer 3 its real time clock keeps it (`OPTION RTC AUTO ENABLE`); otherwise set it after switching on with:

```
WEB NTP
```

### Setting Up GitHub

Do these steps once, on a PC (or a tablet) with a web browser.

**An account.** Go to github.com and click Sign up. It is free, and so are private repositories.

**A repository.** Click the + at the top right of GitHub's page, then New repository. Give it a name, such as mygame, choose Private or Public, and click Create repository. Its full name is your account's name and its own, as in yourname/mygame: GIT uses that name. A repository is one folder of the card.

**An access token.** GIT signs in to GitHub with an access token, not your password: a long string of characters that stands for you, for the repositories you choose, until a date you choose. Reading a public repository needs none; anything else does. To make one:

1. On github.com click your picture at the top right, then Settings.
2. At the bottom of the list on the left, click Developer settings.
3. Click Personal access tokens, then Fine-grained tokens, then Generate new token.
4. Token name: PicoMite (any name will do). Expiration: how long it is to work for; when it runs out, make another in the same way.
5. Resource owner: your account. Repository access: Only select repositories, and choose the repositories the PicoMite is to use. (More can be added later: open the token, click Edit, and add them. The token itself does not change.)
6. Permissions: under Repository permissions set Contents to Read and write. Nothing else is needed.
7. Click Generate token. GitHub shows the token once: it begins github_pat_. Copy it now.

**The token on the A: drive.** GIT reads it from `A:/git/token`, a text file with the token alone on its first line. On a PC, paste the token into Notepad, press Enter, and save the file as token, with no extension: set Save as type to All files, or Notepad calls it token.txt. Copy it into the git folder of the SD card, copy the folder to A: as above, and delete it from the card (`KILL "B:/git/token"`): A: is the PicoMite's own flash, which is not as easily lost as a card.

**Keep it safe.** The token is plain text on A:: anyone with the PicoMite can use it until it runs out. Give it only the repositories it needs, never put it in a repository's folder, and if the PicoMite is lost delete the token on GitHub (on the same page, the token, Delete): it stops working at once.

### The First Clone

Go to the folder that is to hold the repository's folder, and clone it:

```
> CHDIR "B:/"
> GIT CLONE "yourname/mygame"
Cloning yourname/mygame, branch main, commit 3f2a1c4: 2 files
  README.md
  mygame.bas
2 files, 1532 bytes in 4211 ms into B:/mygame
```

The folder is named after the repository. Work in it as usual, with EDIT, RUN and SAVE, then:

<!-- widths: 28,72 -->
| Command | What it does |
|---|---|
| GIT STATUS | Lists the files you have changed, added or deleted |
| GIT PUSH "message" | Sends them to GitHub as one new version, described by the message |
| GIT PULL | Brings in changes made on GitHub, or from a PC, since |
| GIT LOG | Lists the latest versions |

If you work on the repository from a PC too, GIT PULL before you start and GIT PUSH when you have finished. A file changed in both places is kept as you have it, with GitHub's version beside it, its name ending .remote: put what you want of it into your file, delete the .remote file, and GIT PUSH.

GIT PULL replaces a file only when the whole of the new one has arrived, so a connection that is lost leaves the file as it was: GIT PULL again. This, and files whose names were changed on GitHub only between capitals and small letters, need the git.mod of the V8.00.00RC9 programs zip. The older one could lose or damage such a file.

On a PicoComputer 3, a clone of nine files, one of them 300 KB, took 8 seconds, and a push of four changes 5 seconds.

### Leaving It

Each GIT command ends when it has finished, and Ctrl-C stops one part way. GIT keeps its module loaded, with 1 MB of the memory for variables (from the PSRAM), until GIT CLOSE, RUN or NEW. A program's own USER module stays loaded beside it.

### When Something Goes Wrong

The User Manual's chapter GitHub has a list of what GIT says and what to do. The usual ones:

- **GIT needs git.mod in A:/git or B:/git**: copy the git folder to the SD card and to A:, as above.
- **Token refused (401: Bad credentials)**: the token in `A:/git/token` is wrong or has run out. Check the file, or make a new token.
- **GitHub 403: Resource not accessible by personal access token**: the token does not include this repository, or does not have Contents: Read and write. Edit the token on GitHub.
- **Certificate refused: clock ... right? WEB NTP sets it**: set the clock with WEB NTP.
- **GIT PULL first**: something has changed on GitHub since your last pull: GIT PULL, then GIT PUSH again.

## Appendix A: Licences and Source Code

The programs and games are free software or freely distributable, each under its own licence. The licences are in the `licences` folder of the zip.

### MicroPython

MicroPython (MIT), ulab (MIT), usqlite (MIT), SQLite (public domain), micropython-lib's modules (MIT) and Mbed TLS (Apache-2.0): `micropython-LICENSE.txt`, `micropython-lib-LICENSE.txt`, `ulab-LICENSE.txt`, `usqlite-LICENSE.txt` and `MbedTLS-LICENSE.txt`. Its source is github.com/UKTailwind/micropython, branch picomite (ports/picomite).

### Doom

`doom.app`: the GNU GPL version 2 (`GPL-2.0.txt`). Its source is doomgeneric (github.com/ozkl/doomgeneric) at the commit named in `apps/doom/make.py` of the firmware's repository (github.com/UKTailwind/PicoMite), with the files of that folder.

`freedoom1.wad`: copyright the Freedoom project's contributors, under the BSD 3-Clause licence (`Freedoom-COPYING.txt`).

### Heretic

`heretic.app`: the GNU GPL version 2 (`GPL-2.0.txt`). Its source is frank-heretic, copyright (c) 2024-2025 Mikhail Matveev (github.com/rh1tech/frank-heretic), at the commit named in `apps/heretic/make.py` of the firmware's repository, with the patches and the files in `apps/heretic`. It is Chocolate Heretic, on doomgeneric, from Raven Software's source, which is under the GPL.

`heretic1.wad`, the shareware episode: copyright Raven Software and id Software. Its licence (`Heretic-LICENSE.txt`, the shareware release's LICENSE.DOC) lets it be passed on electronically, compressed and free of charge, and not sold or changed. The full game's `heretic.wad` is not in the zip.

### Hexen

`hexen.app`: the GNU GPL version 2 or later (`GPL-2.0.txt`). Its source is frank-idtech1, copyright (c) 2024-2025 Mikhail Matveev (github.com/rh1tech/frank-idtech1), at the commit named in `apps/hexen/make.py` of the firmware's repository, with the patches and the files in `apps/hexen`. It is Chocolate Hexen, on doomgeneric, from Raven Software's source, which is under the GPL.

The game data is not part of it: `hexen.wad` is copyright Raven Software and id Software, and the 4-level demo has no licence to pass it on.

### The NES Emulator and Its Games

`nes.app`: frank-nes, copyright (c) 2026 Mikhail Matveev, the GNU GPL version 3 (`GPL-3.0.txt`); QuickNES, the GNU LGPL version 2.1 or later (`LGPL-2.1.txt`). Its source is github.com/rh1tech/frank-nes at the commit named in `apps/nes/make.py` of the firmware's repository, with the patches and the files in `apps/nes`.

`nova.nes`: Nova the Squirrel 1.0.6a, by NovaSquirrel. Its code is under the GNU GPL version 3 or later (`GPL-3.0.txt`), and its graphics and levels under Creative Commons BY-NC-SA 4.0. Its source is github.com/NovaSquirrel/NovaTheSquirrel.

`thwaite.nes`: Thwaite 0.04, by Damian Yerrick, the GNU GPL version 3 or later (`GPL-3.0.txt`). Its source is github.com/pinobatch/thwaite-nes.

### The Game Boy

`gameboy.app`: MIT (`LICENSE.txt` in its folder, or in Game_Boy_Emulator.zip). It is pico-gameboy 3.4.9 by DnCraptor, copyright (c) 2023 Ilya Maslennikov, with Peanut-GB, copyright (c) 2018-2023 Mahyar Koshkouei, its colours by Vincent Mistler, and minigb_apu, copyright (c) 2017 Alex Baines and (c) 2019 Mahyar Koshkouei. Its source is github.com/DnCraptor/pico-gameboy at the commit named in `apps/gameboy/make.py` of the firmware's repository, with the files in `apps/gameboy`. No game and no boot ROM comes with it. Game Boy is a trademark of Nintendo, who have no part in this.

### The BBC Micro

`bbc.app`: frank-micro by Mikhail Matveev, the GNU GPL version 3 (`GPL-3.0.txt`), with B-em by Tom Walker and others in it, through Graham Sanderson's version for the Pico, the GNU GPL version 2 or later (`GPL-2.0.txt`). Its source is github.com/rh1tech/frank-micro at the commit named in `apps/bbc/make.py` of the firmware's repository, with the patches and the files in `apps/bbc`.

The BBC's ROMs built into `bbc.app` are not under the GPL. The Model B's OS 1.20, BASIC 2 and DFS 2.26, and the Master 128's MOS 3.20 with BASIC 4, VIEW, ViewSheet, Edit, Terminal, ADFS and DFS, are copyright Acorn Computers and those who now hold its rights. They are built in as frank-micro has them, for emulation and preservation, as other BBC emulators include them. No permission has been obtained.

### The ZX Spectrum

`spectrum.app`: pico-spec by DnCraptor, from ESPectrum by Víctor Iborra and David Crespo, with José Luis Sánchez's Z80 emulation, the GNU GPL version 3 (`GPL-3.0.txt`). Its source is github.com/DnCraptor/pico-spec at the commit named in `apps/spectrum/make.py` of the firmware's repository, with the patches and the files in `apps/spectrum`. miniz and the WD1793 emulation in it are under the MIT licence (`spectrum-MIT.txt`). Its MP3 decoder is RealNetworks' Helix through picomp3lib, under the RealNetworks Public Source License (`Helix-MP3-LICENSE.txt`, `Helix-MP3-RPSL.txt` and `picomp3lib-LICENSE.txt`), with its source in pico-spec's `drivers/picomp3lib`.

The ROMs built into `spectrum.app` are not under the GPL. Of the Sinclair and Amstrad ROMs (the 48K, 128K, +2 and their Spanish versions), Amstrad have kindly given their permission for the redistribution of their copyrighted material but retain that copyright (Cliff Lawson of Amstrad, comp.sys.sinclair, 31 August 1999). Their copyright messages are not altered, and no one may charge for them. That permission does not cover the others: TR-DOS, Mr Gluk's reset service, Paul Farrow's ZX81 ROM and the Byte, Pentagon and Profi ROMs. They are as pico-spec has them, and belong to their authors.

### The ZX81 and ZX80

`zx81.app`: picozx81 by Ian Jordan, from sz81 and z81 by Ian Collier, Russell Marks and others, the GNU GPL version 2 or later (`LICENSE.txt` in ZX81_Emulator_Test.zip, which has the source too). Its source is github.com/ikjordan/picozx81 at the commit named in `apps/zx81/make.py` of the firmware's repository, with the patches and the files in `apps/zx81`. No ROM and no Sinclair software comes with it.

### The Commodore 64

`c64.app`: frank-c64 by Mikhail Matveev, from Frodo by Christian Bauer, the GNU GPL version 2 or later (`GPL-2.0.txt`). Its source is github.com/rh1tech/frank-c64 at the commit named in `apps/c64/make.py` of the firmware's repository, with the patches and the files in `apps/c64`.

The ROMs built into `c64.app` are not under the GPL. The C64's BASIC, KERNAL and character ROMs and the 1541's DOS ROM are copyright Commodore Business Machines and those who now hold its rights. They are built in as frank-c64 has them, as other C64 emulators include them. No permission has been obtained.

`hello.prg` and `test.d64`, the examples, are the firmware's own, under the MIT licence.

### The Apple //e

`apple2.app`: frank-apple by Mikhail Matveev, with Michel Pollet's MII emulator in it, both under the MIT licence (`frank-apple-LICENSE.txt`). Its source is github.com/rh1tech/frank-apple at the commit named in `apps/apple2/make.py` of the firmware's repository, with the patch and the files in `apps/apple2`.

The ROMs built into `apple2.app` are not under the MIT licence. The Apple //e's ROMs are copyright Apple Computer, Inc. and those who now hold its rights. They are built in as frank-apple has them, as other Apple //e emulators include them. No permission has been obtained.

### The TRS-80

`trs80.app`: sdltrs by Mark Grebe and Jens Guenther, the BSD 2-Clause licence (`sdltrs-LICENSE.txt`); xtrs by Tim Mann and others, which it is made from, its own licence (`xtrs-LICENSE.txt`). Its source is gitlab.com/jengun/sdltrs at the commit named in `apps/trs80/make.py` of the firmware's repository, with the patches and the files in `apps/trs80`. The Model 4P boot ROM built in is copyright 1999 Peter W. Cervasio, free to copy, change and use with its notice. No Tandy ROM and no TRS-80 software comes with it.

### The Jupiter Ace

`ace.app`: pico-jupiter-ace by Blair Leduc, the GNU GPL version 3 (`GPL-3.0.txt`). Its source is github.com/BlairLeduc/pico-jupiter-ace at the commit named in `apps/ace/make.py` of the firmware's repository, with the patch and the files in `apps/ace`.

The Ace's ROM built into `ace.app` is not under the GPL. It was written by Jupiter Cantab, the company of Richard Altwasser and Steven Vickers. When Jupiter Cantab went into liquidation, Boldfield Computing bought its remaining stock and assets, and in 1998 Paul Downham of Boldfield wrote to Edward Patel, the author of the xAce emulator: "I seem to remember that we gave the ROM listing away, but I am sure nobody is going to get upset about the emulator". The whole email is in `JupiterAce-ROM-COPYING.md`. It is informal, and it does not show that the ROM's copyright passed to Boldfield, but it is what Ace emulators have relied on for more than 25 years. The ROM is built in as pico-jupiter-ace has it, which checks it by its SHA-1, 597ba8a15a292688333c84dc9fd35172abe5e7e6.

### The Dragon 32 and Dragon 64

`dragon.app`: XRoar by Ciaran Anscomb, the GNU GPL version 3 or later (`GPL-3.0.txt`). Its source is XRoar 1.13.1 from www.6809.org.uk/xroar, as `apps/dragon/make.py` of the firmware's repository fetches it and checks it by its SHA-256, with the patches and the files in `apps/dragon`. No Dragon ROM and no Dragon software comes with it. `blank.vdk` is an empty disk image made for the firmware.

### The Acorn Atom

`atom.app`: Atomulator by Tom Walker and David Banks (hoglet67), with AtoMMC by SirMorris and Phill Harvey-Smith as Atomulator has it, and the program around them, under the GNU GPL version 2 (`GPL-2.0.txt`); with miniz, under the MIT licence (`miniz-LICENSE.txt`). Their source is github.com/hoglet67/Atomulator at the commit named in `apps/atom/make.py` of the firmware's repository, with the patches and the files in `apps/atom`. No Acorn ROM and no Atom software comes with it.

### The Acorn Electron

`electron.app`: esp32electron and the 6502 emulation of esp32emu, both by Robert Lucencic, and the program around them, all under the MIT licence (`esp32electron-LICENSE.txt`); with miniz, also under the MIT licence (`miniz-LICENSE.txt`). Their source is github.com/rlucencic/esp32electron and github.com/rlucencic/esp32emu at the commits named in `apps/electron/make.py` of the firmware's repository, with the patches and the files in `apps/electron`. No Electron ROM and no Electron software comes with it.

### The MSX

`msx.app`: esp32msx and the Z80 emulation of esp32emu, both by Robert Lucencic, and the program around them, all under the MIT licence (`esp32msx-LICENSE.txt`). Their source is github.com/rlucencic/esp32msx and github.com/rlucencic/esp32emu at the commits named in `apps/msx/make.py` of the firmware's repository, with the patches and the files in `apps/msx`.

C-BIOS 0.34, the BIOS built into `msx.app`, is by BouKiCHi, Reikan, Maarten ter Huurne, Albert Beevendorp and others, under the BSD 2-Clause licence (`C-BIOS-LICENSE.txt`). Its ROMs are those in openMSX's repository, checked by their SHA-1s. No MSX BIOS, BASIC or disk ROM of Microsoft's or of an MSX's maker comes with it.

### The Amiga Player

`amiga.app`: pico-amiga by drewpo28, the GNU GPL version 3 (`GPL-3.0.txt`), with the Musashi 68000 emulation by Karl Stenerud, the MIT licence (`Musashi-LICENSE.txt`). Its source is github.com/drewpo28/pico-amiga at the commit named in `apps/amiga/make.py` of the firmware's repository, with the patches and the files in `apps/amiga`. Its .ipf reader is one of those files, and follows MAME's (Olivier Galibert, BSD 3-Clause) for the gaps and densities.

No Kickstart, no Workbench and no game comes with it. They belong to their owners.

### CP/M

`cpm.app`: RunCPM by Mockba the Borg (Marcelo Dantas), the MIT licence (`RunCPM-LICENSE.txt`). Its source is github.com/MockbaTheBorg/RunCPM at the commit named in `apps/cpm/make.py` of the firmware's repository, with the files in `apps/cpm`. Its terminal is libvterm by Paul Evans, the MIT licence (`libvterm-LICENSE.txt`), with the Spleen fonts by Frederic Cambus, the BSD 2-Clause licence (`spleen-LICENSE.txt`), which `apps/vt100` fetches and patches.

CP/M 2.2, and its own programs on drive A, are Digital Research's: free to copy and pass on since 2022 by permission of DRDOS, Inc., which holds Digital Research's rights. The other programs on drive A belong to their authors, named in `1STREAD.ME`, as RunCPM passes them on.

### ScummVM

`scummvm.app`: the GNU GPL version 2 or later, with parts under other licences as ScummVM's files say (`ScummVM-*`). Its source is FRANK Quest (github.com/rh1tech/frank-quest) at the commit named in `apps/scummvm/make.py` of the firmware's repository, with the files of that folder.

### curl

`curl.app`: curl 8.23.0, under the curl licence, an MIT-style licence (`curl-COPYING.txt`); Mbed TLS 3.6.8, under the Apache 2.0 licence or the GNU GPL version 2 or later (`MbedTLS-LICENSE.txt`); and zlib 1.3.1, under the zlib licence (`zlib-LICENSE.txt`). `cacert.pem`, from Mozilla's list of certificate authorities: the Mozilla Public License 2.0 (`MPL-2.0.txt`). Its source is `apps/curl` in the firmware's repository, which fetches curl, Mbed TLS and zlib from their own sites and `cacert.pem` from curl.se.

### Internet Radio

`radio.app`: the radio itself, under the MIT licence, with its source in `apps/radio` and `apps/codecbench` of the firmware's repository. Its MP3 decoder is dr_mp3 by David Reid, public domain or MIT No Attribution. Its AAC decoder is RealNetworks' Helix through Earle F. Philhower's BackgroundAudio, under the RealNetworks Public Source License (the licence whose text is `Helix-MP3-RPSL.txt`), fetched at the commit named in `apps/codecbench/make.py`. It has curl, Mbed TLS and zlib in it, under their licences as for curl above, and its characters are the Spleen font by Frederic Cambus, the BSD 2-Clause licence (`spleen-LICENSE.txt`). `cacert.pem` is curl's. `radiocalc.app` is the same program, and has the same parts under the same licences; its screens are in `apps/radiocalc`.

### The Maximite Orchestra

`orchestra.app`, its styles, its demonstration and its own songs: copyright 2026-2027 Peter Mather, the MIT licence. The instruments are made from MuseScore_General.sf2 by S. Christian Collins, from Frank Wen's FluidR3 and Michael Cowgill's mono version of it: the MIT licence. The lettering is the DejaVu fonts, under their own licence, free to use, copy and change. The licences are in its folder, in `orchestra/licences`.

### Text to Speech

`tts.app`, `tts.mod` and the six voices: SVOX PicoTTS, copyright (C) 2008-2009 SVOX AG, the Apache License 2.0 (`PicoTTS-NOTICE.txt`). Its source is github.com/ihuguet/picotts at the commit named in `apps/tts/make.py` of the firmware's repository, with the patches in `apps/tts/patches`. The rest, whose source is in `apps/tts` too, is under the MIT licence.

### Printing

`printer.app`: the MIT licence, with its source in `apps/printer` of the firmware's repository. It is based in part on the work of the Independent JPEG Group (libjpeg 9f, `libjpeg-README.txt`), and uses libpng 1.6.59 (`libpng-LICENSE.txt`) and zlib 1.3.1 (`zlib-LICENSE.txt`). Its font is DejaVu Sans Mono (`DejaVu-LICENSE.txt`).

### TrueType Fonts

`ttf.mod`: FreeType 2.15.0 (www.freetype.org), under the FreeType License, with the module under the firmware's licence. Its source is `apps/ttf` in the firmware's repository. The DejaVu fonts are by the DejaVu Fonts team, from Bitstream Vera, and are free to use and pass on. The licences are in the `ttf` folder (`LICENSE-FreeType.txt` and `LICENSE-DejaVu.txt`).

### zip, unzip, gzip and tar

`zip.app`, `unzip.app`, `gzip.app` and `tar.app`: the MIT licence; with miniz 3.1.2, copyright Rich Geldreich, Tenacious Software, RAD Game Tools and Valve Software, also under the MIT licence (`miniz-LICENSE.txt`). Their source is `apps/zip` in the firmware's repository, which fetches miniz from its release on GitHub (github.com/richgel999/miniz).

### SQL

`sql.mod` and `sql.app`: SQLite 3.47.0 (public domain), with usqlite's settings (MIT: `usqlite-LICENSE.txt`); the OS layer, the module and the program are MIT. Their source is `apps/sql` in the firmware's repository, which fetches SQLite from sqlite.org.

### Neural Networks

`nn.mod`: TinyMaix, copyright 2022 Sipeed Technology Co., Ltd., under the Apache License 2.0 (`TinyMaix-LICENSE.txt`), with the module, the programs and `train_digits.py` under the firmware's licence. Their source is `apps/nn` in the firmware's repository, which fetches TinyMaix from github.com/sipeed/TinyMaix at the commit named in `apps/nn/make.py`. The four networks in `models` are TinyMaix's examples.

`nn_digits.bin` is a network trained on the MNIST digits, by Yann LeCun, Corinna Cortes and Christopher J.C. Burges, which are published under the Creative Commons Attribution-Share Alike 3.0 licence; the test digits in `nn_dtest.bin` are MNIST's own.

### GIT

`git.mod`: the GIT command's module, under the MIT licence: the Colour Maximite 2's, the same file on both. Its source is `apps/git` in the firmware's repository. `cacert.pem`: the roots GitHub's certificates come from, cut from curl's bundle of Mozilla's root certificates (curl.se/ca), under the Mozilla Public License 2.0 (`MPL-2.0.txt`).
