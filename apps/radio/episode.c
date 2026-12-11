/* episode.c: a podcast's episode for radio.app (radio.h), and a page read whole. MIT License, as pmimg.h.

   An episode is downloaded to the card as fast as the network gives it (8 to 20 times faster than it plays) and
   played from the card as it arrives: one file, written at its end and read wherever the player has got to.
     PATH.part   while it is not all there: a later run takes the download up where it stopped (a Range request)
     PATH        once it is whole (renamed when it is closed)
     PATH.pos    how far it had been played, when it was stopped before its end: the next run goes on from there
   With no address (or the file already whole) it is played from the card alone. source_seek moves within what has
   arrived.

   source_fetch reads a small page (a directory's answer, a feed) while nothing plays: it waits, handing each piece to
   the caller, who may stop it early (a feed's newest episodes are at its start, and a feed can be 30 MB). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "radio.h"
#ifdef WITH_NET
#include <curl/curl.h>
void source_common(void *easy);                 /* source.c: the options every transfer has */
static CURLM *multi;
static CURL *easy;
static char errbuf[CURL_ERROR_SIZE];
#endif

static int fd = -1, active, whole, was_part, tries, state;
static uint32_t have, total, rd;                /* bytes on the card, in all (0: not known), and read by the player */
static char final[300], part[308], posfile[308], address[sizeof sinfo.url];
static uint64_t retry_at;

int episode_active(void) { return active; }

#ifdef WITH_NET
static size_t write_cb(char *p, size_t size, size_t nmemb, void *user) {
    int n = (int)(size * nmemb);
    (void)user;
    if(total == 0) {
        curl_off_t len = -1;
        curl_easy_getinfo(easy, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &len);
        if(len > 0) total = have + (uint32_t)len;
    }
    if(lseek(fd, (off_t)have, SEEK_SET) < 0 || write(fd, p, (size_t)n) != n) {
        snprintf(sinfo.error, sizeof sinfo.error, "the card would not take it (full?)");
        return 0;
    }
    have += (uint32_t)n;
    sinfo.bytes += (uint32_t)n;
    return (size_t)n;
}

static void download(void) {
    if((easy = curl_easy_init()) == NULL) return;
    errbuf[0] = 0;
    curl_easy_setopt(easy, CURLOPT_URL, address);
    source_common(easy);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(easy, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)have);
    if(multi == NULL) multi = curl_multi_init();
    curl_multi_add_handle(multi, easy);
}

static void downloaded(CURLcode result) {
    curl_multi_remove_handle(multi, easy);
    curl_easy_cleanup(easy);
    easy = NULL;
    if(result == CURLE_OK) { whole = 1; total = have; return; }
    if(sinfo.error[0] == 0 || result != CURLE_WRITE_ERROR) snprintf(sinfo.error, sizeof sinfo.error, "%s", errbuf[0] ? errbuf : curl_easy_strerror(result));
    if(result == CURLE_RANGE_ERROR) { have = 0; total = 0; }       /* (the server will not resume: from its start) */
    if(result == CURLE_WRITE_ERROR || ++tries > 10) { tries = 99; return; }   /* (what there is can still be played) */
    sinfo.drops++;
    retry_at = now_us() + 3000000u;
}
#endif

int source_open_episode(const char *url, const char *path) {
    struct stat st;
    FILE *f;
    source_close();
    memset(&sinfo, 0, sizeof sinfo);
    snprintf(final, sizeof final, "%s", path);
    snprintf(part, sizeof part, "%s.part", path);
    snprintf(posfile, sizeof posfile, "%s.pos", path);
    snprintf(sinfo.url, sizeof sinfo.url, "%s", url ? url : path);
    snprintf(address, sizeof address, "%s", url ? url : "");
    have = total = rd = 0;
    whole = was_part = tries = 0;
    retry_at = 0;
    if(stat(final, &st) == 0) {
        fd = open(final, O_RDONLY);
        have = total = (uint32_t)st.st_size;
        whole = 1;
    } else if(url != NULL) {
        if(stat(part, &st) == 0) { fd = open(part, O_RDWR); have = (uint32_t)st.st_size; }
        else fd = open(part, O_RDWR | O_CREAT, 0666);
        was_part = 1;
    }
    if(fd < 0) { snprintf(sinfo.error, sizeof sinfo.error, "cannot open %s", whole || url == NULL ? final : part); return state = SRC_FAILED; }
    if((f = fopen(posfile, "r")) != NULL) {
        unsigned long at = 0;
        if(fscanf(f, "%lu", &at) == 1 && at < have) rd = (uint32_t)at;
        fclose(f);
    }
    active = 1;
    player_live(0);
    sinfo.connects = 1;
#ifdef WITH_NET
    if(!whole) download();
#endif
    return state = SRC_STREAM;
}

int episode_pump(void) {
    static uint8_t buf[4096];
#ifdef WITH_NET
    if(easy == NULL && !whole && tries <= 10 && retry_at && now_us() >= retry_at) { retry_at = 0; download(); }
    /* The sound comes first. One curl_multi_perform takes all that has come (TLS, and the card's writes) and can last
       a third of a second, where player_step decodes for 15 ms at most: at 500 KB/s the sound fell behind and ran dry
       a few seconds in, with half a megabyte there to decode (a Colour Maximite 2 G3, 11 December 2026). So while the
       sound is low the download waits, and the network holds it back. */
    if(easy != NULL && !player_short()) {
        CURLMsg *m;
        int running, left;
        curl_multi_perform(multi, &running);
        while(easy != NULL && (m = curl_multi_info_read(multi, &left)) != NULL)
            if(m->msg == CURLMSG_DONE && m->easy_handle == easy) downloaded(m->data.result);
    }
#endif
    while(rd < have && player_room() >= (int)sizeof buf) {
        int n = have - rd < sizeof buf ? (int)(have - rd) : (int)sizeof buf;
        if(lseek(fd, (off_t)rd, SEEK_SET) < 0 || (n = (int)read(fd, buf, (size_t)n)) <= 0) { tries = 99; whole = 1; have = rd; break; }
        player_feed(buf, n);
        rd += (uint32_t)n;
    }
    if(rd >= have && (whole || tries > 10) && state != SRC_DONE) { player_eof(); state = SRC_DONE; }
    return state;
}

/* where the listener is: the bytes read, less what the player still holds */
static uint32_t played_to(void) {
    uint32_t held = (uint32_t)player_stream_bytes();
    if(pinfo.frames_in && pinfo.rate)
        held += (uint32_t)((uint64_t)player_buffered_ms() * pinfo.bytes_in * (uint32_t)pinfo.rate / pinfo.frames_in / 1000u);
    return rd > held ? rd - held : 0;
}

int hls_seek(int seconds);                      /* source.c: a live HLS station, within what it keeps */

int source_seek(int seconds) {
    int64_t to;
    if(!active) return hls_seek(seconds);
    if(pinfo.frames_in == 0 || pinfo.rate == 0) return -1;
    to = (int64_t)played_to() + (int64_t)seconds * (int64_t)((uint64_t)pinfo.bytes_in * (uint32_t)pinfo.rate / pinfo.frames_in);
    rd = to < 0 ? 0 : to > (int64_t)have ? have : (uint32_t)to;
    player_flush();
    if(state == SRC_DONE) state = SRC_STREAM;
    return 0;
}

int source_progress(uint32_t *got, uint32_t *all, uint32_t *at) {
    if(!active) return -1;
    *got = have;
    *all = total;
    *at = played_to();
    return 0;
}

void episode_close(void) {
    FILE *f;
    if(!active) return;
    active = 0;
#ifdef WITH_NET
    if(easy != NULL) {
        curl_multi_remove_handle(multi, easy);
        curl_easy_cleanup(easy);
        easy = NULL;
    }
#endif
    if(pinfo.ended == 1 || played_to() < 65536) unlink(posfile);   /* heard to its end, or hardly begun */
    else if((f = fopen(posfile, "w")) != NULL) { fprintf(f, "%lu\n", (unsigned long)played_to()); fclose(f); }
    if(fd >= 0) close(fd);
    fd = -1;
    if(whole && was_part && tries <= 10) rename(part, final);
}

#ifdef WITH_NET
struct fetch { int (*sink)(const char *p, int n, void *user); void *user; int stopped; };

static size_t fetch_cb(char *p, size_t size, size_t nmemb, void *user) {
    struct fetch *f = user;
    if(f->sink(p, (int)(size * nmemb), f->user)) { f->stopped = 1; return 0; }
    return size * nmemb;
}

void (*source_fetch_idle)(void);

static int fetch_idle_cb(void *user, curl_off_t dt, curl_off_t dn, curl_off_t ut, curl_off_t un) {
    (void)user; (void)dt; (void)dn; (void)ut; (void)un;
    if(source_fetch_idle) source_fetch_idle();
    return 0;
}

int source_fetch(const char *url, int (*sink)(const char *p, int n, void *user), void *user, char *err, size_t errsize) {
    struct fetch f = { sink, user, 0 };
    char eb[CURL_ERROR_SIZE] = "";
    CURL *h = curl_easy_init();
    CURLcode r;
    long code = 0;
    if(h == NULL) { snprintf(err, errsize, "no memory"); return -1; }
    curl_easy_setopt(h, CURLOPT_URL, url);
    source_common(h);
    curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");           /* (gzip: nine feeds in ten offer it) */
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, fetch_cb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &f);
    curl_easy_setopt(h, CURLOPT_ERRORBUFFER, eb);
    curl_easy_setopt(h, CURLOPT_XFERINFOFUNCTION, fetch_idle_cb);  /* (what is playing goes on while this waits) */
    curl_easy_setopt(h, CURLOPT_NOPROGRESS, 0L);
    r = curl_easy_perform(h);
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(h);
    if(r == CURLE_OK || f.stopped) return 0;
    if(r == CURLE_HTTP_RETURNED_ERROR) snprintf(err, errsize, "the server answered %ld", code);
    else snprintf(err, errsize, "%s", eb[0] ? eb : curl_easy_strerror(r));
    return -1;
}
#else
void (*source_fetch_idle)(void);
int source_fetch(const char *url, int (*sink)(const char *p, int n, void *user), void *user, char *err, size_t errsize) {
    (void)url; (void)sink; (void)user;
    snprintf(err, errsize, "this build has no network");
    return -1;
}
#endif
