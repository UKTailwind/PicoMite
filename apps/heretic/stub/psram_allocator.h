/* psram_allocator.h: r_plane.c's tables, in the program's own memory (its heap is in the PSRAM already). Zeroed, as
   the static arrays they replace were: a visplane's bottom[] is written only for the columns it covers, and a 0xff
   left in another (R_MakeSpans's b1) drew row 255, past spanstart[] and the screen: a fault on loading a game */
#include <stdlib.h>
#define psram_malloc(n) calloc(1, (n))
