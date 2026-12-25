# Play your Amiga games on the Pico Computer 3

There is a new program for the Pico Computer 3: `amiga.app`, a player for your own Amiga 500 game disks, with their sound, a USB mouse, a keyboard and gamepads.

- **Original disks:** it reads .ipf files, which hold a disk as it was sold, copy protection included. It reads .adf files too.
- **The Amiga's own speed:** 50 frames a second, with the Pico Computer 3 at 378 MHz. Of the games played so far only F17 Challenge leaves out some frames, in a race.
- **Changing disks:** F11 lists your disks at any time. Or put disk 2 in a second drive: Lemmings then never asks for it.
- **No gamepad?** The arrow keys and the right Ctrl key can be the joystick.

**Played so far:** Lemmings, Lotus Turbo Challenge 2, Turrican, Superfrog, Bubble Bobble, Arkanoid, Test Drive and F17 Challenge.

**You need** a Pico Computer 3 with the PicoMitePC3 firmware, 8.00.00RC8, and a monitor that accepts 640x480 at 75 Hz. It has not been tried on other boards. You also need a Kickstart 1.3 ROM and disks of your own. They do not come with it, as they are still copyright. Amiga Forever (www.amigaforever.com) is the legal way to get a Kickstart, and has games as well. Dream17 (dream17.abime.net) has Team17's games as .ipf files.

**To install it:**

1. Download `PicoMite_Programs-8.00.00RC8.zip` again from the release, as I have added the program to it today, and copy its `amigaplay` folder to the root of the SD card.
2. Copy your Kickstart into that folder, named `amiga-os-130.rom` (Amiga Forever's name for it) or `kick13.rom`, and your disks with it.
3. Set the speed, once. The board restarts:

```
OPTION RESOLUTION 640,378000
```

Then:

```
DRIVE "B:" : CHDIR "/amigaplay"
RUN "amiga.app"
```

Choose a disk with the arrow keys and press Enter. F12 goes back to MMBasic. To start a game straight away, with its second disk in the second drive:

```
RUN "amiga.app", "lemm1.ipf -df1 lemm2.ipf"
```

The App User Guide has a new chapter on it, in `PicoMite_Supplementary_Manuals-8.00.00RC8.zip`, which I have also updated. The other programs in the zip have not changed.

It is made from pico-amiga by drewpo28, with Karl Stenerud's Musashi 68000, under the GNU GPL version 3. The source is in `apps/amiga` of the PicoMite's repository.

If you try a game that is not in the list, please say here how it went.

https://github.com/UKTailwind/PicoMite/releases/tag/PicoMite-V8.00.00RC8
