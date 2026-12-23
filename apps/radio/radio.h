/* radio.h: radio.app's parts (docs/Internet_Radio_Study.md). MIT License, as pmimg.h.

     source.c   where the bytes come from: a station or a file over HTTP or HTTPS (libcurl), or a file on the card;
                ICY titles taken out, playlists followed, a dropped station joined again
     player.c   the stream ring, the frames found in it, the decoder, the resampler, the sound ring and fill
     radio.c    main: the arguments, the loop, the keys and what is printed */
#ifndef RADIO_H
#define RADIO_H
#include <stdint.h>
#include <stddef.h>
#include "codecbench.h"                         /* the decoders' interface (apps/codecbench) */

#ifdef HOST
#include <time.h>
static inline uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)(t.tv_nsec / 1000);
}
#else
#include "cmm2.h"
static inline uint64_t now_us(void) { return cmm2->micros(); }
#endif

/* ---- player.c ---- */
#define OUT_NONE   0                            /* no sound: decoded as fast as the bytes come (a test, a PC) */
#define OUT_PACED  1                            /* no sound, but taken at the rate a sound output would take it */
#define OUT_SOUND  2                            /* audio_start's stream */

typedef struct {
    const codec *dec;                           /* NULL until the stream's kind is known */
    int rate, channels, flags;                  /* the last frame's */
    int out_rate;                               /* the sound's */
    uint64_t bytes_in;                          /* taken from the stream ring by the decoder */
    uint64_t frames_in, frames_out;             /* decoded (at rate), and put in the sound ring (at out_rate): 64 bits,
                                                   as 32 at 48 kHz last only 24.9 hours, and a station plays for days */
    uint32_t decoded;                           /* decoder calls that made sound */
    uint32_t errors, junk;                      /* frames the decoder refused, bytes passed over looking for a frame */
    uint32_t underruns, fills;                  /* fill found the ring short; fill's calls */
    uint64_t decode_us;                         /* in the decoder and the resampler */
    int trim_ppm;                               /* the resampler's correction for the station's clock */
    int ended;                                  /* the source ended and all it sent has been played */
    const char *why;                            /* why it cannot be played, or NULL */
} player_info;
extern player_info pinfo;

int  player_init(int out, uint32_t stream_bytes, uint32_t sound_frames);   /* the sound's rate, or negative */
void player_close(void);
void player_new_stream(void);                   /* what follows is another stream: framing and decoder start again */
void player_flush(void);                        /* what is not yet played is dropped: a jump within a file */
void player_reset(void);                        /* a new station or file */
int  player_room(void);                         /* the bytes the stream ring can take */
void player_feed(const uint8_t *d, int n);      /* (n <= player_room()) */
void player_eof(void);                          /* the source has no more */
void player_live(int on);                       /* a station (its clock followed by the trim), not a file */
int  player_step(void);                         /* decodes while there is room, for 15 ms at most: 1 if it did any */
int  player_buffered_ms(void);                  /* sound decoded and not yet played */
int  player_stream_bytes(void);                 /* in the stream ring and the frame buffer */
int  player_short(void);                        /* the sound decoded is running low, with plenty there to decode: what
                                                   else would take the time (an episode's download) should wait */
void player_volume(int percent);
int  player_wav(const char *name);              /* what is played also to a WAV file: 0, or -1 */
int  player_playing(void);
int  player_starved(void);                      /* the sound has run out (not paused, nor waiting on nothing) */
void player_pause(int on);                      /* silence, and nothing lost, until it is taken off */

/* ---- source.c ---- */
#define SRC_IDLE     0
#define SRC_OPENING  1                          /* connecting, redirects, a playlist being read */
#define SRC_STREAM   2                          /* bytes arriving */
#define SRC_WAIT     3                          /* dropped: joining again shortly (sinfo.wait_s), or when the network is
                                                   back (sinfo.offline) */
#define SRC_DONE     4                          /* a file's end */
#define SRC_FAILED   5

typedef struct {
    char url[1024];                             /* the address in use now, after playlists */
    char name[128], genre[64], title[256];      /* icy-name, icy-genre, StreamTitle */
    char ctype[64];
    int icy_br, metaint, live;                  /* live: no Content-Length */
    uint32_t bytes;                             /* received, titles and all */
    uint32_t connects, drops;
    int title_changed;                          /* set with each new title: radio.c prints it and clears this */
    int stepped;                                /* set to the new rate (kbit/s) when an HLS station is taken at a lower one,
                                                   the link having proved too slow: said and cleared likewise */
    int fails, wait_s, offline;                 /* SRC_WAIT's: the tries failed in a row, the seconds to the next, and 1
                                                   while the network is down (the next waits for it) */
    char error[256];
} source_info;
extern source_info sinfo;

int  source_init(const char *ca_file, int verify, int verbose);
int  source_open(const char *url);
/* An episode: url downloaded to the file path (taken up again where an earlier download stopped) and played from
   it as it arrives; with url NULL, or the file already whole, it is played from the card alone. */
int  source_open_episode(const char *url, const char *path);
int  source_seek(int seconds);                  /* an episode, or a live HLS station within what it still keeps (the
                                                   BBC's: six hours), moved on or back: 0, or -1 if it cannot be */
int  source_behind(int *kept);                  /* a live HLS station: seconds behind its live end, and how many it keeps
                                                   (kept may be NULL); -1 for anything else */
extern int hls_back;                            /* a station is begun this many seconds behind its live end (-back) */
int  source_progress(uint32_t *have, uint32_t *total, uint32_t *at);   /* an episode's bytes on the card, in all, and played to */
/* A page read whole (blocking: nothing is playing), each piece handed to sink, which returns non-zero to stop it
   there. 0, or -1 with why in err. */
int  source_fetch(const char *url, int (*sink)(const char *p, int n, void *user), void *user, char *err, size_t errsize);
int  source_pump(void);                         /* the SRC_ state */
void source_close(void);
/* ---- library.c ---- */
typedef struct { char name[96], url[512], info[48]; } entry;       /* a station or a podcast: info is "AAC 128 GB", or
                                                                      who makes the podcast */
typedef struct { char title[128], date[16], url[1024]; uint32_t bytes; int seconds; } episode;

int  lib_stations(const char *words, entry *out, int max, char *err, size_t errsize);   /* how many, or -1 */
int  lib_podcasts(const char *words, entry *out, int max, char *err, size_t errsize);
int  lib_feed(const char *url, episode *out, int max, char *title, size_t tsize, char *err, size_t errsize);
int  lib_load(const char *file, entry *out, int max);              /* a list on the card, "name|address" a line */
/* the entry called words (-play), or -1. LIB_OWN: among the favourites, the same name, or the same but for what is in
   brackets after it or the words before it ("Radio 4" is "BBC Radio 4 (128k)", never "BBC Radio 4 Extra").
   LIB_FOUND: among what the directory found, the same name, the same but for the brackets, or else the first, the
   most listened to. LIB_LIKE: a favourite with the words anywhere in its name. */
enum { LIB_OWN, LIB_FOUND, LIB_LIKE };
int  lib_named(const char *words, const entry *e, int n, int how);
extern int lib_volume;                                             /* and the last one read's "volume=NN" line, or -1 */
int  lib_save(const char *file, const entry *e, int n, int volume);   /* volume: that line written first, or -1 for none */

/* ---- radio.c, for the screens (ui.c) ---- */
#define FAVS  40
#define FOUND 20
#define EPS   100
extern entry favs[FAVS], subs[FAVS], found[FOUND];
extern episode eps[EPS];
const char *radio_format(char *buf, size_t size);                  /* "AAC, 48000 Hz stereo, 320 kbit/s (Helix AAC)" */
void radio_episode_path(const char *url, const char *datadir, char *path, size_t size);   /* its file in the folder pod */
/* the screens: 0 when the user leaves, 1 if Ctrl-C ended the program; volume is kept in stations.txt */
int  ui_run(const char *datadir, int *volume, int verbose);
extern const char *ui_play;                     /* -play: the station played as the screens open, or NULL */
extern int ui_keys_only;                        /* -keys: the screens laid out for a keyboard, a touch screen not looked for */
int  radio_clock_unset(void);                   /* 1 if the machine's clock has not been set: certificates will fail */
/* A page read whole, each piece handed to sink, which returns non-zero to stop it there. 0, or -1 with why in err.
   It waits; while it does, source_fetch_idle (if set) is called often, so that what is playing can go on. */
extern void (*source_fetch_idle)(void);
#endif
