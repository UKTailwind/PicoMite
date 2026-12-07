/* screen.h: radio.app's drawing on the machine's own display (screen.c). MIT License, as pmimg.h.

   One layout for every machine: a display 320 pixels wide, drawn as a grid of 6 x 12 cells, 53 across (Peter,
   7 December 2026: "the same screens could be used for all versions", and a dedicated player with an ILI9341 panel
   later). That is 20 rows on 320x240 (the PicoMite's HDMI MODE 2, 16 colours; the Colour Maximite 2's MODE 7) and
   26 on the PicoMitePicoCalc's 320x320 panel; a taller display only makes the list longer.

   The loader's services give a program the frame buffer and no more on the PicoMite, so the text is drawn here, in
   Spleen's 6x12 characters (make.py makes radio_font.h from apps/vt100's copy of the font). Colours are the 16
   below. */
#ifndef SCREEN_H
#define SCREEN_H

enum { C_BACK, C_PANEL, C_BAR, C_DIM, C_TEXT, C_BRIGHT, C_ACCENT, C_SELECT, C_GOOD, C_WARN, C_BAD, C_TITLE, C_SELTEXT,
       C_LINE, C_SPARE1, C_SPARE2 };

extern int scr_cols, scr_rows;                  /* the grid */

int  scr_open(void);                            /* the mode set and the palette: 0, or -1 if this display cannot */
void scr_fill(int col, int row, int cols, int rows, int colour);
void scr_text(int col, int row, int cols, const char *s, int fg, int bg);  /* s in exactly cols cells: cut, or padded */
void scr_hline(int row, int colour, int bg);    /* a thin line across the middle of a row of cells */
/* a bar cols cells long in a row, the first `filled` thousandths of it in fg */
void scr_bar(int col, int row, int cols, int filled, int fg, int bg);
int  scr_save(const char *file);                /* the screen as an 8-bit BMP: 0, or -1 */
#endif
