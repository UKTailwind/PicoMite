# LOAD FONT on the PicoMite: text for the release notes

For the release after 8.00.00RC9. Its text went into the User Manual on 30 December 2026 (LOAD FONT, and the section Fonts from
Files), so what waits here is for the release notes. The code is `LoadFont` in `misc/FileIO.c`, and `LoadedFontSet` and
`LoadedFontFree` in `graphics/Draw.c`. It is in every build but the RP2040 MIN, where it needs 880 bytes and 788 were free.

## Release notes

- **LOAD FONT file$** loads a font from a file and makes it font 8, as on the Colour Maximite 2, and reads the same files. A
  program can use many fonts this way, one at a time, without keeping them in program memory. (Not in the RP2040 MIN build.)
