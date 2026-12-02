/* psram_allocator.h: r_plane.c's tables, in the program's own memory (its heap is in the PSRAM already). Zeroed, as
   the static arrays they replace were, and as Heretic's are (apps/heretic/stub): a visplane's bottom[] is written only
   for the columns it covers. Here frank-idtech1's R_MakeSpans checks its rows against SCREENHEIGHT, so a stray 0xff
   left in one was skipped rather than drawn past the screen, as it was in Heretic; zeroed, there is none */
#include <stdlib.h>
#define psram_malloc(n) calloc(1, (n))
