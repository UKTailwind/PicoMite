A Game Boy and Game Boy Color for the Colour Maximite 2 and the PicoMite
=======================================================================
30 December 2026

It plays the games of the Nintendo Game Boy and the Game Boy Color, at their own
speed and with their sound. It is pico-gameboy 3.4.7, DnCraptor's emulator for
the Raspberry Pi Pico, as a program that MMBasic runs. The firmware needs no
change.

It has been run on a Colour Maximite 2 (a Generation 2 and a Generation 3), a
PicoComputer 3 and a PicoCalc. It has not been run on a Generation 1.


What you need
-------------
Colour Maximite 2   firmware 8.00.00RC7 or later, and a USB keyboard or a
                    gamepad.
PicoMite            firmware 8.00.00RC9 or later on a board with PSRAM and HDMI:
                    the PicoComputer 3 (tried), the PicoComputer 2, or another
                    (not tried), with OPTION RESOLUTION 640x480 and a USB
                    keyboard or a gamepad.
PicoCalc            firmware 8.00.00RC9 or later and a processor module with
                    PSRAM. It uses the PicoCalc's own screen and keys.
All of them         your own games. There is none in this zip.


Installing
----------
1. Copy the gameboy folder for your computer to the root of the SD card:

     CMM2\gameboy       to   A:/gameboy    on a Colour Maximite 2
     PicoMite\gameboy   to   B:/gameboy    on a PicoMite or a PicoCalc

   The two programs have the same name but are not the same. The wrong one is
   refused.

2. Copy your games to the same folder: .gb, .gbc or .sgb files, or .zip files
   with one of those in each. It needs no boot ROM.

   Homebrew Hub has hundreds of newer games, free to download:

     https://hh.gbdev.io


Starting
--------
   RUN "A:/gameboy/gameboy.app"              on a Colour Maximite 2
   RUN "B:/gameboy/gameboy.app"              on a PicoMite or a PicoCalc

It lists your games: choose one with the arrows and press Enter.

Words after a comma start a game straight away. On a PicoMite or a PicoCalc they
are all in one string, in quotes. On a Colour Maximite 2 they have no quotes:

   RUN "B:/gameboy/gameboy.app", "mygame.gb"
   RUN "B:/gameboy/gameboy.app", "mygame.gb -size 5"

   RUN "A:/gameboy/gameboy.app", mygame.gb              on a Colour Maximite 2
   RUN "A:/gameboy/gameboy.app", mygame.gb -size 5

The words are:

   -size 5          the picture's size: 1 LARGE, 2 WIDE, 3 FULL, 4 MEDIUM,
                    5 SMALL. Only those that fit your screen
   -nosound         no sound at all
   -stats           prints the speed every 5 seconds, on the serial console


The buttons
-----------
   Game Boy         Keyboard                      Gamepad
   Direction pad    the arrows, or W A S D        D-pad or left stick
   A                Z or O                        A or X (Circle, Triangle)
   B                X or P                        B or Y (Cross, Square)
   START            Enter                         Start
   SELECT           Backspace or the right Shift  Select


The other keys
--------------
   Esc              the menu (a gamepad: Start and Select together)
   Tab, held        fast forward
   Ctrl+F1 to F8    save state 1 to 8
   Alt+F1 to F8     load it
   F5               the picture's next size. If the picture is suddenly small,
                    press it again
   F10              another game
   F12              leave
   Ctrl+Alt+End     leave at once

For a Game Boy game, not a Color one:

   F1, F2, F3       new random colours: the background, the sprites, the other
                    sprites
   F6               new random colours for all three
   F7               keep these colours for this game
   F8               forget them
   F9               the colours that a Game Boy Color gives the game

On a PicoCalc F6 to F10 are Shift with F1 to F5, and F12 is Ctrl+Shift+F2.

The menu has the saved states, some 90 sets of colours, the picture's size, the
volume, Game Genie codes, a swap of A and B, reset, and the way back to MMBasic.


What it saves
-------------
Beside each game, with its name: .sav (what the cartridge's battery kept, as
other emulators have it), .s1 to .s8 (the saved states), .cht (Game Genie codes)
and .ini (its colours). Its settings are in gameboy.ini, beside the program.

A game is saved to the card two seconds after it last changed its battery's
memory, and when you leave it. So leave with F12 or the menu before switching
off.

Some cartridges have a clock. It goes by your computer's, so set TIME$ and DATE$.


What to report
--------------
 * Your computer and its firmware, and which game you ran.
 * A Generation 1, a PicoComputer 2 or another HDMI board: does it run, and is
   it fast enough? -stats prints the figures on the serial console.
 * Do your keyboard and a gamepad work? They have only been simulated: the tests
   were typed on the serial console.
 * Games that do not work, please, with their names.


Licence and source
------------------
pico-gameboy is by DnCraptor, from xrip's, and has Peanut-GB by Mahyar Koshkouei
and minigb_apu by Alex Baines and Mahyar Koshkouei in it. They and this program
are under the MIT licence: see LICENSE.txt. The source is in the folder
apps/gameboy of github.com/UKTailwind/CMM2V1.5 and github.com/UKTailwind/PicoMite,
and pico-gameboy's own site is github.com/DnCraptor/pico-gameboy.

Game Boy is a trademark of Nintendo, who have no part in this.
