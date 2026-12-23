/* library.c: what radio.app can find and what it keeps (radio.h). MIT License, as pmimg.h.

   - Stations: the radio-browser directory's search by name (its JSON; no key; the most clicked first).
   - Podcasts: Apple's search (its JSON; no key), which gives each one's feed.
   - A feed: RSS read as it arrives, and stopped once it has given its newest episodes: title, date, length and the
     enclosure's address. Feeds run to megabytes with years of episodes, the newest first.
   - Lists kept on the card as text, a line each, "name|address": the favourite stations and the podcasts followed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "radio.h"

#define PAGE_MAX (192 << 10)

/* ---- a page read whole ---- */
struct page { char *text; int len; };

static int page_sink(const char *p, int n, void *user) {
    struct page *g = user;
    if(g->len + n > PAGE_MAX) return 1;
    memcpy(g->text + g->len, p, (size_t)n);
    g->len += n;
    return 0;
}

static char *page(const char *url, char *err, size_t errsize) {
    struct page g = { malloc(PAGE_MAX + 1), 0 };
    if(g.text == NULL) { snprintf(err, errsize, "no memory"); return NULL; }
    if(source_fetch(url, page_sink, &g, err, errsize) != 0) { free(g.text); return NULL; }
    g.text[g.len] = 0;
    return g.text;
}

/* words as part of an address: all but letters and digits as %XX */
static void encode(char *out, size_t size, const char *words) {
    size_t n = 0;
    for(; *words && n + 4 < size; words++) {
        if(isalnum((unsigned char)*words)) out[n++] = *words;
        else n += (size_t)snprintf(out + n, 4, "%%%02X", (unsigned char)*words);
    }
    out[n] = 0;
}

/* ---- JSON, as much as these two answers need ---- */
/* a Unicode character as UTF-8 */
static int utf8(char *out, unsigned c) {
    if(c < 0x80) { out[0] = (char)c; return 1; }
    if(c < 0x800) { out[0] = (char)(0xC0 | c >> 6); out[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    out[0] = (char)(0xE0 | c >> 12);
    out[1] = (char)(0x80 | ((c >> 6) & 0x3F));
    out[2] = (char)(0x80 | (c & 0x3F));
    return 3;
}

/* the end of the string that starts at p (a quote): the closing quote */
static const char *string_end(const char *p) {
    for(p++; *p && *p != '"'; p++) if(*p == '\\' && p[1]) p++;
    return p;
}

/* the next object at or after p: its { and, in *end, its } (nested ones and strings passed over), or NULL */
static const char *object(const char *p, const char **end) {
    const char *start;
    int depth = 0;
    while(*p && *p != '{') p = *p == '"' ? string_end(p) + (*string_end(p) != 0) : p + 1;
    if(!*p) return NULL;
    for(start = p; *p; p++) {
        if(*p == '"') { p = string_end(p); if(!*p) return NULL; }
        else if(*p == '{' || *p == '[') depth++;
        else if((*p == '}' || *p == ']') && --depth == 0) { *end = p; return start; }
    }
    return NULL;
}

/* the value of key in the object [obj, end], unescaped, in out: 1, or 0 if it is not there (out empty) */
static int member(const char *obj, const char *end, const char *key, char *out, size_t size) {
    const char *p, *e, *v;
    size_t klen = strlen(key), n = 0;
    int depth = 0;
    out[0] = 0;
    for(p = obj; p < end; p++) {
        if(*p == '{' || *p == '[') depth++;
        else if(*p == '}' || *p == ']') depth--;
        else if(*p == '"') {
            e = string_end(p);
            v = e + 1;
            while(*v == ' ') v++;
            if(depth == 1 && *v == ':' && (size_t)(e - p - 1) == klen && !memcmp(p + 1, key, klen)) {
                for(v++; *v == ' '; v++) {}
                if(*v != '"') {                                 /* a number, true, false or null */
                    while(v < end && *v != ',' && *v != '}' && n + 1 < size) out[n++] = *v++;
                    out[n] = 0;
                    return strcmp(out, "null") != 0;
                }
                for(v++; *v && *v != '"' && n + 4 < size; v++) {
                    if(*v != '\\') { out[n++] = *v; continue; }
                    v++;
                    if(*v == 'u') {
                        unsigned c = 0;
                        for(int i = 1; i <= 4 && isxdigit((unsigned char)v[i]); i++) c = c * 16 + (unsigned)(isdigit((unsigned char)v[i]) ? v[i] - '0' : (v[i] | 32) - 'a' + 10);
                        n += (size_t)utf8(out + n, c >= 0xD800 && c < 0xE000 ? '?' : c);
                        v += 4;
                    } else out[n++] = *v == 'n' || *v == 't' || *v == 'r' ? ' ' : *v;
                }
                out[n] = 0;
                return 1;
            }
            p = e;
        }
    }
    return 0;
}

/* leading and trailing spaces off, and | (the lists' separator) and control characters made spaces */
static void tidy(char *s) {
    char *p = s, *q = s;
    while(*p == ' ' || *p == '\t') p++;
    for(; *p; p++) *q++ = (unsigned char)*p < 32 || *p == '|' ? ' ' : *p;
    while(q > s && q[-1] == ' ') q--;
    *q = 0;
}

int lib_stations(const char *words, entry *out, int max, char *err, size_t errsize) {
    static const char *const hosts[] = { "all", "de1", "de2" };    /* (8 December 2026: fi1 and nl1 have no address now, and
                                                   these three are one machine, which answered 502 and 503 at times
                                                   that evening: a second and a third try of it) */
    char url[400], w[200], codec[16], br[16], cc[8], later[160], *text = NULL;
    const char *p, *end;
    int n = 0;
    encode(w, sizeof w, words);
    for(size_t i = 0; i < sizeof hosts / sizeof hosts[0] && text == NULL; i++) {
        snprintf(url, sizeof url, "https://%s.api.radio-browser.info/json/stations/search?name=%s&hidebroken=true&order=clickcount&reverse=true&limit=%d", hosts[i], w, max);
        text = page(url, i == 0 ? err : later, i == 0 ? errsize : sizeof later);   /* (the first server's reason is the
                                                   one told: with the clock not set every server's certificate is
                                                   refused, and the last reason was only that nl1 has no address) */
    }
    if(text == NULL) return -1;
    for(p = text; n < max && (p = object(p, &end)) != NULL; p = end + 1) {
        entry *e = &out[n];
        if(!member(p, end, "url_resolved", e->url, sizeof e->url) || !e->url[0]) member(p, end, "url", e->url, sizeof e->url);
        member(p, end, "name", e->name, sizeof e->name);
        member(p, end, "codec", codec, sizeof codec);
        member(p, end, "bitrate", br, sizeof br);
        member(p, end, "countrycode", cc, sizeof cc);
        {   /* the directory knows nothing of an HLS station's sound ("UNKNOWN", 0): it is called HLS here, with the
               rate its address names if it names one (the BBC's and others': ...audio=320000...) */
            const char *a = strstr(e->url, "audio=");
            int rate = atoi(br);
            if(a == NULL && (a = strstr(e->url, "audio%3d")) != NULL) a += 2;
            if(rate == 0 && a != NULL) rate = atoi(a + 6) / 1000;
            if(!strcmp(codec, "UNKNOWN")) snprintf(codec, sizeof codec, "%s", strstr(e->url, ".m3u8") ? "HLS" : "");
            if(rate > 0) snprintf(e->info, sizeof e->info, "%s %d %s", codec, rate, cc);
            else snprintf(e->info, sizeof e->info, "%s %s", codec, cc);
        }
        tidy(e->name);
        tidy(e->info);
        if(e->url[0] && e->name[0]) n++;
    }
    free(text);
    return n;
}

/* ---- a station by its name (-play) ---- */
/* the length of a name without what is in brackets at its end: "BBC Radio 3 (128k)" is 11 */
static size_t bare(const char *s) {
    size_t n = strlen(s);
    while(n && s[n - 1] == ' ') n--;
    if(n && (s[n - 1] == ')' || s[n - 1] == ']')) {
        char open = s[n - 1] == ')' ? '(' : '[';
        size_t i = n - 1;
        while(i && s[i] != open) i--;
        if(i) { n = i; while(n && s[n - 1] == ' ') n--; }
    }
    return n;
}

int lib_named(const char *words, const entry *e, int n, int how) {
    size_t w = strlen(words);
    int i;
    if(w == 0) return -1;
    if(how == LIB_LIKE) {
        for(i = 0; i < n; i++)
            for(const char *p = e[i].name; *p; p++) if(!strncasecmp(p, words, w)) return i;
        return -1;
    }
    for(i = 0; i < n; i++) if(!strcasecmp(e[i].name, words)) return i;
    for(i = 0; i < n; i++) if(bare(e[i].name) == w && !strncasecmp(e[i].name, words, w)) return i;
    if(how == LIB_FOUND) return n > 0 ? 0 : -1;
    for(i = 0; i < n; i++) {                    /* (its last words: "Radio 4" for "BBC Radio 4") */
        size_t b = bare(e[i].name);
        if(b > w && e[i].name[b - w - 1] == ' ' && !strncasecmp(e[i].name + b - w, words, w)) return i;
    }
    return -1;
}

int lib_podcasts(const char *words, entry *out, int max, char *err, size_t errsize) {
    char url[400], w[200], *text;
    const char *p, *end;
    int n = 0;
    encode(w, sizeof w, words);
    snprintf(url, sizeof url, "https://itunes.apple.com/search?media=podcast&limit=%d&term=%s", max, w);
    if((text = page(url, err, errsize)) == NULL) return -1;
    p = strstr(text, "\"results\"");
    for(p = p ? p + 9 : text + strlen(text); n < max && (p = object(p, &end)) != NULL; p = end + 1) {
        entry *e = &out[n];
        member(p, end, "feedUrl", e->url, sizeof e->url);
        member(p, end, "collectionName", e->name, sizeof e->name);
        member(p, end, "artistName", e->info, sizeof e->info);
        tidy(e->name);
        tidy(e->info);
        if(e->url[0] && e->name[0]) n++;
    }
    free(text);
    return n;
}

/* ---- a feed ---- */
enum { C_NONE, C_TITLE, C_DATE, C_DURATION };
struct feed {
    episode *out, cur;
    int max, n, in_item, in_tag, cdata, brackets, collect, tlen, xlen;
    char tag[2600], txt[400], *title;
    size_t tsize;
};

/* &amp; and its kind, in place */
static void entities(char *s) {
    static const char *const names[] = { "amp;&", "lt;<", "gt;>", "quot;\"", "apos;'" };
    char *q = s;
    for(; *s; s++) {
        if(*s == '&') {
            size_t i;
            for(i = 0; i < 5; i++) {
                size_t k = strlen(names[i]) - 1;
                if(!strncmp(s + 1, names[i], k)) { *q++ = names[i][k]; s += k; break; }
            }
            if(i < 5) continue;
            if(s[1] == '#') {
                char *e;
                unsigned c = (unsigned)(s[2] == 'x' ? strtoul(s + 3, &e, 16) : strtoul(s + 2, &e, 10));
                if(*e == ';' && c) { q += utf8(q, c > 0xFFFF ? '?' : c); s = e; continue; }
            }
        }
        *q++ = *s;
    }
    *q = 0;
}

/* an attribute's value out of a tag: url="..." */
static void attribute(const char *tag, const char *name, char *out, size_t size) {
    size_t n = strlen(name), k;
    const char *p = tag;
    out[0] = 0;
    while((p = strstr(p, name)) != NULL) {
        if(isspace((unsigned char)p[-1]) && p[n] == '=' && (p[n + 1] == '"' || p[n + 1] == '\'')) {
            const char *e = strchr(p + n + 2, p[n + 1]);
            k = e ? (size_t)(e - p - n - 2) : 0;
            if(k >= size) k = size - 1;
            memcpy(out, p + n + 2, k);
            out[k] = 0;
            entities(out);
            return;
        }
        p += n;
    }
}

static void feed_tag(struct feed *f) {
    char *t = f->tag, num[24];
    size_t k;
    t[f->tlen] = 0;
    k = strcspn(t, " \t\r\n/");
    if(t[0] == '/') {
        f->txt[f->xlen] = 0;
        entities(f->txt);
        tidy(f->txt);
        if(!strcmp(t, "/item")) {
            if(f->in_item && f->cur.url[0] && f->n < f->max) f->out[f->n++] = f->cur;
            f->in_item = 0;
        } else if(!strcmp(t, "/title") && f->collect == C_TITLE) {
            if(f->in_item) snprintf(f->cur.title, sizeof f->cur.title, "%s", f->txt);
            else if(f->title[0] == 0) snprintf(f->title, f->tsize, "%s", f->txt);
        } else if(!strcmp(t, "/pubDate") && f->collect == C_DATE)
            snprintf(f->cur.date, sizeof f->cur.date, "%.11s", strlen(f->txt) > 16 && f->txt[3] == ',' ? f->txt + 5 : f->txt);
        else if(!strcmp(t, "/itunes:duration") && f->collect == C_DURATION) {
            int a = 0, b = 0, c = 0, parts = sscanf(f->txt, "%d:%d:%d", &a, &b, &c);
            f->cur.seconds = parts == 3 ? a * 3600 + b * 60 + c : parts == 2 ? a * 60 + b : a;
        }
        f->collect = C_NONE;
        return;
    }
    f->collect = C_NONE;
    f->xlen = 0;
    if(k == 4 && !strncmp(t, "item", 4)) { f->in_item = 1; memset(&f->cur, 0, sizeof f->cur); }
    else if(k == 5 && !strncmp(t, "title", 5) && (f->in_item || f->title[0] == 0)) f->collect = C_TITLE;
    else if(!f->in_item) return;
    else if(k == 7 && !strncmp(t, "pubDate", 7)) f->collect = C_DATE;
    else if(k == 15 && !strncmp(t, "itunes:duration", 15)) f->collect = C_DURATION;
    else if(k == 9 && !strncmp(t, "enclosure", 9)) {
        attribute(t, "url", f->cur.url, sizeof f->cur.url);
        attribute(t, "length", num, sizeof num);
        f->cur.bytes = (uint32_t)strtoul(num, NULL, 10);
    }
}

static int feed_sink(const char *p, int n, void *user) {
    struct feed *f = user;
    for(; n > 0; p++, n--) {
        char c = *p;
        if(f->cdata) {                          /* <![CDATA[ ... ]]>: text as it stands */
            if(c == '>' && f->brackets >= 2) { f->cdata = 0; if(f->collect && f->xlen >= 2) f->xlen -= 2; continue; }
            f->brackets = c == ']' ? f->brackets + 1 : 0;
            if(f->collect && f->xlen < (int)sizeof f->txt - 1) f->txt[f->xlen++] = c;
        } else if(f->in_tag) {
            if(c == '>') {
                f->in_tag = 0;
                feed_tag(f);
                if(f->n >= f->max) return 1;
            } else {
                if(f->tlen < (int)sizeof f->tag - 1) f->tag[f->tlen++] = c;
                if(f->tlen == 8 && !memcmp(f->tag, "![CDATA[", 8)) { f->in_tag = 0; f->cdata = 1; f->brackets = 0; }
            }
        } else if(c == '<') {
            f->in_tag = 1;
            f->tlen = 0;
        } else if(f->collect && f->xlen < (int)sizeof f->txt - 1)
            f->txt[f->xlen++] = c;
    }
    return 0;
}

int lib_feed(const char *url, episode *out, int max, char *title, size_t tsize, char *err, size_t errsize) {
    struct feed *f = calloc(1, sizeof *f);
    int n;
    if(f == NULL) { snprintf(err, errsize, "no memory"); return -1; }
    f->out = out;
    f->max = max;
    f->title = title;
    f->tsize = tsize;
    title[0] = 0;
    n = source_fetch(url, feed_sink, f, err, errsize) != 0 && f->n == 0 ? -1 : f->n;
    free(f);
    return n;
}

/* ---- the lists ---- */
/* stations.txt's "volume=NN" line: what the last lib_load found (-1: none) */
int lib_volume = -1;

int lib_load(const char *file, entry *out, int max) {
    char line[sizeof out->name + sizeof out->url + 8], *bar;
    FILE *f = fopen(file, "r");
    int n = 0;
    if(f == NULL) return 0;
    while(n < max && fgets(line, sizeof line, f) != NULL) {
        line[strcspn(line, "\r\n")] = 0;
        if(!strncmp(line, "volume=", 7)) { int v = atoi(line + 7); lib_volume = v < 0 ? 0 : v > 100 ? 100 : v; continue; }
        if((bar = strchr(line, '|')) == NULL || bar == line || bar[1] == 0) continue;
        *bar = 0;
        memset(&out[n], 0, sizeof out[n]);
        snprintf(out[n].name, sizeof out[n].name, "%s", line);
        snprintf(out[n].url, sizeof out[n].url, "%s", bar + 1);
        n++;
    }
    fclose(f);
    return n;
}

int lib_save(const char *file, const entry *e, int n, int volume) {
    FILE *f = fopen(file, "w");
    if(f == NULL) return -1;
    if(volume >= 0) fprintf(f, "volume=%d\n", volume);
    for(int i = 0; i < n; i++) fprintf(f, "%s|%s\n", e[i].name, e[i].url);
    return fclose(f);
}
