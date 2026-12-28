/* pico/sync.h: timer_sem's type, and the wait for it (zx81_app.c: the pace) */
#ifndef ZX_SYNC_H
#define ZX_SYNC_H
typedef int semaphore_t;
typedef int mutex_t;
#ifdef __cplusplus
extern "C" {
#endif
void sem_acquire_blocking(semaphore_t *s);
#ifdef __cplusplus
}
#endif
#endif
