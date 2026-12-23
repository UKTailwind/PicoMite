# The MMBasic `help.txt` file format

MMBasic's `HELP` command reads its text from a plain file called `help.txt`.
A reference file is supplied with the firmware, but you can edit
it or write your own — for a library you maintain, for your own notes, or in
another language.

This page is the complete format. It is short, because the reader in the
firmware is short, but a few of the rules are unforgiving: break them and a
topic simply never appears.

## Installing the file

With an SD card configured, `HELP` looks for `B:/PicoMite/help.txt` first,
regardless of the current drive or folder. If the card or file is missing,
or no card is configured, it looks for `A:/help.txt` in internal flash.
It searches only the file it finds first, even if a topic is missing.

To use the SD card, create the `PicoMite` folder at its root and put the
file there as `help.txt`. A file at `B:/help.txt` is ignored.

To use internal flash, keep the name in lower case. LittleFS is case
sensitive. Check the free space on the target drive and back up any
existing help file before replacing it.

```basic
PRINT MM.INFO(DISK SIZE), MM.INFO$(FREE SPACE)
```

If you have the file at the root of the SD card, you can copy it to
internal flash with `COPY "B:/help.txt" TO "A:/help.txt"`. You can also
send it over the serial link with `XMODEM RECEIVE "A:/help.txt"` or use
TFTP on a WiFi build with TFTP enabled.

Choose the version that fits the space available on the target drive.
All three cover the same topics. Rename the file you install to `help.txt`.

| File | Contents |
|---|---|
| [`help.txt`](help.txt) | Full descriptions |
| [`helpmin.txt`](helpmin.txt) | Syntax and a short summary |
| [`helptiny.txt`](helptiny.txt) | Syntax only |

## Using HELP

With the file installed, type `HELP` for the search syntax or `HELP HELP`
for examples and a list of indexes.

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

1. **CRLF line endings.** Save as "Windows (CRLF)" for compatibility with
   older firmware and the supplied tools. The current reader scans forward
   on both drives.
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
