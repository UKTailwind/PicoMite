/* screen.h: radio.app's drawing on the machine's own display (screen.c). MIT License, as pmimg.h.

   One layout for every machine: a display 320 pixels wide (Peter, 7 December 2026: "the same screens could be used
   for all versions", and a dedicated player with an ILI9341 panel later): the PicoMite's HDMI MODE 2 in 16 colours,
   a buffered LCD panel's own size, the Colour Maximite 2's MODE 7. It was a grid of 6 x 12 cells; since the screen
   is worked by touch as well (8 December 2026) it is drawn to the pixel, because a finger's targets (a list's
   lines, the buttons, the keyboard's keys) are not a whole number of text rows high and a key's outline is one
   pixel thick. The loader's services give a program the frame buffer and no more on the PicoMite, so the text is
   drawn here, in Spleen's 6 x 12 characters (make.py makes radio_font.h from apps/vt100's copy of the font). The
   colours are the 16 below. */
#ifndef SCREEN_H
#define SCREEN_H

enum { C_BACK, C_PANEL, C_BAR, C_DIM, C_TEXT, C_BRIGHT, C_ACCENT, C_SELECT, C_GOOD, C_WARN, C_BAD, C_TITLE, C_SELTEXT,
       C_LINE, C_KEY, C_SPARE2 };

#define CW 6                                    /* a character's cell */
#define CH 12

extern int scr_w, scr_h;                        /* the screen, in pixels */

int  scr_open(void);                            /* the mode set and the palette: 0, or -1 if this display cannot */
void scr_dim(int on);                           /* the same picture in darker colours, or in its own again */
void scr_rect(int x, int y, int w, int h, int colour);              /* filled */
/* s from x in a field w pixels wide and 12 high: cut to the characters that fit, the rest of the field in bg */
void scr_str(int x, int y, int w, const char *s, int fg, int bg);
/* a box in bg with s in its middle (cut to what fits) */
void scr_label(int x, int y, int w, int h, const char *s, int fg, int bg);
/* a bar w pixels long and 4 high in the middle of a field 12 high, its first `filled` thousandths in fg */
void scr_bar(int x, int y, int w, int filled, int fg, int bg);
int  scr_save(const char *file);                /* the screen as an 8-bit BMP: 0, or -1 */
#endif
