/* ff_cmm2.c: the part of FatFs frank-apple uses (stub/ff.h), on the loader's file services. frank-apple names its files from its SD card, /apple/..., and here
   its /apple is the folder the program is in (B:/apple2), and its / that folder too: the disk menu's "..", which goes from /apple to /, stays in it, and its
   /tmp is a folder in it. A name frank-apple makes of a folder and a file ("/" and "/x.dsk") has its doubled / made one. From the Colour Maximite 2's, which
   took the folder it was started in: here the folder of RUN's name, argv[0], when it has one, so that RUN "B:/apple2/apple2.app" from another folder finds
   its files too, and its names without a slash at the end (as the C64's, 6 Dec 2026). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cmm2.h"
#include "ff.h"

static char root[128];

/* argv[0]'s folder: as it is with its drive ("B:/apple2/apple2.app"), on the current drive from its root ("/apple2/..."), or in the current folder
   ("apple2/..."); the current folder if it names none ("apple2.app") */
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

/* the name on the card, without a slash at its end but a drive's root's: the PicoMite takes a name as a file's, the part after the last slash its name, so a
   folder's "B:/apple2/" is nothing */
static const char *untrailed(char *buf) {
    size_t l = strlen(buf);
    while(l > 1 && buf[l - 1] == '/' && buf[l - 2] != ':') buf[--l] = 0;
    return buf;
}

/* frank-apple's name as the firmware's: /apple/x and /x are the program's folder's x, and a name without a / at its start is as it is */
static const char *card(const char *path, char *buf, int n) {
    char *d;
    const char *s;
    if(root[0] == 0) find_root();
    if(path[0] != '/' && path[0] != 0) {
        snprintf(buf, n, "%s", path);
        return untrailed(buf);
    }
    if(strncmp(path, "/apple", 6) == 0 && (path[6] == '/' || path[6] == 0)) path += 6;
    snprintf(buf, n, "%s%s", root, path);
    for(s = d = buf; *s; s++) if(!(*s == '/' && s[1] == '/')) *d++ = *s;
    *d = 0;
    return untrailed(buf);
}

static FRESULT result(int r) { return r >= 0 ? FR_OK : (FRESULT)-r; }

FRESULT f_mount(FATFS *fs, const TCHAR *path, BYTE opt) {
    (void)fs; (void)path; (void)opt;
    return FR_OK;                               /* (the firmware's card is mounted) */
}

FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode) {
    char b[300];
    int m = 0;
    if(mode & FA_READ) m |= CMM2_O_READ;
    if(mode & FA_WRITE) m |= CMM2_O_WRITE;
    if(mode & FA_CREATE_ALWAYS) m |= CMM2_O_CREATE;
    else if(mode & FA_OPEN_ALWAYS) m |= CMM2_O_APPEND;   /* (FA_OPEN_APPEND has this bit too) */
    else if(mode & FA_CREATE_NEW) m |= CMM2_O_CREATE;
    fp->obj.fs = NULL;
    fp->h = cmm2->file_open(card(path, b, sizeof(b)), m);
    if(fp->h < 0) return (FRESULT)-fp->h;
    fp->obj.fs = fp;
    fp->size = cmm2->file_size(fp->h);
    fp->pos = 0;
    if((mode & FA_OPEN_APPEND) == FA_OPEN_APPEND) fp->pos = fp->size;
    else if(mode & FA_OPEN_ALWAYS) cmm2->file_seek(fp->h, 0);
    return FR_OK;
}

FRESULT f_close(FIL *fp) {
    if(fp->obj.fs == NULL) return FR_OK;
    fp->obj.fs = NULL;
    return result(cmm2->file_close(fp->h));
}

FRESULT f_read(FIL *fp, void *buf, UINT n, UINT *br) {
    if(br) *br = 0;
    if(fp->obj.fs == NULL) return FR_INVALID_OBJECT;
    int32_t r = cmm2->file_read(fp->h, buf, n);
    if(br) *br = r > 0 ? r : 0;
    if(r < 0) return (FRESULT)-r;
    fp->pos += r;
    return FR_OK;
}

FRESULT f_write(FIL *fp, const void *buf, UINT n, UINT *bw) {
    if(bw) *bw = 0;
    if(fp->obj.fs == NULL) return FR_INVALID_OBJECT;
    int32_t r = cmm2->file_write(fp->h, buf, n);
    if(bw) *bw = r > 0 ? r : 0;
    if(r < 0) return (FRESULT)-r;
    fp->pos += r;
    if(fp->pos > fp->size) fp->size = fp->pos;
    return FR_OK;
}

FRESULT f_lseek(FIL *fp, FSIZE_t ofs) {
    if(fp->obj.fs == NULL) return FR_INVALID_OBJECT;
    int r = cmm2->file_seek(fp->h, ofs);
    if(r < 0) return (FRESULT)-r;
    fp->pos = ofs;
    return FR_OK;
}

FRESULT f_sync(FIL *fp) {
    if(fp->obj.fs == NULL) return FR_INVALID_OBJECT;
    return result(cmm2->file_sync(fp->h));
}

FRESULT f_opendir(DIR *dp, const TCHAR *path) {
    char b[300];
    dp->h = cmm2->dir_open(card(path, b, sizeof(b)));
    return dp->h < 0 ? (FRESULT)-dp->h : FR_OK;
}

FRESULT f_closedir(DIR *dp) { return result(cmm2->dir_close(dp->h)); }

FRESULT f_readdir(DIR *dp, FILINFO *fno) {
    cmm2_dirent e;
    int r = cmm2->dir_read(dp->h, &e);
    if(r < 0) return (FRESULT)-r;
    memset(fno, 0, sizeof(*fno));
    if(r == 0) return FR_OK;                    /* (fname empty: the end) */
    strncpy(fno->fname, e.name, sizeof(fno->fname) - 1);
    strncpy(fno->altname, e.name, sizeof(fno->altname) - 1);
    fno->fsize = e.size;
    fno->fattrib = e.is_dir ? AM_DIR : AM_ARC;
    return FR_OK;
}

FRESULT f_stat(const TCHAR *path, FILINFO *fno) {
    char b[300];
    cmm2_stat st;
    int r = cmm2->file_stat(card(path, b, sizeof(b)), &st);
    if(r < 0) return (FRESULT)-r;
    if(fno) {
        memset(fno, 0, sizeof(*fno));
        fno->fsize = st.size;
        fno->fattrib = st.is_dir ? AM_DIR : AM_ARC;
    }
    return FR_OK;
}

FRESULT f_mkdir(const TCHAR *path) {
    char b[300];
    return result(cmm2->dir_make(card(path, b, sizeof(b))));
}

FRESULT f_unlink(const TCHAR *path) {
    char b[300];
    return result(cmm2->file_remove(card(path, b, sizeof(b))));
}

FRESULT f_rename(const TCHAR *from, const TCHAR *to) {
    char a[300], b[300];
    return result(cmm2->file_rename(card(from, a, sizeof(a)), card(to, b, sizeof(b))));
}
