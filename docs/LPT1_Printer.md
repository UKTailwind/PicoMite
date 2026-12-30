# OPEN "LPT1:" on the PicoMite: text for the release notes

For the release after 8.00.00RC9. Its text went into the User Manual on 30 December 2026 (OPEN "LPT1:", CLOSE and the listings), and
the App User Guide has a chapter on printing, so what waits here is for the release notes. The code is in `misc/Lpt.c`, and it
is in the builds that run loadable programs: PC3, HDMIUSB, PICOCALC, WEBUSBRP2350 and HDMIUSBWIFI. The printing is done by `apps/printer`, which has its own guide.

## Release notes

- **OPEN "LPT1:"** prints on a network printer: whatever is written to the file number (PRINT #n, LIST PINS #n, OPTION LIST #n...)
  is printed when it is closed. It needs `printer.app`, PSRAM and a network connection.
- **A file number on more listings:** LIST OPTIONS, VARIABLES, COLLISIONS, TYPE, SYSTEM I2C, COMMANDS and FUNCTIONS, and MEMORY.
  They work in a program as well, without ALL. (Not in the RP2040 MIN build.)
