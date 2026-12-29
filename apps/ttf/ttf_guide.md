# TrueType fonts

*PicoMite firmware that runs loadable programs (PC3, HDMI with USB, HDMI with USB and Wi-Fi, PicoCalc, Web with USB on the RP2350), on a board with PSRAM*

MMBasic can write with TrueType fonts, the .ttf files that a PC uses: any size from 6 to 250 pixels, with smooth edges, in any colour and over any picture. LOAD FONT, TEXT, FONT and PRINT do it; there are no new commands to learn but FONT CLOSE.

    LOAD FONT "DejaVuSans"
    TEXT 160, 100, "Hello", "CM", 8, 60, RGB(yellow), -1

## What it needs

The folder `ttf` of the programs zip, copied to the SD card as `B:/ttf` (or to `A:/ttf`, where the module is looked for first). It holds the module `ttf.mod`, which draws the letters, and four free fonts:

| File | What it is |
|---|---|
| `DejaVuSans.ttf` | Plain letters, each of its own width |
| `DejaVuSans-Bold.ttf` | The same, bold |
| `DejaVuSerif.ttf` | Letters with serifs, each of its own width |
| `DejaVuSansMono.ttf` | Letters all of one width |

Other .ttf files can be put there too, if their licence lets you. OpenType fonts whose files end in .otf cannot be used.

`RUN "B:/ttf/ttfdemo.bas"` shows what can be done. A key goes on to the next page, and so do 10 seconds. On HDMI it uses MODE 4, and `RUN "B:/ttf/ttfdemo.bas", "3"` shows it in MODE 3, 640x480 in 16 colours (2 and 5 can be given too).

## Loading a font

    LOAD FONT file$ [, [#]font [, size [, smooth]]]

- `file$`: a name with no folder is looked for in the current folder, then in `A:/ttf`, then in `B:/ttf`. The `.ttf` can be left out.
- `font`: its number, 2 to 5 or 8 to 16. It is 8 if none is given. A built-in font with that number comes back when the TrueType one is closed.
- `size`: the height of its lines in pixels, 6 to 250. It is 20 if none is given.
- `smooth`: 1 (the default) for smooth edges, 0 for sharp ones.

A font file in MMBasic's own form (.fnt) still loads into font 8 with `LOAD FONT file$`, in place of the one loaded there before.

A font that cannot be loaded leaves the one that had its number. A TrueType font stays loaded until FONT CLOSE, the next RUN, CHAIN or NEW, or EDIT or FILES at the prompt. That is the same for one loaded in a program and one loaded at the command prompt.

**Fixed or proportional letters.** There is no setting for this: it is how the font is made. Load `DejaVuSansMono` for letters that are all of one width, or one of the others for letters that each have their own.

## Writing with it

    TEXT x, y, text$ [, align$] [, font] [, size] [, colour] [, background]
    FONT [#]font [, size]

- `font` can be the font's name in quotes in place of its number: `TEXT 160, 20, t$, "CT", "DejaVuSerif", 48`. If the font is not loaded yet, this loads it, as the first free number from 10 to 16.
- `size` from 1 to 5 multiplies the size that the font was loaded with, and 6 to 250 is the height in pixels. Left out, it is the size it was loaded with (in TEXT, the size that FONT gave if it is the current font).
- `background` of -1 draws only the letters, over what is on the screen, their edges mixed with it. (A panel that cannot be read back gets a black background, as with the built-in fonts.)
- The alignments and turns of TEXT (`"CM"`, `"LTU"` and so on) work as they do with the built-in fonts.

After FONT, PRINT writes with the font too, and so do the GUI controls that are made after it:

- A comma goes to the next stop. The stops are eight widths of "0" apart, so columns line up.
- TAB(n) and spaces do not make columns with a proportional font, as they count characters. Use commas, PRINT @ or DejaVuSansMono.
- A line that is too long goes on to the next one, before the character that does not fit.
- FILES in a program goes back to font 1, as it does from a built-in font. The TrueType font is still loaded.
- What is typed to INPUT and LINE INPUT appears in the prompt's font.

FONT at the command prompt takes built-in fonts only. TEXT works there with any.

## How wide is it?

    MM.INFO(TEXT WIDTH text$ [, font [, size]])
    MM.INFO(TEXT FIT text$, pixels [, font [, size]])

The first is the width of the text in pixels. The second is how many of its characters go into that many pixels, up to the end of a word if there is one. They work with the built-in fonts too. This sets a paragraph:

    DO WHILE t$ <> ""
      n = MM.INFO(TEXT FIT t$, 300, 8, 24)
      TEXT 20, y, LEFT$(t$, n), "LT", 8, 24, RGB(white), -1
      t$ = MID$(t$, n + 1)
      y = y + 24
    LOOP

## Accents and other letters

MMBasic keeps only the plain characters of a program's own text, so é or ° between quotes in a program does not arrive as it was typed. Give its number instead, with CHR$ or, after OPTION ESCAPE, with a backslash and three figures:

    TEXT 10, 10, "21.5" + CHR$(176) + "C", "LT", 8
    OPTION ESCAPE
    TEXT 10, 50, "21.5\176C, 4.50 \128, caf\233", "LT", 8

| | | | | | |
|---|---|---|---|---|---|
| ° 176 | € 128 | £ 163 | © 169 | ± 177 | µ 181 |
| é 233 | è 232 | ê 234 | à 224 | ç 231 | ñ 241 |
| ä 228 | ö 246 | ü 252 | ß 223 | å 229 | ø 248 |
| ½ 189 | ² 178 | × 215 | ÷ 247 | – 150 | • 149 |

These are the numbers of Windows-1252. Text that a program reads from a file or gets from the network may be in UTF-8 too: a string whose bytes are all valid UTF-8 is shown as that, with every letter that the font has.

## If something is wrong

- */ttf/ttf.mod is not on A: or B:*: the `ttf` folder of the programs zip is not on either drive.
- *TrueType fonts need PSRAM*: the board has none, or it is not enabled (OPTION PSRAM PIN).
- *That font number is the prompt's*: it is the font of the command prompt. Give the TrueType font another number.

## Closing a font

    FONT CLOSE [#]font | name$ | ALL

This gives its memory back.

## Memory

All of it is in the PSRAM: none of the memory inside the chip, which fast programs need, is used. A font takes the size of its file (340 to 760 KB for the four here), and the same file loaded under two numbers takes it once. The module takes about 400 KB with the memory that it works in.

LOAD CONTEXT closes the fonts if any has been loaded or closed since the SAVE CONTEXT.

## Colours

The more colours a mode has, the smoother the edges. On HDMI they are sharp in MODE 1 (two colours) and MODEs 2 and 3 (16 colours), a little smooth in MODE 5 (256) and smooth in MODE 4 (32768). A panel shows them as smooth as its own colours let it.

In a layer (FRAMEBUFFER LAYER) the edges of the letters are not mixed with the colour that is clear.

## Speed

The time to write a line of 30 letters, 16 pixels high, in milliseconds (a PC3 at 315 MHz with 640x480 HDMI, and a PicoCalc at 436 MHz):

| Screen | TrueType, on a colour | Over a picture (-1) | Built-in font 4 |
|---|---|---|---|
| MODE 1 | 1.2 | 0.6 | 0.9 |
| MODEs 2 and 3 | 1.2 | 0.6 | 0.9 |
| MODE 4 | 0.7 | 0.7 | 0.8 |
| MODE 5 | 0.6 | 0.7 | 0.8 |
| PicoCalc | 2.0 | 1.9 | 0.3 |

The first use of each letter at a size takes longer. Letters over 64 pixels high are drawn afresh each time.

## Thanks

The letters are drawn by FreeType 2.15.0 (www.freetype.org), under the FreeType License. The DejaVu fonts are by the DejaVu Fonts team, from Bitstream Vera, and are free to use and pass on. Their licences are in the folder `ttf`.
