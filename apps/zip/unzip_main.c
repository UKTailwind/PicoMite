/* unzip_main.c: unzip.app, Info-ZIP's unzip as far as a PicoMite needs it, on miniz (apps/zip). MIT License, as
   pmimg.h.

       RUN "unzip.app", "[-options] archive[.zip] [names...] [-x names...] [-d folder]"

   -l  list the contents        -v  list them in detail (method, size, CRC)      -t  test: check every entry's CRC
   -p  show the contents on the console, nothing written      -d folder  extract into folder (made if need be)
   -o  overwrite files without asking      -n  never overwrite      -j  no folders: every file into one place
   -x  leave out the names after it        -q  quiet            -h  this help
   names (with * and ?) choose entries; * crosses folders, as in Info-ZIP's unzip ("*.bas" is every .bas anywhere).
   A name that would go outside the folder ("../x", "/x", "C:x") is not extracted. The files' dates are not kept:
   the firmware cannot set them, so they have the time they were written. Encrypted entries are not supported. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "cmm2.h"
#include "miniz.h"
#include "arc.h"

static uint8_t buf[ARC_BUF];
static char **incl, **excl;
static int nincl, nexcl, *matched;

static void usage(void) {
    printf("unzip.app: lists, tests and extracts .zip archives (miniz %s)\n"
           "  RUN \"unzip.app\", \"[-options] archive[.zip] [names...] [-x names...] [-d folder]\"\n"
           "  -l  list          -v  list in detail      -t  test the CRCs        -p  show on the console\n"
           "  -d folder  extract there                  -o  overwrite without asking\n"
           "  -n  never overwrite   -j  no folders      -x  leave out these names   -q  quiet   -h  this help\n",
           MINIZ_RELEASE);
}

typedef struct {
    int fd, err;
    uint64_t pos;
} io;

static size_t io_read(void *o, mz_uint64 ofs, void *p, size_t n) {
    io *f = o;
    int r;
    if(f->err || arc_stopped()) {
        f->err = 1;
        return 0;
    }
    if(ofs != f->pos) {
        if(lseek(f->fd, (off_t)ofs, SEEK_SET) < 0) {
            f->err = 1;
            return 0;
        }
        f->pos = ofs;
    }
    if((r = arc_read_all(f->fd, p, n)) < 0) {
        f->err = 1;
        return 0;
    }
    f->pos += r;
    return r;
}

static int chosen(const char *name) {
    int i, any = !nincl;
    for(i = 0; i < nincl; i++)
        if(arc_match(incl[i], name)) {
            matched[i] = 1;
            any = 1;
        }
    if(!any) return 0;
    for(i = 0; i < nexcl; i++)
        if(arc_match(excl[i], name)) return 0;
    return 1;
}

static void when(time_t t, char *out) {
    struct tm *tm = gmtime(&t);
    if(tm)
        sprintf(out, "%04d-%02d-%02d %02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour,
                tm->tm_min);
    else
        strcpy(out, "                ");
}

static const char *method(int m) {
    return m == 0 ? "Stored" : m == 8 ? "Defl:N" : m == 9 ? "Defl64" : m == 12 ? "BZip2" : m == 14 ? "LZMA" : "Unk";
}

/* the entry's data through a 32 KB buffer: to fd (or the console if fd is -1), or nowhere for a test (fd -2).
   0, or -1 with *why */
static int extract(mz_zip_archive *z, int i, int fd, const char **why) {
    mz_zip_reader_extract_iter_state *it = mz_zip_reader_extract_iter_new(z, i, 0);
    size_t n;
    int bad = 0;
    if(!it) {
        *why = mz_zip_get_error_string(mz_zip_get_last_error(z));
        return -1;
    }
    while((n = mz_zip_reader_extract_iter_read(it, buf, sizeof(buf))) > 0) {
        if(arc_stopped()) {
            bad = 1;
            *why = "stopped";
            break;
        }
        if(fd >= 0 && arc_write_all(fd, buf, n) < 0) {
            bad = 1;
            *why = "could not write it (is the card full?)";
            break;
        }
        if(fd == -1) fwrite(buf, 1, n, stdout);
    }
    if(!mz_zip_reader_extract_iter_free(it) && !bad) {
        mz_zip_error e = mz_zip_peek_last_error(z);     /* (get_ would clear it) */
        bad = 1;
        if(arc_stopped())
            *why = "stopped";
        else if(e == MZ_ZIP_NO_ERROR || e == MZ_ZIP_DECOMPRESSION_FAILED || e == MZ_ZIP_CRC_CHECK_FAILED ||
                e == MZ_ZIP_UNEXPECTED_DECOMPRESSED_SIZE)
            *why = "the data is damaged (its CRC or its compressed data is wrong)";
        else
            *why = mz_zip_get_error_string(e);
    }
    if(fd == -1) fflush(stdout);
    return bad ? -1 : 0;
}

int main(int argc, char **argv) {
    const char *archive = NULL, *exdir = "";
    char arcname[ARC_PATH], name[ARC_PATH], out[ARC_PATH], date[40];
    int list = 0, verbose = 0, test = 0, pipe = 0, overwrite = 0, never = 0, junk = 0, inexcl = 0, all = 0;
    int i, j, n, errors = 0, warns = 0, count = 0, rc;
    uint64_t total = 0, ctotal = 0;
    uint32_t asize;
    mz_zip_archive z;
    io f = {-1, 0, 0};

    arc_prog = "unzip";
    if((incl = malloc(argc * sizeof(char *))) == NULL || (excl = malloc(argc * sizeof(char *))) == NULL ||
       (matched = calloc(argc, sizeof(int))) == NULL)
        return ARC_FAIL;
    for(i = 1; i < argc; i++) {
        const char *a = argv[i];
        if(a[0] == '-' && a[1]) {
            inexcl = 0;
            for(j = 1; a[j]; j++) {
                switch(a[j]) {
                    case 'l': list = 1; break;
                    case 'v': list = verbose = 1; break;
                    case 't': test = 1; break;
                    case 'p': pipe = 1; break;
                    case 'o': overwrite = 1; break;
                    case 'n': never = 1; break;
                    case 'j': junk = 1; break;
                    case 'q': arc_quiet = 1; break;
                    case 'x': inexcl = 1; break;
                    case 'd':
                        if(a[j + 1]) exdir = a + j + 1;
                        else if(i + 1 < argc) exdir = argv[++i];
                        else {
                            arc_error("-d needs a folder");
                            return ARC_FAIL;
                        }
                        j = (int)strlen(a) - 1;
                        break;
                    case 'h': usage(); return ARC_OK;
                    default: arc_error("no such option: -%c (-h lists them)", a[j]); return ARC_FAIL;
                }
            }
        } else if(!archive)
            archive = a;
        else if(inexcl)
            excl[nexcl++] = argv[i];
        else
            incl[nincl++] = argv[i];
    }
    if(!archive) {
        usage();
        return ARC_OK;
    }
    snprintf(arcname, sizeof(arcname) - 4, "%s", archive);
    arc_slashes(arcname);
    if(arc_kind(arcname, &asize, NULL) != 1 && !strchr(arc_base(arcname), '.')) strcat(arcname, ".zip");
    if(arc_kind(arcname, &asize, NULL) != 1 || (f.fd = open(arcname, O_RDONLY)) < 0) {
        arc_error("cannot find or open %s", archive);
        return ARC_FAIL;
    }
    mz_zip_zero_struct(&z);
    z.m_pRead = io_read;
    z.m_pIO_opaque = &f;
    if(!mz_zip_reader_init(&z, asize, 0)) {
        close(f.fd);
        if(arc_stopped()) return ARC_BREAK;
        arc_error("%s is not a zip archive, or is damaged (%s)", arcname, mz_zip_get_error_string(mz_zip_get_last_error(&z)));
        return ARC_FAIL;
    }
    if(!pipe) arc_say("Archive:  %s\n", arcname);
    if(list && !verbose) arc_say("  Length      Date    Time    Name\n---------  ---------- -----   ----\n");
    if(verbose)
        arc_say(" Length   Method    Size  Cmpr    Date    Time   CRC-32   Name\n"
                "--------  ------  ------- ----  ---------- ----- --------  ----\n");
    if(*exdir && !list && !test && !pipe && arc_mkdirs(exdir, 1) < 0) {
        arc_error("cannot make the folder %s", exdir);
        goto done;
    }

    n = (int)mz_zip_reader_get_num_files(&z);
    for(i = 0; i < n; i++) {
        mz_zip_archive_file_stat st;
        const char *why = "", *to;
        int fd, dir;
        if(arc_stopped()) break;
        if(!mz_zip_reader_file_stat(&z, i, &st)) {
            errors++;
            continue;
        }
        if(snprintf(name, sizeof(name), "%s", st.m_filename) >= (int)sizeof(name)) {
            arc_warn("skipping an entry whose name is too long: %.60s...", st.m_filename);
            warns++;
            continue;
        }
        arc_slashes(name);
        if(!chosen(name)) continue;
        dir = st.m_is_directory;
        count++;
        total += st.m_uncomp_size;
        ctotal += st.m_comp_size;
        if(list) {
            when((time_t)st.m_time, date);
            if(verbose)
                arc_say("%8lu  %-6s %8lu %3d%%  %s %08lx  %s\n", (unsigned long)st.m_uncomp_size, method(st.m_method),
                        (unsigned long)st.m_comp_size,
                        st.m_uncomp_size ? (int)(100 - (st.m_comp_size * 100 + st.m_uncomp_size / 2) / st.m_uncomp_size) : 0,
                        date, (unsigned long)st.m_crc32, name);
            else
                arc_say("%9lu  %s   %s\n", (unsigned long)st.m_uncomp_size, date, name);
            continue;
        }
        if(st.m_is_encrypted) {
            arc_warn("skipping %s: it is encrypted, which unzip.app does not do", name);
            warns++;
            continue;
        }
        if(!st.m_is_supported) {
            arc_warn("skipping %s: compressed by a method unzip.app does not have (%s)", name, method(st.m_method));
            warns++;
            continue;
        }
        if(test) {
            arc_say("    testing: %-40s ", name);
            if(dir || extract(&z, i, -2, &why) == 0)
                arc_say("OK\n");
            else {
                arc_say("\n");
                if(arc_stopped()) break;
                arc_error("%s: %s", name, why);
                errors++;
            }
            continue;
        }
        if(pipe) {
            if(!dir && extract(&z, i, -1, &why) < 0) {
                if(arc_stopped()) break;
                arc_error("%s: %s", name, why);
                errors++;
            }
            continue;
        }
        if(arc_unsafe(name)) {
            arc_warn("skipping %s: it would go outside the folder", name);
            warns++;
            continue;
        }
        if(dir) {
            if(junk) continue;
            if(arc_join(out, exdir, name) < 0 || arc_mkdirs(out, 1) < 0) {
                arc_error("cannot make the folder %s", name);
                errors++;
            } else
                arc_say("   creating: %s\n", out);
            continue;
        }
        to = junk ? arc_base(name) : name;
        if(arc_join(out, exdir, to) < 0) {
            arc_error("%s: name too long", name);
            errors++;
            continue;
        }
        if(arc_kind(out, NULL, NULL) == 2) {
            arc_error("%s is a folder: %s not extracted", out, name);
            errors++;
            continue;
        }
        if(arc_kind(out, NULL, NULL) == 1 && !overwrite && all != 'A') {
            int k;
            if(never || all == 'N') continue;
            char q[ARC_PATH + 48];
            snprintf(q, sizeof(q), "replace %s? [y]es, [n]o, [A]ll, [N]one: ", out);
            k = arc_ask(q, "ynAN");
            if(k == 0) break;
            if(k == 'A' || k == 'N') all = k;
            if(k == 'n' || k == 'N') continue;
        }
        if(arc_mkdirs(out, 0) < 0) {
            arc_error("cannot make the folders of %s", out);
            errors++;
            continue;
        }
        if((fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
            arc_error("cannot make %s", out);
            errors++;
            continue;
        }
        arc_say("%s: %s\n", st.m_method ? "  inflating" : " extracting", out);
        if(extract(&z, i, fd, &why) < 0) {
            close(fd);
            if(arc_stopped()) {
                unlink(out);                        /* (half a file is worse than none) */
                break;
            }
            arc_error("%s: %s", out, why);
            errors++;
            if(strstr(why, "write")) unlink(out);
            continue;
        }
        if(close(fd) < 0) {
            arc_error("could not write %s", out);
            errors++;
        }
    }

    if(list && !arc_stopped()) {
        if(verbose)
            arc_say("--------          -------  ---                            -------\n"
                    "%8lu         %8lu %3d%%                            %d file%s\n",
                    (unsigned long)total, (unsigned long)ctotal,
                    total ? (int)(100 - (ctotal * 100 + total / 2) / total) : 0, count, count == 1 ? "" : "s");
        else
            arc_say("---------                     -------\n%9lu                     %d file%s\n", (unsigned long)total,
                    count, count == 1 ? "" : "s");
    }
    if(test && !arc_stopped()) {
        if(errors)
            printf("At least one error was found in %s.\n", arcname);
        else
            arc_say("No errors found in the compressed data of %s.\n", arcname);
    }
    for(i = 0; i < nincl; i++)
        if(!matched[i]) {
            arc_warn("name not matched: %s", incl[i]);
            warns++;
        }

done:
    mz_zip_reader_end(&z);
    close(f.fd);
    if(arc_stopped()) {
        printf("unzip: stopped (Ctrl-C)\n");
        return ARC_BREAK;
    }
    rc = errors ? ARC_FAIL : warns ? ARC_WARN : ARC_OK;
    return rc;
}
