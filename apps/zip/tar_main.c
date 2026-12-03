/* tar_main.c: tar.app, tar as far as a PicoMite needs it, with gzip (z) on miniz (apps/zip). MIT License, as pmimg.h.

       RUN "tar.app", "-c|-t|-x [-zvk] -f archive [-C folder] [names...]"     (or "czvf archive names", without the -)

   -c  create the archive from the names given (folders and all in them)    -t  list it    -x  extract it
   -f archive   the .tar (or .tar.gz, .tgz) file: needed, as there is no tape or pipe
   -z  gzip it: what -c writes is compressed (as it is anyway for a name ending .tgz or .gz); -t and -x find out for
       themselves whether an archive is compressed
   -C folder  -c: the names are in that folder (and kept without it); -x: extract into it
   -v  each name as it goes (-tv: in detail)     -k  keep files that are there already (-x)     -h  this help
   With -t and -x, names (with * and ?) choose members; a folder's name chooses all in it.
   What -c writes is POSIX ustar, with GNU's long-name record for a name that does not fit (as GNU tar writes it);
   -t and -x also read pax's names (GitHub's archives) and GNU's long names. Symbolic links, devices and the like are
   skipped (FAT has none); a hard link is extracted as a copy of its file. A member's date is not kept: the firmware
   cannot set it. A member whose name would go outside the folder ("../x") is skipped, and a leading / is taken off. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <unistd.h>
#include "cmm2.h"
#include "miniz.h"
#include "arc.h"
#include "gz.h"

#define BLOCK 512
#define RECORD 10240                    /* GNU tar's: 20 blocks */

static uint8_t buf[ARC_BUF];
static int verbose, keep, zipped, errors, warns;
static const char *cdir;
static char arcfull[ARC_PATH];

static void usage(void) {
    printf("tar.app: makes, lists and extracts .tar and .tar.gz archives (miniz %s)\n"
           "  RUN \"tar.app\", \"-c|-t|-x [-zvk] -f archive [-C folder] [names...]\"   (or \"czvf archive names\")\n"
           "  -c  create    -t  list    -x  extract    -f archive  the .tar, .tar.gz or .tgz\n"
           "  -z  compress (gzip)       -C folder  work in that folder\n"
           "  -v  verbose   -k  keep files that are there   -h  this help\n", MINIZ_RELEASE);
}

static int ends(const char *s, const char *suffix) {
    size_t a = strlen(s), b = strlen(suffix);
    return a > b && !strcasecmp(s + a - b, suffix);
}

static void whole(const char *p, char *out) {
    char cwd[ARC_PATH];
    if(p[0] && p[1] == ':')
        snprintf(out, ARC_PATH, "%s", p);
    else if(getcwd(cwd, sizeof(cwd)) == NULL)
        snprintf(out, ARC_PATH, "%s", p);
    else if(*p == '/' || *p == '\\')
        snprintf(out, ARC_PATH, "%.2s%s", cwd, p);
    else if(arc_join(out, cwd, p) < 0)
        snprintf(out, ARC_PATH, "%s", p);
    arc_slashes(out);
}

/* ---- the archive's bytes: written plain or through gzip, read plain or through gzip ----------------------------- */

static int afd = -1;
static gzw *gw;
static gzr *gr;
static uint64_t count;                  /* bytes of tar written or read */

static int put(const void *p, size_t n) {
    if(arc_stopped()) return -1;
    if(gw ? gzw_write(gw, p, n) : arc_write_all(afd, p, n)) return -1;
    count += n;
    return 0;
}

/* exactly n bytes: n, 0 at the end before any, or -1 (cut short, damaged, Ctrl-C) */
static int get(void *p, size_t n) {
    size_t got = 0;
    while(got < n) {
        int r = gr ? gzr_read(gr, (uint8_t *)p + got, n - got) : read(afd, (uint8_t *)p + got, n - got);
        if(r < 0) return -1;
        if(r == 0) return got ? -1 : 0;
        got += r;
        if(arc_stopped()) return -1;
    }
    count += n;
    return (int)n;
}

/* ---- headers ----------------------------------------------------------------------------------------------------- */

static void octal(char *f, int width, uint64_t v) {   /* width-1 digits and a NUL */
    int i;
    f[width - 1] = 0;
    for(i = width - 2; i >= 0; i--, v >>= 3) f[i] = '0' + (v & 7);
}

static uint64_t number(const char *f, int width) {   /* octal, or GNU's base 256 (the top bit set) */
    uint64_t v = 0;
    int i = 0;
    if((uint8_t)f[0] & 0x80) {
        v = (uint8_t)f[0] & 0x7f;
        for(i = 1; i < width; i++) v = v << 8 | (uint8_t)f[i];
        return v;
    }
    while(i < width && (f[i] == ' ' || f[i] == 0)) i++;
    for(; i < width && f[i] >= '0' && f[i] <= '7'; i++) v = v * 8 + (f[i] - '0');
    return v;
}

static void checksum(uint8_t *h) {
    unsigned sum = 0, i;
    memset(h + 148, ' ', 8);
    for(i = 0; i < BLOCK; i++) sum += h[i];
    octal((char *)h + 148, 7, sum);                     /* six digits, a NUL, and the space already there */
}

static int checks(const uint8_t *h) {
    unsigned u = 0, i;
    int s = 0;
    uint64_t want = number((const char *)h + 148, 8);
    for(i = 0; i < BLOCK; i++) {
        uint8_t b = i >= 148 && i < 156 ? ' ' : h[i];
        u += b;
        s += (int8_t)b;
    }
    return want == u || want == (uint64_t)(unsigned)s;
}

static int header(const char *name, char type, uint64_t size, time_t mtime) {
    uint8_t h[BLOCK];
    size_t n = strlen(name), split = 0, i;
    memset(h, 0, BLOCK);
    if(n > 100) {                                       /* ustar's prefix: the name split at a '/' */
        for(i = n - 1; i > 0; i--)
            if(name[i] == '/' && i <= 155 && n - i - 1 <= 100 && n - i - 1 > 0) {
                split = i;
                break;
            }
        if(!split) {                                    /* GNU's long name: a record of its own first */
            if(header("././@LongLink", 'L', n + 1, 0) < 0) return -1;
            for(i = 0; i < n + 1; i += BLOCK) {
                uint8_t b[BLOCK];
                memset(b, 0, BLOCK);
                memcpy(b, name + i, n + 1 - i < BLOCK ? n + 1 - i : BLOCK);
                if(put(b, BLOCK) < 0) return -1;
            }
        }
    }
    if(split) {
        memcpy(h + 345, name, split);
        memcpy(h, name + split + 1, n - split - 1);
    } else
        memcpy(h, name, n < 100 ? n : 100);
    octal((char *)h + 100, 8, type == '5' ? 0755 : 0644);
    octal((char *)h + 108, 8, 0);
    octal((char *)h + 116, 8, 0);
    octal((char *)h + 124, 12, size);
    octal((char *)h + 136, 12, mtime > 0 ? (uint64_t)mtime : 0);
    h[156] = type;
    memcpy(h + 257, "ustar", 6);
    memcpy(h + 263, "00", 2);
    checksum(h);
    return put(h, BLOCK);
}

/* ---- -c ---------------------------------------------------------------------------------------------------------- */

static size_t skip;                     /* the length of -C's folder and its '/' in each path walked */

static int add(const char *path, int kind, uint32_t size, time_t mtime, void *opaque) {
    char full[ARC_PATH], name[ARC_PATH + 1];
    const char *n;
    int fd, r;
    uint32_t left = size;
    (void)opaque;
    whole(path, full);
    if(!strcasecmp(full, arcfull)) return 0;            /* (the archive itself) */
    n = cdir ? path + (strlen(path) >= skip ? skip : strlen(path)) : arc_stored(path);
    n = arc_stored(n);
    if(!*n) return 0;
    snprintf(name, sizeof(name) - 1, "%s", n);
    arc_slashes(name);
    if(kind == 2) {
        strcat(name, "/");
        if(verbose) arc_say("%s\n", name);
        return header(name, '5', 0, arc_time(mtime)) < 0;
    }
    if((fd = open(path, O_RDONLY)) < 0) {
        arc_warn("cannot open %s: left out", path);
        warns++;
        return 0;
    }
    if(verbose) arc_say("%s\n", name);
    if(header(name, '0', size, arc_time(mtime)) < 0) {
        close(fd);
        return 1;
    }
    while(left) {
        size_t want = left < sizeof(buf) ? left : sizeof(buf);
        r = arc_read_all(fd, buf, want);
        if(r < (int)want) {                             /* (a file that shrank: its size is in the header already) */
            arc_error("could not read %s", path);
            close(fd);
            return 1;
        }
        if(r % BLOCK) memset(buf + r, 0, BLOCK - r % BLOCK);
        if(put(buf, left == (uint32_t)r ? (r + BLOCK - 1) / BLOCK * BLOCK : (size_t)r) < 0) {
            close(fd);
            return 1;
        }
        left -= r;
    }
    close(fd);
    return 0;
}

static int create(const char *archive, char **names, int nnames) {
    char tmp[ARC_PATH], joined[ARC_PATH];
    int i, rc = ARC_OK;
    if(!nnames) {
        arc_error("nothing to do: no names were given to put in %s", archive);
        return ARC_FAIL;
    }
    whole(archive, arcfull);
    if((afd = open(archive, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
        arc_error("cannot make %s", archive);
        return ARC_FAIL;
    }
    if(zipped && (gw = gzw_open(afd, NULL, time(NULL), 6)) == NULL) {
        arc_error("cannot start the compression");
        rc = ARC_FAIL;
        goto out;
    }
    for(i = 0; i < nnames; i++) {
        const char *p = names[i];
        if(cdir) {
            if(arc_join(joined, cdir, names[i]) < 0) {
                arc_warn("name too long: %s", names[i]);
                warns++;
                continue;
            }
            p = joined;
            skip = strlen(joined) - strlen(names[i]);
        }
        snprintf(tmp, sizeof(tmp), "%s", p);
        int r = arc_walk(tmp, 1, add, NULL);
        if(r < 0) {
            rc = arc_stopped() ? ARC_BREAK : ARC_FAIL;
            goto out;
        }
        if(r) warns++;
    }
    memset(buf, 0, RECORD);                             /* the end: two zero blocks, then the record filled */
    if(put(buf, 2 * BLOCK) < 0 || (count % RECORD && put(buf, RECORD - count % RECORD) < 0)) rc = ARC_FAIL;
out:
    if(gw && gzw_close(gw) < 0 && rc == ARC_OK) rc = ARC_FAIL;
    gw = NULL;
    if(close(afd) < 0 && rc == ARC_OK) rc = ARC_FAIL;
    afd = -1;
    if(rc != ARC_OK) {
        unlink(archive);
        if(rc == ARC_BREAK)
            printf("tar: stopped (Ctrl-C): %s deleted\n", archive);
        else if(!arc_stopped())
            arc_error("could not write %s (is the card full?): deleted", archive);
        return arc_stopped() ? ARC_BREAK : ARC_FAIL;
    }
    return warns ? ARC_WARN : ARC_OK;
}

/* ---- -t and -x --------------------------------------------------------------------------------------------------- */

static int chosen(const char *name, char **names, int nnames, int *matched) {
    int i, any = !nnames;
    size_t l;
    for(i = 0; i < nnames; i++) {
        char p[ARC_PATH];
        snprintf(p, sizeof(p), "%s", names[i]);
        arc_slashes(p);
        l = strlen(p);
        while(l > 1 && p[l - 1] == '/') p[--l] = 0;
        if(arc_match(p, name) || (!strncasecmp(p, name, l) && name[l] == '/')) {
            matched[i] = 1;
            any = 1;
        }
    }
    return any;
}

static void mode_string(char type, char *m) {
    strcpy(m, type == '5' ? "drwxr-xr-x" : type == '2' ? "lrwxrwxrwx" : "-rw-r--r--");
}

/* the value of key in a pax header's records ("len key=value\n"): copied to out, 1 if there */
static int pax(const char *rec, size_t n, const char *key, char *out, size_t room) {
    size_t i = 0, kl = strlen(key);
    while(i < n) {
        size_t len = 0, j = i, e;
        while(j < n && rec[j] >= '0' && rec[j] <= '9') len = len * 10 + (rec[j++] - '0');
        if(!len || i + len > n || j >= n || rec[j] != ' ') return 0;
        j++;
        e = i + len - 1;                                /* (the '\n') */
        if(e - j > kl && !memcmp(rec + j, key, kl) && rec[j + kl] == '=') {
            size_t vl = e - (j + kl + 1);
            if(vl >= room) vl = room - 1;
            memcpy(out, rec + j + kl + 1, vl);
            out[vl] = 0;
            return 1;
        }
        i += len;
    }
    return 0;
}

static int copy_file(const char *from, const char *to) {   /* a hard link's target copied */
    int a = open(from, O_RDONLY), b, r = 0, n;
    if(a < 0) return -1;
    if((b = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
        close(a);
        return -1;
    }
    while((n = read(a, buf, sizeof(buf))) > 0)
        if(arc_write_all(b, buf, n) < 0) {
            r = -1;
            break;
        }
    close(a);
    if(close(b) < 0 || n < 0) r = -1;
    return r;
}

/* the bytes of data after a header of this type: a link, a device or a folder has none, whatever its size field says */
static uint64_t data_of(char type, uint64_t size) {
    return strchr("123456", type) ? 0 : size;
}

/* a member's data written to fd (or skipped, fd -1): 0, -1 if the archive was cut short or damaged, -2 if a write
   failed */
static int member_data(uint64_t size, int fd) {
    uint64_t left = (size + BLOCK - 1) / BLOCK * BLOCK, data = size;
    while(left) {
        size_t k = left < sizeof(buf) ? (size_t)left : sizeof(buf), w;
        if(get(buf, k) != (int)k) return -1;
        w = data < k ? (size_t)data : k;
        if(fd >= 0 && w && arc_write_all(fd, buf, w) < 0) return -2;
        data -= w;
        left -= k;
    }
    return 0;
}

static int extract(const char *archive, int listing, char **names, int nnames) {
    uint8_t h[BLOCK], first[4];
    char name[ARC_PATH * 2], extname[ARC_PATH * 2], extlink[ARC_PATH], link[ARC_PATH], out[ARC_PATH], m[12], date[40];
    const char *why = "";
    int i, ok = 1, said_slash = 0, zeros = 0, *matched = calloc(nnames + 1, sizeof(int));
    if(!matched) return ARC_FAIL;
    if((afd = open(archive, O_RDONLY)) < 0) {
        arc_error("cannot open %s", archive);
        free(matched);
        return ARC_FAIL;
    }
    if(arc_read_all(afd, first, 3) == 3 && gz_is(first, 3)) {
        lseek(afd, 0, SEEK_SET);
        if((gr = gzr_open(afd, &why)) == NULL) {
            arc_error("%s: %s", archive, why);
            close(afd);
            free(matched);
            return ARC_FAIL;
        }
    } else
        lseek(afd, 0, SEEK_SET);
    extname[0] = extlink[0] = 0;
    for(;;) {
        uint64_t size, data;
        char type;
        const char *n;
        int r = get(h, BLOCK), pick, fd;
        if(r == 0) break;                               /* (the end of the file, without the zero blocks) */
        if(r < 0) {
            ok = 0;
            break;
        }
        for(i = 0; i < BLOCK && !h[i]; i++) {}
        if(i == BLOCK) {                                /* a zero block: two together are the end */
            if(++zeros == 2) break;
            continue;
        }
        zeros = 0;
        if(!checks(h)) {
            arc_error(count == BLOCK ? "%s is not a tar archive" : "%s is damaged: a header's checksum is wrong",
                      archive);
            errors++;
            break;
        }
        type = h[156] ? h[156] : '0';
        size = number((char *)h + 124, 12);
        if(type == 'L' || type == 'K' || type == 'x') { /* GNU's long name or link, or pax's record: for the next */
            size_t padded = (size_t)((size + BLOCK - 1) / BLOCK * BLOCK);
            char *d;
            if(size > 65536) {
                arc_error("%s: an extended header too big to read", archive);
                errors++;
                break;
            }
            if((d = malloc(padded + 1)) == NULL || get(d, padded) != (int)padded) {
                free(d);
                ok = 0;
                break;
            }
            d[size] = 0;
            if(type == 'L')
                snprintf(extname, sizeof(extname), "%s", d);
            else if(type == 'K')
                snprintf(extlink, sizeof(extlink), "%s", d);
            else {
                pax(d, (size_t)size, "path", extname, sizeof(extname));
                pax(d, (size_t)size, "linkpath", extlink, sizeof(extlink));
            }
            free(d);
            continue;
        }
        if(type == 'g') {                               /* pax's global header: nothing in it is needed */
            if(member_data(size, -1) < 0) {
                ok = 0;
                break;
            }
            continue;
        }
        if(extname[0])
            snprintf(name, sizeof(name), "%s", extname);
        else if(!memcmp(h + 257, "ustar", 5) && h[345])
            snprintf(name, sizeof(name), "%.155s/%.100s", (char *)h + 345, (char *)h);
        else
            snprintf(name, sizeof(name), "%.100s", (char *)h);
        if(extlink[0])
            snprintf(link, sizeof(link), "%s", extlink);
        else
            snprintf(link, sizeof(link), "%.100s", (char *)h + 157);
        extname[0] = extlink[0] = 0;
        arc_slashes(name);
        data = data_of(type, size);
        pick = chosen(name, names, nnames, matched);

        if(listing || !pick) {
            if(listing && pick) {
                if(verbose) {
                    time_t t = (time_t)number((char *)h + 136, 12);
                    struct tm *tm = gmtime(&t);
                    mode_string(type, m);
                    if(tm)
                        sprintf(date, "%04d-%02d-%02d %02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                                tm->tm_hour, tm->tm_min);
                    else
                        strcpy(date, "?");
                    printf("%s %9lu %s %s%s%s\n", m, (unsigned long)size, date, name,
                           type == '2' ? " -> " : type == '1' ? " link to " : "", type == '1' || type == '2' ? link : "");
                } else
                    printf("%s\n", name);
            }
            if(member_data(data, -1) < 0) {
                ok = 0;
                break;
            }
            continue;
        }

        n = name;
        if(*n == '/' && !said_slash) {
            arc_say("tar: taking the leading / off the members' names\n");
            said_slash = 1;
        }
        while(*n == '/') n++;
        if(!*n || arc_unsafe(n) || arc_join(out, cdir ? cdir : "", n) < 0) {
            if(*n) {
                arc_warn("%s: skipped: %s", name, arc_unsafe(n) ? "it would go outside the folder" : "name too long");
                warns++;
            }
            if(member_data(data, -1) < 0) {
                ok = 0;
                break;
            }
            continue;
        }
        if(verbose) arc_say("%s\n", name);
        if(type == '5') {
            if(arc_mkdirs(out, 1) < 0) {
                arc_error("cannot make the folder %s", out);
                errors++;
            }
            continue;
        }
        if(type == '1') {                               /* a hard link: a copy of the file it names */
            char from[ARC_PATH];
            const char *l = link;
            while(*l == '/') l++;
            if(arc_unsafe(l) || arc_join(from, cdir ? cdir : "", l) < 0 || arc_mkdirs(out, 0) < 0 ||
               copy_file(from, out) < 0) {
                arc_warn("%s: could not make it a copy of %s", name, link);
                warns++;
            }
            continue;
        }
        if(type != '0' && type != '7') {
            arc_warn("%s: skipped: %s", name, type == '2' ? "a symbolic link" : "not a file or a folder");
            warns++;
            if(member_data(data, -1) < 0) {
                ok = 0;
                break;
            }
            continue;
        }
        if(arc_kind(out, NULL, NULL) == 2 || (keep && arc_kind(out, NULL, NULL) == 1)) {
            if(arc_kind(out, NULL, NULL) == 2) {
                arc_error("%s is a folder: %s not extracted", out, name);
                errors++;
            } else if(verbose)
                arc_say("tar: %s is there already: kept\n", out);
            if(member_data(data, -1) < 0) {
                ok = 0;
                break;
            }
            continue;
        }
        if(arc_mkdirs(out, 0) < 0 || (fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
            arc_error("cannot make %s", out);
            errors++;
            if(member_data(data, -1) < 0) {
                ok = 0;
                break;
            }
            continue;
        }
        r = member_data(data, fd);
        if(close(fd) < 0 && r == 0) r = -2;
        if(r < 0) {
            unlink(out);                                /* (half a file is worse than none) */
            if(r == -1) {
                ok = 0;
                break;
            }
            arc_error("could not write %s (is the card full?)", out);
            errors++;
        }
    }
    if(ok && gr) {                                      /* the rest of a gzip stream read, for its CRC */
        int r;
        while((r = gzr_read(gr, buf, sizeof(buf))) > 0) {}
        if(r < 0) ok = 0;
    }
    if(!ok && !arc_stopped()) {
        arc_error("%s: %s", archive, gr && *gzr_why(gr) ? gzr_why(gr) : "it ends too soon, or is damaged");
        errors++;
    }
    if(gr) gzr_close(gr);
    gr = NULL;
    close(afd);
    afd = -1;
    for(i = 0; i < nnames; i++)
        if(!matched[i] && !arc_stopped()) {
            arc_warn("%s: not in the archive", names[i]);
            warns++;
        }
    free(matched);
    if(arc_stopped()) {
        printf("tar: stopped (Ctrl-C)\n");
        return ARC_BREAK;
    }
    return errors ? ARC_FAIL : warns ? ARC_WARN : ARC_OK;
}

/* ---- main -------------------------------------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    char op = 0;
    const char *archive = NULL;
    char **names = malloc(argc * sizeof(char *));
    int nnames = 0, i, j, gzopt = 0;
    arc_prog = "tar";
    if(!names) return ARC_FAIL;
    for(i = 1; i < argc; i++) {
        const char *a = argv[i];
        int bundle = i == 1 && a[0] != '-';             /* ("czvf x.tgz dir": the first word's letters, no -) */
        if((a[0] == '-' && a[1]) || bundle) {
            for(j = a[0] == '-' ? 1 : 0; a[j]; j++) {
                char c = a[j];
                switch(c) {
                    case 'c':
                    case 't':
                    case 'x':
                        if(op && op != c) {
                            arc_error("give one of -c, -t and -x");
                            return ARC_FAIL;
                        }
                        op = c;
                        break;
                    case 'z': gzopt = 1; break;
                    case 'v': verbose = 1; break;
                    case 'k': keep = 1; break;
                    case 'q': arc_quiet = 1; break;
                    case 'f':
                    case 'C':
                        if(a[j + 1] && !bundle) {       /* ("-farchive", "-Cfolder") */
                            if(c == 'f') archive = a + j + 1;
                            else cdir = a + j + 1;
                            j = (int)strlen(a) - 1;
                        } else if(i + 1 < argc) {
                            if(c == 'f') archive = argv[++i];
                            else cdir = argv[++i];
                            if(!bundle) j = (int)strlen(a) - 1;
                        } else {
                            arc_error("-%c needs a name after it", c);
                            return ARC_FAIL;
                        }
                        break;
                    case 'j':
                    case 'J':
                        arc_error("-%c: bzip2 and xz are not here; -z is gzip", c);
                        return ARC_FAIL;
                    case 'h': usage(); return ARC_OK;
                    default: arc_error("no such option: -%c (-h lists them)", c); return ARC_FAIL;
                }
            }
        } else
            names[nnames++] = argv[i];
    }
    if(!op) {
        usage();
        return argc > 1 ? ARC_FAIL : ARC_OK;
    }
    if(!archive) {
        arc_error("-f archive is needed: there is no tape or pipe here");
        return ARC_FAIL;
    }
    if(cdir && op != 'c' && op != 't' && arc_mkdirs(cdir, 1) < 0) {
        arc_error("cannot make the folder %s", cdir);
        return ARC_FAIL;
    }
    if(op == 'c') {
        zipped = gzopt || ends(archive, ".tgz") || ends(archive, ".gz");
        return create(archive, names, nnames);
    }
    return extract(archive, op == 't', names, nnames);
}
