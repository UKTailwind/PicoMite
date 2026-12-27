# PicoMite: MMBasic 8.00.00RC9 (release candidate) release notes

*27 December 2026. Compared with 8.00.00RC8, the last version released, as it was on 24 December.*

This is the eighth published release candidate of MMBasic 8.00 for the PicoMite (release candidate 4 was not published). Please report problems on the Back Shed forum.

**The firmware, the manuals and the programs:** https://github.com/UKTailwind/PicoMite/releases/tag/PicoMite-V8.00.00RC9

There are 21 firmware files, each as a .uf2 for the BOOTSEL drive and a .bin for a debug probe:

- **RP2040:** PicoMiteRP2040, PicoMiteRP2040MIN, PicoMiteRP2040USB, PicoMiteRP2040VGA, PicoMiteRP2040VGAUSB, WebMiteRP2040.
- **RP2350:** PicoMiteRP2350, PicoMiteRP2350USB, PicoMiteRP2350VGA, PicoMiteRP2350VGAUSB, PicoMiteRP2350BT, PicoMiteRP2350BTH, WebMiteRP2350, WebMiteRP2350USB, PicoMiteHDMI, PicoMiteHDMIUSB, PicoMiteHDMIWEB, PicoMiteHDMIUSBWEB, PicoMiteHDMIBTH, PicoMitePC3, PicoMitePicoCalc.

8.00.00RC9 brings:

- **PLAY TTS: the PicoMite speaks,** in UK and US English, German, French, Spanish and Italian, while your program goes on. It is on the builds that run loadable programs.
- **More programs:** text to speech, a player for your own Amiga 500 game disks on the Pico Computer 3, and the internet radio with screens made for the PicoCalc.
- **Cleaner sound on the PicoCalc,** with less of the PWM's own frequency left in it.
- **Many fixes,** most of them of faults reported on GitHub: commands that wrote past the end of a string or an array, which could spoil other variables or restart the board; SORT and LONGSTRING with OPTION BASE 1; a FUNCTION AS FLOAT used as an array index; TURTLE's ARCLEFT and ARCRIGHT, which were the wrong way round; BOX, RBOX, CIRCLE and TRIANGLE with arrays; PS/2 mice that jumped or clicked by themselves; and GIT PULL, which could lose a file.

A few programs may need a change: see What behaves differently.

## Before you update

**From 8.00.00RC7 or RC8 nothing resets:** every build keeps its options, flash slots, saved variables, programs and A: drive.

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

**If you use GIT,** copy the git folder of the new programs zip to the SD card, and git.mod from it to A:/git if you keep it there: the fixes to GIT PULL are in that file, not in the firmware.

## What is new

### PLAY TTS: text to speech

```
PLAY TTS "Hello from the PicoMite."
PLAY TTS "This is said after it."
DO WHILE MM.INFO$(SOUND) = "TTS" : LOOP
```

- **PLAY TTS text$ [, interrupt]** says a text and returns at once. A text given while another is being said waits its turn, and the interrupt is called when the text has been said. The text can be a LONGSTRING too.
- **PLAY TTS FILE file$ [, interrupt]** reads out a text file.
- **PLAY TTS VOICE voice$ [, speed [, pitch]]** sets the voice for what follows: gb, us, de, fr, es or it. The speed (20 to 500) and the pitch (50 to 200) are in per cent.
- **PLAY TTS CLOSE** gives its memory back, as RUN and NEW do.
- **PLAY STOP, PAUSE, RESUME and VOLUME** work as for a WAV file, and MM.INFO$(SOUND) is TTS while it speaks. The speech stops when the program ends.

It is in the PicoMitePC3, PicoMiteHDMIUSB, PicoMiteHDMIUSBWEB, PicoMitePicoCalc and WebMiteRP2350USB. It needs PSRAM, OPTION AUDIO (not a VS1053), and the tts folder of the programs zip on A: or B:. Everything is done on the board, with no network.

On a Pico Computer 3 at 378 MHz a program ran at about 70% of its speed while it spoke, and was never held up for more than 5 ms, except for half a second at the first PLAY TTS and about 0.2 seconds when the voice changes. It takes 3.4 MB of the memory for variables. With an SQL database open as well, give the database a smaller cache: SQL OPEN file$, 1024.

### The PicoCalc's sound

The filter after the PicoCalc's PWM let through much of the 44.1 kHz that it ran at. The PWM now runs at twice the sound's sample rate, which the filter removes better: what is left of it measured 0.40 to 0.48 V, where it was about 0.7 V. The sounds themselves are as they were. A tone takes 4.3% of the processor's time, where it took 3.5%.

### Loadable programs

- **The firmware's messages stay off a program's picture.** A USB device plugged in, or a file sent by TFTP, was reported on the screen across whatever a game or an emulator was showing. While a program shows such a picture, the messages now go to the serial console only.
- **A Colour Maximite 2 program is refused by name.** The two machines' programs have the same names, and an SD card is easily moved between them. RUN now says "This program is for the CMM2, not the PicoMite", and USER LOAD says the same of a module.
- **SQL CLOSE** no longer stops the sound, or closes the sockets, of a USER module.
- **A module** can have a part in the SRAM, as a program can, for those who write them.

## Fixes

### Memory that was written or read past its end

These could change other variables, stop the board or restart it:

- **MID$(s$, n) = value$ and LMID(a%(), n) = value$** with no length wrote the whole value, past the end of the string and into the next element of an array. The value is now cut at the end of the string.
- **EVAL** with an argument of more than 253 characters went past the end of its buffer. It is now refused, with "String too long". Text after a CHR$(0) is no longer lost, and at the prompt EVAL no longer spoils the statements after it on the line.
- **AES128 DECRYPT** (MATH and LONGSTRING), in CBC and CTR, with an empty input hung or restarted the board. An input shorter than 16 bytes is now an error.
- **MATH V_PRINT and M_PRINT** restarted the board with a float of 1E14 or more, or with the smallest integer.
- **An expression passed where a SUB takes an array** (show 1 + 1) could restart the board. It is now the error "Expected an array".
- **SORT with a count** could take one element beyond the end of the array.
- **FRAME TITLE and FRAME HLINE** on a panel at the edge of the frame wrote outside the frame's memory.
- **TURTLE on the PicoMitePC3 and the other HDMI builds with WiFi:** the second program that used TURTLE, or the second RUN of the same one, shared its memory with the program's variables, and each spoiled the other.

### BASIC

- **A SUB called without brackets at the command prompt, or by EXECUTE,** gave "... is not declared" when its first argument began with a letter or a minus sign, such as doMove r, c, 2. The line was taken for a sum to work out, as the prompt does with x + 3. V7.00.00 has the fault too.
- **A FUNCTION AS FLOAT used as an array index** always gave element 0: a(two()) = 9 wrote to a(0).
- **With OPTION BASE 1:** SORT with a start position left out the last element, and LONGSTRING SETBYTE, LGETBYTE and LINPUT refused the last bytes of the array. With OPTION BASE 0, LGETBYTE read one byte past the end.
- **STR$ and MATH V_PRINT of a number from 2^63 up** gave 9223372036854775807. They now give the number with an exponent.
- **MATH SCALE, SHIFT, POWER, INTERPOLATE and ADD, and ARRAY ADD,** evaluated an argument twice, so that a FUNCTION in it ran twice.
- **MATH SENSORFUSION MAHONY** turned too little: about 88 degrees for 90. **MADGWICK** ignored the gyro whenever the accelerometer agreed exactly with the attitude it held, as when a board turns on a level table.
- **INPUT and LINE INPUT** left the LF of a terminal's CR LF behind, so INKEY$ after them gave CHR$(10) at once.
- **OPTION LIST and MM.INFO(OPTION KEYBOARD)** could give nonsense after OPTION KEYBOARD BR, and so could MM.INFO(OPTION KEYBOARD) with an I2C keyboard or the PicoCalc's. They now give BR, I2C and PICOCALC.

### Drawing

- **TURTLE ARCLEFT and ARCRIGHT** were the wrong way round, and ARCRIGHT went backwards. Both now go forwards, ARCLEFT to the left and ARCRIGHT to the right.
- **TURTLE with the turtle shown:** a drawing no longer has pieces missing where the turtle was, and a turtle that goes off the screen no longer stops the program with "Not enough memory".
- **BOX, RBOX, CIRCLE and TRIANGLE with arrays** accept a fill of -1 (none), as single shapes do. BOX and RBOX with arrays and no fill given filled every box with black, and RBOX's radius was 1 and not the 10 that the manual gives.
- **DRAW3D with hidden lines removed** showed every line of an object that was far away.
- **TILEMAP DRAW and SPRITE DRAW** drew whatever followed the image in the flash or RAM slot for a tile beyond the image. Such a tile is not drawn now.
- **CTRLVAL of a caption or a frame with ~ in it** erased only one of its lines.

### PS/2 mice

One bad byte, or one missed, put every packet after it out of step: the pointer jumped, and there were clicks that nobody made. A bad byte now loses its own packet only. After a missed byte the packets are in step again at the next gap between them. The mouse is asked for 100 reports a second, where it was 200, so that there is a gap.

### The PIO assembler

- **PUSH and PULL on their own now wait** for room or for data, as the datasheet says and as the Raspberry Pi assembler (pioasm) has it. They were assembled as PUSH NOBLOCK and PULL NOBLOCK, which lose the word if the FIFO is full, and take X if it is empty.
- **Instructions assembled wrongly, with no error:** JMP !OSRE; PULL IFEMPTY; PUSH IFFULL BLOCK; IRQ NOWAIT; IRQ and WAIT with PREV or NEXT; a delay with no space before it, as in SET X,3[5]; and some numbers in hexadecimal, such as SET X,&H1F.
- **MOV X, ::Y** was a syntax error as a line of a program, and so was WAIT 1 JMPPIN + 1. A missing ] stopped the board.
- **PIO INIT MACHINE after PIO SET BASE n, 16** did nothing, and said nothing. It now asks for PIO CONFIGURE.
- **PIO CONFIGURE** with joinrxfifoput alone set joinrxfifoget as well.
- **The TX interrupt of PIO INTERRUPT** was missed when the FIFO had been emptied before MMBasic looked at it.
- **PIO WRITE to a FIFO that stays full** could not be stopped by Ctrl-C, only by a reset.

### GIT PULL

These are in git.mod, in the programs zip:

- **A file whose name changed only between capitals and small letters on GitHub** was fetched and then deleted, and a file of yours could be written over in the same way.
- **A connection lost during a pull** left a part of a file, or nothing, in place of the old one. The new file now takes the old one's place only when the whole of it has arrived and has been checked.

## What behaves differently

- **PUSH and PULL in a PIO program** wait unless NOBLOCK is given. A program that counted on their not waiting needs PUSH NOBLOCK or PULL NOBLOCK.
- **TURTLE ARCLEFT and ARCRIGHT:** a drawing made with them comes out mirrored compared with before. Swap the two in a program that was written round the fault. ARC is as it was for a positive angle.
- **MID$( and LMID( on the left of = with no length** stop at the end of the string.
- **A negative shift** (<< or >> by less than 0) is the error "Negative shift", as on the Colour Maximite 2.
- **BOX and RBOX with arrays and no fill** draw outlines, as one box does, and RBOX's corners have a radius of 10 unless you give one.
- **STR$ of a number from 2^63 up** has an exponent.
- **EVAL** refuses a text of more than 253 characters.
- **A PS/2 mouse** reports 100 times a second.
- **"/sql/sql.mod is not on A: or B:"** is what SQL OPEN says without the module.

## The programs

PicoMite_Programs-8.00.00RC9.zip is 8.00.00RC8's zip with:

- **tts (new):** the voices and the module of PLAY TTS, and tts.app, which says what you type, reads out a text file, or writes the speech to a WAV file.
- **git:** the fixes to GIT PULL, above.
- **README.txt** and **GETTING_STARTED.txt** for this version.

Two programs joined 8.00.00RC8's zip after its first day, so you may not have them:

- **amigaplay** (25 December): plays your own Amiga 500 game disks, .ipf and .adf, with a USB mouse, keyboard and gamepads. It needs a Pico Computer 3 at 378 MHz and a Kickstart 1.3 of your own.
- **radiocalc** (24 December): the internet radio with larger text on the PicoCalc's screen, its F keys' uses shown, and a player that fills the screen.

Another program was replaced in that zip on 27 December:

- **quest:** ScummVM, quest/scummvm.app. Once Full Throttle had played a video, the scene after it could be scrambled, as the car park is at the end of the opening, and in the motorcycle fights both riders stayed at the left of the road, on every display. If you have an earlier zip, that file is all you need to copy for this.

The other programs are the same files.

Posted with the firmware:

- **usbwifi_adapter_picow_v0.6.uf2** and **usbwifi_adapter_pico2w_v0.6.uf2:** the USB Wi-Fi adapter's firmware, as with 8.00.00RC8.
- **usbwifi_adapter_LICENCES.txt,** and Realtek's **rtl8761bu_fw.bin** and **rtl8761bu_config.bin** for a USB Bluetooth dongle with their licence, **LICENCE.rtlwifi-firmware.txt:** as with 8.00.00RC8.
- **SHA256SUMS.txt:** the checksums of those files.
- **V8.00.00_release_notes.md:** the full notes, with everything that has changed since V7.00.00.

## Tested

**The conformance suite** (https://github.com/UKTailwind/mmbasic-conformance) was run on six boards with the firmware posted here, on 26 and 27 December. The network's modules (the loadable programs' sockets and curl, TFTP and the WEB client) passed through the WiFi of each board that has it:

- **Pico Computer 3 version 3.4, PicoMitePC3,** its own WiFi: 97 modules, 2,335 checks passed and none failed, 4 skipped.
- **A PicoCalc, PicoMitePicoCalc,** its own WiFi: 89 modules, 2,191 checks passed and none failed, 3 skipped.
- **A Pico 2, PicoMiteRP2350,** with an ILI9341 panel: 82 modules, 1,912 checks passed and none failed, 7 skipped.
- **A WebMite RP2350B, WebMiteRP2350,** with an ILI9341 panel: 81 modules, 1,905 checks passed and none failed.
- **A Pico with VGA, PicoMiteRP2040VGA:** 80 modules, 1,884 checks passed and none failed.
- **A Pico, PicoMiteRP2040MIN,** with nothing attached: 71 modules, 1,280 checks passed, 4 skipped. Seven of the modules use something that this version leaves out (structures, regular expressions, or a listing sent to a file), and stopped or failed there. Nothing else did.

The checks skipped need wiring, or files on the SD card, that those boards do not have. The tests that drive the pins were left out on the WebMite and the VGA board. The suite was not run on a Pico Computer 2 this time.

**The fixes** were tried on a Pico Computer 3, most of them before and after the change, but for those named under Known problems. More than 270 checks of them pass now.

**PLAY TTS** was tried on a Pico Computer 3 at 378 MHz: its queue, interrupts, files, voices and memory, with a database and with threads beside it. The speech of each voice is the same, sample for sample, as on a PC. On a PicoCalc, at 436 MHz, 20 checks of it pass: a program ran at about 72% of its speed while it spoke, was held up for 7 ms at the most, and waited 1.2 seconds at the first PLAY TTS. tts.app runs there too.

**GIT PULL** passed 40 checks on a Pico Computer 3, on A: and on the SD card, with replies made to test it, 8 of which passed before. GIT CLONE, STATUS, PULL and LOG work on a PicoCalc.

**The PIO assembler** was compared with pioasm over 5257 forms of the instructions, for both chips: 532 were wrong before and none is now. On a Pico Computer 3, 610 of them typed as the lines of a program gave the right words, and 17 checks of running programs pass, most of which failed before. The conformance suite's 8 checks of the PIO pass on both chips.

**The PicoCalc's sound** was measured on a PicoCalc with an oscilloscope.

## Known problems

- **Not tried on a board:** the PS/2 mouse fixes with a mouse on a PicoMite (they are the Colour Maximite 2's, tried there with a real mouse, and this firmware's own code passed on a PC); the names of the BR and I2C keyboards; CTRLVAL of a caption with ~, tried on a PC only; PLAY TTS on the PicoMiteHDMIUSB, PicoMiteHDMIUSBWEB and WebMiteRP2350USB; the firmware's messages kept off a program's picture.
- **A circle drawn from arrays** is one pixel smaller in radius than a single CIRCLE, as on the Colour Maximite 2.
- **A PS/2 mouse that sends 200 reports a second whatever it is asked** gains less from the fix, as the gaps between its packets are short.
- The known problems of 8.00.00RC8 remain.

## The manuals

- **The User Manual** is for 8.00.00RC9 (PicoMite_User_ManualV8.00.00RC9.pdf). It has PLAY TTS, among the commands and in the chapter Sound Output, and the present list of the programs in its Appendix M. In Appendix F, on the PIO, the text on PUSH and PULL, the FIFOs and the TX interrupt has been corrected, and so has example 2. The help files follow.
- **The App User Guide** has a chapter on text to speech, and those on the Amiga player and the internet radio for the PicoCalc.

## Licences

The firmware's own licence is unchanged, and no third-party component has been added to it since 8.00.00RC8. Text to speech, in the programs zip, is SVOX PicoTTS, under the Apache License 2.0.
