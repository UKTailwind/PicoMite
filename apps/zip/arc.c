/* arc.c: what zip.app, unzip.app, gzip.app and tar.app share (arc.h). MIT License, as pmimg.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "cmm2.h"
#include "arc.h"

const char *arc_prog = "arc";
int arc_quiet;
static int stopped;
static uint64_t polled;

void arc_say(const char *fmt, ...) {
    va_list ap;
    if(arc_quiet) return;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
}

static void tell(const char *what, const char *fmt, va_list ap) {
    printf("%s %s: ", arc_prog, what);
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
}

void arc_warn(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    tell("warning", fmt, ap);
    va_end(ap);
}

void arc_error(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    tell("error", fmt, ap);
    va_end(ap);
}

int arc_stopped(void) {
    uint64_t now;
    if(stopped) return 1;
    now = cmm2->micros();
    if(now - polled >= 20000) {
        polled = now;
        if(cmm2->poll()) stopped = 1;
    }
    return stopped;
}

int arc_ask(const char *prompt, const char *keys) {
    int c;
    printf("%s", prompt);
    fflush(stdout);
    for(;;) {
        if((c = cmm2->con_getc()) < 0) {
            polled = 0;                 /* (the keyboard is seen to by poll: each time round) */
            if(arc_stopped()) {
                printf("\n");
                return 0;
            }
            continue;
        }
        if(c > 0 && strchr(keys, c)) {
            printf("%c\n", c);
            fflush(stdout);
            return c;
        }
    }
}

int arc_kind(const char *path, uint32_t *size, time_t *mtime) {
    struct stat st;
    if(stat(path, &st) < 0) return 0;
    if(size) *size = S_ISDIR(st.st_mode) ? 0 : (uint32_t)st.st_size;
    if(mtime) *mtime = st.st_mtime;
    return S_ISDIR(st.st_mode) ? 2 : 1;
}

time_t arc_time(time_t t) {
    return t >= 315532800 ? t : time(NULL);     /* (1 Jan 1980, the first a zip can keep) */
}

void arc_slashes(char *s) {
    for(; *s; s++)
        if(*s == '\\') *s = '/';
}

int arc_mkdirs(const char *path, int whole) {
    char b[ARC_PATH];
    size_t n = strlen(path), i, start = 0;
    if(n >= sizeof(b)) return -1;
    memcpy(b, path, n + 1);
    arc_slashes(b);
    if(n >= 2 && b[1] == ':') start = 2;
    while(b[start] == '/') start++;
    for(i = start; i <= n; i++) {
        char c = b[i];
        if(c != '/' && !(whole && c == 0)) continue;
        if(i == start || b[i - 1] == '/') continue;     /* ("a//b") */
        b[i] = 0;
        if(arc_kind(b, NULL, NULL) != 2 && mkdir(b, 0777) < 0 && arc_kind(b, NULL, NULL) != 2) return -1;
        b[i] = c;
    }
    return 0;
}

const char *arc_stored(const char *path) {
    if(path[0] && path[1] == ':') path += 2;
    for(;;) {
        while(*path == '/' || *path == '\\') path++;
        if(path[0] == '.' && (path[1] == '/' || path[1] == '\\')) path += 2;
        else return path;
    }
}

int arc_unsafe(const char *name) {
    const char *p = name, *s;
    if(*p == '/' || *p == '\\' || (p[0] && p[1] == ':')) return 1;
    while(*p) {
        for(s = p; *p && *p != '/' && *p != '\\'; p++) {}
        if(p - s == 2 && s[0] == '.' && s[1] == '.') return 1;
        while(*p == '/' || *p == '\\') p++;
    }
    return 0;
}

int arc_wild(const char *s) {
    return strpbrk(s, "*?") != NULL;
}

int arc_match(const char *pat, const char *s) {
    const char *star = NULL, *back = NULL;
    while(*s) {
        if(*pat == '*') {
            star = ++pat;
            back = s;
        } else if(*pat == '?' || (*pat && tolower((unsigned char)*pat) == tolower((unsigned char)*s))) {
            pat++;
            s++;
        } else if(star) {
            pat = star;
            s = ++back;
        } else
            return 0;
    }
    while(*pat == '*') pat++;
    return *pat == 0;
}

const char *arc_base(const char *path) {
    const char *p = strrchr(path, '/'), *q = strrchr(path, '\\');
    if(q > p) p = q;
    if(p) return p + 1;
    return path[0] && path[1] == ':' ? path + 2 : path;
}

int arc_join(char *out, const char *dir, const char *name) {
    size_t d = strlen(dir), n = strlen(name);
    int slash = d && dir[d - 1] != '/' && dir[d - 1] != '\\' && dir[d - 1] != ':';
    if(d + slash + n + 1 > ARC_PATH) return -1;
    memcpy(out, dir, d);
    if(slash) out[d++] = '/';
    memcpy(out + d, name, n + 1);
    return 0;
}

int arc_write_all(int fd, const void *p, size_t n) {
    const char *c = p;
    while(n) {
        int r = write(fd, c, n);
        if(r <= 0) return -1;
        c += r;
        n -= r;
    }
    return 0;
}

int arc_read_all(int fd, void *p, size_t n) {
    char *c = p;
    size_t got = 0;
    while(got < n) {
        int r = read(fd, c + got, n - got);
        if(r < 0) return -1;
        if(r == 0) break;
        got += r;
    }
    return (int)got;
}

/* ---- the walk ---------------------------------------------------------------------------------------------------- */

/* the names in a folder that match pat (all of them if pat is NULL), but "." and "..": a list of strings end to end,
   *count of them, from malloc (NULL and *count -1 if the folder could not be read) */
static char *names_in(const char *dir, const char *pat, int *count) {
    DIR *d = opendir(*dir ? dir : ".");
    struct dirent *e;
    char *list = NULL, *nl;
    size_t used = 0, room = 0, len;
    *count = 0;
    if(!d) {
        *count = -1;
        return NULL;
    }
    while((e = readdir(d)) != NULL) {
        if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if(pat && !arc_match(pat, e->d_name)) continue;
        len = strlen(e->d_name) + 1;
        if(used + len > room) {
            room = room ? room * 2 : 1024;
            while(used + len > room) room *= 2;
            if((nl = realloc(list, room)) == NULL) break;
            list = nl;
        }
        memcpy(list + used, e->d_name, len);
        used += len;
        (*count)++;
    }
    closedir(d);
    return list;
}

static int walk_in(const char *dir, const char *pat, int recurse, arc_walk_cb cb, void *opaque, int *found);

static int visit(const char *path, int recurse, arc_walk_cb cb, void *opaque) {
    uint32_t size;
    time_t mtime;
    int kind = arc_kind(path, &size, &mtime), found;
    if(arc_stopped()) return -1;
    if(kind == 0) return 0;
    if(cb(path, kind, size, mtime, opaque)) return -1;
    if(kind == 2 && recurse) return walk_in(path, NULL, recurse, cb, opaque, &found);
    return 0;
}

static int walk_in(const char *dir, const char *pat, int recurse, arc_walk_cb cb, void *opaque, int *found) {
    int count, i, r = 0;
    char *list = names_in(dir, pat, &count), *n, path[ARC_PATH];
    *found = 0;
    if(count < 0) {
        arc_warn("could not read the folder %s", *dir ? dir : ".");
        return 0;
    }
    for(i = 0, n = list; i < count && r == 0; i++, n += strlen(n) + 1) {
        if(arc_join(path, dir, n) < 0) {
            arc_warn("name too long: %s/%s", dir, n);
            continue;
        }
        (*found)++;
        r = visit(path, recurse, cb, opaque);
    }
    free(list);
    return r;
}

int arc_walk(const char *arg, int recurse, arc_walk_cb cb, void *opaque) {
    char path[ARC_PATH], dir[ARC_PATH];
    const char *base;
    size_t n = strlen(arg);
    int found, r;
    if(n >= sizeof(path)) {
        arc_warn("name too long: %s", arg);
        return 1;
    }
    memcpy(path, arg, n + 1);
    arc_slashes(path);
    while(n > 1 && path[n - 1] == '/' && path[n - 2] != ':') path[--n] = 0;   /* ("dir/", not "B:/" or "/") */
    base = arc_base(path);
    if(!arc_wild(base)) {
        if(arc_kind(path, NULL, NULL) == 0) {
            arc_warn("name not matched: %s", arg);
            return 1;
        }
        return visit(path, recurse, cb, opaque) < 0 ? -1 : 0;
    }
    memcpy(dir, path, base - path);
    dir[base - path] = 0;
    if(base - path > 1 && dir[base - path - 1] == '/' && dir[base - path - 2] != ':') dir[base - path - 1] = 0;
    r = walk_in(dir, base, recurse, cb, opaque, &found);
    if(r < 0) return -1;
    if(!found) {
        arc_warn("name not matched: %s", arg);
        return 1;
    }
    return 0;
}
