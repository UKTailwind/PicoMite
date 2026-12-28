/* The Pimoroni Presto's panel (graphics/ST7701.c) */
#ifndef ST7701_H
#define ST7701_H
#include <stdint.h>
void ST7701Start(void);              // the panel set up and its picture started: on core 1, whose interrupts it uses
uint32_t ST7701Entry(uint32_t rgb);  // a colour (&HRRGGBB) as a palette entry, in the form the PIO sends
void PrestoPalette(void);            // the 256-colour table made and given to the PIO (SPI-LCD.c), before ST7701Start
extern uint32_t *ST7701Palette;      // the table: 256 entries, on a 1 KB boundary
extern volatile int ST7701Scroll;    // the frame buffer's line at the top of the screen
#endif
