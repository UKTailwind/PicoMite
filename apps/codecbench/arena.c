/* arena.c: the decoders' block of the SRAM on the PicoMite (arena.h; make.py builds it when DEC_ARENA is set).
   MIT License, as pmimg.h.

   Why (measured on a PicoMitePC3 at 315 MHz, 7 December 2026: docs/Internet_Radio_Study.md): a program's heap, its
   .bss and, when the SRAM heap is short, its stack are PSRAM, behind a 16 KB cache. Helix decoding HE-AAC took 59%
   of real time with its 79 KB of state there and 23% with it here; dr_mp3 took 28% with its stack (16 KB of work
   space a frame) in the PSRAM and 10% in the SRAM. The decoders' code matters much less. */
#include "arena.h"
#ifdef DEC_ARENA
uint8_t dec_arena[DEC_ARENA] __attribute__((section(".sram_bss"), aligned(8)));

/* The program runs in thread mode on the process stack with PSPLIM set by the loader (misc/Loader.c, LoaderCall).
   The limit is taken off while the stack pointer moves, because either stack may be the lower one; an interrupt in
   between stacks its frame on whichever the pointer names, which is a whole stack either way. */
__attribute__((naked, section(".sram.arena"))) int stack_call(int (*fn)(void *), void *arg, void *top, void *limit) {
    __asm volatile(
        "push   {r4, r5, r6, lr}    \n"
        "mov    r4, sp              \n"
        "mrs    r5, psplim          \n"
        "movs   r6, #0              \n"
        "msr    psplim, r6          \n"
        "mov    sp, r2              \n"
        "msr    psplim, r3          \n"
        "mov    r6, r0              \n"
        "mov    r0, r1              \n"
        "blx    r6                  \n"
        "movs   r6, #0              \n"
        "msr    psplim, r6          \n"
        "mov    sp, r4              \n"
        "msr    psplim, r5          \n"
        "pop    {r4, r5, r6, pc}    \n");
}
#endif
