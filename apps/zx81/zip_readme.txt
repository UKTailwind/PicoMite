A Sinclair ZX81 and ZX80 for the Colour Maximite 2 and the PicoMite
===================================================================
TEST VERSION 2, 28 December 2026

New in version 2: the F2 list moves one file for each press of an arrow (it
skipped files), and an arrow held down for half a second repeats. To update,
copy the new zx81.app over the old one.

It has been run on a Colour Maximite 2 (a Generation 3), a Pico Computer 3 and a
PicoCalc. It has not been run on a Generation 1 or 2, so save your work first.


What you need
-------------
Colour Maximite 2   firmware 8.00.00RC7, any generation (tried: the third), and
                    a USB keyboard.
PicoMite            firmware 8.00.00RC9 on a board with PSRAM and HDMI: the
                    Pico Computer 3 (tried), the Pico Computer 2, or another
                    (not tried), with OPTION RESOLUTION 640x480 and a USB
                    keyboard.
PicoCalc            firmware 8.00.00RC9 and a processor module with PSRAM
                    (tried). It uses the PicoCalc's own screen and keys.
All of them         the ZX81's ROM (see 2).


Installing
----------
1. Copy the zx81 folder for your computer to the root of the SD card:

     CMM2\zx81       to   A:/zx81    on a Colour Maximite 2
     PicoMite\zx81   to   B:/zx81    on a PicoMite or a PicoCalc

   The two programs have the same name but are not the same. The wrong one is
   refused.

2. Add the ROM. It is still copyright, so it does not come with this. picozx81,
   the emulator this is made from, has it in its source. Open this address on a
   PC and save the page in the zx81 folder as zx81rom.h (zx81rom.h.txt will do):

     https://raw.githubusercontent.com/ikjordan/picozx81/main/src/zx81rom.h

   There is nothing to convert. A zx81.rom of 8192 bytes works as well.
   You download it at your own risk.

   Two more are optional, in the same place on that site:
     zx80rom.h     for the ZX80            (or zx80.rom, 4096 bytes)
     zx81x2rom.h   the "Big Bang" ROM, a ZX81 with faster BASIC

3. Copy your programs (.p, .81, .p81, or .o and .80 for a ZX80) to the zx81
   folder or to folders inside it.


Starting
--------
   RUN "A:/zx81/zx81.app"                    on a Colour Maximite 2
   RUN "B:/zx81/zx81.app"                    on a PicoMite or a PicoCalc

Words after a comma choose the rest. On a PicoMite or a PicoCalc they are all in
one string, in quotes. On a Colour Maximite 2 they have no quotes:

   RUN "B:/zx81/zx81.app", "maze.p"          loads and runs maze.p
   RUN "B:/zx81/zx81.app", "-ram 1 maze.p"   the same, with 1 KB

   RUN "A:/zx81/zx81.app", maze.p            on a Colour Maximite 2
   RUN "A:/zx81/zx81.app", -ram 1 maze.p

The words are:

   -zx80            a ZX80
   -ram 1           the memory in KB: 1, 2, 3, 4, 16, 32 or 48 (16 at first)
   -sound zonx      or qs, tv, chroma, none
   -wrx             high resolution graphics from RAM
   -x2              the Big Bang ROM
   -zx80-8k         a ZX80 with the ZX81's ROM
   -nosound         no sound at all
   -stats           prints the speed every 5 seconds, on the serial console

A file's name must have no spaces in it here. In the F2 list it can.


Typing on a ZX81
----------------
The ZX81 types whole words. While its cursor is a K, one key is a command:
P is PRINT, R is RUN, G is GOTO, J is LOAD. Press F5 to see them all on its
keyboard, and Esc to put that away. So for this program:

   10 PRINT "HELLO"
   20 GOTO 10

type 10, P, "HELLO", Enter, then 20, G, 10, Enter. Then R and Enter runs it.

A " is Shift with P, as on a ZX81, and ( ) * $ are Shift with I, O, B and U.
Shift with a digit is always one of the ZX81's own keys, so the " over the 2 of
some keyboards does not type one. The keys of punctuation type what is on them.
Backspace deletes (Del too), and the arrows move the cursor.


The keys
--------
   F1    reset
   F2    load: arrows to choose, Enter to load. LOAD "" does the same.
         Left and right turn the page
   F3    show the settings
   F4    pause. S there saves the screen in the screenshots folder
   F5    the ZX81's keyboard, over the picture. Esc takes it away
   F6    settings to change as it runs
   F7    settings that restart it: the machine, its memory and so on
   F8    leave (F12 too), and Enter to go back to MMBasic
   F9    save a snapshot, which F2 loads
   Ctrl+Alt+End   leave at once

On a PicoCalc F6 to F9 are Shift with F1 to F4, so Shift+F3 is F8 and leaves.

SAVE "NAME" writes NAME.p, over any file of that name, without asking.

A gamepad presses the keys 5, 6, 7, 8 and 0. config.ini changes them, and holds
the other settings, for all programs or for one.


What to report
--------------
 * Your computer and its firmware, and which program you ran.
 * Does it start, and does it leave cleanly with F8?
 * Is the picture steady, and in the right place on the screen?
 * How does the sound sound? It works on a Colour Maximite 2 Generation 3.
 * Do your keyboard (a USB one, or the PicoCalc's) and a gamepad work? They
   have only been simulated.
 * Games that do not work, please, with their names.


Licence and source
------------------
picozx81 is by Ian Jordan, from sz81 and z81, by Ian Collier, Russell Marks and
others. It and this program are under the GNU General Public License, version 2
or later: see LICENSE.txt. The source of both is in the source folder, and
picozx81's own site is github.com/ikjordan/picozx81.
