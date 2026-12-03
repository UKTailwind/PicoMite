/* zip_main.c: zip.app, Info-ZIP's zip as far as a PicoMite needs it, on miniz (apps/zip). MIT License, as pmimg.h.

       RUN "zip.app", "[-options] archive[.zip] files... [-x names...]"

   -r  go into folders         -j  the files' names only, not their folders     -D  no entries for folders
   -0  store (no compression)  -1 .. -9  faster .. smaller (6 if none is given)
   -u  update: only files that are new, or newer than the archive's copies
   -d  delete the names given (wildcards allowed) from the archive
   -x  leave out files that match the names after it          -q  quiet          -h  this help
   A name may have * and ? in its last part, as in *.bas. The archive is written to archive.tmp beside it and
   put in its place only when it is complete, so a Ctrl-C or an error leaves the old one as it was. Entries already in
   it are copied across as they are (not compressed again); those replaced and those added go at the end. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <unistd.h>
#include "cmm2.h"
#include "miniz.h"
#include "arc.h"

typedef struct {
    char *path;                         /* as on the card */
    char *name;                         /* as the archive keeps it: "dir/x.bas", "dir/" */
    uint32_t size;
    time_t mtime;
    int dir, skip;                      /* skip: -u found the archive's copy as new as the file */
} item;

static item *items;
static int nitems, room;
static int recurse, junk, nodirs, update, level = MZ_DEFAULT_LEVEL;
static char **excl;
static int nexcl;
static char arcfull[ARC_PATH], tmpfull[ARC_PATH + 8];

static void usage(void) {
    printf("zip.app: makes and changes .zip archives (miniz %s)\n"
           "  RUN \"zip.app\", \"[-options] archive[.zip] files... [-x names...]\"\n"
           "  -r  go into folders           -j  names only, not their folders   -D  no folder entries\n"
           "  -0  store only                -1 .. -9  faster .. smaller (6)\n"
           "  -u  only new or newer files   -d  delete the names given           -x  leave out these names\n"
           "  -q  quiet                     -h  this help\n"
           "  Files may have * and ? in their last part: zip -r B:/backup A:/*\n", MINIZ_RELEASE);
}

/* path made whole, as the services take it ("B:/dir/x.zip"), for comparing two names of one file */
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

static int excluded(const char *name) {
    int i;
    for(i = 0; i < nexcl; i++)
        if(arc_match(excl[i], name) || arc_match(excl[i], arc_base(name))) return 1;
    return 0;
}

static int collect(const char *path, int kind, uint32_t size, time_t mtime, void *opaque) {
    char full[ARC_PATH], name[ARC_PATH];
    const char *n;
    int i;
    (void)opaque;
    whole(path, full);
    if(!strcasecmp(full, arcfull) || !strcasecmp(full, tmpfull)) return 0;   /* (the archive itself) */
    if(kind == 2 && (junk || nodirs)) return 0;
    n = junk ? arc_base(path) : arc_stored(path);
    if(!*n) return 0;                                   /* (a drive's root: its contents are what is wanted) */
    snprintf(name, sizeof(name) - 1, "%s", n);
    arc_slashes(name);
    if(kind == 2) strcat(name, "/");
    if(excluded(name)) return 0;
    for(i = 0; i < nitems; i++)
        if(!strcasecmp(items[i].name, name)) {
            if(!items[i].dir) arc_warn("%s is named twice: %s is left out", name, path);
            return 0;
        }
    if(nitems == room) {
        item *n2 = realloc(items, (room = room ? room * 2 : 64) * sizeof(item));
        if(!n2) {
            arc_error("not enough memory for the list of files");
            return 1;
        }
        items = n2;
    }
    items[nitems].path = strdup(path);
    items[nitems].name = strdup(name);
    items[nitems].size = size;
    items[nitems].mtime = arc_time(mtime);
    items[nitems].dir = kind == 2;
    items[nitems].skip = 0;
    if(!items[nitems].path || !items[nitems].name) {
        arc_error("not enough memory for the list of files");
        return 1;
    }
    nitems++;
    return 0;
}

/* ---- miniz's I/O: a file read or written at the offsets miniz asks for ------------------------------------------ */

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

static size_t io_write(void *o, mz_uint64 ofs, const void *p, size_t n) {
    io *f = o;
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
    if(arc_write_all(f->fd, p, n) < 0) {
        f->err = 1;
        return 0;
    }
    f->pos += n;
    return n;
}

/* A file of SMALL bytes or less is compressed in memory first, and kept stored if deflate does not make it smaller,
   as Info-ZIP's zip does (miniz would keep a deflated copy that is bigger: a short BASIC program grows by a fifth).
   A bigger file goes through miniz's streaming add. */
#define SMALL 65536

static int add_small(mz_zip_archive *w, item *it) {
    uint8_t *data = malloc(it->size ? it->size : 1), *comp = NULL;
    size_t clen = 0;
    int fd, ok = 0;
    if(!data) return 0;
    if((fd = open(it->path, O_RDONLY)) < 0 || arc_read_all(fd, data, it->size) != (int)it->size) {
        if(fd >= 0) close(fd);
        free(data);
        return 0;
    }
    close(fd);
    if(level && it->size > 3)
        comp = tdefl_compress_mem_to_heap(data, it->size, &clen,
                                          tdefl_create_comp_flags_from_zip_params(level, -15, MZ_DEFAULT_STRATEGY));
    if(comp && clen < it->size)
        ok = mz_zip_writer_add_mem_ex_v2(w, it->name, comp, clen, NULL, 0, level | MZ_ZIP_FLAG_COMPRESSED_DATA, it->size,
                                         (mz_uint32)mz_crc32(MZ_CRC32_INIT, data, it->size), &it->mtime, NULL, 0, NULL, 0);
    else
        ok = mz_zip_writer_add_mem_ex_v2(w, it->name, data, it->size, NULL, 0, 0, 0, 0, &it->mtime, NULL, 0, NULL, 0);
    free(comp);
    free(data);
    return ok && !arc_stopped();
}

/* ---- main -------------------------------------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    const char *archive = NULL;
    char arcname[ARC_PATH];
    char **files = NULL;
    int nfiles = 0, del = 0, i, j, warn = 0, inexcl = 0, had = 0, done = 0, kept = 0, deleted = 0, rc = ARC_OK;
    mz_zip_archive r, w;
    io rf = {-1, 0, 0}, wf = {-1, 0, 0};
    uint32_t asize;

    arc_prog = "zip";
    mz_zip_zero_struct(&r);
    mz_zip_zero_struct(&w);
    if((files = malloc(argc * sizeof(char *))) == NULL || (excl = malloc(argc * sizeof(char *))) == NULL) return ARC_FAIL;
    for(i = 1; i < argc; i++) {
        const char *a = argv[i];
        if(a[0] == '-' && a[1]) {
            inexcl = 0;
            for(j = 1; a[j]; j++) {
                char c = a[j];
                if(c >= '0' && c <= '9') level = c - '0';
                else if(c == 'r') recurse = 1;
                else if(c == 'j') junk = 1;
                else if(c == 'D') nodirs = 1;
                else if(c == 'u') update = 1;
                else if(c == 'd') del = 1;
                else if(c == 'q') arc_quiet = 1;
                else if(c == 'x') inexcl = 1;
                else if(c == 'h') {
                    usage();
                    return ARC_OK;
                } else {
                    arc_error("no such option: -%c (-h lists them)", c);
                    return ARC_FAIL;
                }
            }
        } else if(inexcl)
            excl[nexcl++] = argv[i];
        else if(!archive)
            archive = a;
        else
            files[nfiles++] = argv[i];
    }
    if(!archive) {
        usage();
        return ARC_OK;
    }
    snprintf(arcname, sizeof(arcname) - 4, "%s", archive);
    arc_slashes(arcname);
    if(!strchr(arc_base(arcname), '.')) strcat(arcname, ".zip");
    whole(arcname, arcfull);
    snprintf(tmpfull, sizeof(tmpfull), "%s.tmp", arcfull);
    if(!nfiles) {
        arc_error("nothing to do: no files were named");
        return ARC_FAIL;
    }

    /* the files to add (with -d, the names are patterns for the archive's entries instead) */
    if(!del)
        for(i = 0; i < nfiles; i++) {
            int k = arc_walk(files[i], recurse, collect, NULL);
            if(k < 0) {
                if(arc_stopped()) goto stopped;
                return ARC_FAIL;
            }
            warn |= k;
        }

    /* the archive as it is */
    if(arc_kind(arcname, &asize, NULL) == 1) {
        if((rf.fd = open(arcname, O_RDONLY)) < 0) {
            arc_error("cannot open %s", arcname);
            return ARC_FAIL;
        }
        r.m_pRead = io_read;
        r.m_pIO_opaque = &rf;
        if(!mz_zip_reader_init(&r, asize, 0)) {
            close(rf.fd);
            if(arc_stopped()) goto stopped;
            arc_error("%s is not a zip archive, or is damaged (%s)", arcname,
                      mz_zip_get_error_string(mz_zip_get_last_error(&r)));
            return ARC_FAIL;
        }
        had = 1;
    } else if(del) {
        arc_error("%s is not there", arcname);
        return ARC_FAIL;
    }
    if(!del && !nitems) {
        if(had) {
            mz_zip_reader_end(&r);
            close(rf.fd);
        }
        arc_error("nothing to do: no files to add");
        return ARC_FAIL;
    }

    if((wf.fd = open(tmpfull, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
        arc_error("cannot make %s", tmpfull);
        goto failed;
    }
    w.m_pWrite = io_write;
    w.m_pIO_opaque = &wf;
    if(!mz_zip_writer_init_v2(&w, 0, 0)) {
        arc_error("cannot start the archive");
        goto failed;
    }

    /* the entries kept: copied across as they are */
    if(had) {
        int n = (int)mz_zip_reader_get_num_files(&r), *used = del ? calloc(nfiles, sizeof(int)) : NULL;
        for(i = 0; i < n; i++) {
            mz_zip_archive_file_stat st;
            int drop = 0;
            if(!mz_zip_reader_file_stat(&r, i, &st)) continue;
            if(del) {
                for(j = 0; j < nfiles; j++)
                    if(arc_match(files[j], st.m_filename)) {
                        drop = 1;
                        if(used) used[j] = 1;
                    }
                if(drop) {
                    arc_say("deleting: %s\n", st.m_filename);
                    deleted++;
                }
            } else
                for(j = 0; j < nitems; j++)
                    if(!strcasecmp(items[j].name, st.m_filename)) {
                        if(update && (items[j].dir || items[j].mtime <= (time_t)st.m_time + 1))
                            items[j].skip = 1;          /* (DOS times are to 2 s) */
                        else
                            drop = 1;
                        break;
                    }
            if(drop) continue;
            if(!mz_zip_writer_add_from_zip_reader(&w, &r, i)) {
                if(arc_stopped()) goto stopped;
                arc_error("could not copy %s across: %s", st.m_filename, mz_zip_get_error_string(mz_zip_get_last_error(&w)));
                goto failed;
            }
            kept++;
        }
        if(del) {
            for(j = 0; j < nfiles; j++)
                if(used && !used[j]) {
                    arc_warn("name not matched: %s", files[j]);
                    warn = 1;
                }
            free(used);
            if(!deleted) {
                mz_zip_writer_end(&w);
                close(wf.fd);
                unlink(tmpfull);
                mz_zip_reader_end(&r);
                close(rf.fd);
                arc_error("nothing to do: no entries matched");
                return ARC_FAIL;
            }
        }
    }

    /* the files added, or replacing the archive's copies */
    for(i = 0; i < nitems; i++) {
        item *it = &items[i];
        mz_zip_archive_file_stat st;
        int replace = 0, ok;
        if(it->skip) continue;
        if(had) replace = mz_zip_reader_locate_file(&r, it->name, NULL, 0) >= 0;
        arc_say("%s %s", replace ? "updating:" : "  adding:", it->name);
        if(it->dir)
            ok = mz_zip_writer_add_mem_ex_v2(&w, it->name, NULL, 0, NULL, 0, 0, 0, 0, &it->mtime, NULL, 0, NULL, 0);
        else if(it->size <= SMALL)
            ok = add_small(&w, it);
        else {
            io f = {-1, 0, 0};
            if((f.fd = open(it->path, O_RDONLY)) < 0) {
                arc_say("\n");
                arc_error("cannot open %s", it->path);
                goto failed;
            }
            ok = mz_zip_writer_add_read_buf_callback(&w, it->name, io_read, &f, it->size, &it->mtime, NULL, 0, level, NULL,
                                                     0, NULL, 0);
            close(f.fd);
            if(f.err) ok = 0;
        }
        if(!ok) {
            arc_say("\n");
            if(arc_stopped()) goto stopped;
            arc_error("could not add %s: %s", it->path, mz_zip_get_error_string(mz_zip_get_last_error(&w)));
            goto failed;
        }
        if(mz_zip_reader_file_stat(&w, w.m_total_files - 1, &st) && st.m_uncomp_size)
            arc_say(" (%s %d%%)\n", st.m_method ? "deflated" : "stored",
                    (int)(100 - (int64_t)(st.m_comp_size * 100 + st.m_uncomp_size / 2) / (int64_t)st.m_uncomp_size));
        else
            arc_say(" (stored 0%%)\n");
        done++;
    }

    if(!mz_zip_writer_finalize_archive(&w)) {
        if(arc_stopped()) goto stopped;
        arc_error("could not finish the archive: %s", mz_zip_get_error_string(mz_zip_get_last_error(&w)));
        goto failed;
    }
    mz_zip_writer_end(&w);
    if(close(wf.fd) < 0 || wf.err) {
        wf.fd = -1;
        arc_error("could not write %s", tmpfull);
        goto failed;
    }
    wf.fd = -1;
    if(had) {
        mz_zip_reader_end(&r);
        close(rf.fd);
        had = 0;
    }
    if(!done && !deleted) {                         /* (-u: everything was up to date) */
        unlink(tmpfull);
        arc_say("%s is up to date\n", arcname);
        return warn ? ARC_WARN : ARC_OK;
    }
    if(kept + done == 0) {                          /* (-d took everything out) */
        unlink(tmpfull);
        unlink(arcname);
        arc_warn("%s is empty: deleted", arcname);
        return ARC_WARN;
    }
    if(rename(tmpfull, arcname) < 0) {
        arc_error("could not put %s in place of %s", tmpfull, arcname);
        return ARC_FAIL;
    }
    return warn ? ARC_WARN : rc;

stopped:
    rc = ARC_BREAK;
    printf("zip: stopped (Ctrl-C): %s is as it was\n", arcname);
    goto tidy;
failed:
    rc = ARC_FAIL;
tidy:
    if(w.m_pState) mz_zip_writer_end(&w);
    if(wf.fd >= 0) {
        close(wf.fd);
        unlink(tmpfull);
    }
    if(had) {
        mz_zip_reader_end(&r);
        close(rf.fd);
    }
    return rc;
}
