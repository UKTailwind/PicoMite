/* dec_faad.c: libfaad3 (single-precision floating point: AAC-LC, SBR and parametric stereo) for codecbench, built
   for two channels without DAB or dynamic range control (make.py fetches it into faad3/). MIT License, as pmimg.h;
   libfaad3 is LGPL-2.1-or-later, so a codecbench.app built with it is LGPL as a whole. */
#include <stddef.h>
#include "codecbench.h"
#include "faad3.h"

static faad_decoder *d;
static faad_stream_info si;

static int fa_open(void) {
    faad_config c;
    faad_status st = faad_config_init(&c, sizeof c);
    if(st < 0) return st;
    c.stream_format = FAAD_STREAM_ADTS;
    c.output_format = FAAD_OUTPUT_16BIT;
    si.sample_rate = 0;
    return faad_decoder_open(&c, NULL, 0, &d);
}

static int fa_decode(const uint8_t *in, int len, int16_t *pcm, frameinfo *fi) {
    uint32_t used = 0, wrote = 0, flags = 0;
    faad_status st = faad_decode_frame(d, in, (uint32_t)len, &used, pcm, PCM_BYTES, &wrote, &flags);
    fi->frames = 0;
    if(st < 0) return st;
    if((flags & FAAD_FRAME_FORMAT_CHANGED) || si.sample_rate == 0) {
        si.struct_size = sizeof si;
        faad_decoder_get_info(d, &si);
    }
    fi->rate = si.sample_rate;
    fi->channels = si.channels;
    fi->frames = si.channels ? wrote / 2 / si.channels : 0;
    fi->flags = ((flags & FAAD_FRAME_SBR) ? FLAG_SBR : 0) | ((flags & FAAD_FRAME_PS) ? FLAG_PS : 0);
    return (int)used;
}

static void fa_close(void) { faad_decoder_close(&d); }

const codec codec_faad = { "faad", "libfaad3", FAAD_VERSION_STRING, KIND_AAC, fa_open, fa_decode, fa_close };
