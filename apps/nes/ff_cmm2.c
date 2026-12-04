/* ff_cmm2.c: the part of FatFs frank-nes uses (stub/ff.h), on the loader's file services. frank-nes names its files from the root of
   its SD card, /nes/..., and here that is the root of the drive the program was run from: the drive argv[0] names, or else the
   current one (CWD$'s). It was A: (the CMM2's card), so on the PicoMite the cartridges had to be in the flash's A:/nes, not
   B:/nes beside nes.app as the programs zip's README says ("ROM LIBRARY EMPTY" on a PicoCalc, 3 December 2026). */
#include <stdio.h>
#include <string.h>
#include "cmm2.h"
#include "ff.h"

static const char *card(const char *path, char *buf, int n) {
    static char drive[3];
    if(path[0] != '/') return path;
    if(!drive[0]) {
        const char *a = cmm2_start->argc > 0 ? cmm2_start->argv[0] : "";
        char cwd[64];
        if(a[0] && a[1] == ':') drive[0] = a[0];
        else if(cmm2->dir_current(cwd, sizeof(cwd)) == 0 && cwd[0] && cwd[1] == ':') drive[0] = cwd[0];
        else drive[0] = 'A';
        drive[1] = ':';
    }
    snprintf(buf, n, "%s%s", drive, path);
    return buf;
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
    fp->h = cmm2->file_open(card(path, b, sizeof(b)), m);
    if(fp->h < 0) return (FRESULT)-fp->h;
    fp->size = cmm2->file_size(fp->h);
    fp->pos = 0;
    if((mode & FA_OPEN_APPEND) == FA_OPEN_APPEND) fp->pos = fp->size;
    else if(mode & FA_OPEN_ALWAYS) cmm2->file_seek(fp->h, 0);
    return FR_OK;
}

FRESULT f_close(FIL *fp) { return result(cmm2->file_close(fp->h)); }

FRESULT f_read(FIL *fp, void *buf, UINT n, UINT *br) {
    int32_t r = cmm2->file_read(fp->h, buf, n);
    if(br) *br = r > 0 ? r : 0;
    if(r < 0) return (FRESULT)-r;
    fp->pos += r;
    return FR_OK;
}

FRESULT f_write(FIL *fp, const void *buf, UINT n, UINT *bw) {
    int32_t r = cmm2->file_write(fp->h, buf, n);
    if(bw) *bw = r > 0 ? r : 0;
    if(r < 0) return (FRESULT)-r;
    fp->pos += r;
    if(fp->pos > fp->size) fp->size = fp->pos;
    return FR_OK;
}

FRESULT f_lseek(FIL *fp, FSIZE_t ofs) {
    int r = cmm2->file_seek(fp->h, ofs);
    if(r < 0) return (FRESULT)-r;
    fp->pos = ofs;
    return FR_OK;
}

FRESULT f_sync(FIL *fp) { (void)fp; return FR_OK; }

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

TCHAR *f_gets(TCHAR *buf, int len, FIL *fp) {
    int n = 0;
    char c;
    UINT got;
    while(n < len - 1) {
        if(f_read(fp, &c, 1, &got) != FR_OK || got == 0) break;
        if(c == '\r') continue;
        buf[n++] = c;
        if(c == '\n') break;
    }
    buf[n] = 0;
    return n ? buf : NULL;
}

int f_puts(const TCHAR *str, FIL *fp) {
    UINT n = strlen(str), put;
    return f_write(fp, str, n, &put) == FR_OK ? (int)put : -1;
}
