/* say.c: speech.c on a PC (make.py say, make.py test):
     say VOICES_FOLDER/ VOICE OUT.wav SPEED PITCH VOLUME [-r] TEXT|@FILE
   prints the length, the peak and a checksum of the samples. -r: the text as it is, without speech_text() */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "speech.h"

static int16_t *pcm;
static size_t n, room;
static unsigned long steps;
static int sink(const int16_t *s, int k) {
    if(n + k > room) pcm = realloc(pcm, (room = room * 2 + 65536) * 2);
    memcpy(pcm + n, s, k * 2);
    n += k;
    return 0;
}
static int tick(void) { steps++; return 0; }
static void w32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void w16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }

int main(int argc, char **argv) {
    const speech_voice *v;
    speech_style st;
    uint32_t size = getenv("MEM") ? (uint32_t)atol(getenv("MEM")) : SPEECH_MEMORY;   /* (MEM=bytes: with less, or more) */
    unsigned char *mem = malloc(size);
    char *text, *raw;
    size_t len, clipped = 0;
    uint32_t sum = 2166136261u;
    int peak = 0, skipped, israw = argc > 7 && !strcmp(argv[7], "-r");
    if(argc != 8 + israw || !(v = speech_find(argv[2]))) return printf("usage: see say.c\n"), 2;
    st.speed = atoi(argv[4]); st.pitch = atoi(argv[5]); st.volume = atoi(argv[6]);
    raw = argv[7 + israw];
    len = strlen(raw);
    if(*raw == '@') {
        FILE *f = fopen(raw + 1, "rb");
        raw = malloc(4 << 20);
        len = fread(raw, 1, 4 << 20, f);
        fclose(f);
    }
    text = raw;
    if(!israw) text = speech_text(raw, len, &len);
    memset(mem, 0xA5, size);
    if(speech_open(v, argv[1], mem, size)) return printf("%s\n", speech_error()), 1;
    if(speech_say(text, len, &st, sink, tick, &skipped)) return printf("%s\n", speech_error()), 1;
    speech_close();
    for(size_t i = 0; i < n; i++) {
        sum = (sum ^ (uint16_t)pcm[i]) * 16777619u;
        if(abs(pcm[i]) > peak) peak = abs(pcm[i]);
        clipped += abs(pcm[i]) >= 32767;
    }
    FILE *f = fopen(argv[3], "wb");
    fwrite("RIFF", 4, 1, f); w32(f, 36 + n * 2); fwrite("WAVEfmt ", 8, 1, f); w32(f, 16); w16(f, 1); w16(f, 1);
    w32(f, SPEECH_RATE); w32(f, SPEECH_RATE * 2); w16(f, 2); w16(f, 16); fwrite("data", 4, 1, f); w32(f, n * 2);
    fwrite(pcm, 2, n, f);
    fclose(f);
    printf("%-5s %7.3f s  %8lu samples  peak %5d  clipped %lu  sum %08x  steps %lu, most %u  skipped %d\n", v->name, n / (double)SPEECH_RATE,
           (unsigned long)n, peak, (unsigned long)clipped, (unsigned)sum, steps, speech_longest, skipped);
    return 0;
}
