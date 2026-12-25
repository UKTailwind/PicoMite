/* lean.h: the picture straight into an 8-bit screen (lean.c) */
#pragma once
#include <stdint.h>
#include <stdbool.h>
void lean_screen(uint8_t *base, int pitch, int w, int h, int first_line);   /* first_line: the beam line of the top row, or -1: the picture centred */
extern uint16_t lean_colour[256];               /* the screen's colours, $0RGB; those from lean_pal_lo to lean_pal_hi are new: set them back to 256, -1 */
extern int lean_pal_lo, lean_pal_hi, lean_short;   /* lean_short: colours that found no index free */
extern int lean_settle;                         /* frames from a new colour to its first use, for its entry to be on the display: 0, at once */
extern bool lean_draw;                          /* false: the next frame is not drawn (to catch up) */
extern void (*lean_tick)(void);                 /* called each 32 lines, about 2 ms */
uint8_t lean_index(uint16_t c);                 /* the screen's index for a colour, $0RGB */
