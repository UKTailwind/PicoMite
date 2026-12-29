/* out.c: what printer.app sends, to the printer's own TCP port, by LPR or IPP or to a file (-o); its messages, Ctrl-C and the
   network kept going. MIT License, as cmm2img.h. */
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include "cmm2.h"
#include "printer.h"

/* ---- messages, Ctrl-C and the network kept going ---- */

int stopped;                             /* Ctrl-C has been pressed */
static int counting;                     /* the job is only being measured: nothing is sent, and nothing said */
static uint64_t polled;

int error(const char *fmt, ...) {
    va_list ap;
    if(counting) return 1;               /* (it is said when the job is sent) */
    printf("printer: ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    return 1;
}

void pump(void) {
    uint64_t now;
    cmm2->net_poll();
    now = cmm2->micros();
    if(now - polled >= 20000) {
        polled = now;
        if(cmm2->poll()) stopped = 1;
    }
}

/* ---- where the job goes: the printer, or a file (-o) ---- */

static int sock = -1;
static FILE *outfile;
static uint8_t room[8 + 4096 + 2], *const obuf = room + 8;      /* (a chunk's size goes before it, a new line after) */
#define OBUF      4096
static int on;
static int broken;                       /* the connection failed, and that has been said */
int chunked;                             /* HTTP (ipp.c's): 1 what is put goes in chunks, 2 as it is, and net_failed says what
                                            went wrong */
static int failed;                       /* that; 0: the printer would not have it all */
uint32_t sent;

#define LPR_PORT  515

static const char *net_reason(int r) {
    switch(r) {
    case -19:  return "no Wi-Fi";
    case -103:
    case -104: return "the printer closed the connection";
    case -110: return "no answer";
    case -111: return "refused (is it a printer, or busy with another job?)";
    case -101:
    case -113: return "nothing there";
    default:   return "a network error";
    }
}

/* what is in obuf sent. 0, or -1 with the reason printed. The printer takes a page no faster than it prints it once its
   own memory is full, so a wait is not an error; after Ctrl-C it is given 5 seconds */
int flush(void) {
    const uint8_t *b = obuf;
    int n = 0, r, told = 0;
    uint64_t since;
    if(on == 0) return 0;
    if(counting) {
        sent += on;
        on = 0;
        pump();
        return 0;
    }
    if(outfile) {
        n = (int)fwrite(obuf, 1, on, outfile);
        r = n == on;
        sent += n;
        on = 0;
        if(!r) error("the file could not be written (is the disk full?)");
        return r ? 0 : -1;
    }
    if(chunked == 1) {
        char s[12];
        r = snprintf(s, sizeof(s), "%X\r\n", (unsigned)on);
        b = memcpy(obuf - r, s, r);
        memcpy(obuf + on, "\r\n", 2);
        on += r + 2;
    }
    since = cmm2->micros();
    while(n < on) {
        if(chunked && (r = cmm2->sock_state(sock)) > 0 && (r & 2) && ipp_early()) {
            failed = 0;
            return -1;
        }
        r = cmm2->sock_send(sock, b + n, on - n, NULL, 0);
        if(r < 0 && chunked) {
            failed = r;
            return -1;
        }
        if(r < 0) {
            broken = error("%s", net_reason(r));
            return -1;
        }
        if(r > 0) {
            n += r;
            sent += r;
            since = cmm2->micros();
        }
        pump();
        if(r == 0) {
            uint64_t wait = cmm2->micros() - since;
            if(stopped && wait > 5000000) return -1;
            if(!told && wait > 60000000) {
                told = 1;
                printf("The printer has taken nothing for a minute: is it out of paper or ink? (Ctrl-C stops)\n");
            }
        }
    }
    on = 0;
    return 0;
}

int put(const void *p, int n) {
    const uint8_t *s = p;
    while(n > 0) {
        int k = OBUF - on;
        if(k > n) k = n;
        memcpy(obuf + on, s, k);
        on += k;
        s += k;
        n -= k;
        if(on == OBUF && flush()) return -1;
    }
    return 0;
}

static uint8_t ibuf[512];
static int ihave, iat;                   /* what the printer has said: read, and used */

/* the next byte that the printer says: -1 if it closed the connection, -2: nothing in time, or -3 if that failed */
int net_get(int seconds) {
    uint64_t end = cmm2->micros() + seconds * 1000000ull;
    while(iat == ihave) {
        int r = cmm2->sock_recv(sock, ibuf, sizeof(ibuf), NULL, NULL);
        if(r > 0) {
            ihave = r;
            iat = 0;
        } else if(r != -11) return r == 0 ? -1 : -3;
        else if(cmm2->micros() > end || stopped) return -2;
        else pump();
    }
    return ibuf[iat++];
}

/* the connection made: 0, or 1 with the reason printed */
int net_open(const char *address, int port) {
    uint8_t ip[4], own[16];
    uint64_t end;
    int r = cmm2->net_poll();
    on = ihave = iat = chunked = broken = 0;
    sent = 0;
    if(r == 0) return error("there is no Wi-Fi here");
    for(end = cmm2->micros() + 15000000; r != 2; r = cmm2->net_poll()) {
        pump();
        if(stopped) return 1;
        if(cmm2->micros() > end) return error("no Wi-Fi network is joined: set one with OPTION WIFI");
    }
    for(end = cmm2->micros() + 10000000; (r = cmm2->net_dns(address, ip)) != 0;) {
        pump();
        if(stopped) return 1;
        if(r < 0 || cmm2->micros() > end) return error("%s: no such name on the network", address);
    }
    if(cmm2->net_ifconfig(own) == 0 && !memcmp(own, ip, 4))
        return error("%s is this computer's own address: use -a again with the printer's", address);
    if((sock = cmm2->sock_open(1)) < 0) return error("%s", net_reason(sock));
    r = cmm2->sock_connect(sock, ip, port);
    for(end = cmm2->micros() + 15000000; r >= 0;) {
        r = cmm2->sock_state(sock);
        if(r > 0 && (r & 1)) return 0;
        if(r >= 0 && cmm2->micros() > end) r = -110;
        pump();
        if(stopped) return 1;
    }
    if(r == -111 && port == 9100)
        return error("%s: refused. Is it busy? If it has AirPrint, use  -a ipp:%s ; if it only takes LPR, use  -a lpr:%s", address,
                     address, address);
    if(r == -111 && port == 631) return error("%s: refused. Is it busy, or has it no AirPrint?", address);
    return error("%s: %s", address, net_reason(r));
}

/* ---- LPR (RFC 1179), for a printer that has no port of its own to take a job as it is, or is only known by its queue ----

   The printer is asked for a queue, and given a control file (who prints what) and then the job, whose length has to be
   said before it: so the job is made twice, and only counted the first time. Every step is answered with one byte, 0 for
   yes. The RFC would have the connection come from ports 721 to 731; printers do not look, and it is not done here */

#define LPR_HOST  "mmbasic"

static uint32_t promised;                /* the job's length as the printer was told it; 0: not LPR */

/* lpr:ADDRESS or lpr:ADDRESS/QUEUE (or lpr://, or lpd): what is after the "lpr:", or NULL if the address is not one */
static const char *lpr_address(const char *a) {
    if(strncasecmp(a, "lpr:", 4) && strncasecmp(a, "lpd:", 4)) return NULL;
    a += 4;
    return strncmp(a, "//", 2) ? a : a + 2;
}

int out_is_lpr(const char *address) {
    const char *a = lpr_address(address);
    return a == NULL ? 0 : a[0] == 0 || a[0] == '/' ? -1 : 1;
}

/* from here to count_end what is put is only counted. count_end gives how much it was */
void count_start(void) {
    counting = 1;
    on = 0;
    sent = 0;
}

uint32_t count_end(void) {
    uint32_t n;
    flush();
    n = sent;
    counting = 0;
    sent = 0;
    return n;
}

/* n bytes sent, and the printer's one byte in answer: 0 or what it said, as net_get's -1 to -3, or -4 if they could not be sent, with the reason printed */
static int ask(const char *s, int n) {
    uint32_t was = sent;
    int r = put(s, n) || flush();
    sent = was;                          /* (these are not the job's) */
    return r ? -4 : net_get(15);
}

/* everything before the job itself. 0, or 1 with the reason printed */
static int lpr_start(const char *queue, uint32_t size) {
    char c[160], s[160];                 /* (a queue's name has fewer than 128 letters) */
    int n, k, r, job = (int)(cmm2->micros() / 1000 % 1000);
    r = ask(s, snprintf(s, sizeof(s), "\002%s\n", queue));
    if(stopped || r == -4) return 1;
    if(r == -2) return error("the printer does not answer (LPR). Is it busy with another job?");
    if(r) return error("the printer will not take a job for a queue called %s: give its name, as -a lpr:ADDRESS/NAME", queue);
    n = snprintf(c, sizeof(c), "H%s\nP%s\nJprinter.app\nldfA%03d%s\nUdfA%03d%s\nNprinter.app\n", LPR_HOST, LPR_HOST, job, LPR_HOST,
                 job, LPR_HOST);
    k = snprintf(s, sizeof(s), "\002%d cfA%03d%s\n", n, job, LPR_HOST);
    if((r = ask(s, k)) == 0 && (r = ask(c, n + 1)) == 0) {      /* (with the 0 that ends it) */
        k = snprintf(s, sizeof(s), "\003%lu dfA%03d%s\n", (unsigned long)size, job, LPR_HOST);
        r = ask(s, k);
    }
    if(r == 0) {
        promised = size;
        return 0;
    }
    return stopped || r == -4 ? 1 : error(r == -2 ? "the printer stopped answering (LPR)" : "the printer refused the job (LPR)");
}

/* after the job: its closing 0 and the printer's last answer. A printer may give that only when it has room for all of the
   job, or never, so none is not an error. 0, or 1 with the reason printed */
static int lpr_end(void) {
    uint32_t size = promised;
    int r;
    promised = 0;
    if(stopped || broken) return broken; /* (cut short: the connection is only closed) */
    if(sent != size) return error("the job was not the same when it was sent: is a file being changed?");
    r = ask("", 1);
    if(r > 0) return error("the printer refused the job when it had it all (LPR)");
    return r == -3 ? error("the printer broke the connection at the end of the job (LPR)") : r == -4;
}

/* ---- what ipp.c sends, which is HTTP's ---- */

int net_send(const void *p, int n) {
    chunked = 2;
    return put(p, n) || flush() ? -1 : 0;
}

int net_end(void) {
    if(flush()) return -1;
    return net_send("0\r\n\r\n", 5);
}

/* why a flush of these did not send it all, printed: always 1 */
int net_failed(void) {
    return stopped ? 1 : error("%s", net_reason(failed ? failed : -104));
}

/* wait: the seconds that the printer is given to close its side first, which it was asked to do when it has all of the job
   and has answered. What it may still have said is read: closed with it unread, the connection would be reset */
void net_close(int wait) {
    uint8_t b[64];
    uint64_t end = cmm2->micros() + wait * 1000000ull;
    int r;
    if(sock >= 0) {
        while(((r = cmm2->sock_recv(sock, b, sizeof(b), NULL, NULL)) > 0 || r == -11) && !stopped &&
              cmm2->micros() < end + (r > 0 ? 3000000 : 0)) pump();         /* (3 s more for one that goes on talking) */
        cmm2->sock_close(sock);
    }
    sock = -1;
    on = chunked = 0;
    for(end = cmm2->micros() + 100000; cmm2->micros() < end;) pump();
}

/* ---- opened and closed ---- */

/* closed as soon as everything is sent, which is what makes the printer let the last sheet go. What the printer may have
   said is read first: closed with it unread, the connection would be reset, and the end of the job lost.
   watch: the job went to the printer's own port, where nothing answers for it, and its end (up to 11 KB, or all of a short
   job) is only on its way when it is all sent: so the connection is watched for a moment, and 1 is returned if the printer
   broke it. A printer that is switched off then is not noticed: only the firmware knows what has been acknowledged */
static int close_printer(int watch) {
    uint8_t b[64];
    uint64_t end;
    int r = 0;
    if(sock < 0) return 0;
    for(end = cmm2->micros() + 1500000; watch && !stopped && cmm2->micros() < end; pump())
        if((r = cmm2->sock_recv(sock, b, sizeof(b), NULL, NULL)) <= 0 && r != -11) break;      /* (0: closed in the ordinary way) */
    while(cmm2->sock_recv(sock, b, sizeof(b), NULL, NULL) > 0) {}
    cmm2->sock_close(sock);
    sock = -1;
    for(end = cmm2->micros() + (watch ? 500000 : 1500000); cmm2->micros() < end;) pump();     /* (the last of it on its way) */
    return watch && !stopped && r < 0 && r != -11;
}

/* the way out opened: the file name, or the printer at address. size: the job's length, if out_is_lpr. 0, or 1 with the
   reason printed */
int out_open(const char *name, const char *address, int port, uint32_t size) {
    const char *a = lpr_address(address), *q;
    char host[128];
    on = 0;
    sent = 0;
    if(name) {
        if((outfile = fopen(name, "wb")) == NULL) return error("%s cannot be written", name);
        return 0;
    }
    if(a == NULL) return net_open(address, port);
    snprintf(host, sizeof(host), "%.*s", (int)strcspn(a, "/"), a);
    q = strchr(a, '/');
    return net_open(host, LPR_PORT) || lpr_start(q && q[1] ? q + 1 : "lp", size);
}

int out_close(void) {
    int r = 0, watch = sent > 0 && !promised && !chunked && !broken;     /* (LPR and IPP have the printer's own answer) */
    if(outfile && fclose(outfile)) r = error("the file could not be written");
    outfile = NULL;
    if(promised && lpr_end()) r = 1;
    if(close_printer(watch)) r = error("the printer broke the connection at the end of the job: look whether the last page is there");
    return r;
}
