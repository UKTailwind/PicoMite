# PicoMite: MMBasic 8.00.00RC10 (release candidate) release notes

*31 December 2026. Compared with 8.00.00RC9, the last version released.*

This is the ninth published release candidate of MMBasic 8.00 for the PicoMite (release candidate 4 was not published). Please report problems on the Back Shed forum.

**The firmware, the manuals and the programs:** https://github.com/UKTailwind/PicoMite/releases/tag/PicoMite-V8.00.00RC10

There are 21 firmware files, each as a .uf2 for the BOOTSEL drive and a .bin for a debug probe:

- **RP2040:** PicoMiteRP2040, PicoMiteRP2040MIN, PicoMiteRP2040USB, PicoMiteRP2040VGA, PicoMiteRP2040VGAUSB, WebMiteRP2040.
- **RP2350:** PicoMiteRP2350, PicoMiteRP2350USB, PicoMiteRP2350VGA, PicoMiteRP2350VGAUSB, PicoMiteRP2350BT, PicoMiteRP2350BTH, WebMiteRP2350, WebMiteRP2350USB, PicoMiteHDMI, PicoMiteHDMIUSB, PicoMiteHDMIWEB, PicoMiteHDMIUSBWEB, PicoMiteHDMIBTH, PicoMitePC3, PicoMitePicoCalc.

8.00.00RC10 brings:

- **Every fault that we knew of is corrected.** A list was kept of them, those reported on GitHub (issues 191 to 194) and on the forum among them, and more were found while working through it. Most are old, and are in 8.00.00RC9 and the versions before it.
- **Right results when an argument is worked out with a function,** with joined strings or with a FUNCTION of the program's own. FORMAT$, INSTR, ON ERROR SKIP and many others could go wrong.
- **Printing on a network printer.** A program opens "LPT1:" as it opens a file, and what it writes there is printed when it closes it.
- **TrueType fonts,** the .ttf files that a PC uses, for TEXT, FONT, PRINT and the GUI controls: any size from 6 to 250 pixels, with smooth edges.
- **LOAD FONT** makes a font from a file font 8, as on the Colour Maximite 2.
- **More programs:** a Game Boy and Game Boy Color emulator, a ZX81 and ZX80 emulator, and the printing program.
- **A web server that goes on,** when a request is not answered or an answer is long, and **a Wi-Fi network that is joined again by itself** when it has been lost.
- **SAVE CONTEXT and LOAD CONTEXT** bring back your program's variables and leave everything else alone, and FILES in a program no longer disturbs it.

A few programs may need a change: see What behaves differently.

## Before you update

**From 8.00.00RC7, RC8 or RC9 nothing resets:** every build keeps its options, flash slots, saved variables, programs and A: drive. A context that an earlier version saved with SAVE CONTEXT cannot be loaded.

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

**If you use HELP,** copy the new help file over the old one: help.txt, helpmin.txt or helptiny.txt, whichever you have, as help.txt.

**To print, or to use TrueType fonts,** copy the printer and ttf folders of the new programs zip to the SD card, as B:/printer and B:/ttf. The programs of 8.00.00RC9's zip run as they are.

**The USB Wi-Fi adapter's firmware is version 0.8.** With the earlier ones a web server could be out of reach for up to two minutes after a restart, and a network that vanished was not always reported, so that it is joined again. An adapter with an earlier version goes on working. To load 0.8 on one that you have already, hold down its BOOTSEL button while you plug it into a PC, and copy usbwifi_adapter_picow_v0.8.uf2 (a Pico W) or usbwifi_adapter_pico2w_v0.8.uf2 (a Pico 2 W) to the drive that appears.

## What is new

### OPEN "LPT1:": printing from a BASIC program

```
OPEN "LPT1:" FOR OUTPUT AS #1
PRINT #1, "Temperature: "; t
LIST PINS #1
CLOSE #1
```

- **It is in** the PicoMitePC3, PicoMiteHDMIUSBWEB, PicoMitePicoCalc and WebMiteRP2350USB. It needs PSRAM, Wi-Fi (OPTION WIFI) and the printer folder of the programs zip on A: or B:.
- **Set the printer's address once,** with printer.app. Which printers can be used is under The programs, below:

```
RUN "B:/printer/printer.app", "-a 192.168.1.20"
```

- **CLOSE prints it.** The program waits until the printer has everything, and then goes on. CLOSE stops any sound that is playing.
- **If it cannot be printed** the reason is shown and CLOSE gives an error. The text stays in printout.txt, beside printer.app.
- **Nothing is printed without CLOSE,** if the program ends or stops with an error for example.
- **Options** go after the colon: OPEN "LPT1:-d" FOR OUTPUT AS #1 prints on both sides of the paper, if the printer can, and "LPT1:-t My results" gives the pages a title.
- **Only text** can be written to it, 80 characters to a line. For a picture, or the screen, save it with SAVE IMAGE and give its name to printer.app.

### Listings to a file or the printer

LIST OPTIONS, LIST VARIABLES, LIST COLLISIONS, LIST TYPE, LIST SYSTEM I2C, LIST COMMANDS, LIST FUNCTIONS and MEMORY take a file number, as LIST PINS #n and OPTION LIST #n did already. With one they do not stop at each page, and they work in a program without ALL. This is in every build but the PicoMiteRP2040MIN.

```
OPEN "B:/vars.txt" FOR OUTPUT AS #1
LIST VARIABLES #1
MEMORY #1
CLOSE #1
```

### TrueType fonts

```
LOAD FONT "DejaVuSans", 10, 24
TEXT 160, 100, "Hello", "CM", 10
TEXT 160, 200, "Hello", "CM", 10, 60, RGB(yellow), -1
```

- **LOAD FONT file$ [, [#]font [, size [, smooth]]]** loads a .ttf file as font 2 to 5 or 8 to 16.
- **TEXT and FONT** take the font's number, or its name in quotes. The size is 6 to 250 pixels, or 1 to 5 times the size it was loaded with. A background of -1 draws only the letters, with their edges mixed into the picture.
- **PRINT and the GUI controls** write with it after FONT. PRINT's commas still line up in columns.
- **FONT CLOSE** gives a font's memory back.
- **MM.INFO(TEXT WIDTH text$, font, size)** is how wide a text is, and **MM.INFO(TEXT FIT text$, pixels, font, size)** how many of its characters go into a width. Both work with the built-in fonts too.
- **Four free fonts** are in the zip's ttf folder: DejaVu Sans, Sans Bold, Serif and Sans Mono. You can add your own .ttf files. OpenType fonts in .otf files cannot be used.
- **The command prompt** stays in the built-in fonts, and so does what is typed to INPUT.

It is in the PicoMitePC3, PicoMiteHDMIUSB, PicoMiteHDMIUSBWEB, PicoMitePicoCalc and WebMiteRP2350USB, and needs PSRAM and the ttf folder on A: or B:. The more colours the screen has, the smoother the edges: on HDMI, MODE 4 is the best. RUN "B:/ttf/ttfdemo.bas" shows what it can do, and the App User Guide has a chapter on it.

### LOAD FONT with a .fnt file

LOAD FONT file$ makes a font from a file font 8. It reads the Colour Maximite 2's font files, takes no program memory, and a program can load one after the other. The built-in font 8 is back when a program starts or is loaded. This is in every build but the PicoMiteRP2040MIN, which has no room for it.

### HELP

The help files now have every form of every command in the User Manual. Only the first of the forms that the manual lists together was in them, so that GIT PUSH, PLAY RESUME and many others were missing. There are 1,582 entries, where there were 1,247.

### Loadable programs

- **A program can save the screen,** as SAVE PNG and SAVE IMAGE do, with the colours that it has set. This is gfx_save, for those who write them: the same service as on the Colour Maximite 2.

## Fixes

### An argument worked out with a function

**Wrong results.** Many commands and functions could go wrong when one of their arguments had a string function, joined strings or a FUNCTION of the program's own in it: FORMAT$(LEN(STR$(12345)), "%g") gave 12345, not 5. All of MMBasic was searched for faults of this kind, and those found are corrected:

- **An empty or wrong string, or a wrong number,** from FORMAT$, BIN2STR$, DATETIME$, DAY$, DIR$, INPUT$, JSON$, ABS, DISTANCE, MATH(C_MOD), MATH(C_PHASE), and MM.INFO with MODIFIED, PIN, THREAD ARG or VALID CPUSPEED.
- **Memory spoilt, or a restart,** from an array's name inside an index, such as a(BOUND(b())), and from POLYGON, LOAD JPG, SPRITE LOADBMP, BLIT LOADBMP, the LONGSTRING commands and an array's element as an SQL value.
- **ON ERROR SKIP** with an error in an argument of a call, when another of its arguments had called a FUNCTION first: the SUB that the program was in returned twice, and the variables could be cleared.
- **A structure's member with an index,** such as s(0).v(i), given to a SUB.
- **A command whose own object is closed or replaced by a FUNCTION in its arguments,** such as a sprite, a tilemap, a 3-D object, a frame, a GUI control, or an ADC, PIO or network connection: it could use memory that had been given back. Arguments are now worked out first.

**A FUNCTION that was called more than once.** It matters if the FUNCTION does something each time, such as counting or reading a serial port. READ a(NextOne()) called it twice, and so did many others: MID$( )= and BYTE( )=, INSTR, the graphics commands with an array's element, a BYVAL argument's index, the sizes in STATIC, TIME$ =, PLAY SOUND, and KILL and COPY with wildcards. PAUSE, CPU SLEEP, THREAD WAIT and THREAD LOCK called it again after every interrupt that came during the wait. Each argument is now worked out once.

**A string that a FUNCTION changes in the same statement** could give its new text, where a number gives its old value. Here Change$() sets s$ to "new" and returns "-end":

```
s$ = "old"
PRINT s$ + Change$()     ' now prints old-end
```

A string now keeps the text that it had when the statement reached it: in joins and comparisons, in INC and CASE, and in LEFT$, RIGHT$, MID$, INSTR and the like. A variable given to a SUB or FUNCTION without BYVAL is still the variable itself, so a change to it shows.

### The language

- **EXIT FOR, EXIT DO, CONTINUE FOR and CONTINUE DO in a SUB or FUNCTION** that has no such loop of its own ended, or went round, the loop of the program that had called it. See What behaves differently.
- **A FOR loop that was left without its NEXT** could run again when the program came back to the same FOR, or its NEXT could give "Cannot find a matching FOR".
- **An array with the name of a command,** such as box%(1) = 5, gave "Argument count" or another error, where a plain variable such as box% = 5 was all right. It works if the name has its type letter. DATA% = 5 and FLAGS%(1) = 5 were taken as the DATA and FLAGS commands without an error, and help = 5 as the HELP command.
- **LIST and SAVE left out a LET that was needed:** LET box(1) = 5 was listed as box(1) = 5, which is the BOX command when the program is read again.
- **PAUSE between THEN and ELSE on one line,** as in IF f() THEN PAUSE 300 ELSE PRINT "no", stopped the program with an error if an interrupt came during the pause. THREAD WAIT and others in that place did the same.
- **ON n GOSUB** to a line that is not there kept a place on the GOSUB stack.
- **DIM s AS STRING LENGTH 10** ignored the LENGTH, and s held 255 characters. **DIM a("x")** was taken without an error.
- **An element given for a SUB's array parameter,** as in MySub a(3) for SUB MySub b(), kept the size of the whole array. BOUND was wrong, and the SUB could write past the array's end. A structure's number or string was taken for an array of structures.
- **READ of a text that is longer than its string** could restart the board. It now gives "String too long". **READ with OPTION ESCAPE** read "\&41" as D, not A.
- **MID$(s$, ...) = with a FUNCTION that makes s$ shorter** restarted the board, and MID$(a$, 2) = a$ read what it had just written.
- **ARRAY SET and ARRAY ADD** of an element of the array being written, and ARRAY SET of a text that is longer than the array's LENGTH.
- **LONGSTRING REPLACE, TRIM and MID,** and LONGSTRING COPY, AES128 and BASE64 with the same array as source and destination.
- **Numbers:** STR$(-1E15) gave -10e+14, and 9.99999999999E20 was printed as 10e+20. -2^63 with a width given to STR$ came out wrong.
- **DATE$, DAY$ and EPOCH** took a date that does not exist, such as 31-04-2026.
- **BASE64 DECODE** took the ends of lines as data. **MATH SENSORFUSION MAHONY** gave nothing more after one value that was not a number. **A CRC of an empty string** was an error.
- **STRUCT(FIND ...) with a pattern, and SQL(SELECT ...) into an array of structures,** used more memory for every element or row, until there was none left.

### Memory

- **After a "Stack overflow" error the board restarted** at the next long number that it read or printed. This was on most builds.
- **A file that could not be opened on the SD card** cost 512 bytes of memory each time.
- **ERASE, REDIM and CLEAR of a variable that something still uses,** such as PLAY, ADC, IR, KEYPAD, MATH PID, PIO DMA or a GUI LISTBOX: it went on in memory that had been given back. They are now refused.
- **ERASE of the variable that a running FOR counts in** made the loop go on for ever.

### SAVE CONTEXT, LOAD CONTEXT, FILES and EDIT FILE

LOAD CONTEXT put back all of the memory as it was at the SAVE CONTEXT, and not only the program's variables:

- **Files, serial ports, sprites, BLIT buffers, databases and speech** opened or made since then lost their memory to variables, or were put back as they had been. Now they stay as they are.
- **LOAD CONTEXT in another SUB than the SAVE CONTEXT** deleted every variable at the END SUB, and in a loop begun since then it ended in "Cannot find a matching FOR" or "No DO loop is in effect".
- **FILES in a program** used the same way to save its variables. It lost the TYPE definitions, stopped the sound, took 4 seconds on a board without PSRAM, and lost the variables if it was interrupted. It now needs none of this, and lists a directory of any size.
- **EDIT FILE** of a file that is too large lost the variables too, under ON ERROR SKIP.

### CONTINUE, the prompt and the editor

- **CONTINUE did nothing** after a command had been typed at the prompt, such as PRINT of a variable. With OPTION COMPILE ON it ran the statement in error again. A program in a flash or RAM slot went on without its labels and SUBs.
- **MM.PROMPT:** a SUB that prints a number, or a long line, could leave text in the command line or write past its end.
- **The editor drew the screen shifted sideways** after End on a line that is wider than the screen, followed by some other keys. Reported on the Back Shed forum.
- **A mouse click in the editor** after End on such a line put the cursor on the wrong character. Marking text there drew the other lines unscrolled.
- **AUTOSAVE** on the builds with WiFi kept 16 KB of memory until the next RUN.
- **CPU RESTART,** or an option that restarts the board, could cut off the last text on a serial console.

### Files and transfers

- **An SD card on SPI that pauses for more than 0.1 second** gave an error, and every later read of that file failed too. It now has a second. Reported on the Back Shed forum.
- **TFTP** refused every new transfer for two minutes after a lost or a wrong block, or reported a failure for a file that had arrived whole. A lost block is now sent again, and each transfer ends with one message.
- **XMODEM** that ended with an error left Ctrl-C off, and its file open.

### The web server and the network

- **A program stopped with "No response to request from connection no. n"** when it did not answer a request in time, and with it the web server. It is now a warning, and that connection is closed.
- **Long answers were cut short** on every build with WiFi: more than about 8.7 KB by WEB TCP SEND, or 7.3 KB by WEB TRANSMIT PAGE.
- **WEB TRANSMIT FILE of a file that is not there** could keep the client waiting for 5 seconds.
- **After eight requests that nobody answered,** every new client was kept out for up to half a minute.
- **The rest of an answer** could go to the next client, if the first left in the middle of it.
- **An error in a page's {expression}** left OPTION EXPLICIT off, and a page that sends another page in an expression was cut short.
- **WEB TCP CLIENT STREAM and REQUEST** sent their request about half a second late.
- **Telnet:** with two clients one after the other the console could be left with neither, and a new client was sent text meant for the last one.

### Threads

- **Interrupts were lost** when the last thread ended while the main program was in FRAMEBUFFER WAIT or TEMPR, and when an interrupt fell due while a module or a CSUB called a FUNCTION of the program.
- **A WEB command waited for ever** if the last thread before it had ended during a WEB command of the main program.
- **Two WEB commands could run at once** if a FUNCTION in the first one's arguments used the network itself or started a thread.

### Drawing and the GUI

- **CIRCLE with a line wider than its radius,** or than a narrow ellipse, left holes in the disc or painted the fill where the sides meet. A large ring took seconds: one with a radius of 3000 took 4.3, and now takes 0.3.
- **CIRCLE with arrays** drew every radius one smaller than given.
- **BOX one pixel wide or high** drew nothing but its fill, and a BOX whose sides are thick enough to meet was painted over with its fill. RBOX one pixel wide or high, with a fill, painted outside itself.
- **GUI HIDE, DISABLE, DELETE and PAGE** of a control whose keypad is open left it on the screen, and a control under a keypad could be drawn over it.
- **DRAW3D CREATE** needed the line colours, which the manual says can be left out.
- **TILEMAP CREATE and ATTR** with an error in their DATA moved READ's position and lost memory.

### Sound and devices

- **PLAY TTS with an interrupt SUB** that waits for the end of the sound waited for ever, if there were more texts to say.
- **PLAY SOUND refused while a WAV file plays** lost the file, and the board could stop. A sound table of your own that began with 97, 98 or 99 was not played.
- **PIO DMA:** the transfer after an endless one often did not run on an RP2350, the repeating TX sent its first two words twice, and a transfer without an interrupt called the one of the transfer before.
- **ADC START** with fewer arrays than channels wrote to address 0. ADC RUN and ADC START now stop what the other had going, and END stops the sampling.
- **STEPPER G92** put the axis in the wrong place: at 10 mm, G92 X5 made it 15, not 5. With moves waiting it also forgot where the last of them ends, so that the next move went wrong.
- **STEPPER CLEAR, POSITION with moves waiting, AXIS given again, RESET, and a G28 that failed** left the next move to start from the wrong place. After a G28 that failed the limit switches were ignored too. An arc that was waiting for room in the buffer when a limit switch tripped is no longer kept for the next STEPPER RUN.
- **STEPPER AXIS, SPINDLE and HWLIMITS given again,** or after STEPPER RESET, said that the pins were in use. G90, G91, G61 and G64 alone on a STEPPER GC line gave "Syntax". STEPPER GC G28 X0 and G28 A homed all the axes: they are now errors. STEPPER GCODE G28, X homes X only.
- **STEPPER after CLOSE, or before INIT,** could still switch pins that were in use for something else.
- **IR CLOSE** left IR open: the next IR said "Already open".
- **A device command that ends with an error,** passed over by ON ERROR SKIP, no longer leaves pins, memory or a file in use. This was so for SETPIN, SETTICK, ADC, FRAMEBUFFER LAYER, the GUI controls, SAVE DATA, LOAD DATA and others.

## What behaves differently

- **EXIT FOR, EXIT DO, CONTINUE FOR and CONTINUE DO in a SUB or FUNCTION** work only on a loop in that same SUB or FUNCTION. If the loop is the caller's they are an error, where they used to end the caller's loop. A GOSUB can still leave the loop that it is in. If a SUB of yours does this, let it set a flag, and test that in the loop.
- **ERASE, REDIM, SAVE CONTEXT CLEAR and LOAD CONTEXT are errors inside a FUNCTION,** and in a SUB that a FUNCTION calls: "Invalid in a function". The statement that called the FUNCTION may still be using the variable. An interrupt's SUB counts too, if it comes while a FUNCTION is running. In any other SUB they work as before, except on a variable that a SUB still running was given as an argument. If a FUNCTION of yours does this, move the ERASE or REDIM into a SUB and call that first. In an interrupt, set a flag and do it in the main program.
- **ERASE, REDIM and CLEAR are refused for a variable that something still uses:** "A is in use by PID", for example. Stop or close that first.
- **An element given for an array parameter** is the start of a smaller array. With MySub a(3), b(0) in the SUB is a(3), and BOUND(b()) counts what is left from there.
- **DIM s AS STRING LENGTH 10** gives a string of 10 characters. A longer text is then "String too long".
- **G92** now does what it does elsewhere. If a program of yours gives it another value to make up for the fault, take that out. **STEPPER RESET** now drops the moves that are waiting, and needs STEPPER RUN again. After a **G28** that failed, the position is unknown until STEPPER POSITION or another G28. **STEPPER AXIS** before STEPPER INIT is an error.
- **DATA% = 5, FLAGS% = 5, CASE% = 5 and RUN$ = "x"** are now variables, as the names have their type letter. Without it they are the commands, as before.
- **LOAD CONTEXT** brings back only the program's own variables. A file that was open at the SAVE CONTEXT goes on from where it is now. If something opened since then is in the way, the error is "Close what was opened after SAVE CONTEXT first", and nothing has changed.
- **CONTINUE gives "Cannot continue"** after anything that has cleared the variables or changed the program, and for a program that stopped in a FUNCTION.
- **Dates that do not exist** give "Invalid date".
- **Circles drawn from arrays** are one pixel larger in radius, which is now the radius given.
- **A box one pixel wide or high** draws its line.
- **EDIT FILE** in a program is refused while a thread is running: "Not allowed while a thread is running".
- **A web request that the program does not answer in time** gives a warning, and the connection is closed. It used to be an error, which ended the program.
- **A Wi-Fi network that is lost is joined again by itself.** If it has gone for more than 10 seconds, as when a router restarts, the board tries to join it again, at first every second or so and then every 30, until it is back. The program and its web server run on. Before, it stayed without a network until WEB CONNECT or a restart.
- **A telnet client that connects while another is there** closes the older one.

## The programs

PicoMite_Programs-8.00.00RC10.zip is 8.00.00RC9's zip with:

- **printer** (new): printer.app 1.11, which prints text files, .BAS listings and pictures (JPG, PNG and BMP) on a printer on your network. It is what OPEN "LPT1:" uses. The App User Guide has a chapter on it.
- **ttf** (new): the TrueType fonts' module, four fonts and a demonstration.
- **gameboy** (new): the Game Boy and Game Boy Color emulator pico-gameboy. It needs no boot ROM, and no game comes with it. It is the same program as the one in Game_Boy_Emulator.zip on the Back Shed forum.
- **zx81** (new): the Sinclair ZX81 and ZX80 emulator picozx81. Its ROMs are not in the zip, as they are still copyright: roms.bas fetches them.
- **roms.bas** also fetches the ROMs of the ZX81 and the ZX80, and the "Big Bang" ROM, a ZX81 whose BASIC is faster.
- **README.txt** and **GETTING_STARTED.txt** for this version.

The other programs are the same files.

### printer.app

```
RUN "B:/printer/printer.app", "listing.bas"
RUN "B:/printer/printer.app", "photo.jpg"
```

Tell it once what your printer is, and it is kept:

- **An Epson inkjet that takes ESC/P-R:** "-a 192.168.1.20"
- **Any make with AirPrint or IPP Everywhere,** as most sold since about 2012 have: "-a ipp:192.168.1.20"
- **A laser printer that takes PCL 5e,** as most that say PCL 6 do: "-p pcl -a 192.168.1.20". It prints in black only.

It prints on A4 or US letter paper, and on both sides if the printer can turn the paper over. LPR, and older LaserJets, are in the guide. A printer that is connected only by USB, that takes only encrypted connections, or that works only with its maker's own Windows driver cannot be used.

### The Game Boy

It plays .gb, .gbc and .sgb files, or a .zip with one of them in it, at the Game Boy's own speed and with its sound. It has eight saved states for each game, fast forward and Game Genie codes, and keeps a cartridge's saved game in a .sav file. It needs an RP2350 with PSRAM, and HDMI (OPTION RESOLUTION 640x480) or a PicoCalc. Copy your games to B:/gameboy, or try the free ones at https://hh.gbdev.io. Esc shows its menu, and F12 leaves.

### The ZX81 and ZX80

It runs at the ZX81's own speed, with 1 to 48KB of memory, high resolution graphics, the ZonX and QuickSilva sound boards, Chroma's colours, LOAD and SAVE to the SD card, and snapshots. F5 shows the ZX81's keyboard, F2 lists your programs, and F8 and then Enter leaves. If you have tried a test version from the forum: since the first one, F2's list moves one file for each press of an arrow, and a program's name that starts with ../ or a damaged .p81 file no longer hangs it.

Posted with the firmware:

- **help.txt,** **helpmin.txt** and **helptiny.txt:** the files of the HELP command, in three sizes. Copy the one that fits.
- **usbwifi_adapter_picow_v0.8.uf2** and **usbwifi_adapter_pico2w_v0.8.uf2:** the USB Wi-Fi adapter's firmware, new in this release.
- **usbwifi_adapter_LICENCES.txt,** and Realtek's **rtl8761bu_fw.bin** and **rtl8761bu_config.bin** for a USB Bluetooth dongle with their licence, **LICENCE.rtlwifi-firmware.txt:** as with 8.00.00RC9.
- **SHA256SUMS.txt:** the checksums of those files.
- **V8.00.00_release_notes.md:** the full notes, with everything that has changed since V7.00.00.

## Tested

**The conformance suite** (https://github.com/UKTailwind/mmbasic-conformance) was run on four boards on 31 December, with the firmware as posted. It has 19 new modules, most of them for the corrections above:

- **Pico Computer 3 version 3.4, PicoMitePC3,** its own WiFi: 116 modules, 2,737 checks passed and none failed, 5 skipped.
- **A Pico Computer 2, PicoMiteHDMIUSBWEB,** with a Pico 2 W as its USB Wi-Fi adapter: 114 modules, 2,695 checks passed and none failed, 6 skipped.
- **A Pico 2, PicoMiteRP2350,** with an ILI9341 panel: 96 modules, 2,256 checks passed and none failed, 8 skipped.
- **An RP2040, PicoMiteRP2040VGA,** with an SD card: 93 modules, 2,198 checks passed and none failed, 1 skipped.

The checks skipped need wiring, files or devices that those boards do not have.

**The corrections** were each tried on one or more of the first three of these boards with test builds, most of them before and after the change, but for those named under Known problems.

**OPEN "LPT1:"** passed 18 checks on a Pico Computer 3 and on a Pico Computer 2: the listings, the options, the errors and a missing printer.app.

**printer.app** has printed on paper on an Epson Stylus Photo PX720WD, and, as people on the Back Shed forum have reported, on an Epson ET-7700, an Epson XP-3100, an HP Color LaserJet Pro M252n (by AirPrint and by PCL), an HP ENVY 6400, a Canon PIXMA TS8351a and a Lexmark C431adw, the last of them from a PicoCalc.

**TrueType fonts** passed their own tests on a Pico Computer 3, in MODE 1 to 5, and on a PicoCalc. They were tried briefly on a Pico Computer 2.

**Joining a lost Wi-Fi network again** was tried with a router switched off, on a Pico Computer 3 with its own WiFi, and with the Wi-Fi off for two minutes on a Pico Computer 2 with a Pico 2 W as its adapter. Both joined by themselves when it came back.

**The Game Boy** ran at full speed, 59.7 pictures a second, on a Pico Computer 3 at 315 MHz, with 18% to 63% of its time to spare, and on a PicoCalc at 436 MHz, with 25% to 54%. On a Pico Computer 2 at 315 MHz one game ran at full speed with 20% to 38% to spare. The PicoCalc shows every second picture, as its screen takes that long to fill.

**The ZX81** ran at full speed on a Pico Computer 3 at 315 MHz, on a Pico Computer 2 at the same speed, and on a PicoCalc at 436 MHz, with a third or more of its time to spare.

## Known problems

- **Not tried on a board:** an RP2040 with another version than PicoMiteVGA; a VS1053; the camera; the PicoMiteHDMIUSB and WebMiteRP2350USB; OPEN "LPT1:" on the PicoCalc, but for a job written to a file; a file that cannot be opened on C:; joining a lost network again with a static address.
- **Corrected from reading the source only,** as the fault was not seen on a board: the rest of an answer going to the next web client; the end of the text cut off by CPU RESTART; some faults of threads and telnet when there is no memory left.
- **A printer that is switched off, or loses its network, at the very end of a job** on port 9100 (-a with a plain address) is not noticed. AirPrint and LPR jobs are answered by the printer.
- **A printer that is asleep** may give "no answer". Try again, or switch it off and on.
- **An Epson that prints both sides on separate sheets** may need "-p escp2", which prints text only. The PX720WD does.
- **A FUNCTION in a WEB command's argument** that starts a thread and then waits for it waits for ever, if that thread uses WEB itself. Ctrl-C ends it.
- The known problems of 8.00.00RC9 remain, but for the circles drawn from arrays.

## The manuals

- **The User Manual** is for 8.00.00RC10 (PicoMite_User_ManualV8.00.00RC10.pdf). It has OPEN "LPT1:" and the listings that take a file number, LOAD FONT, TrueType fonts and FONT CLOSE, and an entry for each SQL and STRUCT command. ERASE, REDIM, SAVE CONTEXT, LOAD CONTEXT, FILES, EDIT FILE, CONTINUE, CLEAR and others say what has changed. The help files are made from it.
- **The App User Guide** has chapters on printing, TrueType fonts, the Game Boy, and the ZX81 and ZX80.
- **The Stepper Reference** describes AXIS, POSITION, RESET, G28 and G92 as they are now.
- **SQL Databases** and the **FRAME User Manual** have small corrections.

## Licences

The firmware's own licence is unchanged, and no third-party component has been added to it since 8.00.00RC9. In the programs zip, printer.app uses libjpeg, libpng and zlib, under their own licences; the TrueType module is FreeType 2.15.0, under the FreeType License, and the DejaVu fonts are free to use and pass on; pico-gameboy is under the MIT licence, and picozx81 under the GPL, version 2 or later.
