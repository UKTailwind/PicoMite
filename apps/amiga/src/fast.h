/* fast.h: included before every source of amiga.app (make.py): the core's places for its hottest code and data, in the program's SRAM part */
#ifndef __ASSEMBLER__
#define AMIGA_HOT     __attribute__((section(".sram.hot")))
#define AMIGA_FASTBSS __attribute__((section(".sram_bss")))
#include "hot68k.h"
/* what else each line runs: in the PSRAM, where two of these fall on the same part of its cache cost up to 2.5 ms a frame, and any change
   to the program can move them there */
void floppy_line(void) AMIGA_HOT;
void paula_half_line(void) AMIGA_HOT;
void cia_line(void) AMIGA_HOT;
#endif
