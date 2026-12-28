/* zx81_roms.h: the ROMs, read from the program's folder at the start (zx81_app.c), in place of picozx81's zx80rom.h, zx81rom.h and zx81x2rom.h */
#ifndef ZX81_ROMS_H
#define ZX81_ROMS_H
#include "pico.h"
#ifdef __cplusplus
extern "C" {
#endif
extern unsigned char zx80rom[4096], zx81rom[8192], zx81x2rom[8192];
#ifdef __cplusplus
}
#endif
#endif
