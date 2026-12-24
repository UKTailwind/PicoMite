# radiocalc.app: the internet radio for the PicoCalc

`radio.app` with screens of its own for the PicoCalc: its 320 x 320 panel and its keyboard. It plays the same stations
and podcasts, from a folder of its own, `B:/radiocalc`, where it keeps its lists (`stations.txt`, with the volume, and
`podcasts.txt`) and, in `pod`, the episodes it downloads.

It needs the PicoMitePicoCalc firmware, on an RP2350B board with PSRAM and Wi-Fi, with `OPTION WIFI` set. On any other
display it says so and gives only the text menus: `radio.app` is for those.

![Stations found, the player, and the episodes of a podcast](screens/all.png)

## Running it

Copy the `radiocalc` folder of the programs zip to the root of the card. It holds `radiocalc.app` and `cacert.pem`. Then:

```
RUN "B:/radiocalc/radiocalc.app"                                    the lists
RUN "B:/radiocalc/radiocalc.app", "-play BBC Radio 4"               that station playing, the player on the screen
```

**The volume** starts at 100% and is best left there: use the PicoCalc's wheel. The wheel is after the PWM and its
filter, so turning it down loses nothing, where F4 takes steps from the 12 bits the sound has. The radio remembers the
volume you leave it at. MMBasic's `PLAY VOLUME` applies to a program's sound as well: it is 100 after a restart.

To bring the favourites and podcasts you have in `radio.app`, copy its lists across before the first run. `radio.app`'s
volume comes with them, so put it back to 100% with F5:

```
COPY "B:/radio/stations.txt" TO "B:/radiocalc/stations.txt"
COPY "B:/radio/podcasts.txt" TO "B:/radiocalc/podcasts.txt"
```

The second `RUN` can be the program that `OPTION AUTORUN` starts, to make the PicoCalc a radio that plays when it is switched
on. It waits for the Wi-Fi by itself. `-play` takes a favourite of that name first, and then asks the directory.

## The soft keys

The last line of the screen says what F1 to F5, just below it, do now. While Shift is held it says what F6 to F10 do,
which are Shift with F1 to F5. A key drawn dim would do nothing at the moment.

| Key | | Shift | |
|---|---|---|---|
| F1 | Search, for a station or a podcast | F6 | Address: a station's, typed |
| F2 | Keep it as a favourite, or Follow a podcast; Pause and Resume an episode | F7 | Drop a favourite: it asks first |
| F3 | Player, and back to the List | F8 | Rewind: so many minutes back, or to a time |
| F4 | Volume down | F9 | Live: a rewound station's live end again |
| F5 | Volume up | F10 | Stop, and Start again |

## The other keys

| Key | In the lists | In the player |
|---|---|---|
| Up, Down | Move the highlight | The station before or after |
| Shift with Up, Down | A page up or down | |
| Shift with Tab, Del | The top or the end of the list | |
| Left, Right | Stations or Podcasts | 30 seconds back or on |
| Tab | Stations or Podcasts | Back to the lists |
| Enter | Play it, or open the podcast | Back to the lists |
| Esc, Backspace | Back: from what was found, or from the episodes | Back to the lists |

Everywhere: Space pauses an episode and stops or starts a station, M mutes, `,` and `.` go 30 seconds back and on, `[`
and `]` five minutes, Q ends the program and Ctrl-P saves the screen as a picture beside it. The letters of `radio.app`
(S, A, F, D, X, B, L, + and -) all work too, and P is the player.

**The player** (F3) gives the whole screen to what is playing, with a clock to be read from across the room. Up and Down
go through the favourites, or through the stations found if it was opened from those.

**Going back** works with stations that keep what they have sent: the BBC's keep about six hours.

**The screen goes dim** after a minute without a key, and the next key brings it back and acts as well. Only the colours
change: the panel's light stays as `OPTION BACKLIGHT LCD` or the keys set it, because the firmware saves every change of it
in the options.

## What differs from radio.app

- The volume is 100% the first time, not 50%, as the PicoCalc has a wheel for it.
- Accented letters are shown. `radio.app` has question marks in their place.
- Dropping a favourite is asked about, and Del does not do it: it is beside Backspace here.
- Space stops a station and starts it again, where it only paused an episode.

## Building it

```
python apps/radiocalc/make.py
```

`ui.c` and `screen.c` here are the screens. Everything else is `apps/radio`'s, built by that folder's `make.py`, whose
options it takes. `make.py` here makes the characters from Spleen's fonts.

A terminal on the serial console works it too. It cannot see the terminal's Shift, so Ctrl-O there shows F6 to F10 in
the last line, and again F1 to F5.
