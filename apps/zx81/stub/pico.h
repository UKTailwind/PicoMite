/* pico.h: what picozx81 takes from the Pico SDK's. The attributes place code and data on an RP2040, and mean nothing here */
#ifndef ZX_PICO_H
#define ZX_PICO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define __not_in_flash_func(f) f
#define __in_flash(...)
typedef unsigned int uint;
#endif
