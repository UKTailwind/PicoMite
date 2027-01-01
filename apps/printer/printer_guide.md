# printer.app: printing from the Colour Maximite 2 and the PicoMite

`printer.app` prints text files, `.BAS` listings and pictures (JPG, PNG and BMP) on a printer that is on your network. It is for
plain paper, A4 or US letter. Text has 80 columns and is printed in black, with 62 lines on an A4 page or 58 on a letter one.
Pictures are printed in colour, except on a laser printer that takes PCL.

| Your printer | What to tell the program, once |
|---|---|
| an Epson inkjet that takes ESC/P-R | `-a 192.168.1.20` |
| any make that has AirPrint or IPP Everywhere (most sold since about 2012) | `-a ipp:192.168.1.20` |
| a laser printer that takes PCL 5e, as most that say PCL 6 do: HP LaserJet 4 and later, and many others | `-p pcl -a 192.168.1.20` |
| an older LaserJet, or one with little memory | `-p pcl300 -a 192.168.1.20` |

These have printed with it so far:

| Printer | Printed |
|---|---|
| Epson Stylus Photo PX720WD | text and pictures; by LPR too; text on both sides with `-p escp2` |
| Epson ET-7700 | text and pictures; by LPR and AirPrint too; both sides |
| Epson Expression Home XP-3100 | text and pictures |
| HP Color LaserJet Pro M252n | text and pictures: in colour by AirPrint, in black by PCL |
| HP ENVY 6400 series | text and pictures, by AirPrint |
| Canon PIXMA TS8351a | text and pictures, by AirPrint; both sides |
| Lexmark C431adw | text and pictures in colour; both sides |

You need a Colour Maximite 2 with V8 firmware and Wi-Fi, or a PicoMite that runs programs and has Wi-Fi (the PC3), with
the network set by `OPTION WIFI`.

## Setting the printer

Give the printer's address once. It is kept in `printer.cfg` beside the program.

On the Colour Maximite 2:

```
RUN "A:/printer/printer.app", -a 192.168.1.20
```

On the PicoMite:

```
RUN "B:/printer/printer.app", "-a 192.168.1.20"
```

The address is in the printer's network settings menu, or in your router's list of devices. It is best to have the router
always give the printer the same one.

### Letter paper

The program prints on A4 unless you tell it that the printer has US letter paper (8.5 x 11 inches). Do that once, and it is kept with
the printer's address:

```
RUN "A:/printer/printer.app", "-s letter"
```

`-s a4` puts it back.

### A printer that has AirPrint

Put `ipp:` before the address, and keep the quotes:

```
RUN "A:/printer/printer.app", "-a ipp:192.168.1.20"
```

The program asks the printer what it takes before each job, and says the printer's name, the kind of page and the resolution it
has chosen. `-d` and `-ds` work with pictures as well as text, if the printer can turn the paper over.

A printer that takes only encrypted connections cannot be used, and the program says so. Look in the printer's own web page for a
setting that allows others. On an Epson it is "Allow Non-secure Communication", with the IPP settings, and it may be off until you
turn it on. An Epson inkjet can usually be used without `ipp:` instead.

### A laser printer that takes PCL

```
RUN "A:/printer/printer.app", "-p pcl -a 192.168.1.20"
```

Printing is in black only, at 600 dpi, and pictures are made of small dots as in a newspaper. Use `-p pcl300` for a LaserJet
older than the LaserJet 4, for a 4L, or if a page of pictures gives a memory error: that prints at 300 dpi and needs a quarter of
the memory.

The printer has to be on the network itself, or on a print server. `lpr:` can be put before the address here too.

### A printer that takes LPR

Put `lpr:` before the address, and keep the quotes:

```
RUN "A:/printer/printer.app", "-a lpr:192.168.1.20"
```

If the printer wants its queue named, put that after the address: `lpr:192.168.1.20/auto`. Otherwise the queue is called `lp`.

LPR has to be told how long a job is before it starts, so the program works through the job twice, and says it is measuring it the
first time. That adds about a second for a listing and 3 or 4 seconds for a photo on the Colour Maximite 2.

## Printing

```
RUN "A:/printer/printer.app", "listing.bas"
```

```
RUN "A:/printer/printer.app", "photo.jpg"
```

What a file holds decides how it is printed, not its name. Several files can be given, one after another with spaces between.
They are printed as one job, each starting on a new page, and text and pictures can be mixed.

With options, everything goes inside one pair of quotes:

```
RUN "A:/printer/printer.app", "-w 100 photo.jpg"
```

| Option | Meaning |
|---|---|
| `-a ADDRESS` | the printer's address or name, kept for the next time. `ipp:ADDRESS` for AirPrint, `lpr:ADDRESS` for LPR |
| `-s SIZE` | the paper: `a4` or `letter`. Kept for the next time |
| `-d` | on both sides of the paper, turned over like a book |
| `-ds` | on both sides, turned over at the short edge like a notepad |
| `-p pcl` | a laser printer that takes PCL, at 600 dpi (`-p pcl300`: at 300 dpi). Kept for the next time |
| `-p escp2` | an Epson that turns the paper over only for ESC/P2: see "Both sides of the paper". Kept for the next time |
| `-p escpr` | any other Epson, as at first |
| `-w MM` | pictures are printed this many millimetres wide (5 or more) |
| `-l` | pictures are turned a quarter, so that a wide one fills the page |
| `-b` | pictures are printed in black ink only |
| `-o FILE` | the job is written to FILE and nothing is printed |
| `-t TITLE` | the files are text, whatever is in them, with TITLE in the heading instead of the file's name. One word, but with `LPT1:` it can have spaces |
| `-q` | quiet: a message only if something is wrong |
| `-h` | help |

Ctrl-C stops. The page being printed ends where it is and is let out; an AirPrint printer may give up the whole job.

## Both sides of the paper

`-d` needs a printer that can turn the paper over by itself. Each file starts on the next side, and a job of one page is printed as
usual.

```
RUN "A:/printer/printer.app", "-d listing.bas"
```

Some Epsons turn the paper over only for ESC/P2, the language that Epson's own Windows driver uses. The Stylus Photo PX720WD is one. If
`-d` gives you separate sheets, tell the program once, and it is kept with the printer's address:

```
RUN "A:/printer/printer.app", "-p escp2"
```

- After that, `-d` and `-ds` print text only, in black. Pictures are still printed in colour without them.
- Jobs on one side of the paper are printed as before.
- `-p escpr` puts it back.

The PX720WD is the only printer this has been tried on.

## Printing from a BASIC program

### Text: `LPT1:`

This needs firmware later than 8.00.00RC7 on a Colour Maximite 2, or later than 8.00.00RC9 on a PicoMite that runs programs.
Open the printer as you would a file. Everything written to it is printed when it is closed:

```
OPEN "LPT1:" FOR OUTPUT AS #1
PRINT #1, "Temperature: "; t
LIST PINS #1
CLOSE #1
```

- `printer.app` must be in `A:/printer`, or on a PicoMite in `A:/printer` or `B:/printer`, with the printer's address set as
  above.
- Options go after the colon: `OPEN "LPT1:-d" FOR OUTPUT AS #1` prints on both sides of the paper.
- The heading of each page has the program's name, or `MMBasic` if it is done at the prompt. `CHR$(12)` starts a new page.
- A job with `LIST ALL` in it is headed with the name of the file listed, or of the program in memory if no file is given (the
  first, if there are several). This needs firmware later than 8.00.00RC8 on a Colour Maximite 2, or than 8.00.00RC10 on a
  PicoMite.
- The comma in `PRINT #1, a, b` goes to the next column of `OPTION TAB`, as it does on the screen. This needs the same
  firmware as the line above: before it every tab went to a fourth column, whatever the option was. A terminal on the serial
  console has tab stops of its own, usually every eighth column, which is what `OPTION TAB 8` gives on the screen and the paper.
- For another heading use `-t`: `OPEN "LPT1:-t My results" FOR OUTPUT AS #1`. All the words up to the next option are the title, and
  its first 38 characters are printed. (Before printer.app 1.11 it ended at the first space.)
- `CLOSE` waits until the printer has everything, and stops any sound that is playing. The rest of the program then goes on.
- If it cannot be printed the reason is shown, `CLOSE` gives an error, and the text stays in `printout.txt`, beside
  `printer.app`.
- Nothing is printed if the program ends without `CLOSE`.

These can be sent to it: `LIST ALL`, `PINS`, `OPTIONS`, `VARIABLES`, `TYPE`, `COMMANDS`, `FUNCTIONS` and `COLLISIONS`, `MEMORY`,
`OPTION LIST`, `FLASH LIST`, `LIBRARY LIST ALL`, and at the prompt only, `FILES`. The Colour Maximite 2 also has `LIST PAGES` and
`BLUETOOTH STATUS`, and the PicoMite `LIST SYSTEM I2C`. Each takes the file number after its name, as `LIST PINS #1` does.
`FILES #1` ends the line it is on, so type `CLOSE #1` on the next one.

### Text, with earlier firmware

Write a file and print that. (Here `printer.app` is in `A:/printer`; on a PicoMite it is usually in `B:/printer`.)

```
OPEN "A:/list.txt" FOR OUTPUT AS #1
LIST PINS #1
CLOSE #1
RUN "A:/printer/printer.app", "A:/list.txt"
```

There, `LIST ALL`, `LIST PINS`, `OPTION LIST`, `FLASH LIST`, `LIBRARY LIST ALL`, `FILES` and, on the Colour Maximite 2,
`BLUETOOTH STATUS` take a file number. The others do not.

### Pictures, and the screen

`LPT1:` takes only text. Run the program with the picture's name; yours goes on afterwards with its variables kept. The first
line here saves the screen, so leave it out for a picture that you already have:

```
SAVE IMAGE "A:/screen.bmp"
RUN "A:/printer/printer.app", "-q -w 150 A:/screen.bmp"
```

`-q` keeps the program's messages off your screen, unless something is wrong.

## Pictures

- Each picture has a page to itself, in the middle, with no heading. It is as big as fits with its shape kept, unless `-w` says
  how wide it is to be. The biggest is 204 x 291 mm on A4,
  and 210 x 273 mm (8.3 x 10.8 inches) on letter; it is a little smaller on a laser printer, and on an AirPrint printer that
  says it needs wider margins.
- A photo that the camera marked as taken sideways or upside down is turned the right way up.
- Any size of picture can be printed: one much larger than memory is read a part at a time. A small one is made bigger by
  repeating its dots, so a screen shot keeps its sharp edges.
- Parts of a PNG that are see-through are printed as white paper.
- On a Colour Maximite 2 a page takes about 3 to 20 seconds to prepare. The printer then takes its own time.
- An interlaced PNG and a compressed BMP have to be held whole, so a very large one may be refused for want of memory. Saving it
  again without interlacing or compression cures that.

## How a page of text is laid out

- Each page has a heading: the file's name, the date and time (if the clock is set), and the page number.
- A line longer than 80 characters goes on to the next line. It is broken at a space where there is one in its second half.
- Tabs in a file go to every fourth column (on `LPT1:` it is `OPTION TAB` that says: see above). A form feed (character 12) starts a new page. Blank pages at the end are left out.
- Accented letters are printed from files in Latin-1 or UTF-8. A character the font does not have is printed as `?`.
- A file that is neither text nor a picture it knows is refused before anything is printed.

## If it does not print

| Message | What to do |
|---|---|
| no Wi-Fi network is joined | set the network with `OPTION WIFI` |
| no answer, or nothing there | the printer is off, asleep, or has another address. Try once more, then switch the printer off and on: some lose the Wi-Fi in their sleep. If its address has changed, use `-a` again |
| it is this computer's own address | give the printer's address, not the one that the computer says is its own when it joins the Wi-Fi |
| refused | that address is not a printer that takes jobs that way, or it is busy. Try `ipp:` or `lpr:` before the address |
| it takes only encrypted connections | see "A printer that has AirPrint" |
| it did not answer as an AirPrint printer does | leave out `ipp:`, or try `lpr:` |
| will not take a job for a queue called lp | the printer's queue has another name: `-a lpr:ADDRESS/NAME` |
| the printer has taken nothing for a minute | look at the printer: paper, ink or a jam. It goes on when that is put right |
| it took the job, but did not finish its answer | most likely everything is printed: look whether the last page is there |
| it took the job, but broke the connection | the last part may be missing: look at the paper, and print it again if so |
| the printer broke the connection at the end of the job | the last part may be missing, or all of a short job: look at the paper, and print it again if so |

With a plain address (port 9100) the printer does not say that it has the job. If it is switched off, or loses its network, just as
the last part is sent, the program cannot tell, and says that the job was sent. With `ipp:` or `lpr:` the printer answers for it.

The font is DejaVu Sans Mono (`licences/DejaVu-LICENSE.txt`). This software is based in part on the work of the Independent JPEG
Group (`licences/libjpeg-README.txt`), and uses libpng and zlib (`licences/libpng-LICENSE.txt`, `licences/zlib-LICENSE.txt`).
