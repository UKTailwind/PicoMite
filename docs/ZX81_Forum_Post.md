# A ZX81 for the CMM2 and the PicoMite: testers wanted

Here is a Sinclair ZX81 emulator for the Colour Maximite 2 and the PicoMite, for you to try. It is a ZX80 too. It is a port of picozx81, Ian Jordan's emulator for the Raspberry Pi Pico.

It has 1 to 48 KB of memory, high resolution graphics, ZonX and QuickSilva sound, Chroma colour, gamepads, and `LOAD` and `SAVE` to the SD card.

**This is a test version.** It runs at the ZX81's full speed on a Pico Computer 3 and on a PicoCalc, with time to spare. The CMM2 version has only been run in a simulation on a PC so far, so yours may be the first real CMM2 it meets. Save your work first.

**You need**

- **CMM2:** firmware 8.00.00RC7 and a USB keyboard.
- **PicoMite:** firmware 8.00.00RC9 and a board with PSRAM and HDMI, set to `OPTION RESOLUTION 640x480`, and a USB keyboard. The Pico Computer 3 is the only HDMI board tried, so I would like to hear about others.
- **PicoCalc:** firmware 8.00.00RC9 and a processor module with PSRAM. It uses the PicoCalc's own screen and keys.

**To install it**

1. Unzip `ZX81_Emulator_Test.zip`. Copy the `zx81` folder inside `CMM2` to the root of A: on a CMM2, or the one inside `PicoMite` to the root of B: on a PicoMite or a PicoCalc. The two are not the same, and the wrong one is refused.
2. Add the ZX81's ROM, which is still copyright and so is not in the zip. On a PC, open the address below and save the page in the `zx81` folder as `zx81rom.h`. The emulator reads it as it is. You download it at your own risk.
3. Copy your programs to the same folder: .p, .81 or .p81 files, or .o and .80 for the ZX80. www.zx81stuff.org.uk has a large collection of ZX81 tapes.

```
https://raw.githubusercontent.com/ikjordan/picozx81/main/src/zx81rom.h
```

For the ZX80, save `zx80rom.h` from the same place as well.

**To start it** on a PicoMite or a PicoCalc (on a CMM2 it is A: in place of B:):

```
RUN "B:/zx81/zx81.app"
```

To load and run a program straight away, or to be a ZX80:

```
RUN "B:/zx81/zx81.app", "maze.p"
RUN "B:/zx81/zx81.app", "-zx80"
```

**If you have never used a ZX81,** it types whole words. While the cursor is a K, P is `PRINT`, G is `GOTO` and R is `RUN`. F5 shows them all on the ZX81's keyboard. For this program, type 10, P, "HELLO" and Enter, then 20, G, 10 and Enter. Then R and Enter runs it, until the screen is full:

```
10 PRINT "HELLO"
20 GOTO 10
```

**The keys**

- **F1** resets it
- **F2** lists your programs: choose with the arrows and press Enter
- **F4** pauses it
- **F5** shows the ZX81's keyboard, and Esc puts it away
- **F6 and F7** change the settings, such as the sound and the memory
- **F8** and then Enter goes back to MMBasic
- **F9** saves a snapshot, which F2 loads

On a PicoCalc, F6 to F9 are Shift with F1 to F4, so Shift+F3 is the one that leaves.

`README.txt` in the zip has the rest.

**Please tell me**

- Your computer and its firmware, and whether the emulator starts and leaves cleanly.
- Whether the picture is steady and in the right place.
- How it sounds. The sound has been measured but not listened to.
- Whether your keyboard and gamepad work. They have only been simulated.
- Which games you tried, and any that do not work.

The source is in the zip, under the GNU GPL version 2 or later.
