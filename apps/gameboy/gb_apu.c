/* gb_apu.c: pico-gameboy's Game Boy sound (ext/minigb_apu/minigb_apu.c) as it is, and its state for a saved game: pico-gameboy leaves that out, as its
   sound chip is still set up when a state is loaded in the same run. MIT licence, as minigb_apu. */
#include <stddef.h>
#include "minigb_apu.c"

struct apu_all { struct chan chans[4]; int32_t vol_l, vol_r; uint8_t mem[AUDIO_MEM_SIZE]; };

/* the state copied to `to`, or taken from `from`, either NULL: its size */
size_t apu_state(void *to, const void *from) {
	static struct apu_all a;
	if (to) {
		memset(&a, 0, sizeof(a));
		memcpy(a.chans, chans, sizeof(chans));
		a.vol_l = vol_l;
		a.vol_r = vol_r;
		memcpy(a.mem, audio_mem, sizeof(a.mem));
		memcpy(to, &a, sizeof(a));
	}
	if (from) {
		memcpy(&a, from, sizeof(a));
		memcpy(chans, a.chans, sizeof(chans));
		vol_l = a.vol_l;
		vol_r = a.vol_r;
		memcpy(audio_mem, a.mem, sizeof(a.mem));
	}
	return sizeof(a);
}
