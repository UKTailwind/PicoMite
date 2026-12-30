# OPEN "LPT1:" on the PicoMite: text for the manual and the release notes

For the release after 8.00.00RC9. The manual is the .docx, and the help files are made from it (`tools/gen_help.py`), so this
text waits here until the manual is next changed. The code is in `misc/Lpt.c`, and it is in the builds that run loadable
programs: PC3, HDMIUSB, PICOCALC, WEBUSBRP2350 and HDMIUSBWIFI. The printing is done by `apps/printer`, which has its own guide.

## Release notes

- **OPEN "LPT1:"** prints on a network printer: whatever is written to the file number (PRINT #n, LIST PINS #n, OPTION LIST #n...)
  is printed when it is closed. It needs `printer.app`, PSRAM and a network connection.
- **A file number on more listings:** LIST OPTIONS, VARIABLES, COLLISIONS, TYPE, SYSTEM I2C, COMMANDS and FUNCTIONS, and MEMORY.
  They work in a program as well, without ALL. (Not in the RP2040 MIN build.)

## Commands: a new row, after OPEN fname$

**OPEN "LPT1:[options]" FOR OUTPUT AS [#]fnbr**

Opens a printer on the network. What is then written to 'fnbr' by PRINT #fnbr, or by a listing such as LIST PINS #fnbr or OPTION
LIST #fnbr, is printed when it is closed with CLOSE. For example:

```
OPEN "LPT1:" FOR OUTPUT AS #1
PRINT #1, "Temperature: "; t
LIST PINS #1
CLOSE #1
```

The loadable program printer.app does the printing, so it must be in the folder printer of the A: or the B: drive, with the
printer's address set in it once as its guide describes. 'options' are words for printer.app: "LPT1:-d" prints on both sides of
the paper, and "LPT1:-t My results" puts My results in the heading instead of the program's name.

A page has 62 lines of 80 characters (58 lines on US letter paper) under a heading with the program's name, the date and time if
the clock has been set, and the page number. CHR$(12) starts a new page. Only text can be printed. To print a picture, or the
screen (see SAVE IMAGE), run printer.app with the picture's file name.

CLOSE waits until the printer has everything, and stops any sound that is playing. If it cannot be printed there is an error, and
the text stays in the file printout.txt beside printer.app. Nothing is printed if the program ends without CLOSE. Only one LPT1: can
be open at a time, and not in a thread.

## Commands: rows that change

- CLOSE: add "Closing LPT1: prints what has been written to it (see OPEN "LPT1:")."
- LIST OPTIONS [#nbr], LIST COLLISIONS [#nbr], LIST SYSTEM I2C [#nbr], LIST TYPE [#nbr,] [typename], LIST VARIABLES [ALL] [#nbr],
  LIST COMMANDS [ALL] [#nbr], LIST FUNCTIONS [ALL] [#nbr], MEMORY [#nbr]: add "#nbr sends the list to the serial port, file or
  printer opened as 'nbr', without pausing. (Not in the RP2040 MIN build.)" COMMANDS and FUNCTIONS are then in four columns.
