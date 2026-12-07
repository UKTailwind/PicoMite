/* arena.h: the decoders' block of the SRAM on the PicoMite (arena.c). MIT License, as pmimg.h.

   With -DDEC_ARENA=BYTES (80000 holds Helix with SBR) the decoder that is open has dec_arena[] for its state: Helix
   all of it, dr_mp3 the bottom for its drmp3dec and the rest as the stack it decodes on. One decoder is open at a
   time. Without DEC_ARENA (the CMM2, a PC) the decoders use malloc and the caller's stack, as before. */
#ifndef ARENA_H
#define ARENA_H
#include <stdint.h>
#ifdef DEC_ARENA
extern uint8_t dec_arena[DEC_ARENA];
/* fn(arg) on a stack that runs down from top to limit (both multiples of 8); its return */
int stack_call(int (*fn)(void *), void *arg, void *top, void *limit);
#endif
#endif
