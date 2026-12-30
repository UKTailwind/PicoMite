/* graphics.h: what peanut_gb.h takes from pico-gameboy's display drivers: the colour of its fixPalette, which this port does not use (gb_app.cpp makes its
   colours from the Game Boy Color's own 15 bits) */
#ifndef GB_GRAPHICS_H
#define GB_GRAPHICS_H
#define RGB888(r, g, b) ((uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
#endif
