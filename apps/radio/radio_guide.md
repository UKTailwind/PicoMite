# radio.app: internet radio and podcasts

A loadable program for the PicoMite (the PicoMitePC3, PicoMitePicoCalc and WebMiteRP2350USB builds) and the Colour
Maximite 2 with its Wi-Fi module. It plays internet radio stations and podcasts through the machine's own sound
output. The design is in `docs/Internet_Radio_Study.md`.

**State, 7 December 2026:** on a Colour Maximite 2 (G2 and G3), a PicoMitePC3 and a PicoMitePicoCalc everything here
works: stations, plain and HLS, over HTTP and HTTPS, the screens, the searches, favourites and podcasts.
`docs/Internet_Radio_Study.md` has the results. On the WebMiteRP2350USB build (new that day: Wi-Fi, USB host and the
loader with an LCD panel, where the screen needs a buffered panel) Peter ran it from a USB keyboard, going back to a
time of day on a BBC station included: its first use from a keyboard on the machine.

**8 December 2026:** the screen is worked by touch as well, with its own on-screen keyboard, so that a board with a
touch screen needs no keyboard: `radio_touch.md` has that side, and what has been run. The firmware needs its `touch`
service for it (the PicoMite's after 8.00.00RC2, the Colour Maximite 2's services 25).

**Sound** goes to the machine's own output: PWM, an SPI DAC or I2S on the PicoMite; the DACs (and a G3's HDMI) on
the CMM2. It does not play through a VS1053.

**To a Bluetooth speaker** (the PicoMitePC3, with firmware newer than V8.00.00RC6 and `OPTION AUDIO BLUETOOTH`) it needs a
USB Bluetooth dongle, with `OPTION RADIO WEB`: the WiFi then has the board's radio chip to itself. A TP-Link UB500 was used
for the tests; BBC Radio 3 at 320 kbit/s played for minutes with nothing lost. Without a dongle the one chip has both to do
and a live station does not play properly. The CMM2 sends nothing to Bluetooth yet.

## What it plays

- **Stations:** MP3 and AAC (AAC-LC and HE-AAC), sent as a plain stream over HTTP or HTTPS, with or without titles, or
  as HLS (the BBC's stations and others). An address may be a `.m3u` or `.pls` playlist that leads to the stream.
- **Podcasts:** MP3 episodes (and AAC in ADTS). An episode is downloaded to the card and played as it arrives.
- **Files:** an MP3 or `.aac` file on the card or on a web server.
- **Not played:** Ogg (Vorbis, Opus), FLAC, HLS in fragmented MP4, encrypted HLS, and anything behind a sign-in.
  HE-AAC v2 stations play in mono with the Helix decoder (see `aac=faad` below).

## Running it

Copy `radio.app` to a folder on the card (and `cacert.pem` beside it, or have curl's in `A:/curl`), join the Wi-Fi
with OPTION WIFI, then:

```
RUN "A:/radio/radio.app"                                        the menus
RUN "A:/radio/radio.app", http://stream.example.com/live.mp3    a station at once (the CMM2)
RUN "B:/radio/radio.app", "http://stream.example.com/live.mp3"  (the PicoMite: the arguments are one string)
RUN "B:/radio/radio.app", "-play BBC Radio 4"                   the menus, and that station playing (both machines)
```

**A station from the start.** `-play` and a station's name opens the menus with it playing. A favourite of that name is
taken first: the same name, or the same but for what is in brackets after it or the words before it, so `BBC Radio 3` is
"BBC Radio 3 (128k)", and `BBC Radio 4` is never "BBC Radio 4 Extra". If no favourite fits, the directory is searched and
the station of that name is played, or else the first it gives, the most listened to. Capitals do not matter, and an
address may be given instead of a name. With no Wi-Fi yet it waits for it, so it can be started by OPTION AUTORUN; a
favourite is the surer choice there, as it does not need the directory. `-vol` may follow: `"-play BBC Radio 4 -vol 30"`.

With no address it shows its screen, worked from the machine's keyboard, from the serial console, or by touching
it (`radio_touch.md`). The screen is the same on every machine, 320 pixels wide with 53 characters to a line:
320x240 on the PicoMitePC3 and the Colour Maximite 2 (their 320x240 modes, so the monitor shows it large), and the
PicoMitePicoCalc's own 320x320, whose list is longer. `docs/radio_screens` has pictures of the keyboard's screen as
it was on 7 December, saved by the program itself, and `screens/` here of the finger's.

After a minute without a key or a touch the screen goes dim (`scr_dim` in `screen.c`: the same picture, its colour map
at three tenths), and the next one brings it back. A key acts as well; a touch on a dim screen does nothing else, as it
may have landed on Stop or Quit. With `-v` the console says when it changes.

- **Stations** lists the favourites. `S` and some words searches the radio-browser directory; Enter plays the line
  chosen; `F` keeps a station found (or the one playing) as a favourite; `A` plays an address typed in; `D` drops a
  favourite.
- **Podcasts** (Tab, or the left and right arrows, changes between the two) lists those followed. Enter shows a
  podcast's newest 100 episodes, and Enter there plays one. `S` searches Apple's podcast directory; `F` follows one
  found; `D` drops one.
- **What is playing** is shown below the list, and goes on playing while the lists are looked through: its state, its
  name, the title the station sends (or how far an episode has got), its format, how much sound is in hand, and
  the volume.

| Key | Does |
|---|---|
| Up, Down, PgUp, PgDn, Home, End | Move in the list |
| Enter | Play the station or episode; open the podcast |
| Tab, Left, Right | Stations or Podcasts |
| Esc | Back from a search's results or a podcast's episodes |
| `S`, `A` | Search; an address to play |
| `F`, `D` | Keep or follow; drop |
| `X` | Stop what is playing |
| `+` `-` `M` | Volume up and down; mute |
| `Space` | Pause (a file or an episode) |
| `,` `.` | Back and on 30 s (an episode) |
| F12, or Ctrl-P | The screen to a file, `shotNN.bmp` beside the app |
| `Q`, or Ctrl-C | End the program |

The volume is kept: it starts as it was left (50 the first time), unless `-vol` gives one.

**Going back.** An HLS station's playlist lists what the station still keeps, and any of it can be played: the BBC's
stations keep about six hours, so a concert can be heard from its start by someone who arrives half way through,
whether or not the radio was on. `B` asks how far back to go (minutes, or a time of day such as 19:00); `,` and
`.` go back and on 30 s, `[` and `]` five minutes, and `L` goes to the live broadcast again. `-back MINUTES` starts
a station that far behind. Most other stations keep under a minute (`tools/hlswindow.py` measures the directory's),
and a plain stream keeps nothing.

**The clock.** A time of day for `B` is read from the machine's clock, and so are the dates in the stations'
certificates. So the radio sets the clock by NTP as it starts, in the hours from UTC that `OPTION TIMEZONE` gives
(`OPTION TIMEZONE 1` for Central European time, for example), through the firmware's `clock_ntp` service. With an
older firmware, which has no such service, the clock is left as it is. If the NTP fails, the console says why and the
radio goes on. If the clock has never been set (a year before 2026) the radio says so as it starts: the searches and
the HTTPS stations then fail on their certificates' dates.
- **PicoMite:** firmware newer than V8.00.00RC2. `OPTION TIMEZONE` is 0, UTC, until it is set, as in RC1 and RC2 (it
  was `OFF` until set for some hours of 8 December 2026: a WebMiteRP2350USB with no RTC then started in 2024 and
  every certificate was refused, so Peter put it back). The clock is left alone with `OPTION TIMEZONE OFF`, or when
  an RTC is configured, which set it at power-up. The PicoMitePicoCalc and the WebMiteRP2350USB also set their clock
  this way as they start.
- **Colour Maximite 2:** firmware newer than 8.00.00RC1. There `OPTION TIMEZONE` is `OFF` until it is set, and the
  clock is left alone while it is: the CMM2 has its battery-backed clock. With a zone set, the clock is set even so,
  as that clock can be wrong. With `OPTION DS3231 ON` the DS3231 is set too.

**The best rate a station has.** An HLS station that offers several rates is played at the highest within `-bw`
(400 kbit/s by default). If the sound then runs dry twice in a minute and a half, the link is too slow for it, and
the next rate down is taken. The BBC's stations are always opened from their list of rates, whichever of them the
directory's entry names, so BBC Radio 3 plays at 320 kbit/s (AAC, 48 kHz stereo) where the link allows.

**When a station drops.** Many stations end a listener's connection after some hours (a day, often), and a network
can fail. The station is then joined again from the address it was chosen by, its playlists, redirects and HLS master
read again, so that an address handed out for one listen (with a token in it) is not asked again. It is tried after
1 s, then 2, 4, 8, 15 and 30 s, and every 30 s from then on, for as long as it takes: *Lost it (why): trying again in
8 s*, then *Joined again*. A station that goes quiet without dropping is treated the same: nothing has come for 10 s
on a transfer the radio has not held back, or no sound for 15 s (a trickle, an HLS playlist that has stopped moving).
While `net_poll` says the Wi-Fi is down it shows *No network*, and the tries wait for it, uncounted. A live HLS
station gone back in (90 s or more behind) goes on from where it was. One that has never played is given up after
eight tries, and an answer of 4xx then ends it at once, as before.

**On a PicoMitePC3, turn Bluetooth off for it** (`OPTION RADIO WEB`). With the chip's Bluetooth half on, the WiFi
brought 20 to 40 KB/s at best on the test board, and nothing for seconds at a time; with it off, a steady flow.

`-text` gives the same as questions and answers at the console, with no screen; it is also what a PC build has.

Options: `-vol 0-100`, `-text`, `-keys` (the keyboard's screen, though there is a touch screen), `-k` (certificates not checked), `-ca FILE`, `-bw BITS` (the highest bit rate taken from an
HLS station that offers several, default 400000), `-v` (a line of figures each second), and for tests `-t SECONDS`,
`-n`, `-f` and `-w OUT.WAV` (see the top of `radio.c`).

## Files it keeps

All in the app's own folder:

| File | Holds |
|---|---|
| `stations.txt` | The favourites, a line each: `name|address`, and the volume as it was left (`volume=50`). It can be edited by hand |
| `podcasts.txt` | The podcasts followed: `name|feed address` |
| `pod/XXXXXXXX.mp3` | An episode downloaded whole |
| `pod/XXXXXXXX.mp3.part` | One not yet whole: the next run takes the download up where it stopped |
| `pod/XXXXXXXX.mp3.pos` | How far an episode had been played, when it was stopped before its end |

Episodes are not deleted by the program: delete them from `pod` when the card fills.

## Building

```
python apps/radio/make.py                 the PicoMite: apps/radio/out/radio.app
python apps/radio/make.py cmm2            the CMM2: apps/radio/out/cmm2/radio.app (CMM2_TREE names its tree)
python apps/radio/make.py host            a PC (Linux or WSL): files only, for testing the player
```

On the PicoMite the program takes 55 KB of the SRAM heap in one block (the decoder's working memory is far quicker
there than in PSRAM), and the firmware's sound needs 8 KB more: a BASIC program that runs it must leave that much
free. `arena=80000` builds it with all of Helix's state in SRAM (HE-AAC then takes 23% of a PC3 for 32%), for a
board whose heap has the room. On a board with the card on SDIO it needs
V8.00.00RC2 or later: before that the card driver could not transfer straight to or from PSRAM.

`aac=faad` builds it with libfaad3 in place of Helix for AAC: HE-AAC v2 then plays in stereo, at more processor time,
and the program as a whole is then under the LGPL. The decoders are fetched by `apps/codecbench/make.py`'s rules, and
libcurl, mbedTLS and zlib are apps/curl's.

`apps/radio/tools/stations.py` plays a list of the directory's stations on a board and reports on each.

## Licences

radio.app's own sources are MIT. It is built with dr_mp3 (public domain or MIT-0), Helix AAC (RPSL) or libfaad3
(LGPL-2.1-or-later), curl (its MIT-style licence), mbedTLS (Apache-2.0) and zlib.
