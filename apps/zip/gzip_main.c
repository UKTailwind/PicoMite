/* gzip_main.c: gzip.app, GNU gzip as far as a PicoMite needs it, on miniz (apps/zip). MIT License, as pmimg.h.

       RUN "gzip.app", "[-options] files..."

   x.bas becomes x.bas.gz, and x.bas goes (as gzip does: -k keeps it). -d does the reverse: x.bas.gz becomes x.bas,
   and x.tgz x.tar.
   -d  decompress (gunzip)       -k  keep the files given       -c  to the console, files kept (-dc shows a text file)
   -f  overwrite without asking, and compress a .gz again        -t  test: check each file's CRC
   -l  list: the sizes and the ratio of each .gz                  -1 .. -9  faster .. smaller (6)
   -v  the ratio of each          -q  quiet                      -h  this help
   Names may have * and ? in their last part ("*.txt"). A Ctrl-C or an error leaves the file given as it was and
   removes what was half written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "cmm2.h"
#include "miniz.h"
#include "arc.h"
#include "gz.h"

static uint8_t buf[ARC_BUF];
static int decomp, keep, tocon, force, test, listing, verbose, level = 6, listed;
static int errors, warns;

static void usage(void) {
    printf("gzip.app: compresses files to .gz and back (miniz %s)\n"
           "  RUN \"gzip.app\", \"[-options] files...\"\n"
           "  -d  decompress    -k  keep the files given    -c  to the console    -f  force\n"
           "  -t  test          -l  list                    -1 .. -9  faster .. smaller (6)\n"
           "  -v  verbose       -q  quiet                   -h  this help\n", MINIZ_RELEASE);
}

static int ends(const char *s, const char *suffix) {
    size_t a = strlen(s), b = strlen(suffix);
    return a > b && !strcasecmp(s + a - b, suffix);
}

static int ratio(uint32_t in, uint32_t out) {         /* tenths of a percent saved */
    return in ? (int)(1000 - ((uint64_t)out * 1000 + in / 2) / in) : 0;
}

/* may out be written? (asks if it is there, unless -f) */
static int may_write(const char *out) {
    char q[ARC_PATH + 64];
    int k;
    if(force || arc_kind(out, NULL, NULL) == 0) return 1;
    if(arc_kind(out, NULL, NULL) == 2) {
        arc_error("%s is a folder", out);
        errors++;
        return 0;
    }
    snprintf(q, sizeof(q), "gzip: %s is there already; overwrite (y or n)? ", out);
    k = arc_ask(q, "yn");
    if(k != 'y') {
        if(k) arc_say("        not overwritten\n");
        warns++;
        return 0;
    }
    return 1;
}

static void compress(const char *path, uint32_t size, time_t mtime) {
    char out[ARC_PATH];
    int in, o = -1, r;
    gzw *g;
    if(ends(path, ".gz") || ends(path, ".tgz")) {
        if(!force) {
            arc_warn("%s already ends in .gz: left as it is", path);
            warns++;
            return;
        }
    }
    if(!tocon) {
        if(snprintf(out, sizeof(out), "%s.gz", path) >= (int)sizeof(out)) {
            arc_error("%s: name too long", path);
            errors++;
            return;
        }
        if(!may_write(out)) return;
    }
    if((in = open(path, O_RDONLY)) < 0) {
        arc_error("cannot open %s", path);
        errors++;
        return;
    }
    if(tocon) {
        arc_error("-c with compressing would put binary on the console: give -d too, or leave -c out");
        close(in);
        errors++;
        return;
    }
    if((o = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0 ||
       (g = gzw_open(o, arc_base(path), arc_time(mtime), level)) == NULL) {
        arc_error("cannot make %s", out);
        if(o >= 0) {
            close(o);
            unlink(out);
        }
        close(in);
        errors++;
        return;
    }
    while((r = read(in, buf, sizeof(buf))) > 0)
        if(gzw_write(g, buf, r) < 0) break;
    if(r != 0 || gzw_close(g) < 0) {
        close(in);
        close(o);
        unlink(out);
        if(!arc_stopped()) {
            arc_error("%s: %s", path, r < 0 ? "could not read it" : "could not write the .gz (is the card full?)");
            errors++;
        }
        return;
    }
    close(in);
    {
        struct stat st;
        uint32_t osize = 0;
        if(close(o) < 0) {
            unlink(out);
            arc_error("could not write %s", out);
            errors++;
            return;
        }
        if(stat(out, &st) == 0) osize = (uint32_t)st.st_size;
        if(verbose) {
            int t = ratio(size, osize);
            arc_say("%s:\t%s%d.%d%% -- %s %s\n", path, t < 0 ? "-" : "", abs(t) / 10, abs(t) % 10,
                    keep ? "created" : "replaced with", out);
        }
    }
    if(!keep && unlink(path) < 0) {
        arc_warn("could not delete %s", path);
        warns++;
    }
}

static void decompress(const char *path, uint32_t size) {
    char out[ARC_PATH];
    const char *why = "";
    int in, o = -1, r, wr = !(tocon || test || listing);
    gzr *g;
    uint32_t total = 0;
    if(wr || listing) {
        size_t n = strlen(path);
        if(ends(path, ".tgz"))
            snprintf(out, sizeof(out), "%.*s.tar", (int)(n - 4), path);
        else if(ends(path, ".gz"))
            snprintf(out, sizeof(out), "%.*s", (int)(n - 3), path);
        else if(wr) {
            arc_warn("%s does not end in .gz: left as it is", path);
            warns++;
            return;
        } else
            snprintf(out, sizeof(out), "%s", path);
    }
    if((in = open(path, O_RDONLY)) < 0) {
        arc_error("cannot open %s", path);
        errors++;
        return;
    }
    if(listing) {                                   /* gzip -l: the size from the last member's trailer */
        uint8_t t[4];
        uint32_t isize = 0;
        if((g = gzr_open(in, &why)) == NULL) {
            arc_error("%s: %s", path, why);
            errors++;
            close(in);
            return;
        }
        gzr_close(g);
        if(lseek(in, -4, SEEK_END) >= 0 && arc_read_all(in, t, 4) == 4)
            isize = t[0] | t[1] << 8 | t[2] << 16 | (uint32_t)t[3] << 24;
        close(in);
        if(!listed++) printf("  compressed  uncompressed  ratio  uncompressed name\n");
        r = ratio(isize, size);
        printf("%12lu  %12lu %s%3d.%d%%  %s\n", (unsigned long)size, (unsigned long)isize, r < 0 ? "-" : " ", abs(r) / 10,
               abs(r) % 10, out);
        return;
    }
    if((g = gzr_open(in, &why)) == NULL) {
        arc_error("%s: %s", path, why);
        errors++;
        close(in);
        return;
    }
    if(wr && (!may_write(out) || (o = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)) {
        if(o < 0 && arc_kind(out, NULL, NULL) != 1 && !arc_stopped()) {
            arc_error("cannot make %s", out);
            errors++;
        }
        gzr_close(g);
        close(in);
        return;
    }
    while((r = gzr_read(g, buf, sizeof(buf))) > 0) {
        total += r;
        if(wr && arc_write_all(o, buf, r) < 0) {
            why = "could not write it (is the card full?)";
            r = -2;
            break;
        }
        if(tocon) fwrite(buf, 1, r, stdout);
    }
    if(tocon) fflush(stdout);
    if(r == -1) why = gzr_why(g);
    gzr_close(g);
    close(in);
    if(wr && close(o) < 0 && r == 0) {
        why = "could not write it";
        r = -2;
    }
    if(r < 0) {
        if(wr) unlink(out);
        if(!arc_stopped()) {
            arc_error("%s: %s", path, why);
            errors++;
        }
        return;
    }
    if(test) {
        if(verbose) arc_say("%s:\tOK\n", path);
        return;
    }
    if(verbose && wr) {
        int t = ratio(total, size);
        arc_say("%s:\t%s%d.%d%% -- %s %s\n", path, t < 0 ? "-" : "", abs(t) / 10, abs(t) % 10,
                keep ? "created" : "replaced with", out);
    }
    if(wr && !keep && unlink(path) < 0) {
        arc_warn("could not delete %s", path);
        warns++;
    }
}

static int one(const char *path, int kind, uint32_t size, time_t mtime, void *opaque) {
    (void)opaque;
    if(kind == 2) {
        arc_warn("%s is a folder: left as it is", path);
        warns++;
        return 0;
    }
    if(decomp || test || listing)
        decompress(path, size);
    else
        compress(path, size, mtime);
    return arc_stopped();
}

int main(int argc, char **argv) {
    int i, j, nfiles = 0;
    arc_prog = "gzip";
    for(i = 1; i < argc; i++) {
        const char *a = argv[i];
        if(a[0] == '-' && a[1]) {
            for(j = 1; a[j]; j++) {
                char c = a[j];
                if(c >= '1' && c <= '9') level = c - '0';
                else if(c == 'd') decomp = 1;
                else if(c == 'k') keep = 1;
                else if(c == 'c') tocon = keep = 1;
                else if(c == 'f') force = 1;
                else if(c == 't') test = keep = 1;
                else if(c == 'l') listing = keep = 1;
                else if(c == 'v') verbose = 1;
                else if(c == 'q') arc_quiet = 1;
                else if(c == 'h') {
                    usage();
                    return ARC_OK;
                } else {
                    arc_error("no such option: -%c (-h lists them)", c);
                    return ARC_FAIL;
                }
            }
        } else
            nfiles++;
    }
    if(!nfiles) {
        usage();
        return ARC_OK;
    }
    for(i = 1; i < argc && !arc_stopped(); i++)
        if(!(argv[i][0] == '-' && argv[i][1]) && arc_walk(argv[i], 0, one, NULL) > 0) warns++;
    if(arc_stopped()) {
        printf("gzip: stopped (Ctrl-C)\n");
        return ARC_BREAK;
    }
    return errors ? ARC_FAIL : warns ? ARC_WARN : ARC_OK;
}
