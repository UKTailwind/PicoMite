/* dec_helix.c: RealNetworks' Helix AAC decoder (fixed point: AAC-LC and SBR, no parametric stereo) for codecbench,
   as BackgroundAudio 1.4.4 carries it (make.py fetches it into helix/). MIT License, as pmimg.h; Helix is RPSL. */
#include <stddef.h>
#include <stdlib.h>
#include "codecbench.h"
#include "arena.h"
#include "aacdec.h"

static HAACDecoder h;

/* On the PicoMite (arena.h) its state is in the SRAM, as much of it as the arena holds (measured on a PC3 at
   315 MHz, as shares of real time for AAC-LC and HE-AAC: all in the PSRAM 30% and 70%):
     - an arena of 80000 or more holds all of it (79 KB with SBR): 11% and 23%;
     - one of 52000 or more holds either part, the other coming from the heap: the base (29 KB: all that AAC-LC
       uses) to begin with, 11%, and SBR's part (51 KB) from the first frame that has SBR in it, 32%;
     - a smaller one holds the base only: 11% and 56%. */
#ifdef DEC_ARENA
#include "aaccommon.h"
#define HX_HEAP_PART 56000                      /* (the larger of the two parts, with room) */
static void *hx_heap;
static int hx_sbr_here;                         /* the arena holds SBR's part, not the base */

static int hx_lay(int sbr_here) {
    void *p = dec_arena, *q;
    int sz = DEC_ARENA, qz = HX_HEAP_PART;
    AACDecInfo *a;
    free(hx_heap);
    h = NULL;
    if((q = hx_heap = malloc(HX_HEAP_PART)) == NULL) return -1;
    a = sbr_here ? AllocateBuffersPre(&q, &qz) : AllocateBuffersPre(&p, &sz);
    if(a == NULL || (sbr_here ? InitSBRPre(a, &p, &sz) : InitSBRPre(a, &q, &qz))) { free(hx_heap); hx_heap = NULL; return -1; }
    hx_sbr_here = sbr_here;
    h = (HAACDecoder)a;
    return 0;
}

static int hx_open(void) {
    if(DEC_ARENA >= 80000) return (h = AACInitDecoderPre(dec_arena, DEC_ARENA)) ? 0 : -1;
    return hx_lay(0);
}
#else
static int hx_open(void) {
    h = AACInitDecoder();
    return h ? 0 : -1;
}
#endif

static int hx_decode(const uint8_t *in, int len, int16_t *pcm, frameinfo *fi) {
    unsigned char *p = (unsigned char *)in;
    int left = len, e;
    AACFrameInfo i;
    fi->frames = 0;
    if(h == NULL) return -1;
    e = AACDecode(h, &p, &left, pcm);
    if(e) return e < 0 ? e : -e;
    AACGetLastFrameInfo(h, &i);
#ifdef DEC_ARENA
    if(DEC_ARENA >= 52000 && DEC_ARENA < 80000 && !hx_sbr_here && i.sampRateOut != i.sampRateCore) {
        if(hx_lay(1)) return -1;                /* SBR: its part to the arena, and this frame again */
        p = (unsigned char *)in;
        left = len;
        e = AACDecode(h, &p, &left, pcm);
        if(e) return e < 0 ? e : -e;
        AACGetLastFrameInfo(h, &i);
    }
#endif
    fi->rate = i.sampRateOut;
    fi->channels = i.nChans;
    fi->frames = i.nChans ? i.outputSamps / i.nChans : 0;
    fi->flags = i.sampRateOut != i.sampRateCore ? FLAG_SBR : 0;
    return len - left;
}

static void hx_close(void) {
#ifdef DEC_ARENA
    free(hx_heap);
    hx_heap = NULL;
#else
    AACFreeDecoder(h);
#endif
    h = NULL;
}

const codec codec_helix = { "helix", "Helix AAC", "BackgroundAudio 1.4.4", KIND_AAC, hx_open, hx_decode, hx_close };
