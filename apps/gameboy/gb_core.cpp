/* gb_core.cpp: pico-gameboy's Game Boy (inc/peanut_gb.h: the processor, the display, the timers, the cartridges) as this program builds it. The cartridge
   is read straight from the memory it was loaded in, through the Game Genie. On a PicoMite this file's code runs from the SRAM (make.py's --sram), and
   the Game Boy's own memory is there too, as the PSRAM's cache is too small for both. MIT licence, as pico-gameboy. */
#define GB_CORE_CPP
#include "gb_core.h"

HOT_BSS const uint8_t *gb_rom;
HOT_BSS bool gb_cheats;
uint8_t *gb_cart;
volatile bool gb_cart_changed;
GameGenie game_genie;
HOT_BSS uint32_t gb_audio_cycles;

#define PEANUT_GB_ROM_READ(gb, address, offset) (gb_cheats ? game_genie.patch((address), gb_rom[(offset)]) : gb_rom[(offset)])
#include "peanut_gb.h"

HOT_BSS struct gb_s gb;

uint8_t core_rom_read(struct gb_s *g, const uint_fast32_t addr) { (void)g; return gb_rom[addr]; }
uint8_t core_cart_read(struct gb_s *g, const uint_fast32_t addr) { (void)g; return gb_cart[addr & (CART_RAM_MAX - 1)]; }
void core_cart_write(struct gb_s *g, const uint_fast32_t addr, const uint8_t val) {
    uint8_t *p = gb_cart + (addr & (CART_RAM_MAX - 1));
    (void)g;
    if(*p != val) { *p = val; gb_cart_changed = true; }
}

void core_extra_get(struct core_extra *e) { e->vblank_delayed = gb_vblank_irq_delayed; e->vblank_wait = gb_vblank_irq_wait; }
void core_extra_set(const struct core_extra *e) { gb_vblank_irq_delayed = e->vblank_delayed; gb_vblank_irq_wait = e->vblank_wait; }
