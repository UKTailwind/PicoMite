/* pico/stdlib.h: what pico-jupiter-ace's menu and file code take from the Pico SDK, the time, on the loader's services
   (ace_pico.c). Nothing else of the SDK is built. */
#ifndef ACE_PICO_STDLIB_H
#define ACE_PICO_STDLIB_H
#include <stdbool.h>
#include <stdint.h>

uint32_t time_us_32(void);
uint64_t time_us_64(void);
void busy_wait_us_32(uint32_t us);              /* (the menu's wait between its keyboard polls: the devices are seen to) */
void busy_wait_ms(uint32_t ms);
void sleep_ms(uint32_t ms);

#endif
