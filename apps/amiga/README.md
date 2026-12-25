# amiga.app: Amiga 500 disks on the Pico Computer 3

Plays your own Amiga game disks (`.ipf`, or `.adf`) on the PC3: a PAL Amiga 500 with 1 MB, its picture in MODE 5, its sound, a USB
mouse, keyboard and gamepads.

## What you need

- A PC3 at 378 MHz, for speed: `OPTION RESOLUTION 640,378000`
- `amiga.app`
- A Kickstart 1.3 of your own, 256 KB, named `amiga-os-130.rom` (Amiga Forever's name for it) or `kick13.rom`
- Your disks

Put them all in one folder of the SD card, not `B:/amiga` if the Colour Maximite 2's programs are on the card: that folder has its
own `amiga.app`, which a PC3 cannot run.

## Starting

    DRIVE "B:"
    CHDIR "/amigaplay"
    RUN "amiga.app"

lists the disks in the folder: choose one with the arrows and press Enter. Or name the disks, a name with spaces in double quotes:

    RUN "amiga.app", "lemm1.ipf lemm2.ipf"

The first is in the drive; Ctrl-N on the serial console, or the list, changes to the next. Change it only when the game asks: Lemmings,
for one, stops with a striped screen if its disk goes while it is still reading, as it does on an Amiga.

With firmware 8.00.00RC8 or earlier, the firmware's own messages (a USB device plugged in, a file sent by TFTP) are drawn over the game unless
the console is on the serial port alone; later firmware sees to it:

    OPTION CONSOLE SERIAL : RUN "amiga.app" : OPTION CONSOLE BOTH

| Option | |
|---|---|
| `-df1 disk` | a second drive with that disk in it: Lemmings then never asks for its disk 2 |
| `-joy` | without a gamepad: the arrow keys and the right Ctrl are the joystick in port 2. On the serial console the arrows push it, Tab presses fire, and ` holds fire down until it is pressed again |
| `-kick file` | another Kickstart |
| `-nosound` | no sound |
| `-wp` | every disk write-protected (an `.ipf` always is) |
| `-slowdisk` | the disk at a real drive's speed, not four times it |
| `-stats` | the time a frame takes, on the console, each five seconds |

## Keys

| | USB keyboard | Serial console |
|---|---|---|
| List of disks (change disk) | F11 | Ctrl-D |
| Next disk of those named | | Ctrl-N |
| Back to MMBasic | F12 | Ctrl-] |
| Reset the Amiga | Ctrl+Alt+Del | |
| Mouse | the USB mouse | the arrows, Tab left button, ` right button |
| Save the screen as `picture.bmp` | | Ctrl-P |

In the list, Enter puts the disk in the drive as a disk change, `B` starts the Amiga again with it, `2` puts it in the second drive.
A gamepad is the joystick in port 2, a second one the joystick in port 1 (with `-joy`, the first).

What a game writes to an `.adf` is written to the file.

## How it works

`make.py` fetches [pico-amiga](https://github.com/drewpo28/pico-amiga) (drewpo28's Amiga for the RP2350, with Karl Stenerud's Musashi
68000) and applies `patches/`. Four things make it fit the PC3, which cannot run at the 504 MHz pico-amiga asks for:

- `src/lean.c`, in place of its `denise.c`: one screen pixel for each low-resolution pixel (every other one of high resolution), made a
  line at a time straight into the screen, each Amiga colour with its own palette entry. 256 colours at once: more are shown as the
  nearest. So is a new colour for its first two frames, until the display has its entry: drawn at once it would flash in the entry's
  old colour. The picture is centred from top to bottom, and moved sideways if it is cut off at one side and has nothing in the columns
  that hides at the other (Arkanoid).
- `patches/0008`: when a game waits for the next frame in a loop that only reads memory, the passes are counted, not run. The 68000 is
  left exactly where it would have been, cycle for cycle.
- `patches/0009`: the 68000's registers, main loop and memory map, and the 303 instruction handlers that games use most
  (`src/hot68k.txt`), are in the SRAM, with a small table of the opcodes run lately. So is what runs on every line (`src/fast.h`): two
  such routines on the same part of the PSRAM's cache cost up to 2.5 ms a frame. The program takes 77 KB of the SRAM heap, its stack
  included.
- A frame that comes late is not drawn, two in a row at most; the game and its sound keep their speed.

`patches/0010` is for the picture, not the speed: the copper writes a register as the second word of its instruction comes, and waits
while the bitplanes take its turns, as a real one does. F17 Challenge's sky was 12 pixels to the left of its road without it.

`test/compare.sh` checks the first and the last on a PC: it runs a disk with pico-amiga's picture code and `lean.c` side by side and compares
every pixel of every frame. With `LEAN_SETTLE=2`, as the player sets it, the frames with a new colour differ, and none may flash.

## Licence

GPL-3.0, as pico-amiga is; Musashi has its own. The source must go with any copy given out. No Kickstart or disk comes with it.
