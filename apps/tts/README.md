# Text to speech for the PicoMite: PLAY TTS and tts.app

The PicoMite speaks, in six languages, with SVOX PicoTTS: the voices Android had until 2013. Everything is done on the board. It needs an RP2350 PicoMite with PSRAM, `OPTION AUDIO`, and the voices' files on the SD card.

There are two ways to use it. `PLAY TTS` is a command of the firmware's, which speaks while the BASIC program goes on; it loads `tts.mod`. `tts.app` is a program of its own, for what you type, for WAV files, and for a firmware without the command.

## PLAY TTS

```basic
PLAY TTS "Hello from the PicoMite."          ' returns at once
PLAY TTS "And this follows it.", Done        ' waits its turn; SUB Done is called when it has been said
PLAY TTS text%()                             ' a LONGSTRING
PLAY TTS FILE "B:/story.txt"                 ' a text file, in UTF-8 or Windows-1252
PLAY TTS VOICE "de", 120, 90                 ' for the texts that follow: voice, speed, pitch
PLAY TTS CLOSE                               ' it stops, and its memory is given back
```

The voices are `gb` (at first), `us`, `de`, `fr`, `es` and `it`. The speed (20 to 500) and the pitch (50 to 200) are in per cent, 100 if not given; `""` as the voice keeps the one there is. A text already waiting keeps the voice it was given with.

`PLAY STOP`, `PLAY PAUSE`, `PLAY RESUME` and `PLAY VOLUME` work as for a WAV file, and `MM.INFO(SOUND)` is `TTS` until the last word has been heard. As with a WAV file, the speech ends with the program: wait for it with `DO WHILE MM.INFO(SOUND) = "TTS" : LOOP`. Only one sound plays at a time. `PLAY STOP` calls the interrupt of the text being said, and forgets those waiting.

Each text's interrupt comes when its own last sample has been played, so with several waiting the first comes while the next is being said. To know when everything has been said, give the interrupt with the last one.

`tts.mod` and the voices are looked for in `A:/tts`, then in `B:/tts`, by the first `PLAY TTS`, and stay in memory until `PLAY TTS CLOSE`, `RUN` or `NEW`. The builds that run loadable programs have the command; a VS1053 cannot play it.

What it costs, measured on a PC3 at 378 MHz:

| | |
|---|---|
| The first `PLAY TTS` | 0.5 s, for the module and the voice; the later ones a few ms |
| BASIC's speed while it speaks | about 70% over a few sentences, about 50% for a short text by itself |
| The longest hold-up | 5 ms; a `SETTICK` of 20 ms was at most 3 ms late |
| Another voice | its files are read when its turn comes, which holds BASIC up for about 0.2 s |
| Memory | 3.4 MB of the heap, 84 KB of it in the SRAM |

- A long sentence is read whole before its first sound, so it can start a second or more after the command. One that follows a very short sentence can come up to half a second late.
- With less than about 90 KB of the SRAM heap free, the module's fast part goes to the PSRAM. It still speaks, but BASIC runs at about 20% and the pauses between sentences are longer. With less than about 30 KB free it says "Not enough memory".
- `SQL OPEN` with its usual pool of 2 MB does not fit beside it. `SQL OPEN file$, 1024` does.

## tts.app

```
RUN "B:/tts/tts.app", "Hello, this is the PicoMite."
RUN "B:/tts/tts.app", "-l de -s 120 Guten Tag."
RUN "B:/tts/tts.app", "-f B:/story.txt"
RUN "B:/tts/tts.app", "-w B:/hello.wav Hello."
RUN "B:/tts/tts.app"
```

The last one says what you then type, a line at a time: `/help` lists its commands, and Esc stops the speech, or ends the program when there is none. Ctrl-C ends it at any time.

A BASIC program can use it as a statement: it goes on with the next one when the speech is over. BASIC's strings end at 255 characters, so a longer text goes in a file.

| Option | |
|---|---|
| `-l VOICE` | `gb` (if not given), `us`, `de`, `fr`, `es` or `it`; `en-GB` and the like will do too |
| `-s SPEED` | 20 to 500, 100 is the voice's own |
| `-p PITCH` | 50 to 200 |
| `-v VOLUME` | 0 to 400. 100 is as loud as the voice goes with hardly a clipped sample |
| `-f FILE` | says a text file, in UTF-8 or Windows-1252 |
| `-w FILE` | writes a WAV file (16 kHz, 16 bits, mono) and plays nothing |
| `-stats` | prints the times |
| `--` | the text follows, for one that starts with `-` |

## In the text

A full stop, a question mark or an exclamation mark ends a sentence, and so does an empty line; a line's end by itself is a space. Numbers, times, dates, sums of money and many abbreviations are read as such.

Tags change how what follows is said, up to the closing tag:

| Tag | |
|---|---|
| `<speed level="150">`, `</speed>` | also `<pitch>` and `<volume>`. This is the engine's own volume, not `-v` |
| `<break time="500ms"/>` | a pause, up to 4 s |
| `<spell>PSRAM</spell>` | letter by letter |
| `<p>`, `</p>`, `<s>`, `</s>` | a paragraph, a sentence |

In a BASIC string, write a tag's quotes as `'`: `<break time='500ms'/>`.

## Accented letters

MMBasic does not keep a letter such as `ü` in a program's text, nor take it at the prompt. These give the same speech:

- a text file, in UTF-8 or Windows-1252
- `CHR$(252)` in a string, by the letter's number in Windows-1252
- with `OPTION ESCAPE`, `\252` or `\&FC` in a string

What is typed into `tts.app` can have them: a terminal's, or those of the German layout of a USB keyboard. The firmware's French layout has no `à` and its Spanish one no `ñ`: use a terminal or a file.

## Installing

`python apps/tts/make.py` fetches the engine and the voices once (8 MB, checked by SHA-256), builds `out/tts.app` and `out/mod/tts.mod`, and puts them with the voices and the licence in `out/tts/`. Copy `out/tts/tts/` to the card as `B:/tts`: the program looks for the voices beside it, and `PLAY TTS` for the module and the voices in `A:/tts` or `B:/tts`. Each voice is two files, and those of the voices you do not want can be left out.

## Speed and memory

PC3 at 378 MHz: a voice loads in 0.15 to 0.25 s. Speech is made in about a fifth of the time it takes to say. It is heard 0.1 to 0.3 s after a short sentence is given, and about a second after a long one, as the engine reads the whole sentence first.

It takes about 3 MB of PSRAM, and of the SRAM heap about 88 KB: 72 KB for the code and data that must be fast, 8 KB of stack, and 8 KB for the sound. It has been tried on the PC3 and the PicoCalc. A slower processor has some margin.

## How it is made

| File | |
|---|---|
| `tts.c` | `tts.app`'s side of the board: options, sound, files, keys |
| `tts_mod.c` | `tts.mod`: the texts waiting, made into sound a little at a time. `loader/ttsmod.h` has its functions, `misc/TTS.c` the command |
| `speech.c` | the engine's side: voices, text, and going on after a sentence the engine gives up on |
| `resample.c` | the engine's 16 kHz to the output's rate |
| `hot.c` | the arrays of the engine's last stage, in the SRAM |
| `port/endian.h` | the one header the compiler's library lacks |
| `patches/` | faults of the engine's, and a long step of its work cut into short ones, each explained in its file |
| `test/` | `make.py test`, on Linux or on Windows with WSL, in about a minute; `playtts.bas`, for a board |

The patches matter: as published, the engine crashes on `<spell>`, writes past an array for a very long word, varies its pauses with what the memory held before, and lets `<genfile>` in a text write over any file.

`make.py test` checks the resampler, the module's queue with a simulated board, a sentence in each voice against known sums (which the board gives too), and random texts under the address sanitizer. A few of those, never seen in ordinary prose, stop the engine: it is started again at the next word, and the program says how many passages were left out.

## Licence

PicoTTS and its voices: Copyright (C) 2008-2009 SVOX AG, Apache License 2.0, from [ihuguet/picotts](https://github.com/ihuguet/picotts). Its NOTICE goes with the program. The rest is under the MIT License.
