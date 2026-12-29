# LOAD FONT on the PicoMite: text for the manual and the release notes

For the release after 8.00.00RC9. The manual is the .docx, and the help files are made from it (`tools/gen_help.py`), so this
text waits here until the manual is next changed. The code is `LoadFont` in `misc/FileIO.c`, and `LoadedFontSet` and
`LoadedFontFree` in `graphics/Draw.c`. It is in every build but the RP2040 MIN, where it needs 880 bytes and 788 were free.

## Release notes

- **LOAD FONT file$** loads a font from a file and makes it font 8, as on the Colour Maximite 2, and reads the same files. A
  program can use many fonts this way, one at a time, without keeping them in program memory. (Not in the RP2040 MIN build.)

## Commands: a new row, after LOAD DATA

**LOAD FONT file$**

NOT PICOMITEMIN

Loads the font in 'file$' and makes it font 8, in place of the built-in font 8 (or the program's own) and of any font loaded
before. If an extension is not specified ".fnt" will be added to the file name.

The file is text, in the form DEFINEFONT uses in a program: a line DefineFont #8, the font's data in hex, and a line End
DefineFont. The font number must be 8. Font files made for the Colour Maximite 2 can be used as they are. For example:

```
LOAD FONT "B:/fonts/gothic"
TEXT 10, 10, "Hello", LT, 8
```

The font is held in general memory (see MEMORY), so it takes no program memory. Loading another gives back the memory of the
one before. Font 8 is the built-in font again when a program is run, loaded or chained to, and after NEW, or FILES or EDIT at the
command prompt. If the file cannot be used there is an error, and the font that was there stays.

## Fonts: a paragraph after the one on embedded fonts

A program can also load a font from a file while it runs, with the LOAD FONT command. It always becomes font 8. Each font loaded
replaces the last one, so a program can use any number of fonts, one at a time. The width times the height of a character must be
a multiple of eight.

## Commands: a row that changes

- SAVE CONTEXT, LOAD CONTEXT: no change to the text. A loaded font is saved and put back with the variables.
