# The MMBasic `help.txt` file format

MMBasic's `HELP` command reads its text from a plain file called `help.txt`.
A reference file is supplied with the firmware, but you can edit
it or write your own — for a library you maintain, for your own notes, or in
another language.

This page is the complete format. It is short, because the reader in the
firmware is short, but a few of the rules are unforgiving: break them and a
topic simply never appears.

## Installing the file

`HELP` looks for `B:/PicoMite/help.txt` on the configured SD card first.
If the card or file is missing, it uses `A:/help.txt` in internal flash.
It searches only the first file it finds, even if a topic is missing.

Check the free space with the target drive selected.

```basic
PRINT MM.INFO(DISK SIZE), MM.INFO$(FREE SPACE)
```

On `A:`, LittleFS is case sensitive, so `HELP.TXT` will not be found.
If you have edited `A:/help.txt`, back it up before running `COPY`.

```basic
' Install on A: from the root of the SD card
COPY "B:/help.txt" TO "A:/help.txt"
```

You can also use `XMODEM RECEIVE "A:/help.txt"` over a serial link or send
the file from a PC with TFTP on a WiFi build with TFTP enabled.

Three files are supplied, all with the same topics. Copy whichever one fits
and rename it to `help.txt` on the drive:

| File | Approx. size | What each topic gives you |
|---|---|---|
| [`help.txt`](help.txt) | 640 KiB | the full description from the manual |
| [`helpmin.txt`](helpmin.txt) | 280 KiB | the syntax and a one or two sentence summary |
| [`helptiny.txt`](helptiny.txt) | 110 KiB | the syntax only |

`helptiny.txt` is the one to use if you mostly want reminding of an argument
order and have the manual to hand for everything else.

## Using HELP

`HELP` shows the search syntax. `HELP HELP` lists the indexes.

```basic
HELP PRINT
HELP MATH FFT
HELP MM.INFO(OPTION)
```

Quotes are not needed: everything after `HELP ` on the line is taken as the
name, spaces included.

The name must match a topic **exactly** — so the wildcards are how you explore:

| You type | You get |
|---|---|
| `HELP MATH*` | every topic whose name begins with MATH |
| `HELP *SPRITE*` | every topic with SPRITE anywhere in the name |
| `HELP ???` | every three-character name |
| `HELP OPTION ?????` | OPTION plus any five-character word |

`*` stands for any number of characters, `?` for exactly one. Case does not
matter. If nothing matches, nothing at all is printed — try a wildcard.

## The file format

A topic is a header line starting with `~`, followed by its text. The text runs
until the next `~`:

```
~PIXEL
PIXEL x, y [,c]

Draws a single pixel on the display at the coordinates x, y using the
colour c.  If c is not specified the current foreground colour is used.
See also: PIXEL(), LINE, BOX
```

The header is the topic **name** and nothing else — `~PIXEL`, not
`~PIXEL x, y [,c]`. The match is against the whole header, so a header that
carries the argument list can only be found by someone who types the argument
list too. Put the syntax on the first line of the body instead, where it is
printed but not matched.

Everything else is free text and is printed as written, except that each line
is re-wrapped to the width of your console or display, breaking at spaces. A
line laid out as a table will therefore re-wrap on a narrow screen; that is
normal and the reference file accepts it.

### Rules

1. **CRLF line endings.** Save as "Windows (CRLF)" in your editor.
2. **Keep lines under 250 characters.** The reader has a fixed 256-byte line
   buffer. Long paragraphs are fine — just break them across lines and let the
   firmware re-wrap them.
3. **7-bit ASCII only.** The console strips the top bit, so curly quotes,
   en-dashes and accented characters will not survive. Use `'`, `"` and `-`.
4. **No trailing spaces on a `~` line.** `~PIXEL ` is a different name from
   `~PIXEL` and nobody will ever type it.
5. **A body line must not start with `~`.** It would be taken as the start of
   the next topic and the rest of your text would be lost. Indent it by one
   space if you need a leading tilde.
6. **One header per topic.** Two `~` lines in a row do not make an alias: if the
   first one matches, the body stops immediately at the second. To make a second
   name work, give it its own short topic pointing at the first:

   ```
   ~COLOR
   COLOR is the American spelling.

   Described under:  HELP COLOUR
   ```

### Naming topics

Name a topic after the family it belongs to, most general word first — `MATH`,
`MATH FFT`, `MATH FFT INVERSE`. That way `HELP MATH` finds the overview and
`HELP MATH*` lists the whole family. Names that begin with the argument, or
that read as a sentence, are effectively unreachable.

Long entries pause with `PRESS ANY KEY`, so a topic of one or two screens reads
best. Anything longer belongs in the User Manual, which the topic can point at.

## Regenerating the supplied file

The reference file is generated from the User Manual and from the supplementary
manuals (SPRITE, TILEMAP, RAY, FRAME, STEPPER, STRUCT, DRAW3D and the GUI
controls, whose entries the User Manual delegates to a separate PDF), so that
they cannot drift apart:

```
python tools/gen_help.py            # docs/help.txt      - full text
python tools/gen_help.py --short    # docs/helpmin.txt   - syntax + summary
python tools/gen_help.py --tiny     # docs/helptiny.txt  - syntax only
python tools/help_lint.py docs/help.txt
```

`tools/help_lint.py` applies every rule above using a transcription of the
firmware's own reader, so if it passes, the firmware will read the file the way
you expect. It will also show you what a search would print, without a board:

```
python tools/help_lint.py docs/help.txt --lookup "MATH*"
```
