/* pico_libc.c: what XRoar takes from a C library that newlib (the SDK's) has not: POSIX regular expressions (regex.h has their types,
   libc.a no code) and basename (Peter, 14 Dec 2026).

   The regular expressions are XRoar's tokenisers' (portalib/sdsx.c, for its options and config lines): ":", "=", ",", "[ \t]+",
   "[ \t]*,[ \t]*", "[ \t]*$" and "([ \t]*=[ \t]*|[ \t]+)". This matches those and their like: literal characters, ., [sets] (with ranges and
   ^), the quantifiers *, + and ?, a whole pattern's alternatives with | (in one pair of brackets or none), ^ and $; the leftmost match, and
   of those the longest, as POSIX has it. regcomp refuses anything else. */
#include <regex.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ALT 8
struct pico_re { int n; char *alt[MAX_ALT]; char text[]; };

/* the atom at p: its length in the pattern, and whether c is one */
static int atom_len(const char *p) {
    if(*p == '[') {
        const char *q = p + 1;
        if(*q == '^') q++;
        if(*q == ']') q++;
        while(*q && *q != ']') q++;
        return *q ? (int)(q - p + 1) : -1;
    }
    if(*p == '\\') return p[1] ? 2 : -1;
    return 1;
}

static bool atom_is(const char *p, char c) {
    if(*p == '.') return c != 0;
    if(*p == '\\') return c == p[1];
    if(*p != '[') return c == *p;
    bool neg = p[1] == '^', in = false;
    const char *q = p + 1 + neg;
    do {
        if(q[1] == '-' && q[2] && q[2] != ']') { if(c >= q[0] && c <= q[2]) in = true; q += 3; }
        else { if(c == *q) in = true; q++; }
    } while(*q != ']');
    return c != 0 && in != neg;
}

/* the end of the longest match of pattern p at s (no later than e), or NULL */
static const char *match_here(const char *p, const char *s, const char *e) {
    if(*p == 0) return s;
    if(p[0] == '$' && p[1] == 0) return s == e ? s : NULL;
    int n = atom_len(p);
    char q = p[n];
    if(q == '*' || q == '+' || q == '?') {
        const char *t = s, *r;
        int max = q == '?' ? 1 : 1 << 30, k = 0;
        while(t < e && k < max && atom_is(p, *t)) { t++; k++; }
        for(;; t--, k--) {                     /* (greedy, then back) */
            if(k < (q == '+')) return NULL;
            if((r = match_here(p + n + 1, t, e)) != NULL) return r;
            if(t == s) return NULL;
        }
    }
    return s < e && atom_is(p, *s) ? match_here(p + n, s + 1, e) : NULL;
}

int regcomp(regex_t *preg, const char *pattern, int cflags) {
    (void)cflags;
    size_t l = strlen(pattern);
    struct pico_re *re = malloc(sizeof(*re) + l + 1);
    if(re == NULL) return REG_ESPACE;
    memcpy(re->text, pattern, l + 1);
    char *t = re->text;
    if(t[0] == '(' && l > 1 && t[l - 1] == ')') { t[l - 1] = 0; t++; }   /* (the whole pattern in brackets) */
    re->n = 0;
    for(char *a = t;;) {
        char *bar = a;
        while(*bar && *bar != '|') {
            int n = atom_len(bar);
            if(n < 0 || *bar == '(' || *bar == ')') { free(re); return REG_BADPAT; }
            bar += n;
            if(*bar == '*' || *bar == '+' || *bar == '?') bar++;
        }
        if(re->n == MAX_ALT) { free(re); return REG_ESPACE; }
        re->alt[re->n++] = a;
        if(*bar == 0) break;
        *bar = 0;
        a = bar + 1;
    }
    preg->re_nsub = 0;
    preg->re_g = (struct re_guts *)re;
    return 0;
}

int regexec(const regex_t *preg, const char *string, size_t nmatch, regmatch_t pmatch[], int eflags) {
    const struct pico_re *re = (const struct pico_re *)preg->re_g;
    const char *e = string + strlen(string);
    (void)eflags;
    for(const char *s = string; s <= e; s++) {
        const char *best = NULL;
        for(int i = 0; i < re->n; i++) {
            const char *p = re->alt[i], *r;
            if(*p == '^') { if(s != string) continue; p++; }
            if((r = match_here(p, s, e)) != NULL && (best == NULL || r > best)) best = r;
        }
        if(best != NULL) {
            for(size_t i = 0; i < nmatch; i++) pmatch[i].rm_so = pmatch[i].rm_eo = -1;
            if(nmatch) { pmatch[0].rm_so = s - string; pmatch[0].rm_eo = best - string; }
            return 0;
        }
    }
    return REG_NOMATCH;
}

void regfree(regex_t *preg) {
    free(preg->re_g);
    preg->re_g = NULL;
}

size_t regerror(int errcode, const regex_t *preg, char *errbuf, size_t errbuf_size) {
    (void)preg;
    const char *m = errcode == REG_NOMATCH ? "no match" : errcode == REG_ESPACE ? "out of memory" : "pattern not supported";
    if(errbuf_size) { strncpy(errbuf, m, errbuf_size - 1); errbuf[errbuf_size - 1] = 0; }
    return strlen(m) + 1;
}

/* POSIX's: the part after the last '/' (or the PicoMite's drive's ':'), "." for an empty name */
char *basename(char *path) {
    char *p;
    size_t l;
    if(path == NULL || *path == 0) return ".";
    l = strlen(path);
    while(l > 1 && path[l - 1] == '/') path[--l] = 0;
    p = strrchr(path, '/');
    if(p == NULL) p = strrchr(path, ':');
    return p ? p + 1 : path;
}


