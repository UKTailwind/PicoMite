/* player.c: radio.app's engine (radio.h): the stream ring, the frames found in it, the decoder, the resampler with
   its trim for the station's clock, the sound ring and fill. MIT License, as pmimg.h.

   The source puts bytes in the stream ring (player_feed). player_step tops up a linear frame buffer from it, finds
   what the stream is (MPEG audio or ADTS, by two frame headers in a row: a Content-Type is often wrong), and decodes
   a frame at a time while the sound ring has room for what a frame makes. Each frame goes through the resampler to
   the sound's own rate into the sound ring, which fill (the firmware's interrupt) empties. One writer and one reader,
   each with its own counter, so nothing is locked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio.h"

#define IN_SIZE   32768                         /* the frame buffer: an ADTS frame is 8 KB at most, an MP3 frame 1.4 KB */
/* (the PicoMite: fill and the resampler run from the SRAM, where the PSRAM's cache is not theirs to share) */
#ifdef TARGET_PICO
#define HOT __attribute__((noinline, section(".sram.player")))
#else
#define HOT
#endif

#define OB_FRAMES 1024                          /* the resampler's output, a block at a time */
#define SNIFF_MAX (256 << 10)                   /* bytes looked through for a frame before giving up */

player_info pinfo;

static const codec *const decoders[] = {
#ifdef WITH_MP3
    &codec_drmp3,
#endif
#ifdef WITH_HELIX
    &codec_helix,
#endif
#ifdef WITH_FAAD
    &codec_faad,
#endif
};

/* ---- the stream ring and the frame buffer (the main loop's alone) ---- */
static uint8_t *sbuf;
static uint32_t ssize, srd, scount;
static uint8_t inb[IN_SIZE];
static int ipos, ilen, at_start, eof, open_ok;
static uint32_t skip_left, looked;
static int16_t pcm[PCM_FRAMES * 2];

/* ---- the sound ring: the main loop writes at rwr, fill reads at rrd; both count frames and never wrap back ---- */
static int16_t *ring;
static uint32_t rframes, rmask, start_frames;
static volatile uint32_t rwr, rrd;
static volatile int playing, finishing, held, gain = 4096;
static int out_mode, live;
static uint64_t pace_t0;
static uint32_t pace_done;
static FILE *wav;
static uint32_t wav_bytes;

/* ---- the resampler ---- */
static float work[PCM_FRAMES + 3][2];           /* the block as floats, the three frames before it first */
static int16_t ob[OB_FRAMES * 2];
static uint32_t rs_ip = 1, rs_frac;
static uint64_t rs_step;
static int rs_rate, rs_ppm;

/* ---- the trim ---- */
static uint64_t trim_t, play_t, wait_t;
static int trim_target, trim_smooth;

int player_room(void) { return (int)(ssize - scount); }
int player_stream_bytes(void) { return (int)scount + ilen - ipos; }
int player_short(void) { return player_stream_bytes() >= (64 << 10) && rwr - rrd < rframes / 3 * 2; }
int player_playing(void) { return playing; }
int player_starved(void) { return out_mode != OUT_NONE && !playing && !held; }
void player_pause(int on) { held = on; }
void player_volume(int percent) { gain = percent <= 0 ? 0 : percent >= 100 ? 4096 : percent * 4096 / 100; }
void player_eof(void) { eof = 1; }

int player_buffered_ms(void) {
    return pinfo.out_rate ? (int)((uint64_t)(rwr - rrd) * 1000u / (uint32_t)pinfo.out_rate) : 0;
}

void player_feed(const uint8_t *d, int n) {
    while(n > 0) {
        uint32_t w = (srd + scount) % ssize, k = ssize - w;
        if(k > (uint32_t)n) k = (uint32_t)n;
        memcpy(sbuf + w, d, k);
        scount += k;
        d += k;
        n -= (int)k;
    }
}

/* fill: the firmware's interrupt wants frames. All of them or silence: a ring that has run short is left to fill
   again (player_step starts it once it holds start_frames), unless the source has ended, when what is left goes out. */
HOT static void fill(int16_t *buf, uint32_t frames) {
    uint32_t rd = rrd, have = rwr - rd, n = frames, i;
    int g = gain;
    pinfo.fills++;
    if(held) n = 0;
    else if(!playing || have < frames) {
        if(playing && finishing) n = have;
        else {
            if(playing) { playing = 0; pinfo.underruns++; }
            n = 0;
        }
    }
    for(i = 0; i < n; i++) {
        const int16_t *s = ring + ((rd + i) & rmask) * 2;
        buf[i * 2] = (int16_t)((s[0] * g) >> 12);
        buf[i * 2 + 1] = (int16_t)((s[1] * g) >> 12);
    }
    for(i = n * 2; i < frames * 2; i++) buf[i] = 0;
    rrd = rd + n;
}

static void wav_header(void) {
    uint8_t h[44] = "RIFF____WAVEfmt ";
    uint32_t r = (uint32_t)pinfo.out_rate, v[5] = { 16, 0x00020001u, r, r * 4, 0x00100004u }, riff = 36 + wav_bytes;
    memcpy(h + 4, &riff, 4);
    memcpy(h + 16, v, 20);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &wav_bytes, 4);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, 44, wav);
}

int player_wav(const char *name) {
    if((wav = fopen(name, "wb")) == NULL) return -1;
    wav_bytes = 0;
    wav_header();
    return 0;
}

/* n frames from ob to the sound ring (there is room: player_step saw to it) */
static void ring_put(int n) {
    uint32_t w = rwr & rmask, k = rframes - w;
    if(k > (uint32_t)n) k = (uint32_t)n;
    memcpy(ring + w * 2, ob, k * 4);
    memcpy(ring, ob + k * 2, ((uint32_t)n - k) * 4);
    if(wav != NULL) wav_bytes += (uint32_t)fwrite(ob, 1, (size_t)n * 4, wav);
    rwr += (uint32_t)n;
    pinfo.frames_out += (uint32_t)n;
}

static inline int16_t clip(float v) {
    return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
}

/* A decoded frame to the sound's rate: a four-point Hermite curve through the samples either side, read at a step
   of rate / out_rate that the trim nudges. At a step of exactly one it copies. */
HOT static void resample(const int16_t *in, int n, int ch, int rate) {
    int i, no = 0;
    uint32_t ip, frac, lo, hi;
    if(rate != rs_rate) {                       /* a new rate: the curve starts from silence */
        rs_rate = rate;
        rs_ip = 1;
        rs_frac = 0;
        rs_step = 0;
        memset(work, 0, sizeof(float) * 6);
    }
    if(rs_step == 0) {
        uint64_t base = ((uint64_t)(uint32_t)rate << 32) / (uint32_t)pinfo.out_rate;
        rs_step = (uint64_t)((int64_t)base + (int64_t)base * rs_ppm / 1000000);
    }
    if(ch == 1) for(i = 0; i < n; i++) work[i + 3][0] = work[i + 3][1] = (float)in[i];
    else for(i = 0; i < n; i++) { work[i + 3][0] = (float)in[i * 2]; work[i + 3][1] = (float)in[i * 2 + 1]; }
    ip = rs_ip;
    frac = rs_frac;
    lo = (uint32_t)rs_step;
    hi = (uint32_t)(rs_step >> 32);
    while(ip <= (uint32_t)n) {
        const float *p = work[ip - 1];          /* p[0..1] the frame before, p[2..3] this one, then the two after */
        if(frac == 0) {
            ob[no * 2] = (int16_t)p[2];
            ob[no * 2 + 1] = (int16_t)p[3];
        } else {
            float x = (float)frac * (1.0f / 4294967296.0f);
            for(int c = 0; c < 2; c++) {
                float ym = p[c], y0 = p[2 + c], y1 = p[4 + c], y2 = p[6 + c];
                float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
                ob[no * 2 + c] = clip(((c3 * x + c2) * x + c1) * x + y0);
            }
        }
        if(++no == OB_FRAMES) { ring_put(no); no = 0; }
        frac += lo;
        ip += hi + (frac < lo);
    }
    if(no) ring_put(no);
    rs_ip = ip - (uint32_t)n;
    rs_frac = frac;
    memcpy(work[0], work[n], sizeof(float) * 6);
}

/* the sound not yet decoded, in milliseconds: the stream ring's and frame buffer's bytes at the stream's mean rate */
static int stream_ms(void) {
    uint64_t per_s;                             /* (the stream's bytes a second) */
    if(pinfo.frames_in == 0 || pinfo.rate == 0) return 0;
    per_s = pinfo.bytes_in * (uint32_t)pinfo.rate / pinfo.frames_in;
    return per_s ? (int)((uint64_t)player_stream_bytes() * 1000u / per_s) : 0;
}

/* The trim, once a second while a live station plays: the sound not yet played (in both rings) is held near what it
   was a minute after playing began. A station whose clock runs fast fills the rings, so the resampler reads a
   little faster: 1 part in a million for each 5 ms over, 500 at most (a fortieth of a semitone). The level is
   smoothed over about a minute first, because the network delivers in bursts, and a station's clock is out by
   a steady few parts in a hundred thousand. */
static void trim(uint64_t now) {
    int ms, ppm;
    if(now - trim_t < 1000000u) return;
    trim_t = now;
    if(!live || !playing || pinfo.frames_in < 1000 || pinfo.rate == 0) {
        if(!playing) { play_t = 0; if(rs_ppm) { rs_ppm = 0; rs_step = 0; pinfo.trim_ppm = 0; } }
        return;
    }
    ms = player_buffered_ms() + stream_ms();
    if(play_t == 0) { play_t = now; trim_smooth = ms * 64; trim_target = 0; }
    trim_smooth += ms - trim_smooth / 64;       /* (64 times the level, smoothed) */
    if(now - play_t < 60000000u) return;
    if(trim_target == 0) trim_target = trim_smooth / 64;
    ppm = (trim_smooth / 64 - trim_target) / 5;
    ppm = ppm > 500 ? 500 : ppm < -500 ? -500 : ppm;
    if(ppm != rs_ppm) { rs_ppm = ppm; rs_step = 0; }
    pinfo.trim_ppm = ppm;
}

/* ---- finding the frames ---- */
static const uint8_t mp3_kbps[5][16] = {        /* / 8: MPEG-1 layers 1, 2, 3; MPEG-2 and 2.5 layer 1, layers 2 and 3 */
    { 0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 0 }, { 0, 4, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 0 },
    { 0, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 0 }, { 0, 4, 6, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 0 },
    { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 0 } };
static const uint16_t mp3_rate[3] = { 44100, 48000, 32000 };

/* an MPEG audio header at h: the frame's length, or 0 */
static int mp3_len(const uint8_t *h) {
    int ver = (h[1] >> 3) & 3, layer = (h[1] >> 1) & 3, bri = h[2] >> 4, sri = (h[2] >> 2) & 3, pad = (h[2] >> 1) & 1, br, sr;
    if(h[0] != 0xFF || (h[1] & 0xE0) != 0xE0 || ver == 1 || layer == 0 || bri == 0 || bri == 15 || sri == 3) return 0;
    br = mp3_kbps[ver == 3 ? 3 - layer : layer == 3 ? 3 : 4][bri] * 8000;
    sr = mp3_rate[sri] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
    if(layer == 3) return (12 * br / sr + pad) * 4;
    return (ver == 3 || layer == 2 ? 144 : 72) * br / sr + pad;
}

/* an ADTS header at p (AAC-LC's profile): the frame's length, or 0 */
static int adts_len(const uint8_t *p) {
    int n = ((p[3] & 3) << 11) | (p[4] << 3) | (p[5] >> 5);
    if(p[0] != 0xFF || (p[1] & 0xF6) != 0xF0 || ((p[2] >> 2) & 15) > 12) return 0;
    return n >= 7 ? n : 0;
}

/* the frame buffer topped up from the stream ring; an ID3v2 tag at the very start (a podcast's, up to 0.5 MB with
   its picture) is passed over */
static void topup(void) {
    uint32_t k, w;
    if(ipos && (ipos == ilen || ipos > IN_SIZE / 2)) {
        memmove(inb, inb + ipos, (size_t)(ilen - ipos));
        ilen -= ipos;
        ipos = 0;
    }
    for(;;) {
        if(skip_left) {
            k = skip_left < scount ? skip_left : scount;
            srd = (srd + k) % ssize;
            scount -= k;
            skip_left -= k;
            if(skip_left) return;
        }
        while(ilen < IN_SIZE && scount) {
            w = ssize - srd;
            k = (uint32_t)(IN_SIZE - ilen) < scount ? (uint32_t)(IN_SIZE - ilen) : scount;
            if(k > w) k = w;
            memcpy(inb + ilen, sbuf + srd, k);
            srd = (srd + k) % ssize;
            scount -= k;
            ilen += (int)k;
        }
        if(!at_start || ilen < 10) return;
        at_start = 0;
        if(memcmp(inb, "ID3", 3) != 0 || ((inb[6] | inb[7] | inb[8] | inb[9]) & 0x80)) return;
        skip_left = 10u + ((uint32_t)inb[6] << 21 | (uint32_t)inb[7] << 14 | (uint32_t)inb[8] << 7 | inb[9]) + ((inb[5] & 0x10) ? 10u : 0u);
        k = skip_left < (uint32_t)ilen ? skip_left : (uint32_t)ilen;
        memmove(inb, inb + k, (size_t)ilen - k);
        ilen -= (int)k;
        skip_left -= k;
    }
}

/* What the stream is, from the frame buffer: two headers in a row that agree. Sets pinfo.dec, or pinfo.why. */
static void sniff(void) {
    int i, n, kind = 0;
    if(ilen - ipos >= 5) {
        const char *s = (const char *)inb + ipos;
        if(!memcmp(s, "OggS", 4)) pinfo.why = "an Ogg stream (Vorbis, Opus or FLAC): not played yet";
        else if(!memcmp(s, "fLaC", 4)) pinfo.why = "a FLAC stream: not played yet";
        else if(!memcmp(s, "#EXTM", 5)) pinfo.why = "a playlist where the sound should be";
        else if(s[0] == '<') pinfo.why = "a web page, not a stream";
        if(pinfo.why) return;
    }
    for(i = ipos; i + 10 <= ilen && !kind; i++) {
        if(inb[i] != 0xFF) continue;
        if((n = adts_len(inb + i)) != 0) {
            if(i + n + 7 > ilen) break;
            if(adts_len(inb + i + n) && ((inb[i + 2] ^ inb[i + n + 2]) & 0xFC) == 0) kind = KIND_AAC;
        } else if((n = mp3_len(inb + i)) != 0) {
            if(i + n + 4 > ilen) break;
            if(mp3_len(inb + i + n) && ((inb[i + 1] ^ inb[i + n + 1]) & 0xFE) == 0 && ((inb[i + 2] ^ inb[i + n + 2]) & 0x0C) == 0) kind = KIND_MP3;
        }
        if(kind) break;
    }
    looked += (uint32_t)(i - ipos);
    pinfo.junk += (uint32_t)(i - ipos);
    ipos = i;
    if(!kind) {
        if(looked > SNIFF_MAX || (eof && scount == 0)) pinfo.why = "no MP3 or AAC frames in it";
        return;
    }
    for(i = 0; i < (int)(sizeof decoders / sizeof decoders[0]); i++)
        if(decoders[i]->kind == kind) { pinfo.dec = decoders[i]; break; }
    if(pinfo.dec == NULL) { pinfo.why = kind == KIND_AAC ? "AAC, and no AAC decoder is built in" : "MP3, and no MP3 decoder is built in"; return; }
    if(pinfo.dec->open() != 0) { pinfo.why = "the decoder could not start (memory?)"; pinfo.dec = NULL; return; }
    open_ok = 1;
}

/* fill held off while the rings' counters are changed under it */
static void hold(int on) {
#ifndef HOST
    if(out_mode == OUT_SOUND) { if(on) cmm2->audio_lock(); else cmm2->audio_unlock(); }
#else
    (void)on;
#endif
}

/* everything not yet played is dropped (a jump within a file); the decoder and what is known of the stream stay */
void player_flush(void) {
    hold(1);
    playing = 0;
    rrd = rwr;
    hold(0);
    srd = scount = 0;
    ipos = ilen = 0;
    skip_left = 0;
    at_start = 0;
    eof = finishing = 0;
    pinfo.ended = 0;
    rs_rate = 0;
    wait_t = 0;
    held = 0;
}

/* a new station or file: nothing of the last one is left, and the counts start again */
void player_reset(void) {
    int rate = pinfo.out_rate;
    player_flush();
    player_new_stream();
    memset(&pinfo, 0, sizeof pinfo);
    pinfo.out_rate = rate;
}

void player_new_stream(void) {
    if(open_ok) pinfo.dec->close();
    open_ok = 0;
    pinfo.dec = NULL;
    pinfo.why = NULL;
    srd = scount = 0;
    ipos = ilen = 0;
    skip_left = looked = 0;
    at_start = 1;
    eof = 0;
    finishing = 0;
    pinfo.bytes_in = pinfo.frames_in = 0;
    play_t = 0;
    trim_target = 0;
}

/* one frame decoded and sent on: 1, or 0 if there is not a whole frame yet (or no more) */
static int frame(void) {
    frameinfo fi = { 0, 0, 0, 0 };
    int n, used, avail = ilen - ipos;
    if(pinfo.dec->kind == KIND_AAC) {
        while(avail >= 7 && (n = adts_len(inb + ipos)) == 0) { ipos++; avail--; pinfo.junk++; }
        if(avail < 7 || avail < n) return 0;
        used = pinfo.dec->decode(inb + ipos, n, pcm, &fi);
        if(used < 0) pinfo.errors++;
        ipos += n;
        pinfo.bytes_in += (uint32_t)n;
    } else {
        if(avail < 4096 && !(eof && scount == 0 && avail > 4)) return 0;
        used = pinfo.dec->decode(inb + ipos, avail > 16384 ? 16384 : avail, pcm, &fi);
        if(used <= 0) {                         /* no whole frame in what there is */
            if(avail >= 16384) { ipos++; pinfo.junk++; return 1; }  /* (nor in 16 KB: on, a byte at a time) */
            if(eof && scount == 0) ipos += avail;
            return 0;
        }
        ipos += used;
        pinfo.bytes_in += (uint32_t)used;
    }
    if(fi.frames > 0 && fi.rate > 0 && fi.channels > 0 && fi.channels <= 2 && fi.frames <= PCM_FRAMES) {
        pinfo.rate = fi.rate;
        pinfo.channels = fi.channels;
        pinfo.flags |= fi.flags;
        pinfo.decoded++;
        pinfo.frames_in += (uint32_t)fi.frames;
        resample(pcm, fi.frames, fi.channels, fi.rate);
    }
    return 1;
}

int player_step(void) {
    uint64_t t0 = now_us(), now = t0;
    int did = 0;
    uint32_t need;
    if(out_mode == OUT_PACED) {                 /* what a sound output would have taken by now */
        static int16_t sink[1024 * 2];
        if(pace_t0 == 0) pace_t0 = t0;
        while((uint32_t)((t0 - pace_t0) * (uint32_t)pinfo.out_rate / 1000000u) - pace_done >= 1024) { fill(sink, 1024); pace_done += 1024; }
    }
    while(pinfo.why == NULL) {
        if(out_mode == OUT_NONE) rrd = rwr;
        need = (uint32_t)PCM_FRAMES * (uint32_t)pinfo.out_rate / (uint32_t)(pinfo.rate ? pinfo.rate : 8000) + 64;
        if(rframes - (rwr - rrd) < need) break;
        topup();
        if(pinfo.dec == NULL) {
            if(ilen - ipos < 4096 && !(eof && scount == 0)) break;
            sniff();
            if(pinfo.dec == NULL) break;        /* (not yet: more of it next time) */
        }
        if(!frame()) {
            if(eof && scount == 0) finishing = 1;
            break;
        }
        did = 1;
        if((now = now_us()) - t0 > 3000) break;     /* (a frame a time: the caller polls the firmware between) */
    }
    if(did) pinfo.decode_us += now_us() - t0;
    /* Playing starts (and starts again after the ring has run dry) with 1.5 s decoded and 4 s in hand in all, or
       after 6 s of waiting for that, or with the sound ring full; a file's last second starts whatever there is. */
    if(!playing && out_mode != OUT_NONE) {
        uint32_t have = rwr - rrd;
        if(wait_t == 0) wait_t = now;
        if(finishing ? have != 0 : have >= start_frames &&
           (player_buffered_ms() + stream_ms() >= 4000 || now - wait_t > 6000000u || rframes - have < 2 * PCM_FRAMES)) {
            playing = 1;
            wait_t = 0;
        }
    }
    if((finishing || pinfo.why) && (rwr == rrd || out_mode == OUT_NONE)) pinfo.ended = 1;
    trim(now);
    return did;
}

void player_live(int on) { live = on; }

int player_init(int out, uint32_t stream_bytes, uint32_t sound_frames) {
    int r = 44100;
    out_mode = out;
    for(rframes = 1024; rframes < sound_frames; rframes <<= 1) {}
    rmask = rframes - 1;
    ssize = stream_bytes;
    sbuf = malloc(ssize);
    ring = malloc((size_t)rframes * 4);
    if(sbuf == NULL || ring == NULL) return -12;
    memset(&pinfo, 0, sizeof pinfo);
    pinfo.out_rate = r;
    start_frames = rframes / 2 < 66150 ? rframes / 2 : 66150;      /* 1.5 s, or half a small ring */
    player_new_stream();
#ifndef HOST
    if(out == OUT_SOUND) {
        if((r = cmm2->audio_start(fill)) < 0) return r;
        pinfo.out_rate = r;
    }
#endif
    return r;
}

void player_close(void) {
#ifndef HOST
    if(out_mode == OUT_SOUND) cmm2->audio_stop();
#endif
    if(open_ok) pinfo.dec->close();
    open_ok = 0;
    if(wav != NULL) { wav_header(); fclose(wav); wav = NULL; }
}
