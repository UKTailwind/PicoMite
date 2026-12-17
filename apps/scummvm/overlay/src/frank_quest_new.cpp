/*
 * FRANK Quest
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-quest
 *
 * Derived from Cabal (https://github.com/project-cabal/cabal).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Route all memory allocations (malloc, new) to PSRAM. SRAM is too
 * small for game engines with large resource files.
 *
 * PicoMite (from the Colour Maximite 2's port): new() with no memory left went
 * round for ever, with Ctrl-C not looked at, so that the board had to be
 * restarted. It says so and ends now.
 */

#include <cstddef>
#include <cstring>
#include <new>
#include <stdlib.h>

#include "cmm2_port.h"

extern "C" {
#include "psram_allocator.h"
int printf(const char *, ...);

void *__wrap_malloc(size_t size) {
    return psram_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size) {
    size_t total = count * size;
    void *ptr = psram_malloc(total);
    if (ptr) memset(ptr, 0, total);
    return ptr;
}

void *__wrap_realloc(void *ptr, size_t size) {
    return psram_realloc(ptr, size);
}

void __wrap_free(void *ptr) {
    psram_free(ptr);
}

} // extern "C"

// Said on the screen too, in a mode set afresh, for five seconds, as the prompt clears it, and in MMBasic's own colours:
// the PicoMite leaves the game's in MAP when a mode is set, and they may have none to write in. The sound's mixing, an
// interrupt, can neither say it nor end the program: it stops there, and the firmware says *** FAULT and restarts
static void no_memory(unsigned size) {
    uint32_t ipsr;
    __asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    if (ipsr & 0x1ff) __builtin_trap();
    cmm2_video v;
    static uint8_t rgb[256 * 3];                        // (the colours are RGB332's)
    for (int i = 0; i < 256; i++) {
        rgb[i * 3] = (i >> 5) * 255 / 7;
        rgb[i * 3 + 1] = (i >> 2 & 7) * 255 / 7;
        rgb[i * 3 + 2] = (i & 3) * 255 / 3;
    }
    cmm2->video_mode(5, 8, &v);
    cmm2->video_palette(0, 256, rgb);
    cmm2->con_screen(1);
    printf("\nScummVM: there is no memory left.\n%u bytes more were needed.\n", size);
    uint64_t start = cmm2->micros();
    while (cmm2->micros() - start < 5000000) if (cmm2->poll()) break;       // (Ctrl-C: at once)
    exit(1);
}

void* operator new(std::size_t size) {
    void* ptr = psram_malloc(size);
    if (!ptr) no_memory((unsigned)size);
    return ptr;
}

void* operator new[](std::size_t size) {
    return operator new(size);
}

void operator delete(void* ptr) noexcept { psram_free(ptr); }
void operator delete[](void* ptr) noexcept { psram_free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { psram_free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { psram_free(ptr); }
