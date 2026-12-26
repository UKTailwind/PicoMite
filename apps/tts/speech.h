/* speech.h: SVOX PicoTTS as the program uses it (speech.c): a voice loaded, text said, its samples handed over as they
   are made. Nothing here knows the board, so that make.py can test it on a PC. */
#ifndef SPEECH_H
#define SPEECH_H
#include <stddef.h>
#include <stdint.h>

#define SPEECH_RATE   16000                    /* the samples: 16-bit mono at 16 kHz, every voice */
#define SPEECH_MEMORY 2621440u                 /* what the engine is given (README.md: the most any voice was seen to use) */

typedef struct {
    const char *name, *alias, *country, *language;   /* "en-GB", "en", "gb", "UK English" */
    const char *ta, *sg;                       /* its two files: the text's analysis, and the signal */
    int level;                                 /* the engine's volume at which it is loud and seldom clips: our 100 */
} speech_voice;
extern const speech_voice speech_voices[];
extern const int speech_nvoices;

typedef struct {                               /* per cent: 100 is the voice as it is meant */
    int speed, pitch, volume;
} speech_style;
#define SPEECH_SPEED_MIN  20                   /* (speed and pitch: the engine's own limits) */
#define SPEECH_SPEED_MAX  500
#define SPEECH_PITCH_MIN  50
#define SPEECH_PITCH_MAX  200
#define SPEECH_VOLUME_MIN 0
#define SPEECH_VOLUME_MAX 400

const speech_voice *speech_find(const char *name);   /* by "en-GB", "gb"..., any case; NULL if there is none */

/* The voice loaded from folder ("" or ending in a slash) into memory (SPEECH_MEMORY bytes): 0, or -1 with the reason
   in speech_error(). A voice already loaded goes first. */
int speech_open(const speech_voice *v, const char *folder, void *memory, uint32_t size);
void speech_close(void);
const char *speech_error(void);

/* text (n bytes, UTF-8) said: sink is given the samples as they are made, and tick is called between the engine's
   steps (either may be NULL). When either returns other than 0 the speech is given up: 1. 0: said, but for *skipped
   passages that the engine gave up on (a sentence or so each); -1: the engine's error. */
typedef int (*speech_sink)(const int16_t *s, int n);
typedef int (*speech_tick)(void);
int speech_say(const char *text, size_t n, const speech_style *style, speech_sink sink, speech_tick tick, int *skipped);
extern unsigned speech_longest;               /* the most steps the engine took without a sample (for the tests) */

/* The same a step at a time, which is what speech_say does. speech_begin: 0, or -1; the text stays where it is until it is said.
   speech_step: one step of the engine's, its samples (*n of them, often none) in out. 1: there is more to do; 0: all said, but
   for speech_skipped passages; -1: the engine's error, and the text is given up. speech_stop: given up; 0, or -1 */
#define SPEECH_STEP 64                         /* samples in out: 128 bytes, the most its steps give */
int speech_begin(const char *text, size_t n, const speech_style *style);
int speech_step(int16_t *out, int *n);
int speech_stop(void);
extern int speech_skipped;

/* in (n bytes, UTF-8 or, if it is not that, Windows-1252) as the engine reads it: UTF-8, with the typographer's quotes,
   dashes and spaces made plain. A block from malloc, its length in *len; NULL if there is no room */
char *speech_text(const char *in, size_t n, size_t *len);
char *speech_text_own(char *in, size_t n, size_t *len);   /* the same of a block from malloc of n + 1 bytes or more, which is
                                                             used again, or freed */
#endif
