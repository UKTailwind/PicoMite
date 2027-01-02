# The Nintendo Game Boy and Game Boy Color for the Colour Maximite 2 and the PicoMite

This is [pico-gameboy](https://github.com/DnCraptor/pico-gameboy), DnCraptor's Game Boy for the Raspberry Pi Pico (from xrip's, and that from Peanut-GB), version 3.4.9, as a loadable program. The processor, the display, the cartridges, the sound, the Game Genie and the palettes are pico-gameboy's, unchanged but for one line, for speed (`core()` in make.py). `gb_app.cpp` is the picture, the sound's way out, the controls and the menus on the firmware's services. The folder is the same in both repositories.

It plays Game Boy games, in the colours a Game Boy Color or a Super Game Boy gave them or in others, and Game Boy Color games. It has the battery's saves and the cartridge's clock, eight saved states a game, Game Genie codes, and gamepads.

It needs a Colour Maximite 2 with 8.00.00RC7 or later, or an RP2350 PicoMite with PSRAM and 8.00.00RC9 or later, with HDMI or a buffered panel (the PicoCalc's). No change to either firmware is needed.

There is no game in it, and no boot ROM: it needs none.

## State, 2 January 2027

pico-gameboy 3.4.9 has been tried on the PC, on a Generation 3 and on a PicoComputer 3. The other lines are from 30 December 2026, with 3.4.7.

| | |
|---|---|
| PC (`host/run.sh`) | Both displays' code: four cartridges (two of each kind), zips, damaged files, menus, colours, codes, states, the battery's saves left at every step of a write, the clock, a gamepad. No error under the address checker |
| Colour Maximite 2, Generation 1 | 400 MHz, 8.00.00RC8 (test build): 59.7 pictures a second, every one shown, 43% to 64% of the time to spare, no gaps in the sound |
| Colour Maximite 2, Generation 2 | 480 MHz, 8.00.00RC8 (test build): 59.7 pictures a second, every one shown, 55% to 79% of the time to spare, no gaps in the sound |
| Colour Maximite 2, Generation 3 | 480 MHz, 8.00.00RC8 (test build): the same, 52% to 71% to spare. With 3.4.9: the same, and states saved with 3.4.7 load |
| PicoMite | PicoComputer 3 at 315 MHz, 8.00.00RC9 and a later test build: 59.7 pictures a second, every one shown in steady running, 14% to 63% to spare, no gaps in the sound in steady running. With 3.4.9, on 8.00.00RC11: as fast, within half a percent in the same four games, and a state saved with either version loads in the other. With firmware before 8.00.00RC11 there is now and then one short gap in the sound, with either version: its wait for the display could miss a frame |
| PicoCalc | 436 MHz, 8.00.00RC9 and a later test build: 59.7 pictures a second, every second one shown (see below), 25% to 54% to spare, no gaps in the sound |

The sound has been listened to only on the PicoCalc, where it works.

## Building

    python apps/gameboy/make.py

The first time it fetches pico-gameboy at the commit named in it. It leaves `out/gameboy.app`. Put that in a folder of its own, such as `A:/gameboy` or `B:/gameboy`, with games there or anywhere else.

The program is MIT licensed, as pico-gameboy, Peanut-GB and minigb_apu are.

## Starting it

```basic
RUN "B:/gameboy/gameboy.app"
RUN "B:/gameboy/gameboy.app", "game.gb"
RUN "B:/gameboy/gameboy.app", "My Game (Europe).zip -size 2"
```

Without a name it shows the files. A game is a .gb, .gbc or .sgb file, or a .zip with one in it. A name without a folder is looked for in MMBasic's current folder, then in the program's.

| Words | What they do |
|---|---|
| name | The game. It may have spaces |
| -size N | The picture's size: 1 LARGE, 2 WIDE, 3 FULL, 4 MEDIUM, 5 SMALL |
| -nosound | No sound |
| -stats | Prints the speed, the time to spare and the sound's reserve every 5 seconds, on the serial console |

## The keys

| Key | Game Boy |
|---|---|
| Arrows, or W A S D | The direction pad |
| Z or O | A |
| X or P | B |
| Enter | START |
| Backspace or right Shift | SELECT |

| Key | What it does |
|---|---|
| Esc | The menu |
| Tab, held | Fast forward |
| Ctrl+F1 to Ctrl+F8 | Save state 1 to 8 |
| Alt+F1 to Alt+F8 | Load it |
| F5 | The picture's next size |
| F10 | Another game |
| F12 | Leave |
| Ctrl+Alt+End | Leave at once |

A Game Boy game (not a Color one) also has its colours on keys:

| Key | What it does |
|---|---|
| F1, F2, F3 | New random colours for the background, the first sprites, the second sprites |
| F6 | New random colours for all three |
| F7 | Keep the colours for this game |
| F8 | Forget them: the colours of every game again |
| F9 | The colours a Game Boy Color gives the game |

On a PicoCalc, F6 to F10 are Shift with F1 to F5, and F12, the way out, is Ctrl+Shift+F2. The menu's last line is another way out. States 6 to 8 are in the menu.

**A gamepad:** the pad or the left stick, A or X for A, B or Y for B, START and SELECT. START with SELECT, or the home button, is the menu. SELECT with the right shoulder saves the state, with the left one loads it.

**The serial console** has the same keys, except Tab, the right Shift key and Ctrl or Alt with a function key. Space is A too. Each press is a short one. Ctrl-T saves what the display shows as `gbNN.png` in the current folder, and Ctrl-] leaves at once.

## The menu

Up and down choose, left and right change, A or START does it, B or Esc goes back.

- **SAVE STATE, LOAD STATE**: left and right choose one of eight.
- **COLOURS**: by the game, the Game Boy Color's twelve, pico-gameboy's others, random, or custom. **16 SHADES** takes their place with one of its sets.
- **LCD GHOSTING**: a Game Boy's display is slow, and games used that: a sprite shown every second picture looks half transparent. ON shows it that way, OFF makes it flicker.
- **PICTURE**: LARGE is twice the size in the page (4 x 4 on a Colour Maximite 2's screen). WIDE is wider, FULL fills 320 x 240, MEDIUM is one and a half times, SMALL is as it is. Only those that fit the display are there.
- **A AND B**: swaps the two.
- **GAME GENIE**: codes of the form ABC-DEF or ABC-DEF-GHI, each on or off.

## What it keeps

Beside the game, with the game's name:

| File | What is in it |
|---|---|
| .sav | The cartridge's battery memory, as other emulators have it, and for one with a clock their 48 bytes after it. Written two seconds after the game's last change, and when the game is left. A write goes to .sav.new first, so the old one is there until the new one is whole |
| .s1 to .s8 | The saved states. They are this program's own: not pico-gameboy's, nor another version's if the machine in it changes |
| .cht | The Game Genie codes |
| .ini | The game's own colours (F7) |

`gameboy.ini`, beside the program, has the rest. The custom colours are changed there: `custom=` has twelve (the background's four, then each kind of sprite's), `custom16=` sixteen, as RRGGBB.

A cartridge's clock goes on while the board is off, by the board's own clock, so set that (`TIME$` and `DATE$`, or `OPTION RTC AUTO ENABLE` on a PicoMite with one).

## What is not here

pico-gameboy's picture frames, its demo mode, its recording of a game, its palette editor, the settings of clocks and the launcher.

## Faults found in pico-gameboy

They were reported there as issues 1 to 6, and DnCraptor corrected them all in version 3.4.9. Two of the corrections are in the core, and so in this program:

- A register of the cartridge's clock that does not exist could be written, over the machine's own memory (issue 6). It reads 0xFF now, and a write to it does nothing.
- A cartridge that gives its memory as 64 KB, or as a size there is none of (issue 2): the core knows the one and refuses the other. This program had a table of its own for that, and no longer needs it.

The others are outside the core, in what this program has always done in its own way:

1. The battery's memory was never written to the card (issue 1), and there were 32 KB for it, where some cartridges have 64 or 128 (issue 2).
2. A saved state had pointers in it, right only in the program that saved it, and not the sound's state (issue 3).
3. After an instruction that does not exist the machine went on into nothing (issue 4). pico-gameboy skips it now. Here the game stops, with a message.
4. The cartridge's clock stood still (issue 5). pico-gameboy's goes on while the game runs; here it goes on while the board is off too.

## How it keeps up on a PicoMite

There is no memory for a whole picture twice in the SRAM, and the PSRAM is slow, so on HDMI each line goes to the page as the machine makes it, while the display reads the page. The program measures the display's frame, works out where the display is, and starts a picture only when the two will not meet on the way down. That is at once in most cases, so a display of 75 Hz costs no pictures and shows no tear.

## On a PicoCalc

Its display is sent over a serial bus by the second processor, and the whole of it takes 21 to 27 ms, so it shows every second picture. The game runs at its full speed all the same.

Many games show a sprite in every second picture, to have more of them or a half transparent one. On such a display it would be there always or never. So the picture between is made as well: a Game Boy's fading (LCD GHOSTING) works from it, and in a Color game, or with LCD GHOSTING off, a sprite that blinks like that is shown half transparent. What moves stays sharp.

The panel shows 256 colours at a time, through the driver's table. The program puts the picture's own colours in it as they come, so a game with no more than 256 at once has them all.

## Testing on a PC

`host/run.sh SCRIPT FOLDER [words]`, on Linux or in WSL, runs the real program against `host/host_cmm2.c`, which has the script's commands at its top. `AS=cmm2` or `AS=pm` chooses the display. `SAN=-fsanitize=address,undefined` builds it with the checkers.
