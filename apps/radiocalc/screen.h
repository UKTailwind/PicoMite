/* screen.h: radiocalc.app's drawing on the PicoCalc's 320 x 320 panel (screen.c). MIT License, as pmimg.h.

   radio.app draws for a screen 320 x 240 in one size of characters, 6 x 12. Here there are four, of Spleen's, with the
   accented letters of Latin-1 (make.py makes radiocalc_font.h from apps/vt100's copy of the fonts): a station's name can
   be read at arm's length, and the clock from across the room. Text is UTF-8, or Latin-1 where it is not (many stations
   send their titles so). The panel is a buffered one, MODE 5: a byte a pixel, and the loader sends it to the glass from
   the poll service. */
#ifndef RADIOCALC_SCREEN_H
#define RADIOCALC_SCREEN_H
#include <stdint.h>

enum { C_BACK, C_PANEL, C_BAR, C_DIM, C_TEXT, C_BRIGHT, C_ACCENT, C_SELECT, C_GOOD, C_WARN, C_BAD, C_LINE, C_KEY, C_KEYDIM, COLOURS };
enum { LEFT, CENTRE, RIGHT };

typedef struct { int w, h; const uint8_t *bits; } font;     /* a glyph is h rows of (w + 7) / 8 bytes, the left pixel the top bit */
extern const font SMALL, TEXT, NAME, CLOCK;     /* 6 x 12, 8 x 16, 12 x 24, and 32 x 64 (figures, colon and dash only) */

extern int scr_w, scr_h;                        /* the screen, in pixels */

int  scr_open(void);                            /* the mode set and the palette: 0, or -1 if this display cannot */
void scr_dim(int on);                           /* the same picture in darker colours, or in its own again */
void scr_rect(int x, int y, int w, int h, int colour);              /* filled */
int  scr_len(const char *s);                    /* the characters in s */
/* s in a field w wide and the font's height high, at its left, middle or right: cut to what fits, the rest in bg.
   Each pixel is written once, in its last colour, so that drawing the same again does not show. */
void scr_text(const font *f, int x, int y, int w, const char *s, int fg, int bg, int where);
/* the same in the largest of the fonts TEXT and SMALL that shows all of s, in the middle of a field h high */
void scr_fit(int x, int y, int w, int h, const char *s, int fg, int bg, int where);
/* s over `lines` lines of the field, broken at its spaces; those it does not need are left in bg. The lines it took */
int  scr_wrap(const font *f, int x, int y, int w, int lines, const char *s, int fg, int bg, int where);
/* a bar w long and h high, its first `filled` thousandths in fg */
void scr_bar(int x, int y, int w, int h, int filled, int fg, int bg);
int  scr_save(const char *file);                /* the screen as an 8-bit BMP: 0, or -1 */
#endif
