# radiotouch.app: the internet radio worked from a touch screen

A fork of radio.app's screens for a PicoMite with a touch screen and no keyboard (Peter, 8 December 2026: "remove
the need for a keyboard by utilising the existing OSK. Create a fork of the app and integrate the OSK into it").
The radio itself is radio.app's: the same stations, podcasts, formats and going back in time, described in
`apps/radio/radio_guide.md`. This note covers what is different.

**State, 8 December 2026:** built, and run on a PicoComputer 3 (HDMI, 640x480) with touches sent from the serial
console (see *Testing it without a finger*): the keyboard, a typed search, playing, keeping, the volume, going back
and the live end all work that way. On that board's USB multi-touch screen Peter tried it by hand and it responds.
An LCD panel's own touch (the WebMiteRP2350USB) is written and compiled, and not yet run.

## What it needs

- The PicoMite firmware with the loader's `touch` service, which came after 8.00.00RC2. On older firmware the
  program says *This firmware cannot read a touch screen: the keys work* and is worked from a keyboard.
- A touch screen: a USB touch screen on a build with USB (the PicoMitePC3, PicoMiteHDMIUSB), or an LCD panel's own
  touch, set up with `OPTION TOUCH` and calibrated with `GUI CALIBRATE` (the WebMiteRP2350USB, with a buffered
  panel). With none it says *No touch screen found: the keys work*; a USB one plugged in later is found. With a
  panel whose touch is set up and not calibrated it says *Touch not calibrated: Quit, then GUI CALIBRATE*, and goes
  on saying it: calibrate at the prompt (the keyboard or the console leaves the program with Q).
- Everything radio.app needs: Wi-Fi, PSRAM, the sound output, and on an HDMI board `OPTION RESOLUTION 640x480`.

It is for the PicoMite only. The Colour Maximite 2's firmware has no touch service.

## Installing and starting it

Put `radiotouch.app` in radio.app's folder, `B:/radio`, beside `cacert.pem`. It keeps radio.app's lists
(`stations.txt` with the volume, `podcasts.txt`) and its downloaded episodes, so the two programs share them.

```
RUN "B:/radio/radiotouch.app"
```

radio.app's options work (`-vol 10`, `-v`, an address to play at once).

## The screen

320 pixels wide, as radio.app's, drawn to the pixel rather than in text rows so that the things a finger touches
are as large as the screen allows. On 320x240, from the top:

| Part | Touch |
|---|---|
| The top line: **Stations**, **Podcasts**, where you are, and the time of day | Stations or Podcasts, to change to it |
| The list, 7 lines | A line, to choose it; the chosen line, to play it (or open the podcast). Draw a finger up or down the list to move it. A mark at the right shows where you are in a long list |
| What is playing: its state and name, its title, its format, the sound in hand and the volume | The volume's bar, or draw a finger along it, to set the volume |
| A line for notices | |
| Two rows of buttons | Each does what one of radio.app's keys does |

The top row of buttons changes with the list on the screen; the bottom row is always the same. A button that would
do nothing now is drawn dim.

| List | Top row |
|---|---|
| Favourite stations | Play, Search, Address, Keep, Drop, Up, Down |
| Stations found | Play, Keep, Search, Close, Up, Down |
| Podcasts followed | Open, Search, Drop, Up, Down |
| Podcasts found | Open, Follow, Search, Close, Up, Down |
| A podcast's episodes | Play, Pause, -30 s, +30 s, Close, Up, Down |

Bottom row: Stop, Vol -, Vol +, Mute, Rewind, Live, Quit. **Rewind** is radio.app's B (back by minutes, or to a time
of day, on a station that keeps what it has sent) and **Live** its L. **Close** is Esc: back from a search's results
or a podcast's episodes. The volume's buttons, Up and Down repeat while they are held.

## The keyboard

Search, Address and Rewind ask for something to be typed. The keyboard then takes the place of what is playing and
the buttons, with what is typed in a line above it, and goes when **Ent** or **Cancel** is touched.

It is the firmware's on-screen keyboard (`OPTION SCREEN KEYBOARD`) built into the program, since a loadable program
cannot reach the firmware's: the same grid of 12 keys by 4 rows and the same pages, with the same characters on the
same keys. For a screen 320 pixels wide (Peter: "optimise the keyboard for the smaller resolution, square outlines
with a single thickness separator"):

- the keys are squares sharing outlines one pixel thick, with no gaps or round corners: 26 x 21 pixels each;
- the bottom row is **123** (the figures and signs; **abc** goes back to the letters), **Cancel**, a space bar
  five keys wide, and the colon, hyphen and full stop, in place of Fn, Ctl, Tab and the arrows;
- the key that is Del on the firmware's keyboard is **Clr**, which clears the line.

**Sh** is a latch for one character. **Bsp** repeats while it is held. A key acts when the finger leaves it, and not
at all if the finger has slid off it. Rewind opens the keyboard on its figures, for a time such as 19:00.

A keyboard on the machine, or a terminal on the serial console, still works everything as in radio.app, and with no
touch screen the keyboard is not drawn.

## How it is built

`python apps/radiotouch/make.py` makes `apps/radiotouch/out/radiotouch.app`. Only the screens are forked:

| File | What it is |
|---|---|
| `ui.c` | The screens, the buttons and the touches (a fork of `apps/radio/ui.c`) |
| `screen.c`, `screen.h` | Drawing to the pixel (a fork of `apps/radio/screen.c`) |
| `osk.c`, `osk.h` | The keyboard |
| `make.py` | Calls `apps/radio/make.py` with these in place of its `ui.c` and `screen.c` |

The radio (`radio.c`, `player.c`, `source.c`, `episode.c`, `library.c`), the decoders and the network are
`apps/radio`'s, so a fix there reaches both programs.

The touch screen is read through the loader's `touch` service (`loader/pmimg.h`, `misc/Loader.c`): the position in
the pixels of the mode the screen is in, and whether it is touched. The program reads it 50 times a second, takes
the screen as untouched after two readings without a touch, and follows one finger.

## Testing it without a finger

The program takes a terminal's mouse report from the serial console as a touch: `ESC [ < 0 ; x ; y M` is a finger
put down at x, y (pixels, from 0), the same with 32 for 0 a finger moved, and `ESC [ < 0 ; x ; y m` the finger
lifted. `tools/taps.py` works the program this way by the names of its buttons and keys, and saves the screen
(Ctrl-P or F12, as radio.app):

```
python apps/radiotouch/tools/taps.py "run:RUN \"B:/radio/radiotouch.app\", \"-v -vol 10\"" "wait:[Stations" btn:Search "type:bbc radio 3" key:Ent wait:found shot view:found line:3 line:3
```

With `-v` each touch is printed on the console (`[touch] down x, y`), a real one or one sent this way.
