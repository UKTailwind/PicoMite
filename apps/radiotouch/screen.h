/* screen.h: radiotouch.app's drawing on the machine's own display (screen.c). MIT License, as pmimg.h.

   A fork of apps/radio/screen.h for the screens worked by touch (Peter, 8 December 2026: "remove the need for a
   keyboard"). radio.app's screen is a grid of 6 x 12 cells; this one is drawn to the pixel, because a finger's
   targets (a list's lines, the buttons, the keyboard's keys) are not a whole number of text rows high and a key's
   outline is one pixel thick. The characters are the same: Spleen's 6 x 12 (make.py makes radio_font.h from
   apps/vt100's copy of the font). The colours are the 16 below, radio.app's. */
#ifndef SCREEN_H
#define SCREEN_H

enum { C_BACK, C_PANEL, C_BAR, C_DIM, C_TEXT, C_BRIGHT, C_ACCENT, C_SELECT, C_GOOD, C_WARN, C_BAD, C_TITLE, C_SELTEXT,
       C_LINE, C_KEY, C_SPARE2 };

#define CW 6                                    /* a character's cell */
#define CH 12

extern int scr_w, scr_h;                        /* the screen, in pixels */

int  scr_open(void);                            /* the mode set and the palette: 0, or -1 if this display cannot */
void scr_rect(int x, int y, int w, int h, int colour);              /* filled */
/* s from x in a field w pixels wide and 12 high: cut to the characters that fit, the rest of the field in bg */
void scr_str(int x, int y, int w, const char *s, int fg, int bg);
/* a box in bg with s in its middle (cut to what fits) */
void scr_label(int x, int y, int w, int h, const char *s, int fg, int bg);
/* a bar w pixels long and 4 high in the middle of a field 12 high, its first `filled` thousandths in fg */
void scr_bar(int x, int y, int w, int filled, int fg, int bg);
int  scr_save(const char *file);                /* the screen as an 8-bit BMP: 0, or -1 */
#endif
