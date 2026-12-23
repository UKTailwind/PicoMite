/* atom_app.h: between Atomulator's sources, as patches/ makes them, and atom_app.c (apps/atom). GPL-2.0, as Atomulator. */
#ifndef ATOM_APP_H
#define ATOM_APP_H
#include <stdint.h>

/* 8255.c: each of the 10 rows' keys held, a bit for each of port B's bits 0-5; and the three that are lines of their own */
extern uint8_t atom_keys[16];
extern int atom_ctrl, atom_shift, atom_rept;
void atom_speaker(int on);                      /* port C's bit 2 has been written */

/* video.c: */
extern int atom_drawing;                        /* this field's lines drawn */
uint8_t *atom_line(int line);                   /* where the line's 256 pixels go, a byte each: 0 black, 1 green, 2 yellow, 3 blue, 4 red, 5 buff,
                                                   6 cyan, 7 magenta, 8 orange */
extern uint8_t fontdata[];                      /* the 6847's 64 characters, 12 rows each */

/* csw.c and ssd.c: the CSW tape's bytes, and the discs written to since they were last flushed */
extern int cswsize, ssd_written[2];

/* 6502.c: */
int pages_check(void);
void pages_flat(void);                          /* (ATOM_CPUTEST: all of the memory RAM) */

/* atom_gz.c: deflate, with zlib's header or without one, to a block from malloc of *size bytes; NULL if it is not that */
uint8_t *atom_inflate(const uint8_t *src, int len, int zlib, int *size);
/* a PNG file of w x h pixels, a byte each, by a palette of 256 colours of 3 bytes; 1 if it was written */
int atom_png(const char *path, const uint8_t *px, int w, int h, const uint8_t *plte);

#endif
