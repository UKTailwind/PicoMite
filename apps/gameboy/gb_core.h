/* gb_core.h: the Game Boy that gb_core.cpp builds from pico-gameboy's core (inc/peanut_gb.h), as gb_app.cpp uses it */
#ifndef GB_CORE_H
#define GB_CORE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define ENABLE_LCD 1
#define ENABLE_SOUND 1
#ifndef GB_CORE_CPP
#define PEANUT_GB_HEADER_ONLY                   /* (its structures and prototypes alone) */
#endif
extern "C" {
#include "minigb_apu.h"
size_t apu_state(void *to, const void *from);   /* gb_apu.c */
}
#undef DMG_CLOCK_FREQ                           /* (both headers have these three, the same) */
#undef SCREEN_REFRESH_CYCLES
#undef VERTICAL_SYNC
#include "game_genie.h"
#ifndef GB_CORE_CPP
#include "peanut_gb.h"
#endif

#ifdef PICOMITE
#define HOT __attribute__((section(".sram.gb")))        /* (code in the program's SRAM part: tools/sdk/README.md) */
#define HOT_BSS __attribute__((section(".sram_bss.gb")))
#else
#define HOT
#define HOT_BSS
#endif

#define CART_RAM_MAX 0x20000                    /* 16 banks of 8 KB */
extern const uint8_t *gb_rom;                   /* the cartridge: a power of 2, which num_rom_banks_mask stays within */
extern bool gb_cheats;                          /* the Game Genie has a code on */
extern uint8_t *gb_cart;                        /* its RAM, CART_RAM_MAX bytes */
extern volatile bool gb_cart_changed;           /* written since this was cleared */
extern GameGenie game_genie;
struct gb_s;
extern struct gb_s gb;

/* the core's own state that is not in struct gb_s */
struct core_extra { uint8_t vblank_delayed, vblank_wait; };
void core_extra_get(struct core_extra *e);
void core_extra_set(const struct core_extra *e);
uint8_t core_rom_read(struct gb_s *g, const uint_fast32_t addr);
uint8_t core_cart_read(struct gb_s *g, const uint_fast32_t addr);
void core_cart_write(struct gb_s *g, const uint_fast32_t addr, const uint8_t val);
#endif
