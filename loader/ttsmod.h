/* ttsmod.h: the speech module's functions (apps/tts/tts_mod.c, SVOX PicoTTS), as the firmware's PLAY TTS calls them (misc/TTS.c).
   MIT License, as pmimg.h, so that the module, whatever its licence, can include it.

   The module is a PMIMG_KIND_MODULE image, tts.mod, loaded by the first PLAY TTS and kept while the heap lasts. The firmware
   calls each function through LoaderOwnFn (misc/Loader.c), on the module's own stack: so each takes at most four words of
   arguments. fill is the exception: the sound's interrupt calls it, on the main stack.

   The speech is made in the background: step, called from the firmware's housekeeping while the sound is on, works for a
   millisecond or a few, puts what it made into a ring of up to 3 s, and says when it is to be called again (sh->at, sh->wait);
   fill takes it from there. */
#ifndef TTSMOD_H
#define TTSMOD_H
#include <stdint.h>
#include "pmimg.h"

#define TTSMOD_VERSION     1

typedef struct {                               /* what both sides see without a call */
    volatile uint32_t at, wait;                /* step is due wait us after at (the low half of the clock in us) */
    volatile uint32_t now;                     /* the id of the text being said, or 0 */
    volatile uint32_t ended;                   /* the id of the text step says has been said */
    volatile int      cancel;                  /* the firmware's: the sound is off, what is left to say is given up */
} ttsmod_shared;

#define TTSMOD_SAID        1                   /* step: a text has been said (sh->ended), and more follows */
#define TTSMOD_QUIET       2                   /* and nothing follows: the sound can go off */

typedef struct {
    cmm2mod_head head;                         /* CMM2MOD_MAGIC, TTSMOD_VERSION, forget */
    ttsmod_shared *sh;
    void         (*open)(const char *folder);  /* the voices' folder, ending in a slash */
    const char  *(*voice)(const char *name, int speed, int pitch);   /* for the texts that follow (NULL: the voice there is):
                                                  NULL, or why not */
    const char  *(*say)(const char *text, int n, uint32_t id);   /* a text (copied) after those waiting; n < 0: the text of
                                                  the file of that name. NULL, or why not */
    void         (*start)(int rate);           /* the sound is on, at this rate */
    int          (*step)(int tell);            /* 0, or, if tell, one of the above */
    void         (*fill)(int16_t *buf, uint32_t frames);
} ttsmod;

#endif
