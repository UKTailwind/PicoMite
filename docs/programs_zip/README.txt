Loadable programs for the PicoMite, firmware 8.00.00RC11
========================================================

These programs are written in C and C++ and run with MMBasic's RUN command
on the PicoMitePC3 firmware: the Pico Computer 3, the Pico Computer 2 and the
Olimex RP2350pc, with their PSRAM, and from 8.00.00b2 on the PicoMiteHDMIUSB
firmware once its PSRAM is enabled (OPTION PSRAM PIN). The PicoMiteHDMIUSBWEB
firmware runs them from 8.00.00RC7 on, those that need WiFi among them. Most
are built from the same sources as the Colour Maximite 2's programs. The
release notes (New in V8: loadable programs on the PicoMitePC3) tell you more
about loadable programs.

On a PicoCalc they run on the PicoMitePicoCalc firmware, all but the BBC
Micro, CP/M, the TRS-80 and The Maximite Orchestra:
PicoMite_App_User_Guide.pdf's chapter The PicoCalc tells you how.

Copy everything here to the root of the SD card with a PC, keeping the
folders:

  B:/GETTING_STARTED.txt      five steps from this zip to a running program
  B:/roms.bas                 fetches the ROMs and game data that cannot be here
  B:/micropython.app          MicroPython
  B:/Doom/                    Doom, with the Freedoom game data
  B:/Heretic/                 Heretic, with its shareware episode
  B:/Hexen/                   Hexen (bring its game data, or roms.bas fetches
                              its demo's)
  B:/nes/                     a NES emulator, with two free games
  B:/gameboy/                 a Game Boy and Game Boy Color emulator (bring your
                              own games)
  B:/bbc/                     the BBC Micro (Model B and Master 128)
  B:/zx81/                    a Sinclair ZX81 and ZX80 emulator (roms.bas
                              fetches its ROMs)
  B:/spectrum/                a ZX Spectrum emulator, 48K and 128K
  B:/c64/                     a Commodore 64 emulator, with its 1541 disk drive
  B:/apple2/                  an Apple //e emulator, with two disk drives
  B:/trs80/                   a TRS-80 emulator, the Models I, III, 4 and 4P
                              (roms.bas fetches its ROMs and system disks)
  B:/ace/                     a Jupiter Ace emulator, Jupiter Cantab's Forth
                              computer
  B:/dragon/                  a Dragon 32 and Dragon 64 emulator (roms.bas
                              fetches its ROMs)
  B:/msx/                     an MSX and MSX2 emulator, with a free BIOS for
                              cartridge games built in (roms.bas fetches ROMs
                              for MSX BASIC)
  B:/atom/                    an Acorn Atom emulator (roms.bas fetches its ROMs)
  B:/electron/                an Acorn Electron emulator (roms.bas fetches its
                              ROMs)
  B:/amigaplay/               a player for your own Amiga 500 game disks, on a
                              Pico Computer 3 (bring a Kickstart 1.3)
  B:/cpm/                     CP/M 2.2, on an emulated Z80
  B:/quest/                   ScummVM, for the LucasArts adventures (bring
                              your own games)
  B:/sql/                     SQLite, the database engine of MMBasic's SQL
                              command, with a sample database
  B:/curl/                    curl, for files and pages from the internet
  B:/git/                     the files of MMBasic's GIT command, which keeps a
                              folder in step with a repository on GitHub
  B:/radio/                   internet radio stations and podcasts
  B:/radiocalc/               the same, with screens made for the PicoCalc
  B:/orchestra/               The Maximite Orchestra, a band that plays your
                              songs (with a USB touch screen or a mouse)
  B:/tts/                     text to speech in six voices: the PLAY TTS
                              command's files, and tts.app
  B:/ttf/                     TrueType fonts for LOAD FONT, TEXT, FONT and PRINT
  B:/printer/                 prints listings, text and pictures on a network
                              printer, and is what OPEN "LPT1:" uses
  B:/zip/                     zip, unzip, gzip and tar, for archives and
                              compressed files
  B:/nn/                      neural networks: a digit you draw, what is in a
                              picture, and one that learns while you watch
  B:/licences/                the licences of the programs and games

A program can also be on A: or a USB drive (C:), except Doom, Heretic and
Hexen, whose game data is too big for A:. Copy a program to the board only
with a transfer that keeps its exact size, such as TFTP: XMODEM pads a file,
and RUN then refuses it. A program runs at full speed and returns to MMBasic
when it ends. MicroPython, Doom, Heretic, Hexen and the NES emulator need
firmware 8.00.00b1 or later; the BBC Micro and ScummVM need 8.00.00b2 or
later; SQL needs 8.00.00b3 or later; curl needs 8.00.00b5 or later, and the
PicoMitePC3 firmware with OPTION WIFI; zip, unzip, gzip, tar and the ZX
Spectrum need 8.00.00b6 or later; CP/M and the Commodore 64 need 8.00.00b7
or later; the internet radio needs 8.00.00RC2 or later, and the
PicoMitePC3, PicoMitePicoCalc or WebMiteRP2350USB firmware with OPTION WIFI;
the Apple //e and the TRS-80 need 8.00.00RC2 or later; the neural networks,
the Jupiter Ace, the Dragon, the MSX and the Acorn Electron need 8.00.00RC5
or later (nn_digits.bas any 8.00.00 with PSRAM); GIT needs 8.00.00RC6 or
later, and the PicoMitePC3, PicoMitePicoCalc or WebMiteRP2350USB firmware
with OPTION WIFI; the Acorn Atom and The Maximite Orchestra have been tried
on 8.00.00RC6. Their folders joined this zip on 16 and 17 December 2026. The
Amiga player needs the PicoMitePC3 firmware and 8.00.00RC8 or later. Text to
speech, the Game Boy and the ZX81 need 8.00.00RC9 or later; the TrueType
fonts need 8.00.00RC10 or later, and so does printing with OPEN "LPT1:".
Printing needs the PicoMitePC3, PicoMiteHDMIUSBWEB, PicoMitePicoCalc or
WebMiteRP2350USB firmware with OPTION WIFI. These five have been tried on the
PicoMitePC3 and the PicoMitePicoCalc, and all but text to speech on the
PicoMiteHDMIUSBWEB.

Changed since 8.00.00RC10's zip:
  gameboy   pico-gameboy 3.4.9 in place of 3.4.7. Cartridges of 72, 80 and 96
            banks start, and a game can no longer write over the emulator's
            own memory through a clock register that does not exist. Your
            saved games and saved states work as before.
No other program has changed.

Changed in 8.00.00RC10's zip since 8.00.00RC9's:
  gameboy   new: a Game Boy and Game Boy Color emulator. If you have it from
            Game_Boy_Emulator.zip, it is the same program.
  zx81      new: a Sinclair ZX81 and ZX80 emulator. It is newer than the test
            versions on the forum: a program's name that starts with ../, or a
            damaged .p81 file, no longer hangs it.
  printer   new: prints text files, listings and pictures on a printer on your
            network, and is what OPEN "LPT1:" uses. This is version 1.11.
  ttf       new: the TrueType fonts' module, four fonts and a demonstration
  roms.bas  fetches the ZX81's and the ZX80's ROMs too
No other program has changed.

Changed in 8.00.00RC9's zip since 8.00.00RC8's:
  tts       new: text to speech, for the PLAY TTS command and by itself
  git       GIT PULL no longer loses a file whose name was changed on GitHub
            only between capitals and small letters, and a connection that is
            lost leaves the file as it was. If you keep git.mod in A:/git,
            copy the new one there.
These two joined 8.00.00RC8's zip after its first day:
  amigaplay (25 December 2026) a player for your own Amiga 500 game disks
  radiocalc (24 December 2026) the internet radio with screens made for the
            PicoCalc
This one was replaced in it on 27 December 2026:
  quest     ScummVM: Full Throttle's picture is no longer scrambled after a
            video, and in its motorcycle fights the riders no longer stay at
            the left of the road
No other program has changed.

PicoMite_App_User_Guide.pdf, in the supplementary manuals, describes every
program.


MicroPython
-----------
  RUN "B:/micropython.app"
  RUN "B:/micropython.app", "script.py"     (the script, then back to MMBasic)

MicroPython 1.29 of the Pico Computer 3, with the same modules as its own
MicroPython firmware: the hdmi display, keyboard, mouse, audio and image
modules, SQLite, ulab, and the machine module by GP numbers (Pin, ADC, PWM,
UART, I2C, SPI, RTC and WDT). The flash (A:) is at /, the SD card at /sd and
the USB drive at /usb. With the WiFi module and OPTION WIFI it has sockets,
requests (HTTPS too), MQTT, ntptime and mip. Every example program of the book
"Programming the Pico Computer 3" runs, except those for the RGB512 and
RGB1024 modes, which the PicoMite cannot show at 640x480. RGB640 (640x480 in
256 colours) is shown with 16 colours chosen from the picture: exactly, when
it has 16 colours or fewer. Ctrl-C interrupts a Python program;
machine.reset() returns to MMBasic. The book is in
github.com/UKTailwind/micropython, branch pico-computer-3
(ports/rp2/boards/PICO_COMPUTER_3/book).


Doom
----
  DRIVE "B:" : CHDIR "/Doom"
  RUN "doom.app"

The original game through doomgeneric, playing Freedoom Phase 1, a free
replacement for Doom's game data. It has its sound effects through OPTION
AUDIO's output, but no music: the PicoMite has no FM synthesiser. Keys: the
arrows move, Ctrl fires, Space opens, Shift runs, Alt with the arrows (or ,
and .) strafes, Esc for the menu. Ctrl-C quits. Run it from its folder (CHDIR
first), so that its settings and saved games are kept there. It takes about
30 seconds to start. With a WAD of your own, copy it here as doom.wad or
doom1.wad and remove freedoom1.wad, or give it on RUN's line:
RUN "doom.app", "-iwad x.wad". RUN "doom.app", "-timedemo demo1" measures it:
28 frames a second on a Pico Computer 3 at 315 MHz.


Heretic
-------
  DRIVE "B:" : CHDIR "/Heretic"
  RUN "heretic.app"

Raven Software's Heretic on the Doom engine, through frank-heretic (Chocolate
Heretic for the RP2350, by Mikhail Matveev), as on the Colour Maximite 2,
with its sound effects but no music. It comes with the shareware episode,
City of the Damned (heretic1.wad). For the full game, copy its heretic.wad
into the folder: it is taken before heretic1.wad. Or give a WAD on RUN's
line: RUN "heretic.app", "-iwad x.wad". It needs OPTION RESOLUTION 640x480
and starts in a few seconds. Its keys are Doom's, with 1 to 7 for the
weapons, [ and ] to choose an artifact and Enter to use it, Page Up, Insert
and Home to fly (with the Wings of Wrath), Page Down, Delete and End to look
up, down and ahead, and Tab for the map. Run it from its folder: its
settings and saved games are kept in the heretic folder there.
RUN "heretic.app", "-timedemo demo1" measures it: 28 frames a second on a
Pico Computer 3 at 315 MHz.


Hexen
-----
  DRIVE "B:" : CHDIR "/Hexen"
  RUN "hexen.app"

Raven Software's Hexen, Heretic's sequel, through frank-idtech1 (Chocolate
Hexen for the RP2350, by Mikhail Matveev), with its sound effects but no
music. Its game data is not here: copy hexen.wad into the folder, the full
game's or the 4-level demo's. The demo is a free download
(idstuff/hexen/hexndemo.zip in the idgames archive, www.doomworld.com/idgames)
but has no licence to pass it on. It needs OPTION RESOLUTION 640x480 and
takes about 15 seconds to start. Its keys are Heretic's, with / to jump and
1 to 4 for the weapons. Run it from its folder: its settings and saved games
are kept in the idtech1 folder there. The demo's timedemo runs at 25 frames
a second on a Pico Computer 3 at 315 MHz.


NES emulator
------------
  DRIVE "B:" : CHDIR "/nes"
  RUN "nes.app"

frank-nes, Mikhail Matveev's NES emulator, on the QuickNES core by Shay
Green, in MODE 5 at about 55 frames a second on a Pico Computer 3 at 315 MHz.
Its cartridges are the .nes files in its folder, and it comes with two free
games, Nova the Squirrel and Thwaite. It uses USB gamepads and the USB
keyboard.

  Pad             Keyboard          NES
  d-pad or stick  arrows or WASD    d-pad
  Circle, Triangle  X               A
  Cross, Square   Z                 B
  Start           Enter             Start
  Select          Space             Select

  Start + Select together, or F12: the menu
  F11: back to the cartridges
  Ctrl+Alt+End (or Ctrl-C): back to MMBasic

A generic pad is usually a low speed device: if it gives no response after a
restart, unplug it and plug it in again. The welcome screen moves on by
itself after 10 seconds, whether or not a button has worked.


Game Boy and Game Boy Color
---------------------------
  DRIVE "B:" : CHDIR "/gameboy"
  RUN "gameboy.app"
  RUN "gameboy.app", "mygame.gb"            (starts that game)

pico-gameboy, DnCraptor's emulator, at the Game Boy's own speed and with its
sound. On HDMI it needs OPTION RESOLUTION 640x480. No game comes with it, and
it needs no boot ROM: copy your own to B:/gameboy, as .gb, .gbc or .sgb files,
or .zip files with one of those in each. Homebrew Hub, hh.gbdev.io, has
hundreds of newer ones, free to download. The program lists your games: choose
one with the arrows and Enter.

  Keyboard          Pad                 Game Boy
  arrows or WASD    d-pad or stick      direction pad
  Z or O            Circle, Triangle    A
  X or P            Cross, Square       B
  Enter             Start               START
  Backspace         Select              SELECT

  Esc, or Start + Select together: the menu, with the saved states, the
  colours, the size of the picture, the volume and Game Genie codes
  Tab, held: fast forward
  F5: the size of the picture. F6: new random colours for a Game Boy game
  F10: another game
  F12, or Ctrl+Alt+End: back to MMBasic (Ctrl-C does not end it)
  On a PicoCalc F6 is Shift+F1, F10 is Shift+F5 and F12 is Ctrl+Shift+F2

A game is saved in a .sav file beside it, as its cartridge's battery kept it,
two seconds after it last changed and when you leave it. So leave with F12
before you switch off. A PicoCalc shows every second picture, as its screen
takes longer to fill than a picture lasts, but the game keeps its full speed.


BBC Micro
---------
  DRIVE "B:" : CHDIR "/bbc"
  RUN "bbc.app"

frank-micro, rh1tech's port of Tom Walker's B-em by way of Graham
Sanderson's B-em for the Pico: the BBC Micro Model B and the BBC Master 128,
at the BBC's own 50 frames a second. With OPTION RESOLUTION 720x576 (at 404
MHz) each of the BBC's 256 lines is shown twice, as on the Colour Maximite 2;
at 640x480 its lines are spread over the screen's 480. The BBC's ROMs are
built in. It starts as a Master 128; F12 changes the model.

Put disc images (.ssd, .dsd, .adf, .adl) in B:/bbc/disk and open them with
F11, or name one after the program: RUN "bbc.app", "disk/elite.ssd" puts it
in drive 0 and starts it. What the BBC writes goes into the image on the
card; -ro keeps the discs as they are. Sideways ROM images (.rom or .bin) in
B:/bbc/roms go into its sideways RAM as it starts, on either model; *SRLOAD
loads one from a disc (then Ctrl+Pause, CTRL-BREAK, for the BBC to find it).

  F1 to F10       f0 to f9
  Pause           BREAK (Shift+Pause SHIFT-BREAK, Ctrl+Pause CTRL-BREAK)
  End             COPY
  F11             the discs
  F12             the settings
  Ctrl+Alt+End    back to MMBasic (or Ctrl-] on the serial console)

The other keys give what is printed on them. The first USB gamepad presses
Z, X, : and / for its d-pad, and RETURN and SPACE for its buttons. On a Pico
Computer 3 at 720x576 it has a third of its time to spare at MODE 7's
prompt.


Sinclair ZX81 and ZX80
----------------------
  RUN "B:/zx81/zx81.app"
  RUN "B:/zx81/zx81.app", "maze.p"          (loads and runs maze.p)
  RUN "B:/zx81/zx81.app", "-ram 1 maze.p"   (the same, with 1 KB)
  RUN "B:/zx81/zx81.app", "-zx80"

picozx81, Ian Jordan's emulator, at the ZX81's own speed: 1 to 48 KB of memory,
high resolution graphics, the ZonX and QuickSilva sound boards, Chroma's
colours, LOAD and SAVE to the SD card, and snapshots. On HDMI it needs OPTION
RESOLUTION 640x480. Your programs (.p, .81 and .p81, or .o and .80 for a ZX80)
go in B:/zx81 or in folders inside it.

The ZX81's ROM is still copyright and is not here. roms.bas fetches it, with the
ZX80's and the Big Bang ROM, a ZX81 whose BASIC is faster. Or open this address
on a PC and save the page in the zx81 folder as zx81rom.h (zx81rom.h.txt will
do). Either way it is at your own risk:

  https://raw.githubusercontent.com/ikjordan/picozx81/main/src/zx81rom.h

There is nothing to convert. A zx81.rom of 8192 bytes works as well.

  F1: reset. F2: the list of programs. F3: the settings. F4: pause
  F5: the ZX81's keyboard. F6 and F7: change the settings. F9: a snapshot
  F8 or F12, and then Enter: back to MMBasic. Ctrl+Alt+End leaves at once
  On a PicoCalc F6 to F9 are Shift with F1 to F4, so Shift+F3 leaves

The ZX81 types whole words: while its cursor is a K, P is PRINT and J is LOAD.
F5 shows them all. A " is Shift with P.


ZX Spectrum emulator
--------------------
  DRIVE "B:" : CHDIR "/spectrum"
  RUN "spectrum.app"

pico-spec, DnCraptor's port of the ESPectrum emulator by Victor Iborra and
David Crespo: the Sinclair ZX Spectrum 48K and 128K, at the Spectrum's own 50
frames a second, with its sound. It needs OPTION RESOLUTION 640x480, as at
720x576 the SRAM heap is too small for it. It starts as a 48K Spectrum; the
F1 menu chooses another machine, and it starts as that one from then on. The
48K and 128K have been tried here; the others in its menu are as pico-spec
has them. The ROMs are built in, so it needs nothing else on the card.

Put tapes and snapshots in B:/spectrum and open them with F5, which starts a
tape by itself, or type LOAD "" with the tape chosen. The program calls its
folder SD:/, and keeps its settings there.

  F1              the menu
  F3, F4          load and save a snapshot, in numbered slots
  F5              open a file
  F6              start or stop the tape
  F9, F10         volume down and up
  F11             reset the Spectrum
  F12             restart the emulator: it asks first, with No chosen
  Shift           Caps Shift
  Ctrl            Symbol Shift
  Ctrl+Alt+End    back to MMBasic (or Ctrl-] on the serial console)

Ctrl-C is a Spectrum key here, so it does not end the program. USB gamepads
step its menus and are its joysticks, Kempston unless the menu says otherwise.
On a Pico Computer 3 at 315 MHz it has 28% of its time to spare.


Commodore 64 emulator
---------------------
  DRIVE "B:" : CHDIR "/c64"
  RUN "c64.app"

frank-c64, rh1tech's port of Christian Bauer's Frodo emulator: a PAL C64 with
a 1541 disk drive, at the C64's 50 frames a second, with its SID sound,
joysticks and a 1351 mouse. It has been tried at OPTION RESOLUTION 640x480,
where it shows the C64's screen in MODE 5. The C64's ROMs are built into the
program, so it needs nothing else on the card to start.

Put programs (.prg), disk images (.d64, .g64, .d81) and cartridges (.crt) in
B:/c64 and open them with F10. Load (Run) runs a program, or loads the first
program on a disk; Mount (Insert) puts a disk in drive 8, for LOAD"$",8,
LOAD"NAME",8 and SAVE"NAME",8. The program calls its folder /c64. hello.prg
and test.d64 are examples: on the disk, CTEST tests the joysticks and (with
RUN 1000) the sound, and MOUSE the mouse.

  F1 to F8        the C64's function keys
  F9              swap the joystick ports
  F10             programs, disks and cartridges
  F11             RESTORE
  Ctrl+Alt+Del    reset the C64
  Ctrl+Alt+End    back to MMBasic (or Ctrl-] on the serial console)
  Esc             RUN/STOP
  Left Ctrl, Tab  CTRL
  Left Alt        the Commodore key
  Home            CLR/HOME
  Insert          INST
  Backspace       DEL

The other keys give what is printed on them, by OPTION KEYBOARD, so the
symbols are where your keyboard has them. Ctrl-C is a C64 key here, so it
does not end the program. The first USB gamepad is joystick port 2 and the
second port 1, and any of the four face buttons fires; the arrow keys are
port 2 too. A USB mouse is a 1351 mouse in port 1. Tapes are listed but
cannot be loaded, and cartridges have not been tried yet. On a Pico Computer
3 at 378 MHz it has 64% of its time to spare.

On the PicoCalc its picture is 320x272, all of the C64's border above and
below. F10 is Shift+F5, F11 Ctrl+Shift+F1, Ctrl+Alt+Shift+Del leaves, and
RUN/STOP and RESTORE cannot be pressed together (Shift+Esc is its Break
key). With firmware 8.00.00RC1, two keys held together other than Shift,
Ctrl and Alt, or Alt with a letter, can reach the C64 as the wrong keys; the
firmware after it gives each its own.

On the WebMiteRP2350USB it needs a buffered LCD panel (an OPTION LCDPANEL
type whose name ends in BUFF) at least 320x240, where it shows the C64's
screen as at 640x480.


Apple //e emulator
------------------
  DRIVE "B:" : CHDIR "/apple2"
  RUN "apple2.app"

frank-apple, rh1tech's port of Michel Pollet's MII emulator: an enhanced
Apple //e with 128K, an 80-column card, two Disk II drives and two hard
disks, at the Apple's 60 frames a second, with its speaker's sound. On HDMI
at OPTION RESOLUTION 640x480 it shows the Apple's screen at its full
resolution in MODE 3. On a buffered LCD panel (the PicoCalc's, or on the
WebMiteRP2350USB an OPTION LCDPANEL type whose name ends in BUFF) it uses
MODE 5, 280 dots across: 80 columns and double hi-res keep the brighter of
each two dots. The Apple's ROMs are built into the program, so it needs
nothing else on the card to start; with no disk it goes to Applesoft's ]
prompt. Put disk images (.dsk, .do, .po, .nib, .woz) in B:/apple2 and open
them with F11.

  F11             the disks
  F12             as fast as it can, while held
  F9, F10         the speed, and the colours
  Ctrl+Pause      Ctrl+Reset
  Ctrl+Alt+Del    start the Apple again from cold
  Ctrl+Alt+End    back to MMBasic (or Ctrl-] on the serial console)
  Left Alt        Open Apple (right Alt: Closed Apple)

Ctrl-C is an Apple key here, so it does not end the program. The first USB
gamepad is the Apple's joystick. On the PicoCalc, F11 is Ctrl+Shift+F1 and
Ctrl+Alt+End is Ctrl+Alt+Shift+Del, and the Apple starts in capitals: CapsLk
gives lower case, and capitals again. On a Pico Computer 3 at 315 MHz it has
37% of its time to spare, and on the PicoCalc at 436 MHz 56%. Its chapter of
PicoMite_App_User_Guide.pdf has the disk menu and the rest of the keys.


TRS-80 emulator
---------------
  DRIVE "B:" : CHDIR "/trs80"
  RUN "trs80.app"

sdltrs, Mark Grebe's and Jens Guenther's emulator, from Tim Mann's xtrs: the
TRS-80 Model I, III, 4 and 4P, with floppy and hard disks, cassettes, sound,
a joystick, a mouse and a serial port. It needs HDMI at OPTION RESOLUTION
640x480, where the Model 4's 80 x 24 screen fills MODE 3, so it does not run
on the PicoCalc or the WebMiteRP2350USB.

No Tandy ROM comes with it. The Model 4P needs none: a free boot ROM is built
in, which starts a Model 4 system disk such as LS-DOS 6.3.1. LS-DOS 6.3.1 and
LDOS 5.3.1 may be copied freely, and are on Tim Mann's Misosys page,
www.tim-mann.org/misosys.html (ld4-631.zip, ld1-531.zip, ld3-531.zip): unzip
ld4-631.dsk into B:/trs80 and

  RUN "trs80.app", "-model 4p -disk0 ld4-631.dsk"

The Model I needs its Level II ROM as level2.rom in the folder, and the
Models III and 4 the Model III ROM as model3.rom. Copies are in the
repository github.com/asig/xtrs-roms, to download and use at your own risk:
level2rom.hex and romimage.m3, renamed level2.rom and model3.rom.

With nothing after the name it is the Model I if level2.rom is there, else
the Model III, else the 4P; and with no disk in the first drive a Model I,
III or 4 goes to its ROM BASIC. Run it from its folder: it looks for the ROMs
there, and keeps its settings there in sdltrs.t8c.

  F7              sdltrs's menu: disks, cassettes, settings
  F8              back to MMBasic, after asking (Ctrl+Alt+End at once,
                  or Ctrl-] on the serial console)
  F10             reset (Shift+F10 as from switching on)
  Esc             BREAK
  Home            CLEAR

The ROM's MEMORY SIZE? and a DOS's date and time are answered for you (-ask
leaves them; -himem 32000 gives BASIC the memory up to there only). What the
TRS-80 writes to a disk goes into its file on the card. The first USB gamepad
is its joystick. On a Pico Computer 3 at 315 MHz it has 70% to 90% of its
time to spare. Its chapter of PicoMite_App_User_Guide.pdf has the rest.


Jupiter Ace emulator
--------------------
  DRIVE "B:" : CHDIR "/ace"
  RUN "ace.app"

pico-jupiter-ace, Blair Leduc's emulator of the Jupiter Ace, Jupiter
Cantab's Forth computer of 1982, from two of the ZX Spectrum's designers. It
runs the Ace at its own 50 frames a second, with its sound, tapes and
snapshots and the 3K, 19K and 51K machines, and its ROM is built in. At
OPTION RESOLUTION 640x480 it shows the Ace's screen in MODE 5. Type 2 2 + .
and Enter, and it prints 4  OK.

  Alt+M           its menu: tapes, snapshots, setup, the machine, reset
  Ctrl            SYMBOL SHIFT, held with a key
  Esc             BREAK
  Ctrl+Alt+End    back to MMBasic (or Ctrl-] on the serial console)

Tapes are .tap files in B:/ace/tapes: LOAD NAME loads NAME.tap, and SAVE
NAME writes it. Ctrl-C is an Ace key here. On a Pico Computer 3 at 315 MHz
it has 83% of its time to spare. It runs on the PicoCalc too. Its chapter of
PicoMite_App_User_Guide.pdf has the rest.


Dragon 32 and Dragon 64 emulator
--------------------------------
  DRIVE "B:" : CHDIR "/dragon"
  RUN "dragon.app"

XRoar 1.13.1, Ciaran Anscomb's emulator of Dragon Data's Dragon 32 and
Dragon 64, cycle by cycle, with DragonDOS, tapes, disks and the Dragon's
sound. On HDMI it needs OPTION RESOLUTION 640x480, where it shows the
Dragon's screen in MODE 5. It runs on the PicoCalc too. It starts as a
Dragon 64, and RUN "dragon.app", "-machine dragon32" starts a Dragon 32.

No Dragon ROM comes with it. Put d64rom1.rom and d64rom2.rom (Dragon 64),
d32.rom (Dragon 32) and ddos10.rom (DragonDOS, for disks) in B:/dragon.
Copies are in colorcomputerarchive.com/repo/ROMs/XRoar/Dragon/ (the BASICs
in BASIC_OS, DragonDOS in DOS), to download and use at your own risk; its
chapter of PicoMite_App_User_Guide.pdf says how. Without its BASIC ROM it
says which files it needs.

A tape (.cas) or disk (.vdk) named after the comma is loaded and run:
RUN "dragon.app", "game.cas". -load-fd0 name puts a disk in DragonDOS's
drive 1, and -tape-write name.cas is the file CSAVE writes to. What the
Dragon writes to a disk goes back into its file when you leave. blank.vdk is
an empty disk to copy: put it in a drive, and DSKINIT formats it.

  F1, or Alt+M    its menu: run a tape, disk or program, the CLOAD and
                  CSAVE tapes, the four drives, Dragon 64 or 32, the keys,
                  the arrows as a joystick, reset, exit
  Esc             BREAK
  Home            CLEAR
  Ctrl+Alt+End    back to MMBasic (or Ctrl-] on the serial console)

On a Pico Computer 3 it needs the CPU at 378 MHz or more to draw every frame:
OPTION RESOLUTION 640,378000 (or 640,472000 from 8.00.00RC6, with 23% to
spare, or 640,496000 from 8.00.00RC8, for monitors that do not accept 75 Hz).
At 315 MHz it keeps the Dragon's speed but draws about two frames in three. On
firmware 8.00.00RC5 do not use 640,504000: there it stopped with a fault. The
PicoCalc draws every frame. Its chapter of PicoMite_App_User_Guide.pdf has the
rest.


MSX and MSX2 emulator
---------------------
  RUN "B:/msx/msx.app"
  RUN "B:/msx/msx.app", "game.rom"

esp32msx, Robert Lucencic's emulator of the MSX and the MSX2, as on the Colour
Maximite 2, at their own 59.9 frames a second. Put cartridges (.rom) and disks
(.dsk) in B:/msx. C-BIOS, a free BIOS, is built in, so cartridge games run
with nothing else; www.msxdev.org has many free ones. C-BIOS has no MSX BASIC:
for that, and for nearly all disks, it needs an MSX's own ROMs in B:/msx:
msx.rom (an MSX), or msx2.rom and msx2ext.rom (an MSX2), and disk.rom. They are
still copyright and are not here: roms.bas fetches them, and it then starts in
MSX BASIC.

  F12             the menu: cartridge, drives A and B, MSX or MSX2, 50 or
                  60 Hz, the arrows as a joystick, reset
  F11             the arrow keys as joystick 1, or as the cursor keys
  End, or Pause   STOP
  Page Up         SELECT
  Ctrl+Alt+End    back to MMBasic

The first two USB gamepads are its joysticks. It runs at 640x480 and at
720x576. On a Pico Computer 3 at 315 MHz it has from 30% to two thirds of its
time to spare.


Acorn Atom emulator
-------------------
  RUN "B:/atom/atom.app"
  RUN "B:/atom/atom.app", "game.uef"

Atomulator, Tom Walker's and David Banks's emulator of the Acorn Atom of 1980,
Acorn's first home computer, at its own speed, with its sound, its BASIC and
assembler, tapes (.uef, .csw), AtomDOS disc images (.ssd, .dsd, .dsk), and
AtoMMC, the board that gives an Atom an SD card: here the folder B:/atom/mmc.

No Acorn ROM comes with it. It needs ramrom.rom, and dosrom.rom for discs, in
B:/atom/roms. Both are in github.com/hoglet67/Atomulator/raw/master/roms/
to download and use at your own risk.

  F12, or Alt+M   the menu: tapes, discs, the machine, the keys, BREAK
  F11, or Pause   BREAK
  Alt, or Tab     REPT, which many games fire with
  End             COPY. Caps Lock is LOCK
  Ctrl+Alt+End    back to MMBasic

LOAD "NAME" then RUN starts a BASIC program, and *NAME a machine code one. Try
LOAD "ASMDEMO", a small example of the assembler. The Atom Software Archive,
github.com/hoglet67/AtomSoftwareArchive/releases, unzipped into B:/atom/mmc,
has over a thousand titles: type *MENU.

On a PicoCalc, BREAK is Ctrl+Shift+F1 and Ctrl+Alt+Shift+Del goes back to
MMBasic. On a Pico Computer 3 at 378 MHz it has 60% of its time to spare.
PicoMite_App_User_Guide.pdf has the rest.


Acorn Electron emulator
-----------------------
  RUN "B:/electron/electron.app"
  RUN "B:/electron/electron.app", "game.uef"

esp32electron, Robert Lucencic's emulator of Acorn's Electron of 1983, as on
the Colour Maximite 2, with the Electron's own timing at its own 50 fields a
second: modes 0 to 6, its sound, tapes (.uef), Acorn ADFS discs (.adf, .adl)
and ACP DFS discs (.ssd, .dsd), and the Plus 1's cartridges and joystick.

No Electron ROM comes with it. Put os and basic.rom in B:/electron, and
adfs.rom, dfs.rom and plus1.rom for ADFS discs, DFS discs and the Plus 1's
joystick. All five are in the roms folder of
elkulator.acornelectron.co.uk/ElkulatorV1.0Linux.tar.gz, to download and use
at your own risk, and its discs folder has WelcomeDisc.adf, a first disc to
try. PicoMite_App_User_Guide.pdf has the steps.

  F12, or Alt+M   the menu: tapes, discs, cartridges, the keys, BREAK
  F11, or Pause   BREAK (with Shift: start the disc in drive 0)
  Tab             FUNC. Caps Lock is CAPS LK
  F1 to F10       f1 to f9, f0
  End             COPY
  Ctrl+Alt+End    back to MMBasic

For games choose "Keys: by place" in the menu. A USB gamepad is Z, X, : and /
with RETURN. It runs at 640x480 and at 720x576. On a Pico Computer 3 at 315
MHz it has half of its time to spare, and loads tapes at 3 times their speed.


Amiga player
------------
  DRIVE "B:" : CHDIR "/amigaplay"
  RUN "amiga.app"
  RUN "amiga.app", "lemm1.ipf -df1 lemm2.ipf"

Plays your own Amiga 500 game disks on a Pico Computer 3: .ipf files, which
hold a disk as it was sold, copy protection included, and .adf files. It is a
PAL Amiga with 1 MB, its picture in MODE 5, with its sound, a USB mouse,
keyboard and gamepads. It is made from pico-amiga, drewpo28's Amiga for the
RP2350, with Karl Stenerud's Musashi 68000.

It needs the CPU at 378 MHz: OPTION RESOLUTION 640,378000 once. It also needs
a Kickstart 1.3 of your own, a file of 256 KB, in B:/amigaplay as
amiga-os-130.rom or kick13.rom. Kickstart is still copyright, so it is not
here, and roms.bas does not fetch it. Amiga Forever (www.amigaforever.com) is
the legal way to get one, with games too. Put your disks in the same folder.

With no disk named it lists those in the folder: the arrows and Enter choose.
-df1 and a name put a disk in a second drive, where Lemmings and others look
for it. -joy makes the arrow keys and the right Ctrl the joystick.

  F11             the list, to change disks: Enter changes to the one chosen,
                  B starts the Amiga again with it, 2 puts it in the second
                  drive, Esc goes back to the game
  Ctrl+Alt+Del    resets the Amiga
  F12             back to MMBasic

What a game saves to an .adf goes into its file. An .ipf is write-protected.
On 8.00.00RC8 the firmware's own messages are drawn over the game, and this
keeps them off (it is not needed from 8.00.00RC9 on):

  OPTION CONSOLE SERIAL : RUN "amiga.app" : OPTION CONSOLE BOTH

Lemmings, Lotus Turbo Challenge 2, Turrican, Superfrog, Bubble Bobble,
Arkanoid, Test Drive and F17 Challenge have been played on it.
PicoMite_App_User_Guide.pdf has the rest.


CP/M
----
  RUN "B:/cpm/cpm.app"

CP/M 2.2, the operating system of most 8-bit business computers of the late
1970s and early 1980s, on RunCPM, which emulates a Z80: the Colour Maximite
2's CP/M, as an 80 x 24 VT100 terminal in MODE 3 (640x480 in 16 colours). It
needs OPTION RESOLUTION 640x480, as at 720x576 the SRAM heap is too small
for it. Its drives are folders beside cpm.app, not disk images: B:/cpm/A/0
is drive A, user 0, with CP/M's own tools, Microsoft BASIC, assemblers,
debuggers and editors (TYPE 1STREAD.ME lists them). A CP/M program is a .COM
file copied into a drive's folder, and what CP/M writes is on the card at
once.

  EXIT            back to MMBasic, at the A0> prompt
  F12             its menu: Q back to MMBasic, W stop the program, R reset
                  the screen (from a terminal on the serial console too)
  Ctrl-C          CP/M's own: it stops a CP/M program
  arrows          Ctrl-E, Ctrl-X, Ctrl-S and Ctrl-D, WordStar's keys

RUN "B:/cpm/cpm.app", "-help" lists its options, such as -term adm3a for the
Kaypro's programs, -colour green or amber, and -mode 1 for one colour. On a
Pico Computer 3 at 378 MHz RunCPM puts its Z80 at about 64 MHz.


ScummVM
-------
  DRIVE "B:" : CHDIR "/quest"
  RUN "scummvm.app"

The interpreter for the LucasArts adventures, from FRANK Quest (rh1tech's
port of ScummVM to the RP2350): ScummVM's SCUMM engine, versions 1 to 7. It
shows the games in MODE 5, 320x240 in 256 colours, so it needs OPTION
RESOLUTION 640x480. It has the games' speech, music and sound effects, and
takes the USB mouse. No games are included.

It lists the games it finds in folders of /quest on the current drive (B:
here): choose one with the arrow keys and Enter. In a game Ctrl+Alt+Del
returns to the list and Ctrl-C quits. A game can also be started at once by
its folder's name:

  DRIVE "B:" : CHDIR "/quest" : RUN "scummvm.app", "dott"

Saved games are kept in /quest/saves. F5 opens a menu of nine slots: Up,
Down or 1 to 9 choose one, S saves, R restores and Esc goes back. Alt-1 to 9
save and Ctrl-1 to 9 restore at once, in the same slots. You cannot save
during a cutscene.

Games you own go in folders of /quest. The folder's name tells ScummVM which
game it is, so it must be one of these (in any case); a folder of any other
name is not listed. Copy the game's data files only (not its .EXE files).

  mi1           The Secret of Monkey Island, VGA floppy (needs 000.LFL)
  mi1ega        The Secret of Monkey Island, EGA floppy (needs 000.LFL)
  monkey, mi1cd The Secret of Monkey Island, CD (needs monkey.000)
  monkey2, mi2  Monkey Island 2: LeChuck's Revenge (needs monkey2.000)
  loom          Loom, VGA (needs 000.LFL)
  indy4, atlantis
                Indiana Jones and the Fate of Atlantis (needs atlantis.000)
  dott, tentacle
                Day of the Tentacle (needs tentacle.000)
  samnmax, sam  Sam & Max Hit the Road
  ft, fulltp    Full Throttle (needs ft.la0)

Day of the Tentacle (CD) has been played on a Pico Computer 3 with its
speech, music and the mouse. The Dig (SCUMM v7, not built into FRANK Quest)
and The Curse of Monkey Island (SCUMM v8) are not supported, nor are the
other engines of the Colour Maximite 2's ScummVM (Sierra's, Gobliiins and
Kyrandia), which are left out to leave the PSRAM to the games.


SQL databases
-------------
  SQL OPEN "B:/data/club.db"        in a BASIC program
  RUN "B:/sql/computers.bas"        the example

sql.mod is SQLite 3.47.0, the database engine of MMBasic's SQL command and
SQL( function on the PicoMitePC3 and PicoMiteHDMIUSB firmware, which give
BASIC programs SQL databases on the SD card (B:) or a USB flash drive (C:);
a database on A: is refused. It is not a program to RUN: SQL OPEN loads it
from A:/sql, or else from B:/sql, and SQL CLOSE unloads it, so the sql folder
must be on A: or B: for SQL to work (copied with a transfer that keeps sizes,
as for the programs). While a database is open SQLite takes about 2.6 MB of
the heap in the PSRAM and a stack of its own of 16 KB. SQL_Databases.pdf, in
the supplementary manuals, describes it all.

computers.db is a sample database, a table of home computers, and
computers.bas the guide's example program for it, which reads its rows into
a TYPE; it opens B:/sql/computers.db. sql.app runs SQL statements on a
database at the command prompt, each row a line:
  RUN "B:/sql/sql.app", "B:/sql/computers.db SELECT name, year FROM computer"
-h lists the columns' names first, and @ and a file's name runs the
statements in the file.


curl
----
  RUN "B:/curl/curl.app", "-o B:/page.html https://example.com/"

curl 8.23.0, with its usual options, for files and pages over HTTP and HTTPS,
on the PicoMitePC3 firmware with the PSRAM enabled and OPTION WIFI set. Its
folder can be on B: or A:; cacert.pem, beside curl.app, is the list of the
certificate authorities that HTTPS sites are checked against. Save downloads
to the SD card (B:): A: is small and slow to write. The whole RUN line can
be at most 255 characters; -K reads options from a file.


GIT, for GitHub
---------------
  GIT CLONE "yourname/yourrepo"
  GIT STATUS
  GIT PUSH "what I did"
  GIT PULL
  GIT LOG

GIT is an MMBasic command, not a program to RUN: it keeps a folder of the card
in step with a repository on GitHub, and needs the two files here, git.mod and
cacert.pem. It finds them in B:/git, or copy the folder to A: as A:/git. A
public repository can be cloned with nothing else. To send your own work you
need a GitHub account and an access token, in a file named token in A:/git:
git/README.txt has the steps, and the User Manual's chapter on GitHub has the
rest. Anyone with the board can use the token, so give it only the
repositories it needs.


Internet radio
--------------
  RUN "B:/radio/radio.app"
  RUN "B:/radio/radio.app", "http://stream.example.com/live.mp3"
  RUN "B:/radio/radio.app", "-play BBC Radio 4"

Internet radio stations and podcasts through the PicoMite's own sound, on
the PicoMitePC3, PicoMitePicoCalc or WebMiteRP2350USB firmware with OPTION
WIFI set, from 8.00.00RC2. It finds stations in the radio-browser directory
and podcasts in Apple's, keeps your favourites, and plays a podcast's
episode while it downloads it to the card. It plays MP3 and AAC (AAC-LC and
HE-AAC), sent as a plain stream or as HLS, at the best rate a station has:
BBC Radio 3 at 320 kbit/s in stereo. On a station that keeps what it has
sent, as the BBC's do for about six hours, the B key goes back by minutes or
to a time of day, so a concert can be heard from its start. Its screen is
320 pixels wide on every board, worked from the keyboard or from a terminal
on the console; an address after the comma plays that station at once,
without the screen, and -play and a station's name opens the screen with
that station playing: a favourite of that name first, then the directory's.
On the WebMiteRP2350USB firmware (an RP2350B module with
WiFi and PSRAM, an LCD panel and a USB keyboard) the screen needs a buffered
panel: an OPTION LCDPANEL type whose name ends in BUFF.

With firmware newer than 8.00.00RC2 it can also be worked from a touch
screen, with no keyboard: a USB touch screen on the PicoMitePC3, or an LCD
panel's own touch on the WebMiteRP2350USB (set up with OPTION TOUCH and
calibrated with GUI CALIBRATE). It then draws two rows of buttons for what
its keys do, a line of the list is touched to choose it and again to play
it, and a keyboard comes up on the screen when a search, an address or a
time is to be typed. With no touch screen its screen and its keys are as
they were, and "-keys" after the comma gives that screen where there is one.

Keep the folder on the SD card (B:/radio): the radio keeps its lists there
(stations.txt, with the volume), and the episodes it downloads in
B:/radio/pod, about 1 MB for each minute. cacert.pem, beside radio.app, is
curl's, for the stations over HTTPS. The chapter Internet Radio of
PicoMite_App_User_Guide.pdf has the keys and the options.

With firmware newer than 8.00.00RC2 the radio sets the clock by NTP as it
starts, so that going back to a time of day is right. Its times are local
time by OPTION TIMEZONE, which is 0 (UTC) until you set it. With OPTION
TIMEZONE OFF, or an RTC configured, it leaves the clock alone.


Internet radio for the PicoCalc
-------------------------------
  RUN "B:/radiocalc/radiocalc.app"
  RUN "B:/radiocalc/radiocalc.app", "-play BBC Radio 4"

The internet radio with screens made for the PicoCalc: larger text on its
320x320 panel, the F keys' uses shown just above them, a battery gauge, and
a player that fills the screen, with a large clock (F3). It plays the same
stations and podcasts as radio.app, in the same way. It runs only on the
PicoMitePicoCalc firmware, with OPTION WIFI set, and was made and tested
with 8.00.00RC8. radio.app runs on the PicoCalc as well.

The last line of the screen says what F1 to F5 do, and what F6 to F10 do
while Shift is held. In the player, Up and Down change the station. "-play"
and a station's name start with that station playing, in the player.

Use the PicoCalc's wheel for the volume. The radio's own (F4 and F5) is 100%
the first time and best left there: less of it takes away from the sound's
resolution, and the wheel does not.

It keeps its lists and the episodes it downloads in its own folder, apart
from radio.app's. To bring your favourites and podcasts across, before the
first run (radio.app's volume comes with them: put it back to 100% with F5):

  COPY "B:/radio/stations.txt" TO "B:/radiocalc/stations.txt"
  COPY "B:/radio/podcasts.txt" TO "B:/radiocalc/podcasts.txt"

The chapter Internet Radio for the PicoCalc of PicoMite_App_User_Guide.pdf
has the keys.


The Maximite Orchestra
----------------------
  RUN "B:/orchestra/orchestra.app"
  RUN "B:/orchestra/orchestra.app", "-demo"

A band that plays your songs. Touch some chords, choose a style and press
Play: sampled drums, bass, guitar, piano, strings and others play them, with
an introduction, fills and an ending. Add a tune, change the style while it
plays, mix the band, and make a WAV or MIDI file of the result. It needs no
knowledge of music. It is worked with a USB touch screen or a mouse, and
needs OPTION RESOLUTION 640x480 and OPTION AUDIO.

To see what it can do, touch Song at the top right and then Demo; a touch, a
click or a key stops it. "-demo" plays the demonstration round and round.
Quit leaves it. Its manual, The_Maximite_Orchestra_PicoMite_User_Manual.pdf,
is in its folder, to read on a PC. Keep it on the SD card: the sound stops
while A: is written to. It has been run on a Pico Computer 3 at 378 MHz, not
on other boards yet. It does not run on the PicoCalc.


Text to speech
--------------
  PLAY TTS "Hello from the PicoMite."
  RUN "B:/tts/tts.app", "Hello, this is the PicoMite."
  RUN "B:/tts/tts.app", "-l de -s 120 Guten Tag."
  RUN "B:/tts/tts.app", "-f B:/story.txt"
  RUN "B:/tts/tts.app", "-w B:/hello.wav Hello."
  RUN "B:/tts/tts.app"

Speech in UK and US English, German, French, Spanish and Italian, made on the
board with SVOX PicoTTS, with no network. PLAY TTS is an MMBasic command that
speaks while the program goes on, and needs this folder as B:/tts or A:/tts.
PLAY TTS VOICE "de", 120, 90 sets the voice, the speed and the pitch: the
voices are gb, us, de, fr, es and it. It needs firmware 8.00.00RC9, OPTION
AUDIO (not a VS1053) and 3.4 MB of the memory for variables, which PLAY TTS
CLOSE gives back.

tts.app says the text after its name, reads out a file (-f), or writes a WAV
file and plays nothing (-w). With nothing after its name it says each line you
type: /help lists its commands, and Esc ends it.

Each voice is two files, which start with its language (en-GB, en-US, de-DE,
fr-FR, es-ES, it-IT). Those of the voices you do not want can be left out. It
has been run on a Pico Computer 3 at 378 MHz and on a PicoCalc.
PicoMite_App_User_Guide.pdf has the rest.


TrueType fonts
--------------
  LOAD FONT "DejaVuSans"
  TEXT 160, 100, "Hello", "CM", 8, 60, RGB(yellow), -1
  RUN "B:/ttf/ttfdemo.bas"

With this folder on the card MMBasic writes with TrueType fonts, at any size
from 6 to 250 pixels and with smooth edges: LOAD FONT loads one, and TEXT,
FONT, PRINT and the GUI controls use it. ttf.mod draws the letters. The four
fonts are DejaVu Sans, Sans Bold, Serif and Sans Mono (whose letters are all
of one width); you can put other .ttf files here too, and delete those that
you do not want. ttfdemo.bas shows what can be done, a key at a time. The
folder can be A:/ttf too. It needs PSRAM, and the PicoMitePC3, PicoMiteHDMIUSB,
PicoMiteHDMIUSBWEB, PicoMitePicoCalc or WebMiteRP2350USB firmware.


Printing on a network printer
-----------------------------
  RUN "B:/printer/printer.app", "-a 192.168.1.20"
  RUN "B:/printer/printer.app", "listing.bas"
  RUN "B:/printer/printer.app", "photo.jpg"

Prints text files, .BAS listings and pictures (JPG, PNG and BMP) on a printer
that is on your network. The first line tells it once where the printer is:

  "-a 192.168.1.20"           an Epson inkjet that takes ESC/P-R, as most do
  "-a ipp:192.168.1.20"       any make that has AirPrint or IPP Everywhere, as
                              most sold since about 2012 have
  "-p pcl -a 192.168.1.20"    a laser printer that takes PCL 5e, as most that
                              say PCL 6 do: in black only

It prints on A4, or on US letter paper after "-s letter". -d prints on both
sides, if the printer can turn the paper over, and -h lists the other options.

A BASIC program prints with OPEN "LPT1:" FOR OUTPUT AS #1, and then PRINT #1 or a
listing such as LIST PINS #1. CLOSE #1 prints it. The folder can be A:/printer
too, and is looked for there first.

It cannot use a printer that is connected only by USB, that takes only encrypted
connections, or that works only with its maker's own Windows driver.
printer_guide.md in the folder says more.


zip, unzip, gzip and tar
------------------------
  RUN "B:/zip/zip.app", "-r B:/backup.zip A:/*"
  RUN "B:/zip/unzip.app", "B:/games.zip -d B:/games"
  RUN "B:/zip/gzip.app", "-d B:/log.txt.gz"
  RUN "B:/zip/tar.app", "-xzvf B:/project.tar.gz -C B:/project"

Four programs for archives and compressed files, named after the tools they
copy and taking the commonest of their options: zip and unzip for .zip
files, gzip for .gz, and tar for .tar and .tar.gz (.tgz). The options and the
names come after the program's name, in one string, and -h lists a program's
options. A name may have * and ? in its last part, as FILES takes them; one
with a space in it goes in double quotes, Chr$(34) in BASIC. They work in the
current folder, as MMBasic's own commands do, and their folder can be on B:
or A:. zip adds to an archive that is there already, writing the new one
beside it and putting it in place only when it is complete; unzip asks
before it overwrites a file; gzip deletes the file it has done, unless -k is
given; tar writes POSIX ustar, with GNU's long names, and reads those and the
pax format of GitHub's downloads. Ctrl-C stops any of them, and nothing half
written is left. Extracted files have the time they were written, not the
archive's, and a path can have at most 127 characters, as in BASIC.


Neural networks
---------------
  DRIVE "B:" : CHDIR "/nn"
  RUN "nn_digits.bas"
  RUN "nn_xor.bas"

nn_digits.bas: draw a digit with a USB mouse, or the cursor keys and SPACE,
and a network trained on the MNIST digits says which it is; RUN
"nn_digits.bas", "TEST" checks it on 200 test digits. Its network takes
about 400 KB, so it needs PSRAM. nn_xor.bas: a small network learns XOR
while you watch. nn.mod is TinyMaix as a USER module (USER LOAD
"B:/nn/nn"), which runs networks trained on a PC: models/ has four (a
digit, ten kinds of thing, a person or not, and 1,000 kinds of object),
with the names of the things two of them know. On a VGA or HDMI screen the
programs use MODE 3. The chapter Neural Networks in
PicoMite_App_User_Guide.pdf describes them, and how a BASIC program names
what is in a picture.


Licences and source code
------------------------
micropython.app   MicroPython (MIT), ulab (MIT), usqlite (MIT), SQLite
                  (public domain), micropython-lib's modules (MIT:
                  licences/micropython-lib-LICENSE.txt) and Mbed TLS
                  (Apache-2.0: licences/MbedTLS-LICENSE.txt):
                  licences/micropython-LICENSE.txt and the others beside it.
                  Its source is github.com/UKTailwind/micropython, branch
                  picomite (ports/picomite).
doom.app          GNU GPL version 2 (licences/GPL-2.0.txt). Its source is
                  doomgeneric (github.com/ozkl/doomgeneric) at the commit
                  named in apps/doom/make.py of the firmware's repository
                  (github.com/UKTailwind/PicoMite), with the files of that
                  folder.
freedoom1.wad     Copyright the Freedoom project's contributors, BSD 3-Clause
                  licence (licences/Freedoom-COPYING.txt).
nes.app           frank-nes: Copyright (c) 2026 Mikhail Matveev, GNU GPL
                  version 3 (licences/GPL-3.0.txt). QuickNES: GNU LGPL version
                  2.1 or later (licences/LGPL-2.1.txt). Its source is
                  github.com/rh1tech/frank-nes at the commit named in
                  apps/nes/make.py of the firmware's repository, with the
                  patches and the files in apps/nes.
nova.nes          Nova the Squirrel 1.0.6a, by NovaSquirrel. Its code: GNU GPL
                  version 3 or later (licences/GPL-3.0.txt). Its graphics and
                  levels: Creative Commons BY-NC-SA 4.0
                  (creativecommons.org/licenses/by-nc-sa/4.0). Its source is
                  github.com/NovaSquirrel/NovaTheSquirrel.
thwaite.nes       Thwaite 0.04, by Damian Yerrick. GNU GPL version 3 or later
                  (licences/GPL-3.0.txt). Its source is
                  github.com/pinobatch/thwaite-nes.
gameboy.app       pico-gameboy 3.4.9 by DnCraptor: Copyright (c) 2023 Ilya
                  Maslennikov, with Peanut-GB, Copyright (c) 2018-2023 Mahyar
                  Koshkouei, its colours by Vincent Mistler, and minigb_apu,
                  Copyright (c) 2017 Alex Baines and (c) 2019 Mahyar
                  Koshkouei: MIT licence (gameboy/LICENSE.txt). Source code:
                  github.com/DnCraptor/pico-gameboy at the commit named in
                  apps/gameboy/make.py of the firmware's repository, with the
                  files in apps/gameboy. No game and no boot ROM comes with
                  it. Game Boy is a trademark of Nintendo, who have no part in
                  this.
zx81.app          picozx81 by Ian Jordan, from sz81 and z81 by Ian Collier, Russell
                  Marks and others: GNU GPL version 2 or later
                  (licences/GPL-2.0.txt). Its source is
                  github.com/ikjordan/picozx81 at the commit named in
                  apps/zx81/make.py of the firmware's repository, with the
                  patches and the files in apps/zx81. No ROM comes with it.
bbc.app           frank-micro by Mikhail Matveev: GNU GPL version 3
                  (licences/GPL-3.0.txt), with B-em by Tom Walker and others
                  in it, through Graham Sanderson's version for the Pico, GNU
                  GPL version 2 or later (licences/GPL-2.0.txt). Its source is
                  github.com/rh1tech/frank-micro at the commit named in
                  apps/bbc/make.py of the firmware's repository, with the
                  patches and the files in apps/bbc.
The ROMs in       Not under the GPL. The BBC's ROMs (the Model B's OS 1.20,
bbc.app           BASIC 2 and DFS 2.26, and the Master 128's MOS 3.20 with
                  BASIC 4, VIEW, ViewSheet, Edit, Terminal, ADFS and DFS) are
                  copyright Acorn Computers and those who now hold its rights.
                  They are built in as frank-micro has them, for emulation and
                  preservation, as other BBC emulators include them. No
                  permission has been obtained.
spectrum.app      pico-spec by DnCraptor, from ESPectrum by Victor Iborra and
                  David Crespo, with Jose Luis Sanchez's Z80 emulation: GNU GPL
                  version 3 (licences/GPL-3.0.txt). Its source is
                  github.com/DnCraptor/pico-spec at the commit named in
                  apps/spectrum/make.py of the firmware's repository, with the
                  patches and the files in apps/spectrum. miniz and the WD1793
                  emulation in it: MIT licence (licences/spectrum-MIT.txt). Its
                  MP3 decoder is RealNetworks' Helix through picomp3lib, under
                  the RealNetworks Public Source License
                  (licences/Helix-MP3-LICENSE.txt, Helix-MP3-RPSL.txt and
                  picomp3lib-LICENSE.txt), with its source in pico-spec's
                  drivers/picomp3lib.
The ROMs in       Not under the GPL. Of the Sinclair and Amstrad ROMs (48K,
spectrum.app      128K, +2 and their Spanish versions): Amstrad have kindly
                  given their permission for the redistribution of their
                  copyrighted material but retain that copyright (Cliff Lawson
                  of Amstrad, comp.sys.sinclair, 31 August 1999). Their
                  copyright messages are not altered, and no one may charge for
                  them. That permission does not cover the others: TR-DOS, Mr
                  Gluk's reset service, Paul Farrow's ZX81 ROM and the Byte,
                  Pentagon and Profi ROMs. They are as pico-spec has them, and
                  belong to their authors.
c64.app           frank-c64 by Mikhail Matveev, from Frodo by Christian Bauer:
                  GNU GPL version 2 or later (licences/GPL-2.0.txt). Its source
                  is github.com/rh1tech/frank-c64 at the commit named in
                  apps/c64/make.py of the firmware's repository, with the
                  patches and the files in apps/c64.
The ROMs in       Not under the GPL. The C64's BASIC, KERNAL and character ROMs
c64.app           and the 1541's DOS ROM are copyright Commodore Business
                  Machines and those who now hold its rights. They are built in
                  as frank-c64 has them, as other C64 emulators include them.
                  No permission has been obtained.
c64/hello.prg,    The examples: the firmware's own, MIT licence.
c64/test.d64
apple2.app        frank-apple by Mikhail Matveev, with Michel Pollet's MII: MIT
                  licence (licences/frank-apple-LICENSE.txt). Its source is
                  github.com/rh1tech/frank-apple at the commit named in
                  apps/apple2/make.py of the firmware's repository, with the
                  patch and the files in apps/apple2.
The ROMs in       Not under the MIT licence. The Apple //e's ROMs are copyright
apple2.app        Apple Computer, Inc. and those who now hold its rights. They
                  are built in as frank-apple has them, as other Apple //e
                  emulators include them. No permission has been obtained.
trs80.app         sdltrs by Mark Grebe and Jens Guenther: BSD 2-Clause licence
                  (licences/sdltrs-LICENSE.txt). xtrs by Tim Mann and others,
                  which it is made from: its own licence
                  (licences/xtrs-LICENSE.txt). Its source is
                  gitlab.com/jengun/sdltrs at the commit named in
                  apps/trs80/make.py of the firmware's repository, with the
                  patches and the files in apps/trs80. The Model 4P boot ROM
                  built in is copyright 1999 Peter W. Cervasio, free to copy,
                  change and use with its notice. No Tandy ROM and no TRS-80
                  software comes with it.
ace.app           pico-jupiter-ace by Blair Leduc: GNU GPL version 3
                  (licences/GPL-3.0.txt). Its source is
                  github.com/BlairLeduc/pico-jupiter-ace at the commit named
                  in apps/ace/make.py of the firmware's repository, with the
                  patch and the files in apps/ace.
The ROM in        Not under the GPL. It is Jupiter Cantab's. Boldfield
ace.app           Computing, which bought its assets, wrote in 1998 that
                  "nobody is going to get upset about the emulator": the
                  whole email is in licences/JupiterAce-ROM-COPYING.md. It is
                  what Ace emulators have relied on for more than 25 years.
dragon.app        XRoar by Ciaran Anscomb: GNU GPL version 3 or later
                  (licences/GPL-3.0.txt). Its source is XRoar 1.13.1 from
                  www.6809.org.uk/xroar, as apps/dragon/make.py of the
                  firmware's repository fetches it, with the patches and the
                  files in apps/dragon. No Dragon ROM and no Dragon software
                  comes with it. blank.vdk is an empty disk image.
msx.app           esp32msx and the Z80 of esp32emu, by Robert Lucencic, and
                  the program around them: MIT licence
                  (licences/esp32msx-LICENSE.txt). Their source is
                  github.com/rlucencic/esp32msx and esp32emu at the commits
                  named in apps/msx/make.py of the firmware's repository, with
                  the patches and the files in apps/msx. C-BIOS 0.34, built
                  in: BSD 2-Clause licence (licences/C-BIOS-LICENSE.txt). No
                  other MSX BIOS comes with it.
atom.app          Atomulator by Tom Walker, David Banks and others, with
                  AtoMMC by SirMorris and Phill Harvey-Smith, and the program
                  around it: GNU GPL version 2 (licences/GPL-2.0.txt); miniz:
                  MIT licence (licences/miniz-LICENSE.txt). Its source is
                  github.com/hoglet67/Atomulator at the commit named in
                  apps/atom/make.py of the firmware's repository, with the
                  patches and the files in apps/atom. No Acorn ROM and no Atom
                  software comes with it.
electron.app      esp32electron and the 6502 of esp32emu, by Robert Lucencic,
                  and the program around them: MIT licence
                  (licences/esp32electron-LICENSE.txt); miniz: MIT licence
                  (licences/miniz-LICENSE.txt). Their source is
                  github.com/rlucencic/esp32electron and esp32emu at the
                  commits named in apps/electron/make.py of the firmware's
                  repository, with the patches and the files in apps/electron.
                  No Electron ROM and no Electron software comes with it.
amiga.app         pico-amiga by drewpo28: GNU GPL version 3
                  (licences/GPL-3.0.txt). Musashi by Karl Stenerud: MIT
                  licence (licences/Musashi-LICENSE.txt). Its source is
                  github.com/drewpo28/pico-amiga at the commit named in
                  apps/amiga/make.py of the firmware's repository, with the
                  patches and the files in apps/amiga. Its .ipf reader
                  follows MAME's (Olivier Galibert, BSD 3-clause) for the
                  gaps and densities. No Kickstart, Workbench or other Amiga
                  software comes with it.
cpm.app           RunCPM by Mockba the Borg (Marcelo Dantas): MIT
                  (licences/RunCPM-LICENSE.txt). Its source is
                  github.com/MockbaTheBorg/RunCPM at the commit named in
                  apps/cpm/make.py of the firmware's repository, with the
                  files in apps/cpm. Its terminal: libvterm by Paul Evans, MIT
                  (licences/libvterm-LICENSE.txt), and the Spleen fonts by
                  Frederic Cambus, BSD 2-Clause (licences/spleen-LICENSE.txt),
                  which apps/vt100 fetches and patches.
cpm/A/0           CP/M 2.2 and its own programs: Digital Research's, free to
                  copy and pass on since 2022 by permission of DRDOS, Inc.,
                  which holds Digital Research's rights. The other programs
                  belong to their authors, named in 1STREAD.ME, as RunCPM
                  passes them on.
scummvm.app       GNU GPL version 2 or later, with parts under other licences
                  as ScummVM's files say (licences/ScummVM-*). Its source is
                  FRANK Quest (github.com/rh1tech/frank-quest) at the commit
                  named in apps/scummvm/make.py of the firmware's repository,
                  with the files of that folder.
sql.mod and       SQLite 3.47.0 (public domain), with usqlite's settings (MIT:
sql.app           licences/usqlite-LICENSE.txt); the OS layer, the module and
                  the program are MIT. Their source is apps/sql in the
                  firmware's repository, which fetches SQLite from sqlite.org.
heretic.app       GNU GPL version 2 (licences/GPL-2.0.txt). Its source is
                  frank-heretic (github.com/rh1tech/frank-heretic) at the
                  commit named in apps/heretic/make.py of the firmware's
                  repository, with the patches and the files in apps/heretic.
heretic1.wad      Heretic's shareware episode, copyright Raven Software and
                  id Software. Its licence (licences/Heretic-LICENSE.txt, the
                  shareware release's LICENSE.DOC) lets it be passed on
                  electronically, compressed and free of charge; it may not
                  be sold or changed.
hexen.app         GNU GPL version 2 or later (licences/GPL-2.0.txt). Its
                  source is frank-idtech1 (github.com/rh1tech/frank-idtech1)
                  at the commit named in apps/hexen/make.py of the firmware's
                  repository, with the patches and the files in apps/hexen.
curl.app          curl 8.23.0 (the curl licence: licences/curl-COPYING.txt),
                  Mbed TLS 3.6.8 (Apache-2.0 or GPL-2.0-or-later:
                  licences/MbedTLS-LICENSE.txt) and zlib 1.3.1
                  (licences/zlib-LICENSE.txt). Its source is apps/curl in the
                  firmware's repository, which fetches them. cacert.pem:
                  Mozilla's certificate authorities, MPL 2.0
                  (licences/MPL-2.0.txt).
git.mod           The GIT command's module: MIT licence, with its source in
                  apps/git of the firmware's repository. git/cacert.pem is
                  Mozilla's certificate authorities that GitHub uses, from
                  curl's file, MPL 2.0 (licences/MPL-2.0.txt).
orchestra.app     The Maximite Orchestra, its styles and its own songs:
                  copyright 2026-2027 Peter Mather, the MIT licence. Its instruments
                  are made from MuseScore_General.sf2 by S. Christian Collins,
                  from the work of Frank Wen, Michael Cowgill and others: the
                  MIT licence. Its lettering is the DejaVu fonts, under their
                  own licence. All three are in orchestra/licences. Its source
                  is apps/orchestra of github.com/UKTailwind/CMM2V1.5.
tts.app, tts.mod  SVOX PicoTTS and its voices: copyright (C) 2008-2009 SVOX
and the voices    AG, the Apache License 2.0 (licences/PicoTTS-NOTICE.txt).
                  Its source is github.com/ihuguet/picotts at the commit named
                  in apps/tts/make.py of the firmware's repository, with the
                  patches in apps/tts/patches. The rest, with its source in
                  apps/tts, is MIT.
ttf.mod           The letters are drawn by FreeType 2.15.0, under the FreeType
and the fonts     License (ttf/LICENSE-FreeType.txt): portions of this software
                  are copyright The FreeType Project (www.freetype.org). The
                  DejaVu fonts are under their own licence
                  (ttf/LICENSE-DejaVu.txt). The rest is under the MIT licence.
                  Its source is apps/ttf of the firmware's repository.
printer.app       Copyright 2026-2027 Peter Mather, the MIT licence. It has the DejaVu
                  Sans Mono font under its own licence
                  (licences/DejaVu-LICENSE.txt), libpng 1.6.59
                  (licences/libpng-LICENSE.txt) and zlib 1.3.1
                  (licences/zlib-LICENSE.txt), and is based in part on the work
                  of the Independent JPEG Group (licences/libjpeg-README.txt).
                  Its source is apps/printer of the firmware's repository.
radio.app         The radio itself: MIT, with its source in apps/radio and
                  apps/codecbench of the firmware's repository. Its MP3
                  decoder is dr_mp3 by David Reid, public domain or MIT No
                  Attribution (licences/dr_mp3-LICENSE.txt). Its AAC decoder
                  is RealNetworks' Helix through Earle F. Philhower's
                  BackgroundAudio, under the RealNetworks Public Source
                  License (licences/Helix-AAC-LICENSE.txt, and the licence
                  itself in Helix-MP3-RPSL.txt), fetched at the commit named
                  in apps/codecbench/make.py. It has curl, Mbed TLS and zlib
                  in it, under their licences as for curl.app, and its
                  characters are the Spleen font by Frederic Cambus, BSD
                  2-Clause (licences/spleen-LICENSE.txt). radio/cacert.pem is
                  curl's.
radiocalc.app     The same program as radio.app, with the same parts under the
                  same licences; its screens' source is apps/radiocalc.
                  radiocalc/cacert.pem is curl's.
zip.app,          MIT, with miniz 3.1.2 (copyright Rich Geldreich, Tenacious
unzip.app,        Software, RAD Game Tools and Valve Software), also MIT
gzip.app and      (licences/miniz-LICENSE.txt). Their source is apps/zip in
tar.app           the firmware's repository, which fetches miniz from its
                  release (github.com/richgel999/miniz).
nn.mod            TinyMaix, copyright 2022 Sipeed Technology Co., Ltd.,
                  Apache License 2.0 (licences/TinyMaix-LICENSE.txt); the
                  module and the programs: the firmware's licence. Their
                  source is apps/nn in the firmware's repository, which
                  fetches TinyMaix at the commit named in apps/nn/make.py.
                  The four networks in nn/models are TinyMaix's examples.
nn_digits.bin     A network trained on the MNIST digits (Yann LeCun, Corinna
                  Cortes and Christopher J.C. Burges), Creative Commons
                  Attribution-Share Alike 3.0
                  (creativecommons.org/licenses/by-sa/3.0); the test digits
                  in nn_dtest.bin are MNIST's own.
