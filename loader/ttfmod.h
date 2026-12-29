/* ttfmod.h: the TrueType module's functions (apps/ttf/ttf_mod.c, FreeType), as the firmware's LOAD FONT, TEXT, FONT and PRINT
   call them (misc/TTF.c). MIT License, as pmimg.h, so that the module, whatever its licence, can include it.

   The module is a PMIMG_KIND_MODULE image, ttf.mod in A:/ttf or B:/ttf, loaded by the first LOAD FONT of a TrueType file and kept
   while there is such a font. The firmware calls each function through LoaderOwnFn (misc/Loader.c), on the module's own stack
   (FreeType's rasteriser alone has a 16 KB buffer): so each takes at most four words of arguments. They throw no error and call
   nothing of the firmware's but the C library's own services.

   There is nothing of the PicoMite here but the module's head: a page is its address and its pixels' form, a colour is as the page
   stores it. The Colour Maximite 2's ttf.mod is the same source (its Inc/ttfmod.h has fewer kinds of page, and no box or why). */
#ifndef TTFMOD_H
#define TTFMOD_H
#include <stdint.h>
#include "pmimg.h"

#define TTFMOD_VERSION   1
#define TTFMOD_FONTS     17                    /* fonts are 1 to 16 */
#define TTFMOD_MINPX     6                     /* a font's size, its lines' height in pixels */
#define TTFMOD_MAXPX     250

enum { TTFMOD_LEFT, TTFMOD_CENTRE, TTFMOD_RIGHT };          /* h: MMBasic's JUSTIFY_ values */
enum { TTFMOD_TOP, TTFMOD_MIDDLE, TTFMOD_BOTTOM };          /* v */
enum { TTFMOD_ACROSS, TTFMOD_STACKED, TTFMOD_OVER, TTFMOD_UP, TTFMOD_DOWN };   /* turn: its ORIENT_ values */

typedef struct {
    const uint8_t *s;                          /* the text: UTF-8 if all of it is, else Windows-1252 */
    int32_t  n;                                /* its bytes, 255 at most */
    int32_t  font, px;
    int32_t  x, y;                             /* where, y down the page; draw leaves where a text after it goes */
    uint8_t  h, v, turn;
    uint8_t  fill;                             /* 1: the text's box in bc first; 0: only the letters, blended into the page */
    uint8_t  depth;                            /* bits a pixel: 1, 4, 8 (RGB332), 12 (ARGB4444), 15 (RGB555 in 16), 16 (RGB565),
                                                  24 (bytes B, G, R: DrawBuffer's), 32 (xRGB8888) */
    uint8_t  shows;                            /* depth 24: what the display does with them: 8 stores RGB332, 6 RGB222, 1 has no
                                                  colours between two (1 and 4 bits), 0 shows them as they are */
    uint8_t  marks;                            /* 1: a byte 0xFF is no letter but a mark, and left out (a GUI control's text) */
    uint8_t  keyed;                            /* 1: key is the page's clear colour: a letter's edge is not mixed with it */
    uint8_t  twice;                            /* 1: each of the page's rows is stored twice, pitch being the two */
    uint32_t fc, bc, key;                      /* the colours as the page stores them (depth 24: 0xRRGGBB) */
    uint32_t before;                           /* the character this text goes on from (PRINT), or 0: the two are kerned, and what
                                                  that letter puts past its end is drawn again over this one's background */
    uint8_t *page;
    int32_t  width, height, pitch;             /* in pixels, and a row's bytes */
    int32_t  room;                             /* measure: how many of the text's bytes fit in this many pixels */
    int32_t  w, fit;                           /* what was worked out: the width, and those bytes */
    uint32_t last;                             /* and the text's last character */
    int32_t  bx, by, bw, bh;                   /* box: the pixels draw will touch, on a page without end */
    int32_t  over;                             /* 0 before: only those in the text's own box. 1: a letter's edge past its end too,
                                                  and 1 after if there is one */
} ttfmod_text;

#define TTFMOD_BAD       -1                    /* a TrueType font, but not one FreeType can use */
#define TTFMOD_MEMORY    -2                    /* no room for it in the module's heap */
#define TTFMOD_OTHER     -3                    /* OpenType's other sort of outline (.otf): not in the module, for the room it takes */
#define TTFMOD_NOT       -4                    /* not a font */
/* why's others are the firmware's own, their texts here as its flash is short */
#define TTFMOD_FIXED     -5                    /* a number that cannot be redefined */
#define TTFMOD_PROMPTS   -6                    /* the prompt's font's number */
#define TTFMOD_ATPROMPT  -7                    /* FONT at the prompt */
#define TTFMOD_READ      -8                    /* the file cannot be read */

typedef struct {
    cmm2mod_head head;                         /* CMM2MOD_MAGIC, TTFMOD_VERSION, forget */
    int  (*open)(int font, const uint8_t *data, uint32_t size, int smooth);   /* the file's bytes, which stay where they are */
    void (*close)(int font);
    int  (*measure)(ttfmod_text *t);           /* w, fit and last */
    int  (*draw)(ttfmod_text *t);              /* w, last, x and y */
    int  (*box)(ttfmod_text *t);               /* w, last, bx, by, bw, bh and over */
    const char *(*why)(int r);                 /* what a result below 0 means, for an MMBasic error */
} ttfmod;

#endif
