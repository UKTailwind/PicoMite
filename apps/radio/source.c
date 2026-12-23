/* source.c: where radio.app's bytes come from (radio.h). MIT License, as pmimg.h.

   - A file on the card: read as the stream ring has room.
   - An address: libcurl (apps/curl's build of it, with mbedTLS and zlib, on apps/curl/port's sockets), one transfer
     at a time, pumped from the main loop and never waited on. Redirects are followed. "ICY 200 OK" is taken as
     HTTP's. A transfer that has more than the stream ring can take is paused, and resumed when there is room.
   - What arrives is sound unless its Content-Type or its first bytes say text: then it is a playlist (.m3u, .pls),
     read whole, and its first address opened in its place.
   - A station's titles: asked for with Icy-MetaData: 1, and taken out of the sound every icy-metaint bytes.
   - HLS (a playlist with #EXT-X- lines: the BBC's stations, and 6% of all): from a master playlist the variant with
     the highest BANDWIDTH within hls_max is taken (one without video if there is one); the media playlist's
     segments are fetched one after another, starting three from the end of a live one, and the playlist read
     again when they run out. A segment is MPEG-TS (the audio stream's PES packets taken out) or packed audio (its
     ID3 tag passed over); fragmented MP4 and encrypted segments are refused.
   - A station that drops is joined again from its own address, the one asked for: the playlists, redirects and
     HLS master are read again, so that an address found on the way with a token that has run out (or a server
     that turns away who stayed too long: a day, often) is not asked again. What had arrived goes on playing
     meanwhile, and the player finds the next frame in what comes after. Once it has played it is tried after
     1 s, then 2, 4, 8, 15 and 30 s, and every 30 s from then on, for as long as it takes; while the network is
     down (net_poll) the tries wait for it, uncounted. One that has never played is given up after eight tries.
   - A live station that has gone quiet is dropped and joined again: when nothing has come for 10 s on a transfer
     that is not held back (by the stream ring being full), or the sound has been out for 15 s (a trickle too slow
     for it, an HLS playlist that no longer moves, what comes not sound). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <unistd.h>
#include "radio.h"
#ifdef WITH_NET
#include <curl/curl.h>
#ifdef HOST
static void ca_apply(CURL *handle, const char *bundle) { (void)handle; (void)bundle; }  /* (a PC: the system's own) */
#else
void ca_apply(CURL *handle, const char *bundle);                /* ca.c */
#endif
#endif

#define AGENT    "radio.app/0.1"
#define TEXT_MAX (768 << 10)                    /* (the BBC's playlist of six hours is 217 KB) */

int episode_active(void);                       /* episode.c */
int episode_pump(void);
void episode_close(void);

source_info sinfo;
int hls_max = 400000;                           /* the highest BANDWIDTH taken from an HLS master playlist (-bw) */
int hls_back;                                   /* -back: a station is begun this many seconds behind its live end */
#ifndef WITH_NET
int hls_seek(int seconds) { (void)seconds; return -1; }
int source_behind(int *kept) { (void)kept; return -1; }
#endif
#define QUIET_S   10                            /* nothing come for this long on a transfer: dropped */
#define STARVED_S 15                            /* a live station's sound out for this long: dropped */

static int state, verbose, verify, depth, fails, retry_s;
static const char *ca_file;
static uint64_t retry_at, stream_t, got_t, sound_t;     /* got_t: when the transfer last gave bytes (or began);
                                                           sound_t: when a live station's sound was last playing */
static int fd = -1, fd_ts;

/* rel as an address of its own, from the address it was found at (a playlist's line, a redirect) */
static void url_join(char *out, size_t size, const char *base, const char *rel) {
    const char *p = strstr(base, "://"), *host_end, *q;
    if(strstr(rel, "://") != NULL || p == NULL) { snprintf(out, size, "%s", rel); return; }
    host_end = strchr(p + 3, '/');
    if(host_end == NULL) host_end = base + strlen(base);
    if(rel[0] == '/' && rel[1] == '/') { snprintf(out, size, "%.*s%s", (int)(p + 1 - base), base, rel); return; }
    if(rel[0] == '/') { snprintf(out, size, "%.*s%s", (int)(host_end - base), base, rel); return; }
    q = base + strcspn(base, "?#");                             /* the folder: up to the last / before any query */
    while(q > host_end && q[-1] != '/') q--;
    if(q <= host_end) snprintf(out, size, "%.*s/%s", (int)(host_end - base), base, rel);
    else snprintf(out, size, "%.*s%s", (int)(q - base), base, rel);
}

static int has_played(void) { return sinfo.connects > 0 && pinfo.decoded > 0; }

/* the station dropped: joined again after a wait (source_pump), or given up if it has never played */
static void retry(const char *why) {
    static const uint8_t played_wait[] = { 1, 2, 4, 8, 15, 30 };
    if(why != NULL) snprintf(sinfo.error, sizeof sinfo.error, "%s", why);
    ++fails;
    if(!has_played()) {
        if(fails > 8) { state = SRC_FAILED; return; }
        retry_s = fails < 4 ? 1 << (fails - 1) : 8;
    } else
        retry_s = played_wait[fails <= 6 ? fails - 1 : 5];
    retry_at = now_us() + (uint64_t)retry_s * 1000000u;
    sinfo.fails = fails;
    sinfo.wait_s = retry_s;
    state = SRC_WAIT;
}

/* ---- an HLS segment's sound taken out of it ---- */
static uint32_t seg_skip;
static uint8_t ts[188], head[376];
static int ts_fill, head_len, seg_kind;         /* seg_kind: 0 not known yet, 1 MPEG-TS, 2 packed audio, 3 not playable */
static int pmt_pid, audio_pid;
static uint32_t id3_skip;

/* one transport stream packet: the PAT names the PMT, the PMT the audio stream (ADTS AAC, or MPEG audio), and that
   stream's PES packets carry the frames */
static void ts_packet(const uint8_t *p) {
    const uint8_t *end = p + 188, *s, *q, *e;
    int pid = ((p[1] & 0x1F) << 8) | p[2], afc = (p[3] >> 4) & 3, off = 4, pusi = p[1] & 0x40;
    if(p[0] != 0x47 || !(afc & 1)) return;
    if(afc & 2) off += 1 + p[4];
    if(off >= 188) return;
    if(pusi && (pid == 0 || (pmt_pid && pid == pmt_pid))) {
        s = p + off + 1 + p[off];                               /* (past the pointer field) */
        if(s + 12 > end) return;
        e = s + 3 + (((s[1] & 0x0F) << 8) | s[2]) - 4;          /* (the CRC left off) */
        if(e > end) e = end;
        if(pid == 0 && s[0] == 0x00) {
            for(q = s + 8; q + 4 <= e; q += 4)
                if(q[0] || q[1]) { pmt_pid = ((q[2] & 0x1F) << 8) | q[3]; break; }
        } else if(pid != 0 && s[0] == 0x02) {
            for(q = s + 12 + (((s[10] & 0x0F) << 8) | s[11]); q + 5 <= e; q += 5 + (((q[3] & 0x0F) << 8) | q[4]))
                if(q[0] == 0x0F || q[0] == 0x03 || q[0] == 0x04) { audio_pid = ((q[1] & 0x1F) << 8) | q[2]; break; }
        }
    } else if(audio_pid && pid == audio_pid) {
        if(pusi) {
            if(off + 9 > 188 || p[off] || p[off + 1] || p[off + 2] != 1) return;
            off += 9 + p[off + 8];
            if(off >= 188) return;
        }
        player_feed(p + off, 188 - off);
    }
}

static void demux(const uint8_t *p, int n);

/* what the segment is, from its first bytes */
static void seg_decide(void) {
    int n = head_len;
    if(n >= 4 && head[0] == 0x47 && (n < 189 || head[188] == 0x47)) seg_kind = 1;
    else if(n >= 10 && !memcmp(head, "ID3", 3)) {
        seg_kind = 2;
        id3_skip = 10u + ((uint32_t)(head[6] & 0x7F) << 21 | (uint32_t)(head[7] & 0x7F) << 14 | (uint32_t)(head[8] & 0x7F) << 7 | (head[9] & 0x7F)) + ((head[5] & 0x10) ? 10u : 0u);
    } else if(n >= 2 && head[0] == 0xFF && (head[1] & 0xE0) == 0xE0) seg_kind = 2;
    else seg_kind = 3;
    head_len = 0;
    demux(head, n);
}

static void demux(const uint8_t *p, int n) {
    int k;
    if(seg_skip) {                              /* (a segment fetched again: what the first try had given) */
        k = (uint32_t)n < seg_skip ? n : (int)seg_skip;
        seg_skip -= (uint32_t)k;
        p += k;
        n -= k;
    }
    if(seg_kind == 0) {
        k = n < (int)sizeof head - head_len ? n : (int)sizeof head - head_len;
        memcpy(head + head_len, p, (size_t)k);
        head_len += k;
        p += k;
        n -= k;
        if(head_len < (int)sizeof head) return;
        seg_decide();
    }
    if(seg_kind == 1) {
        while(n > 0) {
            if(ts_fill == 0 && n >= 188 && p[0] == 0x47) { ts_packet(p); p += 188; n -= 188; continue; }
            if(ts_fill == 0 && p[0] != 0x47) { p++; n--; continue; }       /* (lost: on to a sync byte) */
            k = n < 188 - ts_fill ? n : 188 - ts_fill;
            memcpy(ts + ts_fill, p, (size_t)k);
            p += k;
            n -= k;
            if((ts_fill += k) == 188) { ts_packet(ts); ts_fill = 0; }
        }
    } else if(seg_kind == 2) {
        if(id3_skip) {
            k = (uint32_t)n < id3_skip ? n : (int)id3_skip;
            id3_skip -= (uint32_t)k;
            p += k;
            n -= k;
        }
        if(n > 0) player_feed(p, n);
    }
}

/* a segment's end: what is left of a short one decided and sent, and the next starts afresh */
static int demux_end(void) {
    int kind;
    if(seg_kind == 0 && head_len > 0) seg_decide();
    kind = seg_kind;
    seg_kind = ts_fill = head_len = 0;
    id3_skip = 0;
    return kind;
}

#ifdef WITH_NET
static CURLM *multi;
static CURL *easy;
static struct curl_slist *hdrs, *aliases;
static char errbuf[CURL_ERROR_SIZE];
static int mode, paused, want;                  /* mode: 0 not known yet, 1 sound, 2 text, 3 an HLS segment; want: the
                                                   same, asked of start() (0: whichever it turns out to be) */
static char *text;
static int text_len;
static int icy_left, meta_len, meta_got;
static char meta[4081];

static int start(const char *url, int what);

/* ---- HLS ---- */
enum { H_OFF, H_PLAYLIST, H_SEGMENT, H_IDLE };
static int hls, hls_endlist, hls_changed, hls_tries, hls_missed;
/* The rate of an HLS station that offers several. Its master playlist lists them: the highest within hls_max is
   taken, and if the sound then runs dry twice in a minute and a half the next one down is (the link, not the
   station, is what is short), and so on down. A media playlist of a Unified Streaming origin (the BBC's:
   .../name.isml/name-audio=96000.norewind.m3u8) has its master beside it (.../name.isml/.m3u8): that is tried in
   its place, so that the highest rate is what plays whichever of them the directory named. */
static char given[sizeof sinfo.url];            /* the address asked for, while its master is tried in its place */
static char master[sizeof sinfo.url];           /* the master the variant playing came from, or "" */
static int trying_master, no_lower;
static long cur_bw, hls_cap, stepping;          /* the variant's BANDWIDTH; the most to take now (0: hls_max); and the
                                                   one stepped down from, until the next is chosen */
static uint32_t dry_seen;
static int dry_count;
static uint64_t dry_first;
static int start(const char *url, int what);
static uint64_t hls_hold;                       /* no segment asked for before then: a second after one failed */
static char *pl, pl_url[sizeof sinfo.url];      /* the media playlist, and where it came from */
static int pl_len;
static long hls_first, hls_count, hls_next = -1, hls_target;
static long hls_resume = -1;                    /* joined again: the segment to go on from, if it had been gone back in */
static char origin[sizeof sinfo.url];           /* the address asked for (source_open's): what a drop is joined from */
static uint64_t hls_loaded;
static long seg_ms = 6000;                      /* a segment's length, from the playlist's first #EXTINF */
static uint32_t seg_got, seg_size;
/* an attribute's value in a tag's line: BANDWIDTH=128000, or NULL */
static const char *attr(const char *line, const char *name) {
    size_t n = strlen(name);
    const char *p = line;
    while((p = strstr(p, name)) != NULL) {
        if((p == line || p[-1] == ',' || p[-1] == ':') && p[n] == '=') return p + n + 1;
        p += n;
    }
    return NULL;
}

/* in the long searches of a playlist (the BBC's lists six hours): the firmware's poll every 2 ms, which feeds a Bluetooth
   speaker */
static void breathe(void) {
#ifndef HOST
    static uint64_t last;
    uint64_t now = now_us();
    if(now - last >= 2000) { last = now; cmm2->net_poll(); }
#endif
}

/* the media playlist's segment numbered seq: 1 with its address, 0 if the playlist does not reach it. Looked for from
   whichever end is nearer: a live station's next is among the last of the BBC's six hours */
static int hls_find(long seq, char *url, size_t size) {
    const char *p, *e;
    char rel[sizeof sinfo.url];
    long n;
    if(pl == NULL || seq < hls_first || seq >= hls_first + hls_count) return 0;
    if(seq - hls_first > hls_count / 2) {
        n = hls_first + hls_count - 1;
        for(e = pl + pl_len; e > pl; e = p) {
            while(e > pl && (e[-1] == '\r' || e[-1] == '\n')) e--;
            for(p = e; p > pl && p[-1] != '\r' && p[-1] != '\n'; ) p--;
            if(e > p && *p != '#' && n-- == seq) goto found;
            breathe();
        }
        return 0;
    }
    n = hls_first;
    for(p = pl; *p; p = e + strspn(e, "\r\n")) {
        e = p + strcspn(p, "\r\n");
        if(*p != '#' && e > p && n++ == seq) goto found;
        breathe();
    }
    return 0;
found:
    snprintf(rel, sizeof rel, "%.*s", (int)(e - p), p);
    url_join(url, size, pl_url, rel);
    return 1;
}

/* a playlist's lines gone through once, for all that is wanted of them */
typedef struct { int master, map, endlist; const char *key; long first, target, count; double inf; } hls_lines;
static void hls_scan(const char *p, hls_lines *s) {
    const char *e;
    memset(s, 0, sizeof *s);
    s->target = 6;
    for(; *p; p = e + strspn(e, "\r\n")) {
        e = p + strcspn(p, "\r\n");
        breathe();
        if(*p != '#') { if(e > p) s->count++; continue; }
        if(strncmp(p, "#EXT", 4) != 0) continue;
        if(s->inf == 0 && !strncmp(p, "#EXTINF:", 8)) s->inf = atof(p + 8);
        else if(!strncmp(p, "#EXT-X-STREAM-INF", 17)) s->master = 1;
        else if(s->key == NULL && !strncmp(p, "#EXT-X-KEY", 10)) s->key = p;
        else if(!strncmp(p, "#EXT-X-MAP", 10)) s->map = 1;
        else if(!strncmp(p, "#EXT-X-MEDIA-SEQUENCE:", 22)) s->first = atol(p + 22);
        else if(!strncmp(p, "#EXT-X-TARGETDURATION:", 22)) s->target = atol(p + 22);
        else if(!strncmp(p, "#EXT-X-ENDLIST", 14)) s->endlist = 1;
    }
}

static void hls_fail(const char *why) {
    if(trying_master) {                         /* (no master there after all: the address as it was given) */
        trying_master = 0;
        hls = H_OFF;
        depth = 0;
        start(given, 0);
        return;
    }
    snprintf(sinfo.error, sizeof sinfo.error, "%s", why);
    hls = H_OFF;
    state = SRC_FAILED;
}

/* a playlist with #EXT-X- lines, read whole into text: a master's variant chosen and fetched, or a media playlist kept */
static void hls_playlist(const char *from) {
    char *line, *save = NULL;
    hls_lines s;
    hls_scan(text, &s);
    if(s.master) {
        char best[sizeof sinfo.url] = "", next[sizeof sinfo.url];
        long bw = 0, best_bw = -1, most = hls_cap > 0 && hls_cap < hls_max ? hls_cap : hls_max;
        int video = 0, best_video = 1, pending = 0;
        for(line = strtok_r(text, "\r\n", &save); line != NULL; line = strtok_r(NULL, "\r\n", &save)) {
            if(!strncmp(line, "#EXT-X-STREAM-INF", 17)) {
                const char *v = attr(line, "BANDWIDTH");
                bw = v ? atol(v) : 0;
                video = attr(line, "RESOLUTION") != NULL;
                pending = 1;
            } else if(*line != '#' && *line && pending) {
                /* better: no video over video; then within the most to take the highest, over it the lowest */
                int better = best_bw < 0 || video < best_video ||
                             (video == best_video && (bw <= most ? (best_bw > most || bw > best_bw) : (best_bw > most && bw < best_bw)));
                if(better) { best_bw = bw; best_video = video; snprintf(best, sizeof best, "%s", line); }
                pending = 0;
            }
        }
        if(!best[0]) { hls_fail("an HLS playlist with no stream in it"); return; }
        if(++depth > 5) { hls_fail("playlists within playlists"); return; }
        url_join(next, sizeof next, from, best);
        trying_master = 0;
        snprintf(master, sizeof master, "%s", from);
        if(stepping) {                          /* (stepped down: to this, or there is none lower) */
            if(best_bw >= stepping) no_lower = 1;
            else sinfo.stepped = (int)(best_bw / 1000);
            stepping = 0;
        }
        cur_bw = best_bw;
        sinfo.icy_br = (int)(best_bw / 1000);
        hls = H_PLAYLIST;
        start(next, 2);
        return;
    }
    if(s.key != NULL) {
        const char *m = attr(s.key, "METHOD");
        if(m != NULL && strncmp(m, "NONE", 4) != 0) { hls_fail("an encrypted HLS station"); return; }
    }
    if(s.map) { hls_fail("an HLS station in fragmented MP4: not played yet"); return; }
    {
        long first = s.first, count = s.count, old_end = hls_first + hls_count;
        char *copy = realloc(pl, (size_t)text_len + 1);
        if(copy == NULL) { hls_fail("no memory for the playlist"); return; }
        pl = copy;
        for(int at = 0; at <= text_len; at += 16384) {
            memcpy(pl + at, text + at, (size_t)(text_len + 1 - at > 16384 ? 16384 : text_len + 1 - at));
            breathe();
        }
        pl_len = text_len;
        snprintf(pl_url, sizeof pl_url, "%s", from);
        hls_target = s.target < 1 ? 1 : s.target;
        hls_endlist = s.endlist;
        if(count == 0) { hls_fail("an HLS playlist with no segments"); return; }
        seg_ms = s.inf > 0.5 ? (long)(s.inf * 1000.0) : hls_target * 1000;
        hls_changed = hls_next < 0 || first + count != old_end;
        hls_first = first;
        hls_count = count;
        if(hls_next < 0) {                      /* the start: a live one three segments from its end */
            if(hls_resume >= first && hls_resume < first + count) hls_next = hls_resume;   /* (joined again behind live: where it was) */
            else {
                hls_next = hls_endlist || count <= 3 ? first : first + count - 3;
                if(hls_back > 0 && !hls_endlist) {  /* (begun behind: as far back as asked, or as the playlist goes) */
                    hls_next -= (long)hls_back * 1000 / seg_ms;
                    if(hls_next < first) hls_next = first;
                }
            }
            hls_resume = -1;
            dry_seen = pinfo.underruns;         /* (a drop's silence is not the link being too slow) */
            dry_count = 0;
            sinfo.live = !hls_endlist;
            player_live(0);                     /* (the rings' level is ours to set here: no trim) */
            sinfo.connects++;
            stream_t = now_us();
        } else if(hls_next < first) {           /* fell behind what the playlist still lists */
            sinfo.drops++;
            hls_next = first;
        }
        hls_loaded = now_us();
        hls = H_IDLE;
        state = SRC_STREAM;
    }
}

/* ---- going back: a live HLS playlist lists what the station still keeps (the BBC's: six hours), and any of it
   can be played. The segment being heard is taken as the one before the next to fetch, less what the stream ring
   holds; the playlist is read again only when the next one is not in it, so its end is older than the live end by
   the time since it was read. ---- */
static long hls_heard(void) {
    long behind = seg_size ? (long)((uint32_t)player_stream_bytes() / seg_size) : 0;
    long at = hls_next - 1 - behind;
    return at < hls_first ? hls_first : at;
}

/* seconds behind the live end, and (kept) how far back the station goes; -1 if it is not a live HLS station */
int source_behind(int *kept) {
    long end = hls_first + hls_count - 1;
    if(hls == H_OFF || pl == NULL || hls_next < 0 || hls_endlist) return -1;
    if(kept) *kept = (int)(hls_count * seg_ms / 1000);
    return (int)((end - hls_heard()) * seg_ms / 1000 + (long)((now_us() - hls_loaded) / 1000000u));
}

/* back (negative) or on by so many seconds, within what the playlist lists; to its live end if that is nearer:
   0, or -1 if this is not a live HLS station */
int hls_seek(int seconds) {
    long to, live = hls_first + hls_count - 3;
    if(hls == H_OFF || pl == NULL || hls_next < 0 || hls_endlist) return -1;
    to = hls_heard() + (long)seconds * 1000 / seg_ms;
    if(to > live) to = live;
    if(to < hls_first) to = hls_first;
    if(hls == H_SEGMENT && easy != NULL) {      /* (the segment on its way is not wanted) */
        curl_multi_remove_handle(multi, easy);
        curl_easy_cleanup(easy);
        easy = NULL;
        hls = H_IDLE;
    }
    demux_end();
    player_flush();
    hls_next = to;
    hls_tries = hls_missed = 0;
    hls_hold = 0;
    dry_count = 0;
    if(state == SRC_DONE) state = SRC_STREAM;
    return 0;
}

/* the link has proved too slow for the variant playing: the master again, for the next one down */
static void step_down(void) {
    if(easy != NULL) {
        curl_multi_remove_handle(multi, easy);
        curl_easy_cleanup(easy);
        easy = NULL;
    }
    stepping = cur_bw;
    hls_cap = cur_bw - 1;
    hls = H_OFF;
    depth = 0;
    dry_count = 0;
    player_new_stream();                        /* (another stream's frames follow: the decoder starts again) */
    start(master, 0);
}

/* between transfers: the next segment if the playlist has it and the stream ring has room for one, the playlist
   again when it has run out (after its target duration, or half that if it had not changed) */
static void hls_step(void) {
    static long looked = -1;                    /* the segment last looked for, in the playlist read when, and whether it was there: */
    static uint64_t looked_at;                  /* the search is 20 ms and more of the BBC's six hours, too long for every pass */
    static int there;
    char url[sizeof sinfo.url];
    if(now_us() < hls_hold) return;
    if(looked != hls_next || looked_at != hls_loaded) {
        there = hls_find(hls_next, url, sizeof url);
        looked = hls_next;
        looked_at = hls_loaded;
    }
    if(there) {
        uint32_t need = seg_size + seg_size / 4 > (96u << 10) ? seg_size + seg_size / 4 : 96u << 10;
        if((uint32_t)player_room() < need && player_stream_bytes() > (32 << 10)) return;
        hls_find(hls_next, url, sizeof url);
        hls = H_SEGMENT;
        seg_skip = hls_tries ? seg_got : 0;
        seg_got = 0;
        start(url, 3);
    } else if(hls_endlist) {
        player_eof();
        hls = H_OFF;
        state = SRC_DONE;
    } else if(now_us() - hls_loaded >= (uint64_t)(hls_changed ? hls_target * 1000000 : hls_target * 500000)) {
        hls = H_PLAYLIST;
        start(pl_url, 2);
    }
}

/* sinfo.url opened: source_open's, and a drop's joined again */
static void begin_net(void) {
    hls = H_OFF;
    master[0] = 0;
    trying_master = 0;
    depth = 0;
    {   /* (a Unified Streaming media playlist: its master first, see above) */
        const char *p = strstr(sinfo.url, ".isml/");
        size_t n = strlen(sinfo.url);
        if(p != NULL && n > 5 && !strcasecmp(sinfo.url + n - 5, ".m3u8") && strcmp(p + 6, ".m3u8") != 0 && strchr(p + 6, '/') == NULL) {
            snprintf(given, sizeof given, "%s", sinfo.url);
            snprintf(sinfo.url + (p + 6 - sinfo.url), sizeof sinfo.url - (size_t)(p + 6 - sinfo.url), ".m3u8");
            trying_master = 1;
        }
    }
    start(sinfo.url, 0);
}

/* The station as it is given up, to be joined again from its own address after retry's wait (source_pump). A live
   HLS station that had been gone back in (90 s or more behind) goes on from where it was, if its playlist still has
   it; one at its live end starts there again. */
static void drop(const char *why) {
    int behind = source_behind(NULL);
    hls_resume = behind >= 90 ? hls_next : -1;
    if(easy != NULL) {
        curl_multi_remove_handle(multi, easy);
        curl_easy_cleanup(easy);
        easy = NULL;
    }
    hls = H_OFF;
    sinfo.drops++;
    retry(why);
}

/* an HLS station's transfers keep failing: one that has played is joined again, as a plain stream is; one that has
   never played is given up */
static void hls_lost(const char *why) {
    if(trying_master || !has_played()) { hls_fail(why); return; }
    fails = 0;
    drop(why);
}

/* an HLS transfer has ended */
static void hls_finished(CURLcode result, const char *from, const char *why) {
    if(hls == H_PLAYLIST) {
        if(result == CURLE_OK && mode == 2) { fails = 0; retry_s = 0; hls_playlist(from); return; }
        if(pl != NULL) { hls = H_IDLE; hls_loaded = now_us(); hls_changed = 0; if(++fails > 8) hls_lost(why); return; }   /* (read it again shortly) */
        hls = H_OFF;
        retry(why);
        return;
    }
    if(result == CURLE_OK) {
        if(demux_end() == 3) { hls_fail("HLS segments that are neither MPEG-TS nor packed audio"); return; }
        seg_size = seg_got;
        hls_next++;
        hls_tries = hls_missed = 0;
        fails = 0;
    } else {
        hls_hold = now_us() + 1000000u;
        if(++hls_tries >= 3) {                  /* this one will not come: on to the next */
            demux_end();
            sinfo.drops++;
            hls_next++;
            hls_tries = 0;
            if(++hls_missed >= 4) {             /* nor will any: the station is not sending */
                char msg[sizeof sinfo.error];
                snprintf(msg, sizeof msg, "its segments do not come (%.200s)", why);
                hls_lost(msg);
                return;
            }
        }
    }
    hls = H_IDLE;
}

/* StreamTitle='...'; out of a block of ICY metadata */
static void title(void) {
    char *s = strstr(meta, "StreamTitle='"), *e, t[sizeof sinfo.title];
    size_t i, n;
    if(s == NULL) return;
    s += 13;
    if((e = strstr(s, "';")) == NULL) e = s + strlen(s);
    n = (size_t)(e - s) < sizeof t - 1 ? (size_t)(e - s) : sizeof t - 1;
    for(i = 0; i < n; i++) t[i] = (unsigned char)s[i] < 32 ? ' ' : s[i];
    t[n] = 0;
    if(strcmp(t, sinfo.title) != 0) { strcpy(sinfo.title, t); sinfo.title_changed = 1; }
}

/* the sound, with the titles taken out: icy-metaint bytes of sound, a length byte (x 16), that much text, again */
static void sound(const uint8_t *p, int n) {
    int k;
    if(sinfo.metaint <= 0) { player_feed(p, n); return; }
    while(n > 0) {
        if(icy_left > 0) {
            k = n < icy_left ? n : icy_left;
            player_feed(p, k);
            icy_left -= k;
        } else if(meta_len < 0) {
            meta_len = *p * 16;
            meta_got = 0;
            k = 1;
            if(meta_len == 0) { meta_len = -1; icy_left = sinfo.metaint; }
        } else {
            k = n < meta_len - meta_got ? n : meta_len - meta_got;
            memcpy(meta + meta_got, p, (size_t)k);
            if((meta_got += k) == meta_len) {
                meta[meta_len] = 0;
                title();
                meta_len = -1;
                icy_left = sinfo.metaint;
            }
        }
        p += k;
        n -= k;
    }
}

static int has(const char *s, const char *word) { return strstr(s, word) != NULL; }

static size_t write_cb(char *p, size_t size, size_t nmemb, void *user) {
    int n = (int)(size * nmemb);
    (void)user;
    got_t = now_us();
    if(mode == 0 && want) {
        mode = want;
        text_len = 0;
        if(text == NULL && (text = malloc(TEXT_MAX + 1)) == NULL) return 0;
    }
    if(mode == 0) {
        curl_off_t len = -1;
        const char *c = sinfo.ctype;
        curl_easy_getinfo(easy, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &len);
        if(has(c, "mpegurl") || has(c, "scpls") || has(c, "text/") || has(c, "html") || has(c, "xml") ||
           (n >= 7 && (!memcmp(p, "#EXTM3U", 7) || !strncasecmp(p, "[playli", 7)))) {
            mode = 2;
            text_len = 0;
            if(text == NULL && (text = malloc(TEXT_MAX + 1)) == NULL) return 0;
        } else {
            mode = 1;
            sinfo.live = len < 0;
            player_live(sinfo.live);
            icy_left = sinfo.metaint;
            meta_len = -1;
            sinfo.connects++;
            stream_t = now_us();
            state = SRC_STREAM;
        }
    }
    if(mode == 2) {
        if(text_len + n > TEXT_MAX) return 0;
        memcpy(text + text_len, p, (size_t)n);
        text_len += n;
        breathe();                              /* (the BBC's 10 KB unpacks to 217) */
        return (size_t)n;
    }
    if(player_room() < n) { paused = 1; return CURL_WRITEFUNC_PAUSE; }
    if(mode == 3) {
        demux((const uint8_t *)p, n);
        seg_got += (uint32_t)n;
        sinfo.bytes += (uint32_t)n;
        return (size_t)n;
    }
    sound((const uint8_t *)p, n);
    sinfo.bytes += (uint32_t)n;
    return (size_t)n;
}

/* a header's value, if the line is that header */
static const char *header(const char *line, const char *name) {
    size_t n = strlen(name);
    if(strncasecmp(line, name, n) != 0 || line[n] != ':') return NULL;
    line += n + 1;
    while(*line == ' ' || *line == '\t') line++;
    return line;
}

static size_t header_cb(char *b, size_t size, size_t nmemb, void *user) {
    char line[256];
    const char *v;
    size_t n = size * nmemb, k = n < sizeof line - 1 ? n : sizeof line - 1;
    (void)user;
    memcpy(line, b, k);
    while(k && (line[k - 1] == '\r' || line[k - 1] == '\n' || line[k - 1] == ' ')) k--;
    line[k] = 0;
    if(!strncmp(line, "HTTP/", 5) || !strncmp(line, "ICY ", 4)) {   /* a new answer (after a redirect, too) */
        sinfo.ctype[0] = 0;
        sinfo.metaint = sinfo.icy_br = 0;
        mode = 0;
    } else if((v = header(line, "content-type")) != NULL) snprintf(sinfo.ctype, sizeof sinfo.ctype, "%s", v);
    else if((v = header(line, "icy-metaint")) != NULL) sinfo.metaint = atoi(v);
    else if((v = header(line, "icy-br")) != NULL) sinfo.icy_br = atoi(v);
    else if((v = header(line, "icy-name")) != NULL) snprintf(sinfo.name, sizeof sinfo.name, "%s", v);
    else if((v = header(line, "icy-genre")) != NULL) snprintf(sinfo.genre, sizeof sinfo.genre, "%s", v);
    return n;
}

/* a playlist read whole: the first address in it (.m3u: a line that is not a comment; .pls: File1=) is opened */
static void playlist(const char *from) {
    char *line, *save = NULL, next[sizeof sinfo.url];
    text[text_len] = 0;
    if(strstr(text, "#EXT-X-") != NULL) {
        free(pl);
        pl = NULL;
        hls_next = -1;
        hls_first = hls_count = 0;
        hls_tries = hls_missed = 0;
        hls_hold = 0;
        seg_size = 0;
        pmt_pid = audio_pid = 0;
        demux_end();
        hls_playlist(from);
        return;
    }
    for(line = strtok_r(text, "\r\n", &save); line != NULL; line = strtok_r(NULL, "\r\n", &save)) {
        while(*line == ' ' || *line == '\t') line++;
        if(*line == 0 || *line == '#' || *line == '[') continue;
        if(!strncasecmp(line, "File", 4) && strchr(line, '=') != NULL) line = strchr(line, '=') + 1;
        else if(strstr(line, "://") == NULL && strchr(line, '=') != NULL) continue;      /* (Title1=, Length1=...) */
        url_join(next, sizeof next, from, line);
        if(++depth > 5) break;
        start(next, 0);
        return;
    }
    snprintf(sinfo.error, sizeof sinfo.error, depth > 5 ? "playlists within playlists" : "a playlist with no address in it");
    state = SRC_FAILED;
}

static void finished(CURLcode result) {
    char from[sizeof sinfo.url];
    char *eff = NULL;
    long code = 0;
    int was = mode;
    curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_getinfo(easy, CURLINFO_EFFECTIVE_URL, &eff);
    snprintf(from, sizeof from, "%s", eff ? eff : sinfo.url);
    curl_multi_remove_handle(multi, easy);
    curl_easy_cleanup(easy);
    easy = NULL;
    if(trying_master && (result != CURLE_OK || was != 2)) {         /* no master there: the address as it was given */
        trying_master = 0;
        hls = H_OFF;
        depth = 0;
        start(given, 0);
        return;
    }
    if(hls != H_OFF) {
        char why[sizeof sinfo.error];
        if(result == CURLE_HTTP_RETURNED_ERROR) snprintf(why, sizeof why, "the server answered %ld", code);
        else snprintf(why, sizeof why, "%s", errbuf[0] ? errbuf : curl_easy_strerror(result));
        text[mode == 2 ? text_len : 0] = 0;
        hls_finished(result, from, why);
        return;
    }
    if(was == 2 && result == CURLE_OK) { playlist(from); return; }
    if(was == 1 && result == CURLE_OK && !sinfo.live) { player_eof(); state = SRC_DONE; return; }
    if(was == 1) {
        sinfo.drops++;
        if(now_us() - stream_t > 10000000u) { fails = 0; retry_s = 0; }     /* (it had been going: start over) */
    }
    if(result == CURLE_HTTP_RETURNED_ERROR) snprintf(sinfo.error, sizeof sinfo.error, "the server answered %ld", code);
    else snprintf(sinfo.error, sizeof sinfo.error, "%s", result == CURLE_OK ? "the server closed the stream" : errbuf[0] ? errbuf : curl_easy_strerror(result));
    if(was == 1 && !sinfo.live) { player_eof(); state = SRC_DONE; return; }  /* (a file cut short: what there is) */
    if(result == CURLE_HTTP_RETURNED_ERROR && code >= 400 && code < 500 && code != 408 && code != 429 && !has_played()) {
        state = SRC_FAILED;                     /* refused, or not there: asking again will not change it (once it has
                                                   played, it may: a token run out, a listener turned away for a time) */
        return;
    }
    retry(NULL);
}

/* the options every transfer of radio.app's has (episode.c's too) */
void source_common(void *h) {
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(h, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);    /* (all the boards' libcurl has: a PC's the same) */
    curl_easy_setopt(h, CURLOPT_USERAGENT, AGENT);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_TCP_NODELAY, 1L);
    curl_easy_setopt(h, CURLOPT_VERBOSE, verbose > 1 ? 1L : 0L);
    if(!verify) {
        curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 0L);
    } else
        ca_apply(h, ca_file);
}

static int start(const char *url, int what) {
    if(url != sinfo.url && what != 3) snprintf(sinfo.url, sizeof sinfo.url, "%s", url);
    if((easy = curl_easy_init()) == NULL) { retry("no memory for the transfer"); return -1; }
    mode = paused = 0;
    want = what;
    errbuf[0] = 0;
    got_t = now_us();
    curl_easy_setopt(easy, CURLOPT_URL, url);
    source_common(easy);
    curl_easy_setopt(easy, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(easy, CURLOPT_HTTP200ALIASES, aliases);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, errbuf);
    if(what == 2 || strstr(url, ".m3u8") != NULL)   /* a playlist is asked for compressed: the BBC's long one is 217 KB
                                                       plain and 10 KB so, every six seconds */
        curl_easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "");
    curl_multi_add_handle(multi, easy);
    if(what != 3 && hls != H_IDLE && !(hls == H_PLAYLIST && pl != NULL)) state = SRC_OPENING;
    return 0;
}

/* the network there: net_poll says 2 joined (with an address), 1 not joined, 0 no Wi-Fi here (taken as there, as the
   firmware has its own way). A PC's is there unless a file "offline" is in the folder it runs in (a test's). */
static int net_up(void) {
#ifdef HOST
    return access("offline", F_OK) != 0;
#else
    return cmm2->net_poll() != 1;
#endif
}

/* a live station gone quiet, dropped (see the top) */
static void watch(void) {
    char why[48];
    uint64_t t = now_us();
    if(state != SRC_STREAM || !sinfo.live || !player_starved()) sound_t = t;
    else if(t - sound_t > (uint64_t)STARVED_S * 1000000u) {
        snprintf(why, sizeof why, "no sound for %d s", STARVED_S);
        drop(why);
        return;
    }
    if(state == SRC_STREAM && sinfo.live && easy != NULL && !paused && t - got_t > (uint64_t)QUIET_S * 1000000u) {
        snprintf(errbuf, sizeof errbuf, "nothing has come for %d s", QUIET_S);
        finished(CURLE_OPERATION_TIMEDOUT);
    }
}
#endif

int source_init(const char *ca, int check, int loud) {
    ca_file = ca;
    verify = check;
    verbose = loud;
#ifdef WITH_NET
    if(curl_global_init(CURL_GLOBAL_DEFAULT) != 0 || (multi = curl_multi_init()) == NULL) return -1;
    hdrs = curl_slist_append(NULL, "Icy-MetaData: 1");
    aliases = curl_slist_append(NULL, "ICY 200 OK");
#endif
    return 0;
}

int source_open(const char *url) {
    source_close();
    memset(&sinfo, 0, sizeof sinfo);
    depth = fails = retry_s = 0;
    snprintf(sinfo.url, sizeof sinfo.url, "%s", url);
    if(strncasecmp(url, "http://", 7) != 0 && strncasecmp(url, "https://", 8) != 0) {
        if((fd = open(url, O_RDONLY)) < 0) { snprintf(sinfo.error, sizeof sinfo.error, "cannot open the file"); return state = SRC_FAILED; }
        player_live(0);
        fd_ts = strlen(url) > 3 && !strcasecmp(url + strlen(url) - 3, ".ts");    /* (a saved HLS segment: a test) */
        return state = SRC_STREAM;
    }
#ifdef WITH_NET
    snprintf(origin, sizeof origin, "%s", url);
    no_lower = dry_count = 0;
    cur_bw = hls_cap = stepping = 0;
    dry_seen = 0;
    hls_resume = -1;
    begin_net();
    return state;
#else
    snprintf(sinfo.error, sizeof sinfo.error, "this build has no network");
    return state = SRC_FAILED;
#endif
}

int source_pump(void) {
    if(episode_active()) return state = episode_pump();
    if(fd >= 0) {
        static uint8_t part[4096];
        while(player_room() >= (int)sizeof part) {
            int n = (int)read(fd, part, sizeof part);
            if(n <= 0) { close(fd); fd = -1; if(fd_ts) demux_end(); player_eof(); state = SRC_DONE; break; }
            if(fd_ts) demux(part, n);
            else player_feed(part, n);
            sinfo.bytes += (uint32_t)n;
        }
        return state;
    }
#ifdef WITH_NET
    if(state == SRC_WAIT && now_us() >= retry_at) {
        if(!net_up()) {                         /* (no network: waited for, the tries not counted) */
            sinfo.offline = 1;
            retry_at = now_us() + 1000000u;
        } else {
            if(sinfo.offline) { sinfo.offline = 0; fails = 0; }
            snprintf(sinfo.url, sizeof sinfo.url, "%s", origin);   /* (its own address again) */
            begin_net();
        }
    }
    if(master[0] && hls != H_OFF && pinfo.underruns != dry_seen) {  /* the sound ran dry: twice in 90 s is the link */
        uint64_t t = now_us();
        dry_seen = pinfo.underruns;
        if(dry_count == 0 || t - dry_first > 90000000u) { dry_count = 1; dry_first = t; }
        else if(++dry_count >= 2 && !no_lower) step_down();
    }
    if(hls == H_IDLE && easy == NULL) hls_step();
    if(easy != NULL) {
        CURLMsg *m;
        int running, left;
        if(paused && player_room() >= 32768) { paused = 0; got_t = now_us(); curl_easy_pause(easy, CURLPAUSE_CONT); }
        curl_multi_perform(multi, &running);
        while(easy != NULL && (m = curl_multi_info_read(multi, &left)) != NULL)
            if(m->msg == CURLMSG_DONE && m->easy_handle == easy) finished(m->data.result);
    }
    watch();
#endif
    return state;
}

void source_close(void) {
    episode_close();
    if(fd >= 0) { close(fd); fd = -1; }
#ifdef WITH_NET
    if(easy != NULL) {
        curl_multi_remove_handle(multi, easy);
        curl_easy_cleanup(easy);
        easy = NULL;
    }
#endif
    state = SRC_IDLE;
}
