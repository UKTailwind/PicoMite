/* gitmod.c: the GIT command's module, A:/git/git.mod (docs/Git_Plan.md). The firmware's GIT command (Src/User.c,
   cmd_git) loads it at the first GIT and hands it the statement after GIT, as USER hands a USER module its own:
       GIT CLONE "owner/repo" [, branch$] [, folder$]
       GIT STATUS
       GIT PULL
       GIT PUSH "message"
       GIT LOG [n]
       MM.INFO(GIT STATUS)      the number of files changed since the last clone, pull or push
       MM.INFO(GIT BRANCH)      the branch, MM.INFO(GIT REPO) the repository, MM.INFO(GIT COMMIT) its commit (7 digits)
   It keeps a folder of the card in step with a branch of a GitHub repository through GitHub's REST API (the Git Data
   API): no pack files and no history here. The folder's state is its .cmm2git file: the repository, the branch, the
   commit and tree it was last in step with, and a line for each file (its git hash, its line endings, its path).
   - The network: the firmware's sockets with TLS (services version 27): one connection to api.github.com for each GIT
     statement, kept alive between its requests, the certificate checked against A:/git/cacert.pem.
   - Signing in: the first line of A:/git/token, a GitHub personal access token, if there is one (a public repository
     clones, pulls and logs without one).
   - Line endings: a file held with LF in the repository is CR LF on the card (EDIT's and SAVE's), and goes back as LF;
     any other (CR LF already, or binary: a zero byte in its first 8,000, as git decides) is kept as it is. A new file
     goes up with LF, unless it is binary. The hashes compared are of the repository's form.
   - An error (MMBasic's, from B->error) leaves the module at once, as Ctrl-C does: what it held (the connection, the
     CA bundle, its files and memory) is given back at the start of the next GIT and when it goes (forget).
   MIT License, as cmm2img.h. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cmm2user.h"

#define HOST       "api.github.com"
#define CAFILE     "A:/git/cacert.pem"
#define TOKENFILE  "A:/git/token"
#define STATEFILE  ".cmm2git"
#define PARTFILE   STATEFILE ".part"            /* a file of GitHub's as it arrives, in the folder's root */
#define INMEM_MAX  (256 * 1024)                 /* a blob up to this is read whole, then written; a longer one is
                                                   written as it comes, its kind told from its first 8,000 bytes */
#define SECS       30                           /* the longest wait for GitHub, in seconds */

static const struct cmm2_basic *B;

/* ---- what a GIT statement holds, given back by release() ---- */
static int sock = -1;                           /* the connection, or -1 */
static int ca_loaded;                           /* the CA bundle given to tls_ca */
static FILE *fin, *fout;                        /* a file being read or written */
static char part[300];                          /* PARTFILE's full name while there is one: it goes if the pull stops */
static char *body;                              /* a response's body, malloc's */
static char token[256];

typedef struct {                                /* a file of the folder, as .cmm2git has it */
    char sha[41];
    char eol;                                   /* 'L': LF in the repository, CR LF here; '-': as it is */
    char exec;                                  /* '7': mode 100755; '6': 100644 */
    char state;                                 /* what STATUS found: 0 unchanged, 'M' changed, 'D' deleted, 'N' new */
    char *path;
    char newsha[41];                            /* the hash it has here now ('M', 'N') */
} entry_t;
static struct {
    char dir[256];                              /* the folder, a full path ("A:/PROJ") */
    char repo[128];                             /* owner/name */
    char branch[128];
    char commit[41], tree[41];
    entry_t *e;
    int n, cap;
} S;

static void free_state(void) {
    for (int i = 0; i < S.n; i++) free(S.e[i].path);
    free(S.e);
    S.e = NULL;
    S.n = S.cap = 0;
}

static void release(void) {
    if (sock >= 0) { cmm2->sock_close(sock); sock = -1; }
    if (ca_loaded) { cmm2->tls_ca(NULL, 0); ca_loaded = 0; }
    if (fin) { fclose(fin); fin = NULL; }
    if (fout) { fclose(fout); fout = NULL; }
    if (part[0]) { cmm2->file_remove(part); part[0] = 0; }
    free(body);
    body = NULL;
    free_state();
}

/* MMBasic's error, with printf's formatting, after what the statement held is given back */
/* (a message should fit in 63 characters as it will be printed: the PicoMite's MM.ERRMSG$ and its error line are cut
   there, MAXERRMSG 64) */
static void fail(const char *fmt, ...) {
    char m[240];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof(m), fmt, ap);
    va_end(ap);
    release();
    B->error("$", m);
}

static void abort_check(void) {
    if (cmm2->break_take()) fail("GIT stopped by Ctrl-C");
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (p == NULL) fail("GIT has not enough memory (%u bytes wanted)", (unsigned)n);
    return p;
}

static char *xstrdup(const char *s) {
    char *p = xmalloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}

static void say(const char *fmt, ...) {
    char m[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof(m), fmt, ap);
    va_end(ap);
    B->print(m);
}

static unsigned long now_ms(void) { return (unsigned long)(cmm2->micros() / 1000); }

/* ---- SHA-1 (FIPS 180-4), for git's hashes: "blob <size>\0" and the bytes ---- */
typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; int n; } sha1_t;

static uint32_t rol(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }

static void sha1_block(sha1_t *s, const uint8_t *p) {
    uint32_t w[80], a, b, c, d, e, t;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
}

static void sha1_init(sha1_t *s) {
    static const uint32_t h0[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    memcpy(s->h, h0, sizeof(h0));
    s->len = 0;
    s->n = 0;
}

static void sha1_add(sha1_t *s, const void *data, size_t n) {
    const uint8_t *p = data;
    s->len += n;
    while (n) {
        int k = 64 - s->n < (int)n ? 64 - s->n : (int)n;
        memcpy(s->buf + s->n, p, k);
        s->n += k; p += k; n -= k;
        if (s->n == 64) { sha1_block(s, s->buf); s->n = 0; }
    }
}

static void sha1_hex(sha1_t *s, char out[41]) {
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80, z = 0, l[8];
    sha1_add(s, &pad, 1);
    while (s->n != 56) sha1_add(s, &z, 1);
    for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_add(s, l, 8);
    for (int i = 0; i < 5; i++) sprintf(out + 8 * i, "%08lx", (unsigned long)s->h[i]);
    out[40] = 0;
}

/* ---- the network: one TLS connection to api.github.com ---- */
static uint8_t rx[2048];                        /* what has arrived and is not taken yet */
static int rxn, rxp;

static void load_ca(void) {
    FILE *f;
    long n;
    char *pem;
    int r;
    if (ca_loaded) return;
    f = fopen(CAFILE, "rb");
    if (f == NULL) fail("Cannot find %s: GitHub's root certificates", CAFILE);
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    pem = xmalloc(n);
    if (fread(pem, 1, n, f) != (size_t)n) { fclose(f); free(pem); fail("Cannot read %s", CAFILE); }
    fclose(f);
    r = cmm2->tls_ca(pem, (int)n);
    free(pem);
    if (r) fail("%s has no certificate GIT can use (%d)", CAFILE, r);
    ca_loaded = 1;
}

static void net_close(void) {
    if (sock >= 0) { cmm2->sock_close(sock); sock = -1; }
    rxn = rxp = 0;
}

static void net_open(void) {
    static uint8_t ip[4];
    static int have_ip;
    unsigned long t0;
    int r, st;
    if (sock >= 0) {                            /* kept alive from the last request, if GitHub has not closed it */
        st = cmm2->sock_state(sock);
        if (st > 0 && (st & 1) && !(st & 8)) return;
        net_close();
    }
    load_ca();
    if (!have_ip) {
        t0 = now_ms();
        while ((r = cmm2->net_dns(HOST, ip)) == 1) {
            cmm2->net_poll();
            abort_check();
            if (now_ms() - t0 > 10000) fail("No DNS answer for %s: is the WiFi connected?", HOST);
        }
        if (r) fail("%s not found (%d): is the WiFi connected?", HOST, r);
        have_ip = 1;
    }
    sock = cmm2->sock_open(1);
    if (sock == -19) { sock = -1; fail("No WiFi: GIT needs OPTION WIFI and a network"); }
    if (sock < 0) { int e = sock; sock = -1; fail("No socket free (%d)", e); }
    if ((r = cmm2->sock_tls(sock, HOST)) != 0) fail("TLS could not be set up (%d)", r);
    if ((r = cmm2->sock_connect(sock, ip, 443)) != 0) { have_ip = 0; fail("Cannot connect to %s (%d)", HOST, r); }
    t0 = now_ms();
    while ((st = cmm2->sock_state(sock)) < 0 || !(st & 1)) {   /* (an error first: -103 has its low bit set) */
        if (st < 0) {                            /* (a certificate's dates are checked against the clock) */
            int d[6];
            cmm2->datetime(d);
            have_ip = 0;
            fail("Certificate refused: clock %02d-%02d-%04d right? WEB NTP sets it", d[2], d[1], d[0]);
        }
        cmm2->net_poll();
        abort_check();
        if (now_ms() - t0 > SECS * 1000UL) fail("No connection to %s in %d s", HOST, SECS);
    }
    rxn = rxp = 0;
}

static void send_all(const void *data, int n) {
    const uint8_t *p = data;
    unsigned long t0 = now_ms();
    while (n > 0) {
        int k = cmm2->sock_send(sock, p, n, NULL, 0);
        if (k < 0) fail("The connection to GitHub failed while sending (%d)", k);
        if (k > 0) { p += k; n -= k; t0 = now_ms(); }
        cmm2->net_poll();
        abort_check();
        if (now_ms() - t0 > SECS * 1000UL) fail("GitHub took nothing for %d s", SECS);
    }
}

/* the next byte from GitHub, or -1 once it has closed the connection */
static int rx_byte(void) {
    unsigned long t0;
    if (rxp < rxn) return rx[rxp++];
    t0 = now_ms();
    for (;;) {
        int k = cmm2->sock_recv(sock, rx, sizeof(rx), NULL, NULL);
        if (k > 0) { rxn = k; rxp = 1; return rx[0]; }
        if (k == 0) return -1;
        if (k != -11) fail("The connection to GitHub failed (%d)", k);
        cmm2->net_poll();
        abort_check();
        if (now_ms() - t0 > SECS * 1000UL) fail("No answer from GitHub in %d s", SECS);
    }
}

/* ---- HTTP/1.1 ---- */
static struct {
    int status;
    long length;                                /* Content-Length, or -1 */
    int chunked, close;
    long left;                                  /* of the body (or of its chunk) */
    int done;
} R;

static void url_add(char *out, int size, const char *s) {   /* s added to out, %-encoded as a URL's path needs */
    int n = strlen(out);
    for (; *s && n < size - 4; s++) {
        unsigned char c = *s;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("-._~/", c))
            out[n++] = c;
        else n += sprintf(out + n, "%%%02X", c);
    }
    out[n] = 0;
}

/* a request begun: its line and headers sent (body_len -1: no body), the connection opened if need be */
static void request(const char *method, const char *path, long body_len, const char *accept) {
    char h[700];
    int n;
    net_open();
    n = snprintf(h, sizeof(h), "%s %s HTTP/1.1\r\nHost: " HOST "\r\nUser-Agent: MMBasic-GIT\r\nAccept: %s\r\n"
                 "X-GitHub-Api-Version: 2022-11-28\r\n", method, path, accept ? accept : "application/vnd.github+json");
    if (token[0]) n += snprintf(h + n, sizeof(h) - n, "Authorization: Bearer %s\r\n", token);
    if (body_len >= 0) n += snprintf(h + n, sizeof(h) - n, "Content-Type: application/json\r\nContent-Length: %ld\r\n",
                                     body_len);
    n += snprintf(h + n, sizeof(h) - n, "\r\n");
    send_all(h, n);
}

static int read_line(char *buf, int size) {      /* a header's line, without its CR LF: its length, or -1 at the end */
    int n = 0, c;
    while ((c = rx_byte()) >= 0) {
        if (c == '\n') break;
        if (c != '\r' && n < size - 1) buf[n++] = c;
    }
    buf[n] = 0;
    return c < 0 && n == 0 ? -1 : n;
}

static long hexval(const char *s) { return strtol(s, NULL, 16); }

/* the reply's status line and headers */
static void response(void) {
    char line[512];
    memset(&R, 0, sizeof(R));
    R.length = -1;
    do {                                         /* (a 100 Continue is followed by the real status) */
        if (read_line(line, sizeof(line)) < 0) fail("GitHub closed the connection with no reply");
        if (strncmp(line, "HTTP/1.", 7) || strlen(line) < 12) fail("Not an HTTP reply: %.60s", line);
        R.status = atoi(line + 9);
        while (read_line(line, sizeof(line)) > 0) {
            if (!strncasecmp(line, "Content-Length:", 15)) R.length = atol(line + 15);
            else if (!strncasecmp(line, "Transfer-Encoding:", 18) && strstr(line, "chunked")) R.chunked = 1;
            else if (!strncasecmp(line, "Connection:", 11) && strstr(line, "close")) R.close = 1;
        }
    } while (R.status == 100);
    if (R.chunked) R.left = 0;
    else if (R.length >= 0) R.left = R.length;
    else { R.left = -1; R.close = 1; }           /* (to the end of the connection) */
    if (R.left == 0 && !R.chunked) R.done = 1;
}

/* up to n bytes of the body: how many, 0 at its end */
static int body_read(uint8_t *buf, int n) {
    int k = 0, c;
    char line[64];
    while (k < n && !R.done) {
        if (R.chunked && R.left == 0) {
            if (read_line(line, sizeof(line)) < 0) fail("GitHub closed the connection in a reply");
            if (line[0] == 0 && read_line(line, sizeof(line)) < 0) fail("GitHub closed the connection in a reply");
            R.left = hexval(line);
            if (R.left == 0) {                    /* the last chunk: its trailer, to the empty line */
                while (read_line(line, sizeof(line)) > 0) {}
                R.done = 1;
                break;
            }
        }
        c = rx_byte();
        if (c < 0) {
            if (R.left < 0) { R.done = 1; break; }
            fail("GitHub closed the connection in a reply");
        }
        buf[k++] = c;
        if (R.left > 0 && --R.left == 0 && !R.chunked) R.done = 1;
    }
    return k;
}

/* the rest of the reply read: its body in body (malloc's, a zero after it), and the connection closed if GitHub
   closes it */
static long body_all(void) {
    long cap = R.length >= 0 && !R.chunked ? R.length + 1 : 4096, n = 0;   /* (a known length read exactly) */
    int k;
    free(body);
    body = xmalloc(cap);
    for (;;) {
        if (cap - n - 1 == 0) {
            if (R.done) break;
            char *b = realloc(body, cap * 2);
            if (b == NULL) fail("GitHub's reply is too long for GIT's memory (%ld bytes)", n);
            body = b;
            cap *= 2;
        }
        k = body_read((uint8_t *)body + n, cap - n - 1 < 4096 ? (int)(cap - n - 1) : 4096);
        if (k == 0) break;
        n += k;
    }
    body[n] = 0;
    if (R.close) net_close();
    return n;
}

/* ---- JSON: just enough to read GitHub's replies, on a string with a zero at its end ---- */
static const char *jws(const char *p) { while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; return p; }

static const char *jskip(const char *p) {         /* past the value at p */
    int depth = 0;
    p = jws(p);
    do {
        if (*p == 0) return p;
        if (*p == '"') {
            for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
            if (*p) p++;
        } else if (*p == '{' || *p == '[') { depth++; p++; }
        else if (*p == '}' || *p == ']') { depth--; p++; }
        else if (depth == 0) {                     /* a number, true, false or null */
            while (*p && !strchr(",}] \n\r\t", *p)) p++;
        } else p++;
        p = depth ? p : jws(p);
    } while (depth > 0);
    return p;
}

/* the value of key in the object at o, or NULL */
static const char *jget(const char *o, const char *key) {
    size_t kl = strlen(key);
    o = jws(o);
    if (o == NULL || *o != '{') return NULL;
    o = jws(o + 1);
    while (*o == '"') {
        const char *k = o + 1, *e = k;
        while (*e && *e != '"') { if (*e == '\\' && e[1]) e++; e++; }
        o = jws(e + 1);
        if (*o != ':') return NULL;
        o = jws(o + 1);
        if ((size_t)(e - k) == kl && !strncmp(k, key, kl)) return o;
        o = jws(jskip(o));
        if (*o == ',') o = jws(o + 1);
    }
    return NULL;
}

static int hex4(const char *p) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : 0);
    }
    return v;
}

/* the string at v into out (UTF-8): its length, or -1 if it is not a string (null is "") */
static int jstr(const char *v, char *out, int size) {
    int n = 0;
    v = jws(v);
    if (v == NULL || *v != '"') { out[0] = 0; return v && !strncmp(v, "null", 4) ? 0 : -1; }
    for (v++; *v && *v != '"' && n < size - 1; v++) {   /* (a character of more than one byte only if it fits) */
        if (*v == '\\') {
            v++;
            switch (*v) {
                case 'n': out[n++] = '\n'; break;
                case 'r': out[n++] = '\r'; break;
                case 't': out[n++] = '\t'; break;
                case 'b': out[n++] = '\b'; break;
                case 'f': out[n++] = '\f'; break;
                case 'u': {
                    int c = hex4(v + 1);
                    v += 4;
                    if (n + 3 >= size) { out[n] = 0; return n; }   /* (no room: the string ends here) */
                    if (c < 0x80) out[n++] = c;
                    else if (c < 0x800) { out[n++] = 0xC0 | c >> 6; out[n++] = 0x80 | (c & 63); }
                    else { out[n++] = 0xE0 | c >> 12; out[n++] = 0x80 | (c >> 6 & 63); out[n++] = 0x80 | (c & 63); }
                    break;
                }
                default: out[n++] = *v;
            }
        } else out[n++] = *v;
    }
    out[n] = 0;
    return n;
}

static const char *jfirst(const char *a) {        /* the first element of the array at a, or NULL */
    a = jws(a);
    if (a == NULL || *a != '[') return NULL;
    a = jws(a + 1);
    return *a == ']' ? NULL : a;
}

static const char *jnext(const char *e) {         /* the element after e, or NULL */
    e = jws(jskip(e));
    if (*e != ',') return NULL;
    return jws(e + 1);
}

/* GitHub's message in the body of a refusal */
static const char *gh_message(void) {
    static char m[160];
    if (body == NULL || jstr(jget(body, "message"), m, sizeof(m)) <= 0) strcpy(m, "no message");
    return m;
}

/* a whole request (body NULL: none) and its reply read into body: its status, the expected ones left to the caller */
static int api(const char *method, const char *path, const char *json) {
    request(method, path, json ? (long)strlen(json) : -1, NULL);
    if (json) send_all(json, strlen(json));
    response();
    body_all();
    if (R.status == 401) fail("Token refused (401: %.20s): see %s", gh_message(), TOKENFILE);
    if (R.status == 403 || R.status == 429) fail("GitHub %d: %.50s", R.status, gh_message());
    return R.status;
}

static void api_ok(const char *method, const char *path, const char *json, const char *what) {
    int st = api(method, path, json);
    if (st == 404) fail("%s: not found (is the token right?)", what);
    if (st == 409 && strstr(gh_message(), "empty"))
        fail("Empty repository: make a first commit on GitHub (a README)");
    if (st < 200 || st > 299) fail("%s: GitHub said %d, %s", what, st, gh_message());
}

/* ---- JSON out ---- */
static int json_esc(char *out, int size, const char *s) {   /* s as a JSON string's characters */
    int n = 0;
    for (; *s && n < size - 8; s++) {
        unsigned char c = *s;
        if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = c; }
        else if (c == '\n') { out[n++] = '\\'; out[n++] = 'n'; }
        else if (c == '\r') { out[n++] = '\\'; out[n++] = 'r'; }
        else if (c == '\t') { out[n++] = '\\'; out[n++] = 't'; }
        else if (c < 32) n += sprintf(out + n, "\\u%04x", c);
        else out[n++] = c;
    }
    out[n] = 0;
    return n;
}

/* ---- files ---- */
static void read_token(void) {
    FILE *f = fopen(TOKENFILE, "rb");
    token[0] = 0;
    if (f == NULL) return;
    if (fgets(token, sizeof(token), f) == NULL) token[0] = 0;
    fclose(f);
    for (char *p = token; *p; p++)
        if (*p == '\r' || *p == '\n' || *p == ' ' || *p == '\t') { *p = 0; break; }
}

static int is_file(const char *name, long *size) {
    cmm2_stat st;
    if (cmm2->file_stat(name, &st) != 0 || st.is_dir) return 0;
    if (size) *size = st.size;
    return 1;
}

static int is_dir(const char *name) {
    cmm2_stat st;
    return cmm2->file_stat(name, &st) == 0 && st.is_dir;
}

static void make_dirs(const char *file) {         /* the folders a file's path names, made if they are not there */
    char d[300];
    strncpy(d, file, sizeof(d) - 1);
    d[sizeof(d) - 1] = 0;
    for (char *p = d + 3; *p; p++)                /* (after "A:/") */
        if (*p == '/') {
            *p = 0;
            if (!is_dir(d)) cmm2->dir_make(d);
            *p = '/';
        }
}

static void local_name(char *out, int size, const char *path) {
    snprintf(out, size, "%s/%s", S.dir, path);
}

/* a path GitHub may have that the card cannot: a name with a character FAT refuses */
static int fat_ok(const char *path) {
    for (const char *p = path; *p; p++)
        if (strchr("\\:*?\"<>|", *p) || (unsigned char)*p < 32) return 0;
    return strlen(path) < 200;
}

/* ---- line endings ---- */
static char classify(const uint8_t *b, long n) {   /* 'L' text with LF only (or no line), '-' CR LF text or binary */
    long m = n < 8000 ? n : 8000;
    if (memchr(b, 0, m)) return '-';
    for (long i = 0; i + 1 < n; i++) if (b[i] == '\r' && b[i + 1] == '\n') return '-';
    return 'L';
}

/* a file read in the repository's form: for 'L', each CR LF made LF */
typedef struct { FILE *f; char eol; int cr; uint8_t buf[1024]; int n, p; } rform_t;

static void rf_open(rform_t *r, const char *name, char eol) {
    memset(r, 0, sizeof(*r));
    r->f = fopen(name, "rb");
    if (r->f == NULL) fail("Cannot open %s", name);
    fin = r->f;
    r->eol = eol;
}

static void rf_rewind(rform_t *r) {
    fseek(r->f, 0, SEEK_SET);
    r->n = r->p = r->cr = 0;
}

static void rf_close(rform_t *r) {
    if (r->f) fclose(r->f);
    r->f = NULL;
    fin = NULL;
}

static int rf_byte(rform_t *r) {                  /* the next byte, or -1 */
    for (;;) {
        int c;
        if (r->p >= r->n) {
            r->n = fread(r->buf, 1, sizeof(r->buf), r->f);
            r->p = 0;
            if (r->n <= 0) {
                if (r->cr) { r->cr = 0; return '\r'; }
                return -1;
            }
        }
        c = r->buf[r->p++];
        if (r->eol != 'L') return c;
        if (r->cr) {                               /* a CR held back: dropped before an LF */
            r->cr = 0;
            if (c == '\n') return '\n';
            r->p--;
            return '\r';
        }
        if (c == '\r') { r->cr = 1; continue; }
        return c;
    }
}

static long rf_length(rform_t *r) {
    long n = 0;
    rf_rewind(r);
    while (rf_byte(r) >= 0) n++;
    rf_rewind(r);
    return n;
}

/* the git hash of a file of the card, in the repository's form for eol */
static void hash_file(const char *name, char eol, char out[41]) {
    rform_t r;
    sha1_t s;
    char h[32];
    long n;
    int c;
    rf_open(&r, name, eol);
    n = rf_length(&r);
    sha1_init(&s);
    sha1_add(&s, h, sprintf(h, "blob %ld", n) + 1);
    while ((c = rf_byte(&r)) >= 0) { uint8_t b = c; sha1_add(&s, &b, 1); }
    rf_close(&r);
    sha1_hex(&s, out);
}

/* a new file's line endings: '-' if it is binary, else 'L' (it goes up with LF) */
static char new_eol(const char *name) {
    uint8_t b[512];
    FILE *f = fopen(name, "rb");
    long k = 0, got;
    if (f == NULL) return '-';
    while (k < 8000 && (got = fread(b, 1, sizeof(b), f)) > 0) {
        if (memchr(b, 0, got)) { fclose(f); return '-'; }
        k += got;
    }
    fclose(f);
    return 'L';
}

/* ---- .cmm2git ---- */
static entry_t *add_entry(const char *path) {
    if (S.n == S.cap) {
        entry_t *e = realloc(S.e, (S.cap ? S.cap * 2 : 64) * sizeof(entry_t));
        if (e == NULL) fail("GIT has not enough memory for the list of files");
        S.e = e;
        S.cap = S.cap ? S.cap * 2 : 64;
    }
    entry_t *e = &S.e[S.n++];
    memset(e, 0, sizeof(*e));
    e->path = xstrdup(path);
    e->eol = '-';
    e->exec = '6';
    return e;
}

static entry_t *find_entry(const char *path) {
    for (int i = 0; i < S.n; i++) if (!strcmp(S.e[i].path, path)) return &S.e[i];
    return NULL;
}

/* the folder holding .cmm2git, from the current directory up: 1 found, its state read */
static void load_state(void) {
    char cwd[256], name[300], line[400];
    FILE *f;
    free_state();
    if (cmm2->dir_current(cwd, sizeof(cwd)) != 0) fail("The current directory is too long");
    for (;;) {                                    /* this folder, then each above it, the root last */
        snprintf(name, sizeof(name), "%s%s" STATEFILE, cwd, cwd[strlen(cwd) - 1] == '/' ? "" : "/");
        if (is_file(name, NULL)) break;
        char *s = strrchr(cwd, '/');
        if (strlen(cwd) <= 3 || s == NULL) fail("Not a GIT folder: GIT CLONE one, then CHDIR to it");
        if (s == cwd + 2) s[1] = 0;               /* ("A:/x" up to "A:/") */
        else *s = 0;
    }
    strcpy(S.dir, cwd);
    if (S.dir[strlen(S.dir) - 1] == '/') S.dir[strlen(S.dir) - 1] = 0;
    f = fopen(name, "rb");
    if (f == NULL) fail("Cannot open %s", name);
    fin = f;
    S.repo[0] = S.branch[0] = S.commit[0] = S.tree[0] = 0;
    while (fgets(line, sizeof(line), f)) {
        char *e = line + strlen(line);
        while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
        if (line[0] == '#' || line[0] == 0) continue;
        if (!strncmp(line, "repo ", 5)) snprintf(S.repo, sizeof(S.repo), "%s", line + 5);
        else if (!strncmp(line, "branch ", 7)) snprintf(S.branch, sizeof(S.branch), "%s", line + 7);
        else if (!strncmp(line, "commit ", 7)) snprintf(S.commit, sizeof(S.commit), "%s", line + 7);
        else if (!strncmp(line, "tree ", 5)) snprintf(S.tree, sizeof(S.tree), "%s", line + 5);
        else if (strlen(line) > 44 && line[40] == ' ' && line[43] == ' ') {
            line[40] = 0;
            entry_t *en = add_entry(line + 44);
            strcpy(en->sha, line);
            en->eol = line[41];
            en->exec = line[42];
        }
    }
    fclose(f);
    fin = NULL;
    if (!strcmp(S.commit, "none")) S.commit[0] = 0;             /* (an empty repository's) */
    if (!strcmp(S.tree, "none")) S.tree[0] = 0;
    if (!S.repo[0] || !S.branch[0] || (S.commit[0] && strlen(S.commit) != 40)) fail("%s is damaged", name);
}

static void save_state(void) {
    char name[300], tmp[300];
    FILE *f;
    snprintf(name, sizeof(name), "%s/" STATEFILE, S.dir);
    snprintf(tmp, sizeof(tmp), "%s/" STATEFILE ".new", S.dir);
    f = fopen(tmp, "wb");
    if (f == NULL) fail("Cannot write %s", tmp);
    fout = f;
    fprintf(f, "# GIT's record of this folder (MMBasic's GIT command): do not change it\r\n");
    fprintf(f, "repo %s\r\nbranch %s\r\ncommit %s\r\ntree %s\r\n", S.repo, S.branch, S.commit[0] ? S.commit : "none",
            S.tree[0] ? S.tree : "none");
    for (int i = 0; i < S.n; i++)
        if (S.e[i].sha[0]) fprintf(f, "%s %c%c %s\r\n", S.e[i].sha, S.e[i].eol, S.e[i].exec, S.e[i].path);
    if (fclose(f) != 0) { fout = NULL; fail("Cannot write %s", tmp); }
    fout = NULL;
    cmm2->file_remove(name);
    if (cmm2->file_rename(tmp, name) != 0) fail("Cannot write %s", name);
}

/* ---- the repository's tree ---- */
typedef struct { char *path; char sha[41]; char exec; long size; } rentry_t;
static rentry_t *T;
static int Tn;

static void free_tree(void) {
    for (int i = 0; i < Tn; i++) free(T[i].path);
    free(T);
    T = NULL;
    Tn = 0;
}

static rentry_t *find_rentry(const char *path) {
    for (int i = 0; i < Tn; i++) if (!strcmp(T[i].path, path)) return &T[i];
    return NULL;
}

/* the branch's commit now, in sha: 1; 0 if the repository is empty (it has no commit yet, GitHub's 409), sha "" */
static int branch_commit(char sha[41]) {
    char path[400] = "";
    int st;
    snprintf(path, sizeof(path), "/repos/%s/git/ref/heads/", S.repo);
    url_add(path, sizeof(path), S.branch);
    st = api("GET", path, NULL);
    sha[0] = 0;
    if (st == 409 && strstr(gh_message(), "empty")) return 0;
    if (st == 404) fail("Branch %s: not found (is the token right?)", S.branch);
    if (st != 200) fail("Branch %s: GitHub said %d, %.24s", S.branch, st, gh_message());
    if (jstr(jget(jget(body, "object"), "sha"), sha, 41) != 40) fail("GitHub gave no commit for %s", S.branch);
    return 1;
}

/* the folder's commit as STATUS and CLONE name it */
static const char *commit_name(void) {
    static char c[48];
    if (S.commit[0]) snprintf(c, sizeof(c), "commit %.7s", S.commit);
    else strcpy(c, "no commit yet (an empty repository)");
    return c;
}

/* the commit's tree (sha) and its files (T), skipped ones counted */
static void read_tree(const char *commit, char tree[41], int *skipped) {
    char path[300], s[300], type[16], mode[16];
    const char *e;
    snprintf(path, sizeof(path), "/repos/%s/git/commits/%s", S.repo, commit);
    api_ok("GET", path, NULL, "The commit");
    if (jstr(jget(jget(body, "tree"), "sha"), tree, 41) != 40) fail("GitHub gave no tree for the commit");
    snprintf(path, sizeof(path), "/repos/%s/git/trees/%s?recursive=1", S.repo, tree);
    api_ok("GET", path, NULL, "The tree");
    if (!strncmp(jws(jget(body, "truncated")) ? jws(jget(body, "truncated")) : "", "true", 4))
        fail("The repository has more files than GitHub lists at once");
    free_tree();
    *skipped = 0;
    int cap = 64;
    T = xmalloc(cap * sizeof(rentry_t));
    for (e = jfirst(jget(body, "tree")); e; e = jnext(e)) {
        jstr(jget(e, "type"), type, sizeof(type));
        if (!strcmp(type, "tree")) continue;
        jstr(jget(e, "path"), s, sizeof(s));
        jstr(jget(e, "mode"), mode, sizeof(mode));
        if (strcmp(type, "blob") || !strcmp(mode, "120000") || !fat_ok(s)) {
            say("  skipped: %s (%s)\r\n", s, strcmp(type, "blob") ? "a submodule" : !strcmp(mode, "120000") ?
                "a symbolic link" : "a name the card cannot have");
            (*skipped)++;
            continue;
        }
        if (Tn == cap) {
            rentry_t *t = realloc(T, cap * 2 * sizeof(rentry_t));
            if (t == NULL) fail("GIT has not enough memory for the list of files");
            T = t;
            cap *= 2;
        }
        rentry_t *r = &T[Tn++];
        r->path = xstrdup(s);
        jstr(jget(e, "sha"), r->sha, 41);
        r->exec = !strcmp(mode, "100755") ? '7' : '6';
        const char *sz = jws(jget(e, "size"));
        r->size = sz ? atol(sz) : 0;
    }
    free(body);
    body = NULL;
}

/* bytes written to the file, each LF given a CR before it for 'L' (which reading in the repository's form undoes
   exactly, whatever the bytes) */
static void put_conv(const char *name, const uint8_t *b, long n, char eol) {
    if (eol == 'L') {
        for (long i = 0; i < n; i++) {
            if (b[i] == '\n') fputc('\r', fout);
            if (fputc(b[i], fout) == EOF) fail("Cannot write %s: is the card full?", name);
        }
    } else if (fwrite(b, 1, n, fout) != (size_t)n) fail("Cannot write %s: is the card full?", name);
}

/* a blob from GitHub written to name: its line endings ('L' or '-'), its hash checked. It is written to PARTFILE, and
   takes name's place once it is whole and its hash right: written over name itself, a connection lost half way left
   the start of the new file, or nothing, which the next PULL took for a change made here and a PUSH sent (issue #189) */
static char fetch_blob(const rentry_t *r, const char *name) {
    char path[300], got[41], h[32];
    sha1_t s;
    char eol = '-';
    snprintf(path, sizeof(path), "/repos/%s/git/blobs/%s", S.repo, r->sha);
    request("GET", path, -1, "application/vnd.github.raw+json");
    response();
    if (R.status != 200) {
        body_all();
        fail("%s: GitHub said %d, %s", r->path, R.status, gh_message());
    }
    make_dirs(name);
    snprintf(part, sizeof(part), "%s/" PARTFILE, S.dir);
    fout = fopen(part, "wb");
    if (fout == NULL) fail("Cannot write %s", part);
    sha1_init(&s);
    sha1_add(&s, h, sprintf(h, "blob %ld", r->size) + 1);
    if (r->size <= INMEM_MAX) {                   /* in memory: its line endings seen, then written */
        long n = body_all();
        sha1_add(&s, body, n);
        eol = classify((uint8_t *)body, n);
        put_conv(name, (uint8_t *)body, n, eol);
        free(body);
        body = NULL;
    } else {                                      /* as it comes: its kind from its first 8,000 bytes, as git tells */
        uint8_t b[1024], *head = xmalloc(8000);
        long hn = 0;
        int k;
        while (hn < 8000 && (k = body_read(head + hn, 8000 - hn)) > 0) hn += k;
        sha1_add(&s, head, hn);
        eol = classify(head, hn);
        put_conv(name, head, hn, eol);
        free(head);
        while ((k = body_read(b, sizeof(b))) > 0) {
            sha1_add(&s, b, k);
            put_conv(name, b, k, eol);
        }
        if (R.close) net_close();
    }
    if (fclose(fout) != 0) { fout = NULL; fail("Cannot write %s: is the card full?", name); }
    fout = NULL;
    sha1_hex(&s, got);
    if (strcmp(got, r->sha)) fail("%s arrived damaged (its hash is not GitHub's)", r->path);
    cmm2->file_remove(name);                      /* (no matter if it is not there: a new file) */
    if (cmm2->file_rename(part, name) != 0) {
        part[0] = 0;                              /* (kept: it may be all there is of the file now) */
        fail("Cannot write %s: it is in " PARTFILE, name);
    }
    part[0] = 0;
    return eol;
}

/* ---- the folder now: each file's state against .cmm2git ---- */
static int scan_dir(const char *dir, const char *rel) {   /* the new files under dir: added as 'N'; how many */
    cmm2_dirent d;
    char sub[300], subrel[300], *names = NULL;
    int h, n = 0, used = 0, cap = 0;
    h = cmm2->dir_open(dir);                       /* (its names read first and the handle closed: there are four) */
    if (h < 0) return 0;
    while (cmm2->dir_read(h, &d) == 1) {
        int L = strlen(d.name);
        if (!strcmp(d.name, ".") || !strcmp(d.name, "..")) continue;
        if (used + L + 2 > cap) {
            char *q = realloc(names, cap = cap * 2 + L + 512);
            if (q == NULL) { free(names); cmm2->dir_close(h); fail("GIT has not enough memory for %s's names", dir); }
            names = q;
        }
        names[used++] = d.is_dir ? 'D' : 'F';
        strcpy(names + used, d.name);
        used += L + 1;
    }
    cmm2->dir_close(h);
    for (int at = 0; at < used; at += strlen(names + at + 1) + 2) {
        const char *name = names + at + 1;
        snprintf(subrel, sizeof(subrel), "%s%s%s", rel, rel[0] ? "/" : "", name);
        snprintf(sub, sizeof(sub), "%s/%s", dir, name);
        if (names[at] == 'D') {
            if (strcasecmp(name, ".git")) n += scan_dir(sub, subrel);
            continue;
        }
        if (!rel[0] && (!strcmp(name, STATEFILE) || !strcmp(name, STATEFILE ".new") || !strcmp(name, PARTFILE))) continue;
        size_t L = strlen(name);
        if (L > 7 && !strcmp(name + L - 7, ".remote")) continue;   /* (PULL's copies of GitHub's) */
        int known = 0;
        for (int i = 0; i < S.n; i++) if (!strcasecmp(S.e[i].path, subrel)) { known = 1; break; }
        if (!known) {
            entry_t *e = add_entry(subrel);
            e->state = 'N';
            n++;
        }
    }
    free(names);
    return n;
}

/* every file's state: 'M', 'D', 'N' or 0; how many changed */
static int find_changes(void) {
    char name[300];
    int n = 0;
    int known = S.n;
    for (int i = 0; i < known; i++) {
        entry_t *e = &S.e[i];
        local_name(name, sizeof(name), e->path);
        if (!is_file(name, NULL)) { e->state = 'D'; n++; continue; }
        hash_file(name, e->eol, e->newsha);
        if (strcmp(e->newsha, e->sha)) { e->state = 'M'; n++; }
        abort_check();
    }
    n += scan_dir(S.dir, "");
    for (int i = known; i < S.n; i++) {
        entry_t *e = &S.e[i];
        local_name(name, sizeof(name), e->path);
        e->eol = new_eol(name);
        hash_file(name, e->eol, e->newsha);
    }
    return n;
}

/* ---- the commands ---- */
static char *skip(char *p) { while (*p == ' ') p++; return p; }

static void end_of(char *p) { if (*skip(p)) fail("Unexpected text: %s", skip(p)); }

static void c_clone(char *p) {
    char *argv[10], repo[128], branch[128] = "", folder[128] = "", cwd[256], name[300], path[300];
    int argc, skipped;
    unsigned long t0 = now_ms();
    long bytes = 0;
    B->getargs(&p, 5, ",", argv, &argc);
    if (argc < 1 || !*argv[0]) fail("GIT CLONE \"owner/repo\" [, branch$] [, folder$]");
    snprintf(repo, sizeof(repo), "%s", B->get_cstring(argv[0]));
    if (argc >= 3 && *argv[2]) snprintf(branch, sizeof(branch), "%s", B->get_cstring(argv[2]));
    if (argc >= 5 && *argv[4]) snprintf(folder, sizeof(folder), "%s", B->get_cstring(argv[4]));
    char *slash = strchr(repo, '/');
    if (slash == NULL || slash == repo || !slash[1] || strchr(slash + 1, '/')) fail("The repository is owner/name");
    for (char *q = repo; *q; q++)
        if (!((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') || strchr("-._/", *q)))
            fail("%s is not a repository's name", repo);
    if (!folder[0]) strcpy(folder, slash + 1);
    if (folder[0] && folder[1] == ':') snprintf(S.dir, sizeof(S.dir), "%s", folder);
    else {
        if (cmm2->dir_current(cwd, sizeof(cwd)) != 0) fail("The current directory is too long");
        snprintf(S.dir, sizeof(S.dir), "%s%s%s", cwd, cwd[strlen(cwd) - 1] == '/' ? "" : "/", folder);
    }
    if (S.dir[strlen(S.dir) - 1] == '/') S.dir[strlen(S.dir) - 1] = 0;
    snprintf(name, sizeof(name), "%s/" STATEFILE, S.dir);
    if (is_file(name, NULL)) fail("%s is a GIT folder already: GIT PULL there", S.dir);
    if (is_dir(S.dir)) {                          /* an empty folder may be cloned into */
        cmm2_dirent d;
        int h = cmm2->dir_open(S.dir), any = 0;
        if (h >= 0) {
            while (cmm2->dir_read(h, &d) == 1) if (strcmp(d.name, ".") && strcmp(d.name, "..")) { any = 1; break; }
            cmm2->dir_close(h);
        }
        if (any) fail("%s is there already, and not empty", S.dir);
    }
    snprintf(S.repo, sizeof(S.repo), "%s", repo);
    if (!branch[0]) {
        snprintf(path, sizeof(path), "/repos/%s", repo);
        api_ok("GET", path, NULL, repo);
        if (jstr(jget(body, "default_branch"), branch, sizeof(branch)) <= 0) fail("GitHub gave no default branch");
    }
    snprintf(S.branch, sizeof(S.branch), "%s", branch);
    if (!branch_commit(S.commit)) {               /* an empty repository: the folder and its record, no files */
        make_dirs(name);
        if (!is_dir(S.dir)) fail("Cannot make %s", S.dir);
        S.tree[0] = 0;
        save_state();
        say("Cloned %s into %s: the repository is empty (branch %s). GIT PUSH sends this folder's files as its first "
            "commit\r\n", repo, S.dir, branch);
        return;
    }
    read_tree(S.commit, S.tree, &skipped);
    make_dirs(name);                              /* (the folder and any above it, once GitHub has answered) */
    if (!is_dir(S.dir)) fail("Cannot make %s", S.dir);
    say("Cloning %s, branch %s, commit %.7s: %d file%s\r\n", repo, branch, S.commit, Tn, Tn == 1 ? "" : "s");
    for (int i = 0; i < Tn; i++) {
        local_name(name, sizeof(name), T[i].path);
        entry_t *e = add_entry(T[i].path);
        e->eol = fetch_blob(&T[i], name);
        strcpy(e->sha, T[i].sha);
        e->exec = T[i].exec;
        bytes += T[i].size;
        say("  %s\r\n", T[i].path);
        abort_check();
    }
    save_state();
    say("%d file%s, %ld bytes in %lu ms into %s%s\r\n", Tn, Tn == 1 ? "" : "s", bytes, now_ms() - t0, S.dir,
        skipped ? " (some skipped: see above)" : "");
    free_tree();
}

static void c_status(char *p) {
    int n;
    end_of(p);
    load_state();
    n = find_changes();
    say("%s, branch %s, %s, in %s\r\n", S.repo, S.branch, commit_name(), S.dir);
    for (int i = 0; i < S.n; i++)
        if (S.e[i].state)
            say("  %s %s\r\n", S.e[i].state == 'M' ? "changed:" : S.e[i].state == 'N' ? "new:    " : "deleted:",
                S.e[i].path);
    if (n) say("%d change%s: GIT PUSH \"message\" sends %s\r\n", n, n == 1 ? "" : "s", n == 1 ? "it" : "them");
    else say("No changes\r\n");
}

/* a file sent in base64 inside JSON, streamed so that a file of any size goes: head, the file in the repository's
   form, tail; the reply read into body */
static void send_file_json(const char *method, const char *path, const char *head, const char *tail, entry_t *e) {
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char name[300];
    uint8_t in[3], out[1024 + 8];
    rform_t r;
    long n, len;
    int k = 0, c, m;
    local_name(name, sizeof(name), e->path);
    rf_open(&r, name, e->eol);
    n = rf_length(&r);
    len = (long)strlen(head) + (n + 2) / 3 * 4 + (long)strlen(tail);
    request(method, path, len, NULL);
    send_all(head, strlen(head));
    for (;;) {
        m = 0;
        while (m < 3 && (c = rf_byte(&r)) >= 0) in[m++] = c;
        if (m == 0) break;
        out[k++] = b64[in[0] >> 2];
        out[k++] = b64[(in[0] & 3) << 4 | (m > 1 ? in[1] >> 4 : 0)];
        out[k++] = m > 1 ? b64[(in[1] & 15) << 2 | (m > 2 ? in[2] >> 6 : 0)] : '=';
        out[k++] = m > 2 ? b64[in[2] & 63] : '=';
        if (k >= 1024) { send_all(out, k); k = 0; }
        if (m < 3) break;
    }
    if (k) send_all(out, k);
    send_all(tail, strlen(tail));
    rf_close(&r);
    response();
    body_all();
    if (R.status == 401) fail("Token refused (401: %.20s): see %s", gh_message(), TOKENFILE);
    if (R.status == 403 || R.status == 429) fail("GitHub %d: %.50s", R.status, gh_message());
}

/* a file sent as a blob: its hash, checked against what GitHub gives */
static void push_blob(entry_t *e) {
    char path[200], sha[41];
    snprintf(path, sizeof(path), "/repos/%s/git/blobs", S.repo);
    send_file_json("POST", path, "{\"encoding\":\"base64\",\"content\":\"", "\"}", e);
    if (R.status != 201) fail("%s: GitHub said %d, %s", e->path, R.status, gh_message());
    if (jstr(jget(body, "sha"), sha, 41) != 40 || strcmp(sha, e->newsha))
        fail("%s: GitHub's hash of it is not GIT's", e->path);
}

/* an empty repository's first commit, made by the contents API with the file e alone (the Git Data API does not work
   on an empty repository): its commit and tree */
static void push_first(entry_t *e, const char *msg, char commit[41], char tree[41]) {
    char path[400], sha[41];
    int hl = strlen(msg) * 6 + strlen(S.branch) * 6 + 64, len;
    char *head = B->temp(hl);                     /* (freed when the statement ends, an error or not) */
    const char *c;
    snprintf(path, sizeof(path), "/repos/%s/contents/", S.repo);
    url_add(path, sizeof(path), e->path);
    len = sprintf(head, "{\"message\":\"");
    len += json_esc(head + len, hl - len, msg);
    len += sprintf(head + len, "\",\"branch\":\"");
    len += json_esc(head + len, hl - len, S.branch);
    strcpy(head + len, "\",\"content\":\"");
    send_file_json("PUT", path, head, "\"}", e);
    if (R.status == 409 || R.status == 422) fail("GIT PULL first: the repository has a commit now");
    if (R.status != 201) fail("%s: GitHub said %d, %s", e->path, R.status, gh_message());
    if (jstr(jget(jget(body, "content"), "sha"), sha, 41) != 40 || strcmp(sha, e->newsha))
        fail("%s: GitHub's hash of it is not GIT's", e->path);
    c = jget(body, "commit");
    if (jstr(jget(c, "sha"), commit, 41) != 40 || jstr(jget(jget(c, "tree"), "sha"), tree, 41) != 40)
        fail("GitHub gave no commit for %s", e->path);
}

static void c_push(char *p) {
    char *argv[4], msg[256], now[41], path[300], tree[41], commit[41], first_commit[41] = "", ref[80];
    int argc, n, root, st;
    entry_t *first = NULL;
    unsigned long t0 = now_ms();
    B->getargs(&p, 1, ",", argv, &argc);
    if (argc != 1 || !*argv[0]) fail("GIT PUSH \"message\"");
    snprintf(msg, sizeof(msg), "%s", B->get_cstring(argv[0]));
    if (!msg[0]) fail("GIT PUSH needs a message");
    if (!token[0]) fail("GIT PUSH needs a GitHub token, the first line of %s", TOKENFILE);
    load_state();
    n = find_changes();
    if (n == 0) { say("No changes to push\r\n"); release(); return; }
    root = !S.commit[0];                          /* an empty repository: this push makes its first commit */
    if (branch_commit(now)) {
        if (root || strcmp(now, S.commit)) fail("GIT PULL first: the branch has moved on GitHub");
    } else if (!root) fail("The repository on GitHub has no commit now");
    for (int i = 0; i < S.n; i++)                 /* the files' blobs */
        if (S.e[i].state == 'M' || S.e[i].state == 'N') {
            if (root && first == NULL) {          /* (an empty repository: its first commit, with this file) */
                first = &S.e[i];
                say("  sending %s, the repository's first commit\r\n", first->path);
                push_first(first, msg, first_commit, tree);
                continue;
            }
            say("  sending %s\r\n", S.e[i].path);
            push_blob(&S.e[i]);
        }
    if (root && n == 1) strcpy(commit, first_commit);   /* (one file: that commit is the push) */
    else {
        /* the tree: the folder's commit's with the changes; or, for an empty repository, every file */
        int cap = 256, len, comma = 0;
        for (int i = 0; i < S.n; i++) if (S.e[i].state) cap += strlen(S.e[i].path) * 6 + 120;
        char *j = B->temp(cap);
        len = root ? sprintf(j, "{\"tree\":[") : sprintf(j, "{\"base_tree\":\"%s\",\"tree\":[", S.tree);
        for (int i = 0; i < S.n; i++) {
            entry_t *e = &S.e[i];
            if (!e->state) continue;
            len += sprintf(j + len, "%s{\"path\":\"", comma ? "," : "");
            len += json_esc(j + len, cap - len, e->path);
            if (e->state == 'D') len += sprintf(j + len, "\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":null}");
            else len += sprintf(j + len, "\",\"mode\":\"%s\",\"type\":\"blob\",\"sha\":\"%s\"}",
                                e->exec == '7' ? "100755" : "100644", e->newsha);
            comma = 1;
        }
        strcpy(j + len, "]}");
        snprintf(path, sizeof(path), "/repos/%s/git/trees", S.repo);
        api_ok("POST", path, j, "The new tree");
        if (jstr(jget(body, "sha"), tree, 41) != 40) fail("GitHub gave no tree");
        /* the commit: the folder's commit its parent, or none (an empty repository's first) */
        cap = strlen(msg) * 6 + 200;
        j = B->temp(cap);
        len = sprintf(j, "{\"message\":\"");
        len += json_esc(j + len, cap - len, msg);
        if (root) sprintf(j + len, "\",\"tree\":\"%s\",\"parents\":[]}", tree);
        else sprintf(j + len, "\",\"tree\":\"%s\",\"parents\":[\"%s\"]}", tree, S.commit);
        snprintf(path, sizeof(path), "/repos/%s/git/commits", S.repo);
        api_ok("POST", path, j, "The commit");
        if (jstr(jget(body, "sha"), commit, 41) != 40) fail("GitHub gave no commit");
        /* the branch moved to it, refused if it has moved since. For an empty repository the branch is the first
           file's commit, made above: this one, holding every file, takes its place, so that the push is one commit.
           That needs a forced move, made only once the branch is seen to be still where GIT put it */
        if (root && (!branch_commit(now) || strcmp(now, first_commit)))
            fail("GIT PULL first: someone pushed while this push was made");
        snprintf(path, sizeof(path), "/repos/%s/git/refs/heads/", S.repo);
        url_add(path, sizeof(path), S.branch);
        snprintf(ref, sizeof(ref), "{\"sha\":\"%s\",\"force\":%s}", commit, root ? "true" : "false");
        st = api("PATCH", path, ref);
        if (st == 422) fail("GIT PULL first: the branch moved on GitHub while pushing");
        if (st != 200) fail("The branch: GitHub said %d, %s", st, gh_message());
    }
    /* the record */
    strcpy(S.commit, commit);
    strcpy(S.tree, tree);
    for (int i = 0; i < S.n; i++) {
        entry_t *e = &S.e[i];
        if (e->state == 'D') e->sha[0] = 0;
        else if (e->state) strcpy(e->sha, e->newsha);
    }
    save_state();
    say("Pushed %d change%s as commit %.7s to %s, branch %s%s, in %lu ms\r\n", n, n == 1 ? "" : "s", commit, S.repo,
        S.branch, root ? " (its first)" : "", now_ms() - t0);
}

/* a file whose name differs from GitHub's only in its capitals: no drive tells the two names apart (the card's FAT, and
   the PicoMite's A:, whose LittleFS is made to do the same), so it is GitHub's file, and it takes GitHub's name, here
   and in the record. As two files, one new and one deleted, PULL wrote it and then deleted it, or wrote over the text it
   had been given here (issue #189). On the PicoMite's A: such a rename does nothing: the file has its
   old capitals there until its text changes */
static void follow_case(void) {
    char name[300], old[300];
    for (int i = 0; i < Tn; i++) {
        if (find_entry(T[i].path)) continue;
        for (int k = 0; k < S.n; k++) {
            entry_t *e = &S.e[k];
            if (strcasecmp(e->path, T[i].path) || find_rentry(e->path)) continue;
            local_name(name, sizeof(name), T[i].path);
            if (!is_file(name, NULL)) continue;
            local_name(old, sizeof(old), e->path);
            cmm2->file_rename(old, name);         /* (refused, it keeps its old capitals: the same file all the same) */
            say("  renamed: %s to %s\r\n", e->path, T[i].path);
            char *q = xstrdup(T[i].path);
            free(e->path);
            e->path = q;
            break;
        }
    }
}

static void c_pull(char *p) {
    char now[41], tree[41], name[300], rname[310];
    int skipped, got = 0, removed = 0, conflicts = 0;
    unsigned long t0 = now_ms();
    end_of(p);
    load_state();
    find_changes();
    if (!branch_commit(now)) {
        if (S.commit[0]) fail("The repository on GitHub has no commit now");
        say("Already up to date: the repository is empty\r\n");
        release();
        return;
    }
    if (!strcmp(now, S.commit)) { say("Already up to date: commit %.7s\r\n", now); release(); return; }
    read_tree(now, tree, &skipped);
    say("Pulling %s, branch %s: %s to commit %.7s\r\n", S.repo, S.branch, commit_name(), now);
    follow_case();
    for (int i = 0; i < Tn; i++) {                /* each file GitHub has */
        rentry_t *r = &T[i];
        entry_t *e = find_entry(r->path);
        local_name(name, sizeof(name), r->path);
        if (e && !strcmp(e->sha, r->sha)) continue;           /* not changed on GitHub */
        if (e && e->state == 0) {                              /* changed only on GitHub */
            e->eol = fetch_blob(r, name);
            strcpy(e->sha, r->sha);
            e->exec = r->exec;
            say("  updated: %s\r\n", r->path);
            got++;
        } else if (e == NULL || (e->state == 'N' && strcmp(e->newsha, r->sha))) {
            if (e == NULL) {                                   /* new on GitHub */
                e = add_entry(r->path);
                e->eol = fetch_blob(r, name);
                say("  new:     %s\r\n", r->path);
                got++;
            } else goto both;                                  /* new on both sides, not the same */
            strcpy(e->sha, r->sha);
            e->exec = r->exec;
            e->state = 0;
        } else if ((e->state == 'M' || e->state == 'N') && !strcmp(e->newsha, r->sha)) {
            strcpy(e->sha, r->sha);                            /* the same change on both sides */
            e->state = 0;
        } else {
        both:                                                  /* changed on both sides: GitHub's beside it */
            snprintf(rname, sizeof(rname), "%s.remote", name);
            fetch_blob(r, rname);
            strcpy(e->sha, r->sha);                            /* (the next PUSH sends this folder's, as merged) */
            e->exec = r->exec;
            say("  both changed: %s (GitHub's is %s.remote)\r\n", r->path, r->path);
            conflicts++;
        }
        abort_check();
    }
    for (int i = 0; i < S.n; i++) {               /* each file GitHub no longer has */
        entry_t *e = &S.e[i];
        if (!e->sha[0] || find_rentry(e->path)) continue;
        local_name(name, sizeof(name), e->path);
        if (e->state == 0) {
            cmm2->file_remove(name);
            say("  deleted: %s\r\n", e->path);
            removed++;
        } else say("  deleted on GitHub, changed here: %s (kept)\r\n", e->path);
        e->sha[0] = 0;
    }
    strcpy(S.commit, now);
    strcpy(S.tree, tree);
    save_state();
    free_tree();
    say("%d file%s updated, %d deleted, %d changed on both sides, in %lu ms\r\n", got, got == 1 ? "" : "s", removed,
        conflicts, now_ms() - t0);
}

static void c_log(char *p) {
    char path[300], sha[41], date[32], who[64], msg[120];
    int n = 10;
    p = skip(p);
    if (*p) n = (int)B->get_int(p, 1, 100);
    load_state();
    snprintf(path, sizeof(path), "/repos/%s/commits?per_page=%d&sha=", S.repo, n);
    url_add(path, sizeof(path), S.branch);
    if (api("GET", path, NULL) == 409 && strstr(gh_message(), "empty")) { say("No commits: the repository is empty\r\n"); return; }
    if (R.status == 404) fail("The log: not found (is the token right?)");
    if (R.status != 200) fail("The log: GitHub said %d, %s", R.status, gh_message());
    for (const char *e = jfirst(body); e; e = jnext(e)) {
        const char *c = jget(e, "commit");
        jstr(jget(e, "sha"), sha, sizeof(sha));
        jstr(jget(jget(c, "author"), "date"), date, sizeof(date));
        jstr(jget(jget(c, "author"), "name"), who, sizeof(who));
        jstr(jget(c, "message"), msg, sizeof(msg));
        char *nl = strchr(msg, '\n');
        if (nl) *nl = 0;
        date[10] = 0;
        say("%.7s %s %-16.16s %s%s\r\n", sha, date, who, msg, strcmp(sha, S.commit) ? "" : "  <- this folder");
    }
}

/* MM.INFO(GIT STATUS | BRANCH | REPO | COMMIT) */
static void f_info(char *args, cmm2_value *r) {
    char *p;
    load_state();
    if ((p = B->checkstring(args, "STATUS"))) {
        end_of(p);
        r->type = CMM2_T_INT;
        r->i = find_changes();
    } else {
        const char *v;
        if ((p = B->checkstring(args, "BRANCH"))) v = S.branch;
        else if ((p = B->checkstring(args, "REPO"))) v = S.repo;
        else if ((p = B->checkstring(args, "COMMIT"))) { static char c[8]; snprintf(c, sizeof(c), "%.7s", S.commit); v = c; }
        else fail("MM.INFO(GIT STATUS | BRANCH | REPO | COMMIT)");
        end_of(p);
        r->type = CMM2_T_STR;
        r->s[0] = strlen(v) > 255 ? 255 : strlen(v);
        memcpy(r->s + 1, v, (unsigned char)r->s[0]);
    }
    release();
}

typedef struct { const char *name; void (*fn)(char *p); } command_t;
static const command_t commands[] = {
    {"CLONE", c_clone}, {"STATUS", c_status}, {"PULL", c_pull}, {"PUSH", c_push}, {"LOG", c_log},
};

static void command(char *line) {
    char *p;
    release();                                    /* (what an error or Ctrl-C left last time) */
    free_tree();
    read_token();
    for (unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); i++)
        if ((p = B->checkstring(line, commands[i].name)) != NULL) {
            commands[i].fn(p);
            release();
            free_tree();
            return;
        }
    fail("GIT CLONE, STATUS, PULL, PUSH, LOG or CLOSE");
}

static void function(char *args, cmm2_value *r) {
    release();
    free_tree();
    f_info(args, r);
}

static void forget(void) {
    release();
    free_tree();
}

static const cmm2user_head table = {
    {CMM2MOD_MAGIC, CMM2USER_VERSION, forget},
    CMM2USER_MAGIC,
    command,
    function,
};

const void *module_main(void) {
    B = cmm2_start->basic;
    if (B == NULL || B->version < CMM2USER_VERSION || B->size < sizeof(struct cmm2_basic)) return NULL;
#ifdef PMIMG_API_VERSION                        /* (the PicoMite's table keeps its version and grows: TLS is there if the
                                                   firmware's table reaches sock_tls, after 8.00.00RC5) */
    if (cmm2->size < offsetof(struct cmm2_services, sock_tls) + sizeof(cmm2->sock_tls)) return NULL;
#else
    if (cmm2->version < 27) return NULL;          /* (TLS: services version 27) */
#endif
    return &table;
}
