/* dec_mp3.c: dr_mp3 for codecbench: the firmware's own dr_mp3.h (make.py copies the tree's into drmp3/), built as
   the firmware builds it but with layers 1 and 2 left in, and called a frame at a time (its low level, which is
   minimp3: the radio would feed it from a ring, not through its file callbacks). MIT License, as pmimg.h; dr_mp3 is
   public domain or MIT-0. */
#include <stdlib.h>
#include "codecbench.h"
#include "arena.h"

/* (the PicoMite's copy includes the firmware's Memory.h, for its file reader's work space: make.py's stands in) */
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DR_MP3_NO_SIMD
#include "dr_mp3.h"

#if DRMP3_VERSION_MINOR >= 7                    /* (the CMM2's 0.7.4 renamed it, and keeps its work space in drmp3dec) */
#define MP3_RATE(i) ((i).sample_rate)
#else
#define MP3_RATE(i) ((i).hz)
#endif

static drmp3dec *dec;

#ifdef DEC_ARENA                                /* (arena.h: the state at the arena's foot, the stack above it) */
#define MP3_STATE ((sizeof(drmp3dec) + 7) & ~7u)
#endif

static int mp3_open(void) {
#ifdef DEC_ARENA
    dec = (drmp3dec *)dec_arena;
#else
    dec = malloc(sizeof(drmp3dec));
#endif
    if(dec == NULL) return -1;
    drmp3dec_init(dec);
    return 0;
}

typedef struct { const uint8_t *in; int len; int16_t *pcm; drmp3dec_frame_info *info; } mp3_call;

static int mp3_frame(void *v) {
    mp3_call *c = v;
    return drmp3dec_decode_frame(dec, c->in, c->len, c->pcm, c->info);
}

static int mp3_decode(const uint8_t *in, int len, int16_t *pcm, frameinfo *fi) {
    drmp3dec_frame_info info;
    mp3_call c = { in, len, pcm, &info };
#ifdef DEC_ARENA
    int n = stack_call(mp3_frame, &c, dec_arena + (DEC_ARENA & ~7), dec_arena + MP3_STATE);
#else
    int n = mp3_frame(&c);
#endif
    fi->frames = n;
    fi->rate = n ? MP3_RATE(info) : 0;
    fi->channels = n ? info.channels : 0;
    fi->flags = 0;
    return info.frame_bytes;
}

static void mp3_close(void) {
#ifndef DEC_ARENA
    free(dec);
#endif
    dec = NULL;
}

const codec codec_drmp3 = { "mp3", "dr_mp3", DRMP3_VERSION_STRING, KIND_MP3, mp3_open, mp3_decode, mp3_close };
