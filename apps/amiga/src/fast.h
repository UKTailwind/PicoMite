/* fast.h: included before every source of amiga.app (make.py): the core's places for its hottest code and data, in the program's SRAM part */
#ifndef __ASSEMBLER__
#define AMIGA_HOT     __attribute__((section(".sram.hot")))
#define AMIGA_FASTBSS __attribute__((section(".sram_bss")))
#include "hot68k.h"
#endif
