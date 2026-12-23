/* types_first.h (the TRS-80's, apps/trs80/sdl): put before every source (make.py's -include): newlib's dirent.h needs its ssize_t from sys/types.h. Not in an assembler file: the
   PicoMite's SDK builds its own fwdouble.S with the same flags (8 Dec 2026). */
#ifndef __ASSEMBLER__
#include <sys/types.h>
#endif
