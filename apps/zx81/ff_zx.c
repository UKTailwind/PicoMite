/* ff_zx.c: the part of FatFs picozx81 uses (stub/ff.h), on the loader's file services. From apps/ace's ff_ace.c, but for where the names go: what is
   the card's root to picozx81 is the folder the program is in (RUN's name, argv[0]: A:/zx81 for RUN "A:/zx81/zx81.app"), so config.ini, the ROMs, the
   programs and screenshots/ are there. A name with a drive in it (B:/games/x.p) is that. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "cmm2.h"
#include "ff.h"

static char root[200];

/* argv[0]'s folder: as it is with its drive, on the current drive from its root, or in the current folder */
static void find_root(void) {
    const char *a = cmm2_start->argc > 0 ? cmm2_start->argv[0] : "";
    const char *slash = strrchr(a, '/');
    char cwd[96];
    size_t l;
    if(getcwd(cwd, sizeof(cwd)) == NULL) strcpy(cwd, "A:");
    l = strlen(cwd);
    if(l && cwd[l - 1] == '/') cwd[--l] = 0;
    if(slash == NULL) snprintf(root, sizeof(root), "%s", cwd);
    else if(a[0] && a[1] == ':') snprintf(root, sizeof(root), "%.*s", (int)(slash - a), a);
    else if(a[0] == '/') snprintf(root, sizeof(root), "%.2s%.*s", cwd, (int)(slash - a), a);
    else snprintf(root, sizeof(root), "%s/%.*s", cwd, (int)(slash - a), a);
}

/* "." and ".." (and a second slash) taken out of a name, in place. A ".." with nothing before it stays ("../games/", or "/../games/", which is the same
   here: beside the program's folder), but not after a drive, whose root has nothing above it. As text, because FatFs has no ".." on an exFAT card: it
   stays in the same folder */
void zx_path_prune(char *path) {
    char *first = path, *in, *out;
    int drive = path[0] && path[1] == ':';
    if(drive) first += 2;
    if(first[0] == '/') first++;
    for(in = out = first; *in;) {
        size_t part = strcspn(in, "/"), l = part + (in[part] == '/');
        if(part == 2 && in[0] == '.' && in[1] == '.') {
            char *prev = out;                   /* (the start of the part before) */
            if(prev > first) prev--;
            while(prev > first && prev[-1] != '/') prev--;
            if(prev < out && strncmp(prev, "../", 3) != 0) out = prev;
            else if(!drive) { memmove(out, in, l); out += l; }
        } else if(part > 1 || (part == 1 && in[0] != '.')) { memmove(out, in, l); out += l; }
        in += l;
    }
    *out = 0;
}

/* the name on the card, without a slash at its end but a drive's root's: the PicoMite takes a name as a file's, the part after the last slash its
   name, so a folder's "B:/games/" was nothing */
const char *zx_path(const char *name, char *buf, int n) {
    if(root[0] == 0) find_root();
    if(name[0] && name[1] == ':') snprintf(buf, n, "%s", name);
    else snprintf(buf, n, "%s/%s", root, name[0] == '/' ? name + 1 : name);
    zx_path_prune(buf);
    size_t l = strlen(buf);
    while(l > 1 && buf[l - 1] == '/' && buf[l - 2] != ':') buf[--l] = 0;
    return buf;
}

static FRESULT result(int r) { return r >= 0 ? FR_OK : (FRESULT)-r; }

FRESULT f_mount(FATFS *fs, const TCHAR *path, BYTE opt) { (void)fs; (void)path; (void)opt; return FR_OK; }   /* (the firmware's card is mounted) */

FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode) {
    char b[300];
    int m = 0;
    if(mode & FA_READ) m |= CMM2_O_READ;
    if(mode & FA_WRITE) m |= CMM2_O_WRITE;
    if(mode & FA_CREATE_ALWAYS) m |= CMM2_O_CREATE;
    fp->open = 0;
    fp->h = cmm2->file_open(zx_path(path, b, sizeof(b)), m);
    if(fp->h < 0) return result(fp->h);
    fp->open = 1;
    fp->size = cmm2->file_size(fp->h);
    fp->pos = 0;
    return FR_OK;
}

FRESULT f_close(FIL *fp) {
    if(!fp->open) return FR_OK;
    fp->open = 0;
    return result(cmm2->file_close(fp->h));
}

FRESULT f_read(FIL *fp, void *buf, UINT n, UINT *br) {
    int32_t r = cmm2->file_read(fp->h, buf, n);
    if(br) *br = r > 0 ? r : 0;
    if(r < 0) return result(r);
    fp->pos += r;
    return FR_OK;
}

FRESULT f_write(FIL *fp, const void *buf, UINT n, UINT *bw) {
    int32_t r = cmm2->file_write(fp->h, buf, n);
    if(bw) *bw = r > 0 ? r : 0;
    if(r < 0) return result(r);
    fp->pos += r;
    if(fp->pos > fp->size) fp->size = fp->pos;
    return FR_OK;
}

FRESULT f_lseek(FIL *fp, FSIZE_t ofs) {
    int r = cmm2->file_seek(fp->h, ofs);
    if(r < 0) return result(r);
    fp->pos = ofs;
    return FR_OK;
}

FRESULT f_opendir(DIR *dp, const TCHAR *path) {
    char b[300];
    dp->h = cmm2->dir_open(zx_path(path, b, sizeof(b)));
    return result(dp->h);
}

FRESULT f_closedir(DIR *dp) { return dp->h < 0 ? FR_OK : result(cmm2->dir_close(dp->h)); }

FRESULT f_readdir(DIR *dp, FILINFO *fno) {
    static cmm2_dirent e;                       /* (not on the stack: 260 bytes, and FILINFO is there already) */
    int r;
    memset(fno, 0, sizeof(*fno));
    do {
        r = cmm2->dir_read(dp->h, &e);
        if(r < 0) return result(r);
        if(r == 0) return FR_OK;                /* (fname empty: the end) */
    } while(e.name[0] == '.');                  /* (. and .., and what is hidden) */
    memcpy(fno->fname, e.name, sizeof(fno->fname));
    fno->fsize = e.size;
    fno->fattrib = e.is_dir ? AM_DIR : AM_ARC;
    return FR_OK;
}

FRESULT f_stat(const TCHAR *path, FILINFO *fno) {
    char b[300];
    cmm2_stat st;
    int r = cmm2->file_stat(zx_path(path, b, sizeof(b)), &st);
    if(r < 0) return result(r);
    if(fno) {
        memset(fno, 0, sizeof(*fno));
        fno->fsize = st.size;
        fno->fattrib = st.is_dir ? AM_DIR : AM_ARC;
    }
    return FR_OK;
}

FRESULT f_mkdir(const TCHAR *path) {
    char b[300];
    cmm2_stat st;
    zx_path(path, b, sizeof(b));
    if(cmm2->file_stat(b, &st) >= 0) return st.is_dir ? FR_EXIST : FR_DENIED;
    return result(cmm2->dir_make(b));
}

FRESULT f_unlink(const TCHAR *path) {
    char b[300];
    return result(cmm2->file_remove(zx_path(path, b, sizeof(b))));
}

/* a line with its \n (FatFs's), a block at a time: a service call for each character would be slow */
TCHAR *f_gets(TCHAR *buf, int len, FIL *fp) {
    UINT got;
    FSIZE_t at = fp->pos;
    if(len < 2 || f_read(fp, buf, (UINT)len - 1, &got) != FR_OK || got == 0) return NULL;
    buf[got] = 0;
    char *nl = memchr(buf, '\n', got);
    if(nl) {
        nl[1] = 0;
        f_lseek(fp, at + (FSIZE_t)(nl + 1 - buf));
    }
    return buf;
}
