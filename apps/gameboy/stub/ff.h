/* ff.h: the part of FatFs pico-gameboy's game_genie.cpp uses, on the loader's file services (gb_files.cpp) */
#ifndef GB_FF_H
#define GB_FF_H
#include <stdint.h>
typedef unsigned int UINT;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_NO_FILE, FR_NO_PATH } FRESULT;
typedef struct { int h; } FIL;
#define FA_READ 0x01
FRESULT f_open(FIL *fp, const char *path, int mode);
FRESULT f_close(FIL *fp);
FRESULT f_read(FIL *fp, void *buf, UINT n, UINT *br);
FRESULT f_lseek(FIL *fp, uint32_t ofs);
#endif
