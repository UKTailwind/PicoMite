# The Sinclair ZX81 (and ZX80) for the Colour Maximite 2 and the PicoMite

This is picozx81, Ian Jordan's ZX81 and ZX80 for the Raspberry Pi Pico, as a loadable program. The machine, its menus and its settings are picozx81's; `zx81_app.c` is the display, sound, keyboard and gamepad on the firmware's services. The folder is the same in both repositories.

It has a ZX81 with 1 to 48 KB, a ZX80 with its own ROM or the ZX81's, WRX high resolution, user-defined graphics (QS and CHR$128), the ZonX and QuickSilva sound boards, the sound a television made of the ZX81's sync pulses, Chroma's colours, and snapshots.

It needs a Colour Maximite 2 whose firmware has the loader, or an RP2350 PicoMite with PSRAM and a 320 x 240 MODE 5, or the 320 x 320 one of the PicoCalc, where the picture is in the middle and its border colour fills the strips above and below.

## State, 28 December 2026

| | |
|---|---|
| PC (`host/run.sh`) | Both displays' code: BASIC, menus, LOAD and SAVE, snapshots, ZonX, Chroma, the ZX80, the Big Bang ROM, 50 and 60 Hz, keys, gamepad. No error under the address checker |
| PicoMite | PicoComputer 3 at 315 MHz, 8.00.00RC9: 50 steps a second, 40% to 60% of the time to spare, no gaps in the sound in steady running |
| PicoCalc | 436 MHz, 8.00.00RC9: 50 steps a second, 45% (Chroma) to 60% to spare, no gaps in the sound |
| Colour Maximite 2 | Generation 3 at 480 MHz, 8.00.00RC7: 50 steps a second, 72% to 76% to spare (73% with Chroma), no gaps in the sound in steady running. BASIC, menus, LOAD and SAVE, a snapshot, ZonX (listened to), Chroma, the ZX80, the Big Bang ROM. Not a Generation 2 |
| Colour Maximite 2, Generation 1 | 400 MHz, 8.00.00RC8 (29 December 2026): 50 steps a second, 72% to 73% to spare with a BASIC program. LOAD and RUN with names that start with ../, .p81 files and damaged ones, from the serial console |

Not tried here on any board: the USB keyboard, the PicoCalc's keys and a gamepad (the serial console typed). The sound has been listened to only on the Colour Maximite 2. Few real games have been tried anywhere.

## Building

    python apps/zx81/make.py

The first time it fetches picozx81 and applies `patches/`. In `out/` it leaves `zx81.app`, `config.ini` and three ROMs made from picozx81's source: `zx81.rom` (needed), `zx80.rom` (the ZX80) and `zx81x2.rom` (the Big Bang ROM, which runs BASIC faster). Put them in a folder of their own, such as `B:/zx81`, with programs there or in folders below it.

The program is GPL-2.0 or later, as picozx81 is: its source goes with any copy given out. **The ROMs are another matter**: no clear permission to pass them on was found, so they are separate files and not in the program or in the test zip. In place of NAME.rom the program also takes picozx81's own source of it, NAMErom.h, saved from its site as it is (`zx81rom.h` or `zx81rom.h.txt`), so a user has one file to fetch and nothing to convert.

`make_zip.py` packs both repositories' programs as `ZX81_Emulator_Test.zip`, in the PicoMite's folder, with `zip_readme.txt`, the licence and the source, and without a ROM.

## Starting it

```basic
RUN "B:/zx81/zx81.app"
RUN "B:/zx81/zx81.app", "games/maze.p"
RUN "B:/zx81/zx81.app", "-ram 1 -sound none maze.p"
```

On a PicoMite the words after the comma are all in one string. On a Colour Maximite 2 they have no quotes (`RUN "A:/zx81/zx81.app", -ram 1 -sound none maze.p`): what is in quotes there is one word.

| Words | What they do |
|---|---|
| name | A program: .p .81 .p81 (ZX81), .o .80 (ZX80), or a snapshot, .s. No spaces in the name here |
| -zx80, -zx80-8k, -x2 | A ZX80; a ZX80 with the ZX81's ROM; a ZX81 with the Big Bang ROM |
| -ram KB | 1, 2, 3, 4, 16, 32 or 48 |
| -sound | none, zonx, qs, tv or chroma |
| -wrx | High resolution from RAM |
| -nosound | No sound at all |
| -stats | Prints the speed, the time to spare and the stack every 5 seconds, on the serial console |

They take the place of what `config.ini` says for that program.

## The keys

Letters, digits, Shift, Enter (NEWLINE) and space are the ZX81's. Backspace or Delete is RUBOUT, and the arrows are its cursor keys. A key of punctuation types the character on it, if the ZX81 has it. Shift with a digit is always the ZX81's own (so a " over the 2 is not typed: Shift+P is "). The ZX81 types whole words: at the start of a line P is PRINT.

| Key | What it does |
|---|---|
| F1 | Reset |
| F2 | Load: the arrows choose (one row a press; held, they repeat after half a second), Enter loads, A shows every file |
| F3 | Shows the settings |
| F4 | Pause. S there saves the screen in `screenshots` |
| F5 | The keyboard's picture over the screen. Esc takes it away |
| F6, F7 | Change the settings; those of F7 restart the machine |
| F8 or F12 | Leave: Enter goes back to MMBasic |
| F9 | Save a snapshot |
| Ctrl+Alt+End | Leave at once |

On a PicoCalc, F6 to F10 are Shift with F1 to F5 (so Shift+F3 leaves), and Ctrl+Alt+Shift+Del is Ctrl+Alt+End.

`LOAD ""` opens the same list as F2. `SAVE "NAME"` writes NAME.p, and **overwrites a file of that name without asking**. The gamepad presses the keys that `config.ini` names.

The serial console types too, and a program can be pasted: each key waits for the ZX81's editor. Ctrl-E is EDIT, Ctrl-F FUNCTION, Ctrl-G GRAPHICS. Ctrl-] leaves, Ctrl-\ prints the text on the screen, Ctrl-T saves what the display shows as `zx81NN.bmp`.

## Settings

`config.ini`, beside the program, has them, with the names picozx81's README lists. `[Default]` is for every program, `[maze.p]` for that one, and a folder of games can have a `config.ini` of its own. FrameSync and FiveSevenSix do nothing here, as the display is the firmware's. Chroma needs Memory = 48 and LowRAM = On.

The ZX81 makes 50 pictures a second and the display shows 60 or 75, so smooth scrolling is slightly uneven.

## What the patch changes in picozx81

- Delete is RUBOUT too. The ROMs are read from files, there is no Pico to restart, and F8 leaves.
- **A fault of picozx81's is mended**: with NTSC on, the ROM was still told 50 Hz except while it loaded a tape, so the picture rolled.
- **And another**: the list of F2 looked at the keys only every 120 ms, and moved each time it found an arrow down, so a tap moved it by none, one or two rows (reported by two of the first testers). It moves once for a press, and repeats after half a second.
- A snapshot that is not 67,312 bytes long is refused. Reading a wrong one crashed the board.
- Messages for each file opened are gone.

## Testing on a PC

`host/run.sh SCRIPT FOLDER [words]`, on Linux or in WSL, runs the real program against `host/host_cmm2.c`, which has the script's commands at its top. The script goes by the clock, not by how often the program looks at the keys. `SAN=-fsanitize=address,undefined` builds it with the checkers.
