/* hot.c: the arrays of the engine's last stage, which makes the samples, in the SRAM and not in the engine's memory, which is
   PSRAM: the FFT goes over them all the time. The engine takes them one by one in sigAllocate; make.py has the linker send that
   call and the engine's own allocator's here (--wrap). There is one engine at a time (speech.c), so they are taken and given back
   together; what does not fit comes from the engine's memory, as without this file. */
#include <stddef.h>
#include <stdint.h>

#define ARENA 34560                            /* (they take 34,552 bytes. With 23,552: 2.1 s for what takes 1.8) */
static uint8_t arena[ARENA] __attribute__((section(".sram_bss"), aligned(8)));
static size_t used;
static int taking;

int __real_sigAllocate(void *mm, void *sig);
void *__real_picoos_allocate(void *mm, size_t size);
void __real_picoos_deallocate(void *mm, void **p);

int __wrap_sigAllocate(void *mm, void *sig) {
    int r;
    used = 0;
    taking = 1;
    r = __real_sigAllocate(mm, sig);
    taking = 0;
    return r;
}

void *__wrap_picoos_allocate(void *mm, size_t size) {
    if(taking) {
        size_t n = (size + 7) & ~(size_t)7;
        if(used + n <= ARENA) {
            used += n;
            return arena + used - n;
        }
    }
    return __real_picoos_allocate(mm, size);
}

void __wrap_picoos_deallocate(void *mm, void **p) {
    if((uint8_t *)*p >= arena && (uint8_t *)*p < arena + ARENA) *p = NULL;
    else __real_picoos_deallocate(mm, p);
}
