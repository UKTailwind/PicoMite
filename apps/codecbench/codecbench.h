/* codecbench.h: what codecbench.c asks of a decoder (dec_mp3.c, dec_helix.c, dec_faad.c). MIT License, as pmimg.h. */
#ifndef CODECBENCH_H
#define CODECBENCH_H
#include <stdint.h>

#define KIND_MP3 1
#define KIND_AAC 2

#define PCM_FRAMES 2048                         /* the most a frame makes: HE-AAC's 2048 (MP3 1152, AAC-LC 1024) */
#define PCM_BYTES  (PCM_FRAMES * 2 * 2)

#define FLAG_SBR 1
#define FLAG_PS  2

typedef struct {
    int frames, rate, channels, flags;          /* what the frame made: frames of channels samples, at rate */
} frameinfo;

typedef struct {
    const char *id, *name, *version;           /* id: what -d calls it */
    int kind;
    int (*open)(void);                          /* 0, or the decoder's error */
    /* One frame from in[0..len): for AAC a whole ADTS frame, for MP3 as much of the file as is left (up to 16 KB).
       Returns the bytes used (with fi->frames 0 if they made no sound), 0 when no whole frame is left, or a negative
       error of the decoder's own. */
    int (*decode)(const uint8_t *in, int len, int16_t *pcm, frameinfo *fi);
    void (*close)(void);
} codec;

extern const codec codec_drmp3, codec_helix, codec_faad;
#endif
