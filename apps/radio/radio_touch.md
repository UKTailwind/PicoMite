# radio.app worked from a touch screen

radio.app is worked from a keyboard, from a terminal on the serial console, or by touching its screen (Peter,
8 December 2026: "remove the need for a keyboard by utilising the existing OSK"). This note covers the touch side;
`radio_guide.md` has the rest. For a day this was a fork, radiotouch.app, with only the screens forked; Peter then
chose to "replace the original with this", so it is radio.app's own screens now, on both machines.

**State, 8 December 2026:**
- As the fork it was run on a PicoComputer 3 (HDMI, a USB multi-touch screen) and on a WebMiteRP2350USB
  (ILI9341BUFF, resistive touch on the system SPI), by touches sent from the serial console (see *Testing it without
  a finger*) and by Peter's hand on both: a typed search, playing, keeping, the volume, going back and the live end.
- As radio.app's own screens (the same code, with the keyboard's layout added for when there is no touch screen) it
  is built for both machines and run on a Colour Maximite 2 G3 with touches sent from the console. Not yet run: the
  PicoMite's build on a board, and a finger on the Colour Maximite 2's USB touch screen.

## What it needs

- Firmware with the loader's `touch` service: the PicoMite's after 8.00.00RC2 (`loader/pmimg.h`), the Colour Maximite
  2's services version 25 (`Inc/cmm2img.h`). Older firmware has none, and the screen is then the keyboard's.
- A touch screen: a USB touch screen (the PicoMitePC3, the PicoMiteHDMIUSB, the Colour Maximite 2), or on the PicoMite
  an LCD panel's own touch, set up with `OPTION TOUCH` and calibrated with `GUI CALIBRATE` (the WebMiteRP2350USB, with
  a buffered panel). A USB one plugged in later is found. A panel that is set up and not calibrated gets *Touch not
  calibrated: Quit, then GUI CALIBRATE*, which stays on the screen.

`-keys` gives the keyboard's screen even though there is a touch screen.

## The two screens

The screen is 320 pixels wide and drawn to the pixel (`screen.c`), so that the things a finger touches are as large
as the screen allows. `layout()` in `ui.c` chooses between two sets of heights:

| | For a keyboard | For a finger |
|---|---|---|
| The top line | 12 pixels | 18 |
| A line of the list | 12: 11 lines on 320x240, 18 on 320x320 | 16: 7 lines on 320x240 |
| What is playing | 4 lines of text | the same |
| The line for notices | 12 | 13 |
| The foot | two lines saying what the keys do | two rows of buttons, 21 pixels each |
| Typing | in the line for notices | on the keyboard on the screen |

The keyboard's screen is what radio.app had before, to within a few pixels. The time of day is at the right of the
top line on both (--:-- while the clock is not set).

## Touching it

| Part | Touch |
|---|---|
| Stations, Podcasts in the top line | Changes to it |
| The list | A line, to choose it; the chosen line, to play it (or open the podcast). Draw a finger up or down the list to move it. A mark at the right shows where you are in a long list |
| The volume's bar | Sets the volume there; a finger drawn along it follows |
| The buttons | Each does what one of the keys does |

The top row of buttons changes with the list on the screen; the bottom row is always the same. A button that would
do nothing now is drawn dim.

| List | Top row |
|---|---|
| Favourite stations | Play, Search, Address, Keep, Drop, Up, Down |
| Stations found | Play, Keep, Search, Close, Up, Down |
| Podcasts followed | Open, Search, Drop, Up, Down |
| Podcasts found | Open, Follow, Search, Close, Up, Down |
| A podcast's episodes | Play, Pause, -30 s, +30 s, Close, Up, Down |

Bottom row: Stop, Vol -, Vol +, Mute, Rewind, Live, Quit. **Rewind** is the B key (back by minutes, or to a time of
day, on a station that keeps what it has sent) and **Live** the L key. **Close** is Esc. The volume's buttons, Up and
Down repeat while they are held.

## The keyboard

The Search, Address and Rewind buttons ask for something to be typed. The keyboard then takes the place of what is
playing and the buttons, with what is typed in a line above it, and goes when **Ent** or **Cancel** is touched.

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

The keyboard is for a finger: when what is to be typed was asked for with a key (S, A or B on a real keyboard), it
stays away and the typing is in the line for notices (Peter: "If I enter search with the physical keyboard then can
we not pop the OSK?"). Touching the screen while typing brings it up, with what has been typed kept.

## How it is made

| File | What it is |
|---|---|
| `ui.c` | The screens, the keys, the buttons and the touches |
| `screen.c`, `screen.h` | Drawing to the pixel: boxes, text, labels, bars, the screen saved as a picture |
| `osk.c`, `osk.h` | The keyboard |

The touch screen is read through the loader's `touch` service: the position in the pixels of the mode the screen is
in, and whether it is touched. The program reads it 50 times a second, takes the screen as untouched after two
readings without a touch, and follows one finger.

## Testing it without a finger

The program takes a terminal's mouse report from the serial console as a touch: `ESC [ < 0 ; x ; y M` is a finger
put down at x, y (pixels, from 0), the same with 32 for 0 a finger moved, and `ESC [ < 0 ; x ; y m` the finger
lifted. The first such report only changes the screen to the finger's, if it was the keyboard's. `tools/taps.py`
works the program this way by the names of its buttons and keys, for a screen 320 x 240, and saves the screen
(Ctrl-P or F12):

```
python apps/radio/tools/taps.py "run:RUN \"B:/radio/radio.app\", \"-v -vol 10\"" "wait:[Stations" btn:Search "type:bbc radio 3" key:Ent wait:found shot view:found line:3 line:3
```

Its console is codecbench's `pm.py` (`PM_PORT`), which reaches a Colour Maximite 2 as well when that is at 115200.
With `-v` each touch is printed on the console (`[touch] down x, y`), a real one or one sent this way.
`screens/` has pictures of the finger's screens from a board.
