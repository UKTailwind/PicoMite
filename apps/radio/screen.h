/* screen.h: radio.app's drawing on the machine's own display (screen.c). MIT License, as pmimg.h.

   The loader's services give a program the frame buffer and no more on the PicoMite, so the text is drawn here, in
   Spleen's 8x16 characters (make.py makes radio_font.h from apps/vt100's copy of the font). The screen is a grid of
   those cells: 80 x 30 on the PicoMite (MODE 3: 640x480 in 16 colours), 100 x 37 on the Colour Maximite 2 (MODE 1:
   800x600, of whose 256 colours the first 16 are set). Colours are the 16 below. */
#ifndef SCREEN_H
#define SCREEN_H

enum { C_BACK, C_PANEL, C_BAR, C_DIM, C_TEXT, C_BRIGHT, C_ACCENT, C_SELECT, C_GOOD, C_WARN, C_BAD, C_TITLE, C_SELTEXT,
       C_LINE, C_SPARE1, C_SPARE2 };

extern int scr_cols, scr_rows;                  /* the grid */

int  scr_open(void);                            /* the mode set and the palette: 0, or -1 if this display cannot */
void scr_fill(int col, int row, int cols, int rows, int colour);
/* s at a cell, in exactly cols cells (cut, or padded with spaces); big: twice the size, 2 x 2 cells a character */
void scr_text(int col, int row, int cols, const char *s, int fg, int bg, int big);
void scr_hline(int row, int colour, int bg);    /* a thin line across the middle of a row of cells */
/* a bar cols cells long in a row, the first `filled` thousandths of it in fg */
void scr_bar(int col, int row, int cols, int filled, int fg, int bg);
int  scr_save(const char *file);                /* the screen as an 8-bit BMP: 0, or -1 */
#endif
