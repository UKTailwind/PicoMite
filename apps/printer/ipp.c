/* ipp.c: the way to a printer that has AirPrint or IPP Everywhere, for printer.app: IPP (RFC 8010 and 8011) over HTTP/1.1, on TCP
   port 631. The printer is asked what it takes, and then sent the job, whose pages airprint.c makes. MIT License, as cmm2img.h.

   A printer that takes only encrypted connections is refused here: its certificate is its own, which the firmware will not trust. */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "printer.h"

ipp_printer its;

static char host[128], path[80];
static int port;
static int version = 2;                         /* IPP 2.0; 1: the printer takes only 1.1 */
static int gothead;                             /* the head of its answer has been read */
static int patience;                            /* how long it is waited for, in seconds */
static int http, status;                        /* its last answer: HTTP's code, IPP's status (-1: none), */
static char reason[96];                         /* and what it said about that */

/* ipp:ADDRESS, ipp:ADDRESS:PORT/PATH (or with //, or airprint:). 1, 0 if it is not one, or -1: nothing after the "ipp:" */
int ipp_address(const char *a) {
    int n;
    if(!strncasecmp(a, "ipp:", 4)) a += 4;
    else if(!strncasecmp(a, "airprint:", 9)) a += 9;
    else return 0;
    if(!strncmp(a, "//", 2)) a += 2;
    n = (int)strcspn(a, ":/");
    if(n == 0) return -1;
    snprintf(host, sizeof(host), "%.*s", n, a);
    a += n;
    port = *a == ':' ? atoi(a + 1) : 631;
    a += strcspn(a, "/");
    snprintf(path, sizeof(path), "%s", a);
    return 1;
}

/* ---- a request: put() sends it, in chunks once http_start has been called ---- */

static int attribute(int tag, const char *name, const char *v, int n) {
    int l = (int)strlen(name);
    uint8_t h[3] = {tag, l >> 8, l}, b[2] = {n >> 8, n};
    return put(h, 3) || put(name, l) || put(b, 2) || put(v, n);
}

static int word(int tag, const char *name, const char *v) {
    return attribute(tag, name, v, (int)strlen(v));
}

/* the HTTP request's head, and the start of the IPP one: 0x0B asks what the printer takes, 2 prints a job */
static int request(int operation) {
    char s[320];
    const uint8_t h[9] = {version, version == 1, 0, operation, 0, 0, 0, 1, 1};
    int n = snprintf(s, sizeof(s), "POST %s HTTP/1.1\r\nHost: %s:%d\r\nUser-Agent: printer.app\r\nContent-Type: application/ipp\r\n"
                     "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n", path, host, port);
    gothead = 0;
    if(net_send(s, n)) return -1;
    chunked = 1;
    n = snprintf(s, sizeof(s), "ipp://%s:%d%s", host, port, path);
    return put(h, 9) || word(0x47, "attributes-charset", "utf-8") || word(0x48, "attributes-natural-language", "en") ||
           attribute(0x45, "printer-uri", s, n) ? -1 : 0;
}

/* ---- the answer ---- */

static int left;                                /* the body's bytes still to come (in this chunk): -1 until they are known */
static int inchunks;
static int ended;                               /* its end has been read */
static int said;                                /* net_get's last: a byte, or why there was none */

static int get(void) {
    return said = net_get(patience);
}

static int line(char *s, int size) {
    int n = 0, c;
    while((c = get()) >= 0 && c != '\n')
        if(c != '\r' && n < size - 1) s[n++] = c;
    s[n] = 0;
    return c < 0 ? -1 : n;
}

/* the answer's head: 0, or -1 if there is none. (An HTTP 100 comes before the answer, and says only "go on") */
static int head(void) {
    char s[160];
    if(line(s, sizeof(s)) < 0 || strncmp(s, "HTTP/1.", 7)) return -1;
    http = atoi(s + 8);
    inchunks = ended = 0;
    left = -1;
    while(line(s, sizeof(s)) > 0) {
        if(!strncasecmp(s, "Content-Length:", 15)) left = atoi(s + 15);
        if(!strncasecmp(s, "Transfer-Encoding:", 18) && strstr(s + 18, "hunked")) inchunks = 1;
    }
    if(inchunks) left = 0;
    gothead = http != 100;
    return 0;
}

/* an answer that starts to come while the job is being sent: a refusal, or one that will be finished when the job is */
int ipp_early(void) {
    if(gothead) return 0;
    if(head()) return 1;
    return gothead && http != 200;
}

static int body(void) {
    char s[24];
    int c;
    if(inchunks && left == 0) {
        if(line(s, sizeof(s)) < 0) return -1;
        if(s[0] == 0 && line(s, sizeof(s)) < 0) return -1;      /* (the new line after the last chunk) */
        if((left = (int)strtol(s, NULL, 16)) <= 0) {
            while((c = line(s, sizeof(s))) > 0) {}              /* (what may follow the 0, and an empty line) */
            ended = c == 0;
            return -1;
        }
    }
    if(left == 0) {
        ended = 1;
        return -1;
    }
    c = get();
    if(left > 0) left--;
    else if(c == -1) ended = 1;                                 /* (it goes on until the connection is closed) */
    return c;
}

/* what follows IPP's own end in the answer to a job, read. A printer may answer before it has taken in all of the job, and end
   its answer only when it has: closed before that, the connection is reset, and the end of the job is lost. 0, or if the end
   does not come net_get's reason. Only a connection that breaks (-3) is an error: a printer that leaves its answer
   unfinished may have printed everything */
static int rest(void) {
    patience = 30;
    while(body() >= 0) {}
    return ended ? 0 : said;
}

static int number(int n) {
    int v = 0, c;
    for(; n--; v = v << 8 | c)
        if((c = body()) < 0) return -1;
    return v;
}

/* urf-supported's word is w, alone or with the depths that can be had: W8, or W8-16 */
static int depth8(const char *s, const char *w) {
    const size_t n = strlen(w);
    return !strncmp(s, w, n) && (s[n] == 0 || s[n] == '-');
}

/* one value of an attribute that the printer gave */
static void note(const char *name, int tag, const uint8_t *v, int n) {
    static const char *const media[PAPERS] = {"iso_a4_210x297mm", "na_letter_8.5x11in"};
    static const char *const backs[] = {"normal", "flipped", "rotated", "manual-tumble"};
    const char *s = (const char *)v;
    int i, k = n >= 4 ? (int)((uint32_t)v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]) : 0;
    raster *u = &its.as[URF], *p = &its.as[PWG];
    if(!strcmp(name, "status-message")) snprintf(reason, sizeof(reason), "%.95s", s);
    else if(!strcmp(name, "printer-make-and-model")) snprintf(its.model, sizeof(its.model), "%.79s", s);
    else if(!strcmp(name, "document-format-supported")) {
        if(!strcmp(s, "image/urf")) u->ok = 1;
        if(!strcmp(s, "image/pwg-raster")) p->ok = 1;
    } else if(!strcmp(name, "urf-supported")) {
        if(depth8(s, "W8")) u->grey = 1;
        if(depth8(s, "SRGB24")) u->colour = 1;
        if(!strncmp(s, "DM", 2) && s[2] >= '1' && s[2] <= '4') u->back = s[2] - '1';
        if(!strncmp(s, "RS", 2))
            for(s++; *s == 'S' || *s == '-'; s += strspn(s, "0123456789"))
                if((k = atoi(++s)) > 0 && u->n < MAXDPI) u->dpi[u->n++] = k;
    } else if(!strcmp(name, "pwg-raster-document-type-supported")) {
        if(!strcmp(s, "sgray_8")) p->grey = 1;
        if(!strcmp(s, "srgb_8")) p->colour = 1;
    } else if(!strcmp(name, "pwg-raster-document-sheet-back")) {
        for(i = 0; i < 4; i++)
            if(!strcmp(s, backs[i])) p->back = i;
    } else if(!strcmp(name, "pwg-raster-document-resolution-supported")) {
        if(tag == 0x32 && n == 9 && v[8] == 3 && !memcmp(v, v + 4, 4) && p->n < MAXDPI) p->dpi[p->n++] = k;
    } else if(!strcmp(name, "sides-supported")) {
        if(!strcmp(s, "two-sided-long-edge")) its.sides |= LONG_EDGE;
        if(!strcmp(s, "two-sided-short-edge")) its.sides |= SHORT_EDGE;
    } else if(!strcmp(name, "print-color-mode-supported")) {
        if(!strcmp(s, "color")) its.modes |= 1;
        if(!strcmp(s, "monochrome")) its.modes |= 2;
    } else if(!strcmp(name, "print-scaling-supported")) {
        if(!strcmp(s, "none")) its.unscaled = 1;
    } else if(!strcmp(name, "media-supported")) {
        for(i = 0; i < PAPERS; i++)
            if(!strcmp(s, media[i])) its.paper[i] = 1;
    } else if(!strcmp(name, "media-left-margin-supported") || !strcmp(name, "media-right-margin-supported")) {
        if(tag == 0x21 && k > its.side && k < 2540) its.side = k;
    } else if(!strcmp(name, "media-top-margin-supported") || !strcmp(name, "media-bottom-margin-supported")) {
        if(tag == 0x21 && k > its.end && k < 2540) its.end = k;
    } else if(!strcmp(name, "printer-state-reasons") && strcmp(s, "none")) {
        n = (int)strlen(its.says);
        snprintf(its.says + n, sizeof(its.says) - n, "%s%s", n ? ", " : "", s);
    }
}

/* the rest of the answer read: 0 (IPP's status is then in status), or -1 if there was none, or it broke off */
static int answer(void) {
    static uint8_t v[256];
    char name[64] = "";
    int tag, n, i, c, deep = 0;
    status = -1;
    reason[0] = 0;
    while(!gothead)
        if(head()) return -1;
    if(http != 200) return 0;
    if(number(2) < 0 || (n = number(2)) < 0 || number(4) < 0) return -1;
    while((tag = body()) != 3) {
        if(tag < 0) return -1;
        if(tag < 0x10) continue;
        if((i = number(2)) < 0) return -1;
        for(c = 0; i > 0; i--, c++) {           /* (no name: another value of the last one) */
            int b = body();
            if(b < 0) return -1;
            if(c < (int)sizeof(name) - 1) {
                name[c] = b;
                name[c + 1] = 0;
            }
        }
        if((i = number(2)) < 0) return -1;
        for(c = 0; i > 0; i--) {
            int b = body();
            if(b < 0) return -1;
            if(c < (int)sizeof(v) - 1) v[c++] = b;
        }
        v[c] = 0;
        if(tag == 0x34) deep++;                 /* (a collection: nothing in one is wanted) */
        else if(tag == 0x37) deep--;
        else if(deep == 0) note(name, tag, v, c);
    }
    status = n;
    return 0;
}

/* what was wrong with an answer, printed: always 1 */
static int wrong(const char *what) {
    if(http == 426) return error("%s: it takes only encrypted connections, which this program cannot make. Look for a setting that allows others in the printer's own web page", host);
    if(http == 401 || http == 403) return error("%s: it wants a password for %s (HTTP %d)", host, what, http);
    if(http == 503 || status == 0x0507) return error("%s is busy with another job: try again when that is done", host);
    if(http != 200) return error("%s: it does not take %s here (HTTP %d)", host, what, http);
    if(status == 0x0506) return error("%s is not taking jobs", host);
    return error("%s refused %s: %s (IPP %04X)", host, what, reason[0] ? reason : "no reason given", (unsigned)status);
}

/* the printer asked what it takes: 0 with that in its, or 1 with the reason printed */
int ipp_ask(void) {
    static const char *const paths[] = {"/ipp/print", "/ipp/printer", "/ipp", "/"};
    static const char *const want[] = {
        "printer-make-and-model", "document-format-supported", "urf-supported", "pwg-raster-document-type-supported",
        "pwg-raster-document-resolution-supported", "pwg-raster-document-sheet-back", "sides-supported", "print-color-mode-supported",
        "print-scaling-supported", "media-supported", "media-left-margin-supported", "media-right-margin-supported", "media-top-margin-supported",
        "media-bottom-margin-supported", "printer-state-reasons"};
    int given = path[0] != 0, n = 0, i, r;
    patience = 30;
    for(;;) {
        if(!given) snprintf(path, sizeof(path), "%s", paths[n]);
        memset(&its, 0, sizeof(its));
        if(net_open(host, port)) return 1;
        r = request(0x0B);
        for(i = 0; r == 0 && i < (int)(sizeof(want) / sizeof(want[0])); i++) r = word(0x44, i ? "" : "requested-attributes", want[i]);
        if(r == 0) r = put("\003", 1) || net_end();
        if(answer()) r = r ? net_failed() : -1;
        else r = 0;
        net_close(0);
        if(stopped || r > 0) return 1;
        if(r) return error("%s: it did not answer as an AirPrint printer does", host);
        if(status == 0x0503 && version == 2) version = 1;
        else if(!given && n < 3 && (http == 404 || http == 405 || http == 400 || http == 403)) n++;
        else break;
    }
    return http != 200 || status < 0 || status > 0xFF ? wrong("questions") : 0;
}

/* a job begun: 0, or 1 with the reason printed. ipp_job, once it is known how its pages are to be, sends all that comes before
   them: 0 or -1 */
int ipp_open(void) {
    patience = 120;                             /* (it may take in the last page before it answers) */
    return net_open(host, port) ? 1 : request(2) ? net_failed() : 0;
}

int ipp_job(const char *format, int colour, int sides) {
    if(word(0x42, "requesting-user-name", "mmbasic") || word(0x42, "job-name", "printer.app") || word(0x49, "document-format", format) ||
       put("\002", 1)) return -1;
    if(its.paper[paper] && word(0x44, "media", paper == LETTER ? "na_letter_8.5x11in" : "iso_a4_210x297mm")) return -1;
    if(its.sides && word(0x44, "sides", sides == LONG_EDGE ? "two-sided-long-edge" : sides ? "two-sided-short-edge" : "one-sided")) return -1;
    if((its.modes & (colour ? 1 : 2)) && word(0x44, "print-color-mode", colour ? "color" : "monochrome")) return -1;
    if(its.unscaled && word(0x44, "print-scaling", "none")) return -1;
    return put("\003", 1);
}

/* the job ended (r -1: it could not all be sent), and what the printer thinks of it: 0, or 1 with the reason printed. After
   Ctrl-C the connection is only closed, and the printer gives up what it has not printed */
int ipp_close(int r) {
    if(!stopped) {
        if(r >= 0) r = net_end();
        if(r < 0) patience = 10;
        if(answer()) r = stopped ? 1 : r < 0 ? net_failed() : error("%s did not say whether it took the job", host);
        else if(http != 200 || status < 0 || status > 0xFF) r = wrong("the job");
        else if(r < 0) r = net_failed();
        else if((r = rest()) == -3) r = error("%s took the job, but broke the connection: look whether the last page is there", host);
        else {
            if(r && !stopped) printf("%s took the job, but did not finish its answer: look whether the last page is there\n", host);
            r = 0;
        }
    }
    net_close(!stopped && r == 0 ? 2 : 0);
    return stopped || r;
}
