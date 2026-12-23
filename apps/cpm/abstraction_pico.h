/* abstraction_pico.h: RunCPM's host layer for the PicoMite (apps/cpm): the Colour Maximite 2's abstraction_cmm2.h (its
   apps/cpm at 182c60d) as it is. RunCPM's main.c names this as the one file a platform supplies; RunCPM's other files are
   built as they are. It is RunCPM's abstraction_posix.h (MIT License, Copyright (c) 2017 Mockba the Borg) with these
   changes:
   - Files stay open between CP/M's 128-byte records. The POSIX layer opened and closed the file for each record, so
     loading MBASIC (24 KB) took 3.7 s. Up to CACHE_FILES are kept, each closed before anything else touches its file
     by name, and written out (flushed and synced) when the console is next waited on, every half second while a
     program runs, and at the end: cpm_files_sync() and cpm_files_close().
   - A directory search reads the folder once, at its first call, with the sizes (the POSIX layer globbed the folder
     again, and stat'ed each name, for every entry it returned).
   - The console is the screen's terminal, in cpm_pico.c, which also gives millis().
   cpm_pico.c includes this before RunCPM's main.c (see there). */
#ifndef ABSTRACT_H
#define ABSTRACT_H

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "cmm2.h"

#define HostOS 0x02                                     /* (RunCPM's INFO: "running on Posix", as the files are) */

/* the console and the clock: cpm_pico.c */
static int _kbhit(void);
static uint8 _getch(void);
static void _putch(uint8 ch);
static uint8 _getche(void);
static void _clrscr(void);
static void _console_init(void);
static void _console_reset(void);
static unsigned long cpm_millis(void);
#define millis() cpm_millis()

/* Externals for abstracted functions need to go here */
static FILE *_sys_fopen_r(uint8 *fname);
int _sys_fseek(FILE *file, long delta, int origin);
long _sys_ftell(FILE *file);
long _sys_fread(void *buffer, long size, long count, FILE *file);
int _sys_fflush(FILE *file);
int _sys_fclose(FILE *file);

/* Memory abstraction functions */
/*===============================================================================*/
static uint16 _RamLoad(uint8 *fname, uint16 address, uint16 maxsize) {
    long l;
    FILE *file = _sys_fopen_r(fname);
    if (file == NULL)
        return 0;
    _sys_fseek(file, 0, SEEK_END);
    l = _sys_ftell(file);
    if (maxsize && l > maxsize)
        l = maxsize;
    if (l > 0x10000L - address)                         /* (not past the top of the Z80's memory) */
        l = 0x10000L - address;
    _sys_fseek(file, 0, SEEK_SET);
    _sys_fread(_RamSysAddr(address), 1, l, file);
    _sys_fclose(file);
    return (uint16)l;
}

/* Filesystem (disk) abstraction functions */
/*===============================================================================*/
#define FOLDERCHAR '/'
#define FILEBASE "./"                                   /* (cpm_pico.c makes the app's folder the current one) */

typedef struct {
    uint8 dr;
    uint8 fn[8];
    uint8 tp[3];
    uint8 ex, s1, s2, rc;
    uint8 al[16];
    uint8 cr, r0, r1, r2;
} CPM_FCB;

typedef struct {
    uint8 dr;
    uint8 fn[8];
    uint8 tp[3];
    uint8 ex, s1, s2, rc;
    uint8 al[16];
} CPM_DIRENTRY;

/* ---- the files kept open ---- */
#define CACHE_FILES 4
static struct {
    char name[24];                                      /* "A/0/NAME.EXT", as RunCPM gives it: "" if the slot is free */
    FILE *f;
    uint8 writable;                                     /* opened "r+b" (else "rb": the file is read-only) */
    uint8 dirty;                                        /* written since it was last put on the card */
    uint32 used;                                        /* for choosing the slot to give up */
    long size;                                          /* its length: a read at or past it reads nothing, and never
                                                           seeks there (FatFs makes a file open for writing longer
                                                           when it seeks past the end) */
} cache[CACHE_FILES];
static uint32 cache_clock;
static uint8 cache_dirty;                               /* any slot dirty */

static void cache_put_out(int i) {                      /* written to the card */
    if (cache[i].dirty) {
        fflush(cache[i].f);
        fsync(fileno(cache[i].f));
        cache[i].dirty = 0;
    }
}

static void cache_close(int i) {
    if (!cache[i].name[0])
        return;
    fclose(cache[i].f);                                 /* (fclose writes out what is buffered, and FatFs's close syncs) */
    cache[i].name[0] = 0;
    cache[i].dirty = 0;
}

/* the file closed if it is kept open, before it is touched by name: a separate open would see what is on the card,
   not what is buffered, and a remove or rename of an open file goes wrong under FatFs */
static void cache_drop(const char *name) {
    int i;
    for (i = 0; i < CACHE_FILES; i++)
        if (cache[i].name[0] && strcasecmp(cache[i].name, name) == 0)
            cache_close(i);
}

void cpm_files_sync(void) {                             /* what has been written put on the card (cpm_pico.c) */
    int i;
    if (!cache_dirty)
        return;
    for (i = 0; i < CACHE_FILES; i++)
        if (cache[i].name[0])
            cache_put_out(i);
    cache_dirty = 0;
}

void cpm_files_close(void) {                            /* at the end (cpm_pico.c) */
    int i;
    for (i = 0; i < CACHE_FILES; i++)
        cache_close(i);
    cache_dirty = 0;
}

/* the slot of the file open for a record: kept open from the last time, or opened now ("r+b", else "rb" for reading).
   -1 if it cannot be opened (or only for reading, and write is wanted) */
static int cache_get(const char *name, int write) {
    int i, slot = -1;
    char path[sizeof(cache[0].name) + 2];
    FILE *f;
    uint8 writable = 1;
    for (i = 0; i < CACHE_FILES; i++)
        if (cache[i].name[0] && strcmp(cache[i].name, name) == 0) {
            if (write && !cache[i].writable)
                return -1;
            slot = i;
            break;
        }
    if (slot < 0) {
        if (strlen(name) >= sizeof(cache[0].name))
            return -1;
        for (i = 0; i < CACHE_FILES; i++)               /* a free slot, else the one used longest ago */
            if (!cache[i].name[0]) {
                slot = i;
                break;
            }
        if (slot < 0) {
            slot = 0;
            for (i = 1; i < CACHE_FILES; i++)
                if (cache[i].used < cache[slot].used)
                    slot = i;
            cache_close(slot);
        }
        snprintf(path, sizeof(path), FILEBASE "%s", name);
        if ((f = fopen(path, "r+b")) == NULL) {
            if (write || (f = fopen(path, "rb")) == NULL)
                return -1;
            writable = 0;
        }
        fseek(f, 0, SEEK_END);
        strcpy(cache[slot].name, name);
        cache[slot].f = f;
        cache[slot].writable = writable;
        cache[slot].dirty = 0;
        cache[slot].size = ftell(f);
    }
    cache[slot].used = ++cache_clock;
    if (write) {
        cache[slot].dirty = 1;
        cache_dirty = 1;
    }
    return slot;
}

/* a record read into the DMA buffer, as the POSIX layer's reads did (0x1A after a short end); 0 if there was one, else
   1: at or past the end reads nothing, as the POSIX layer's sequential read gave there whether its seek failed or not */
static uint8 cache_read(int slot, long fpos) {
    uint8 dmabuf[128];
    uint8 bytesread;
    uint8 i;
    if (fpos >= cache[slot].size || fseek(cache[slot].f, fpos, SEEK_SET))
        return 0x01;
    for (i = 0; i < 128; ++i)
        dmabuf[i] = 0x1a;
    bytesread = (uint8)fread(&dmabuf[0], 1, 128, cache[slot].f);
    if (bytesread) {
        for (i = 0; i < 128; ++i)
            _RamWrite(dmaAddr + i, dmabuf[i]);
    }
    return bytesread ? 0x00 : 0x01;
}

/* a record written from the DMA buffer: 0, or err if the seek failed, 0xff if the write did */
static uint8 cache_write(int slot, long fpos, uint8 err) {
    if (fseek(cache[slot].f, fpos, SEEK_SET))
        return err;
    if (!fwrite(_RamSysAddr(dmaAddr), 1, 128, cache[slot].f))
        return 0xff;
    if (fpos + 128 > cache[slot].size)
        cache[slot].size = fpos + 128;
    return 0x00;
}

static uint8 _sys_exists(uint8 *fname) {
    struct stat st;
    uint8 fullpath[128] = FILEBASE;
    strcat((char *)fullpath, (char *)fname);
    return (stat((const char *)fullpath, &st) == 0);
}

static FILE *_sys_fopen_r(uint8 *fname) {
    uint8 fullpath[128] = FILEBASE;
    cache_drop((char *)fname);
    strcat((char *)fullpath, (char *)fname);
    return (fopen((const char *)fullpath, "rb"));
}

static FILE *_sys_fopen_w(uint8 *fname) {
    uint8 fullpath[128] = FILEBASE;
    cache_drop((char *)fname);
    strcat((char *)fullpath, (char *)fname);
    return (fopen((const char *)fullpath, "wb"));
}

__attribute__((unused)) static FILE *_sys_fopen_rw(uint8 *fname) {
    uint8 fullpath[128] = FILEBASE;
    cache_drop((char *)fname);
    strcat((char *)fullpath, (char *)fname);
    return (fopen((const char *)fullpath, "r+b"));
}

static FILE *_sys_fopen_a(uint8 *fname) {
    uint8 fullpath[128] = FILEBASE;
    cache_drop((char *)fname);
    strcat((char *)fullpath, (char *)fname);
    return (fopen((const char *)fullpath, "a"));
}

int _sys_fseek(FILE *file, long delta, int origin) {
    return (fseek(file, delta, origin));
}

long _sys_ftell(FILE *file) {
    return (ftell(file));
}

long _sys_fread(void *buffer, long size, long count, FILE *file) {
    return (fread(buffer, size, count, file));
}

__attribute__((unused)) static long _sys_fwrite(const void *buffer, long size, long count, FILE *file) {
    return (fwrite(buffer, size, count, file));
}

static int _sys_fputc(int ch, FILE *file) {
    return (fputc(ch, file));
}

__attribute__((unused)) static int _sys_feof(FILE *file) {
    return (feof(file));
}

int _sys_fflush(FILE *file) {
    return (fflush(file));
}

int _sys_fclose(FILE *file) {
    return (fclose(file));
}

static int _sys_remove(uint8 *fname) {
    uint8 fullpath[128] = FILEBASE;
    cache_drop((char *)fname);
    strcat((char *)fullpath, (char *)fname);
    return (remove((const char *)fullpath));
}

static int _sys_rename(uint8 *name1, uint8 *name2) {
    uint8 fullpath1[128] = FILEBASE;
    uint8 fullpath2[128] = FILEBASE;
    cache_drop((char *)name1);
    cache_drop((char *)name2);
    strcat((char *)fullpath1, (char *)name1);
    strcat((char *)fullpath2, (char *)name2);
    return (rename((const char *)fullpath1, (const char *)fullpath2));
}

/* RunCPM selects the drive before every record: its folder's presence is kept for a second, not looked up on the card
   each time */
static int _sys_select(uint8 *disk) {
    static uint64_t seen[16];                           /* when each drive's folder was last found, in microseconds */
    struct stat st;
    uint8 fullpath[128] = FILEBASE;
    int d = toupper(disk[0]) - 'A';
    uint64_t now = cmm2->micros();
    if (d >= 0 && d < 16 && !disk[1] && seen[d] && now - seen[d] < 1000000)
        return 1;
    strcat((char *)fullpath, (char *)disk);
    if ((stat((char *)fullpath, &st) == 0) && S_ISDIR(st.st_mode)) {
        if (d >= 0 && d < 16 && !disk[1])
            seen[d] = now;
        return 1;
    }
    return 0;
}

static long _sys_filesize(uint8 *fname) {
    long l = -1;
    FILE *file = _sys_fopen_r(fname);
    if (file != NULL) {
        _sys_fseek(file, 0, SEEK_END);
        l = _sys_ftell(file);
        _sys_fclose(file);
    }
    return (l);
}

static int _sys_openfile(uint8 *fname) {
    FILE *file = _sys_fopen_r(fname);
    if (file != NULL)
        _sys_fclose(file);
    return (file != NULL);
}

#ifdef CPM3
// Returns the host file modification time (seconds since the Unix epoch), or 0 if not found
unsigned long _sys_filemtime(uint8 *filename) {
    struct stat st;
    uint8 fullpath[128] = FILEBASE;
    cpm_files_sync();
    strcat((char *)fullpath, (char *)filename);
    if (stat((char *)fullpath, &st) == 0)
        return ((unsigned long)st.st_mtime);
    return (0);
}

// Returns 1 if the host file is read-only (no write permission), 0 otherwise
uint8 _sys_isreadonly(uint8 *filename) {
    FILE *f;
    uint8 fullpath[128] = FILEBASE;
    cache_drop((char *)filename);
    strcat((char *)fullpath, (char *)filename);
    if ((f = fopen((char *)fullpath, "r+b")) == NULL)
        return 1;
    fclose(f);
    return 0;
}

// Truncates the host file to 'length' bytes. Returns 0 on success.
int _sys_truncate(uint8 *filename, long length) {
    uint8 fullpath[128] = FILEBASE;
    int fd, r;
    cache_drop((char *)filename);
    strcat((char *)fullpath, (char *)filename);
    if ((fd = open((char *)fullpath, O_RDWR)) < 0)
        return -1;
    r = ftruncate(fd, length);
    close(fd);
    return r;
}
#endif

static int _sys_makefile(uint8 *fname) {
    FILE *file = _sys_fopen_a(fname);
    if (file != NULL)
        _sys_fclose(file);
    return (file != NULL);
}

static int _sys_deletefile(uint8 *fname) {
    return (!_sys_remove(fname));
}

static int _sys_renamefile(uint8 *fname, uint8 *nname) {
    return (!_sys_rename(&fname[0], &nname[0]));
}

#ifdef DEBUGLOG
void _sys_logbuffer(uint8 *buffer) {
    FILE *file;
    #ifdef CONSOLELOG
    puts((char *)buffer);
    #else
    uint8 s = 0;
    while (*(buffer + s)) // Computes buffer size
        ++s;
    file = _sys_fopen_a((uint8 *)LogName);
    _sys_fwrite(buffer, 1, s, file);
    _sys_fclose(file);
    #endif
}
#endif

static uint8 _sys_readseq(uint8 *fname, long fpos) {
    int slot = cache_get((char *)fname, 0);
    return slot < 0 ? 0x10 : cache_read(slot, fpos);
}

static uint8 _sys_writeseq(uint8 *fname, long fpos) {
    int slot = cache_get((char *)fname, 1);
    return slot < 0 ? 0x10 : cache_write(slot, fpos, 0x01);
}

static uint8 _sys_readrand(uint8 *fname, long fpos) {
    long extSize;
    int slot = cache_get((char *)fname, 0);
    if (slot < 0)
        return 0x10;
    if (fpos < cache[slot].size)
        return cache_read(slot, fpos);
    /* past the end: the POSIX layer's answer for a seek that fails there (as it does with SdFat on an Arduino; on
       Linux the seek succeeds and the answer was 0x01 for all) */
    if (fpos >= 65536L * 128)
        return 0x06; // seek past 8MB (largest file size in CP/M)
    // round file size up to next full logical extent
    extSize = cache[slot].size;
    extSize = 16384 * ((extSize / 16384) + ((extSize % 16384) ? 1 : 0));
    return fpos < extSize ? 0x01 : 0x04; // reading unwritten data, or seek to unwritten extent
}

static uint8 _sys_writerand(uint8 *fname, long fpos) {
    int slot = cache_get((char *)fname, 1);
    return slot < 0 ? 0x10 : cache_write(slot, fpos, 0x06);
}

static uint8 _Truncate(char *fn, uint8 rc) {
    uint8 result = 0x00;
    uint8 fullpath[128] = FILEBASE;
    int fd;
    cache_drop(fn);
    strcat((char *)fullpath, (char *)fn);
    if ((fd = open((char *)fullpath, O_RDWR)) < 0)
        return 0xff;
    if (ftruncate(fd, rc * 128))
        result = 0xff;
    close(fd);
    return (result);
}

static void _MakeUserDir(void) {
    uint8 dFolder = cDrive + 'A';
    uint8 uFolder = toupper(tohex(userCode));

    uint8 path[4] = {dFolder, FOLDERCHAR, uFolder, 0};
    uint8 fullpath[128] = FILEBASE;
    strcat((char *)fullpath, (char *)path);

    mkdir((char *)fullpath, S_IRUSR | S_IWUSR | S_IXUSR);
}

static uint8 _sys_makedisk(uint8 drive) {
    uint8 result = 0;
    if (drive < 1 || drive > 16) {
        result = 0xff;
    } else {
        uint8 dFolder = drive + '@';
        uint8 disk[2] = {dFolder, 0};
        uint8 fullpath1[128] = FILEBASE;
        strcat((char *)fullpath1, (char *)disk);
        if (mkdir((char *)fullpath1, S_IRUSR | S_IWUSR | S_IXUSR)) {
            result = 0xfe;
        } else {
            uint8 path[4] = {dFolder, FOLDERCHAR, '0', 0};
            uint8 fullpath2[128] = FILEBASE;
            strcat((char *)fullpath2, (char *)path);
            mkdir((char *)fullpath2, S_IRUSR | S_IWUSR | S_IXUSR);
        }
    }

    return (result);
}

/* ---- directory searches: the folder (or a drive's user folders) read once, at the search's first call ---- */
typedef struct {
    char name[16];                                      /* "A/0/NAME.EXT" less the drive and user: "NAME.EXT" */
    uint8 user;
    uint32 size;
} found_t;
static found_t *found;
static int nfound, found_room;
static int dirPos;

static int found_cmp(const void *a, const void *b) {   /* (as glob gave them: by user, then name) */
    const found_t *x = a, *y = b;
    if (x->user != y->user)
        return x->user - y->user;
    return strcmp(x->name, y->name);
}

static void found_folder(char drive, int user) {        /* one user folder's files */
    char path[16];
    cmm2_dirent e;
    int h;
    snprintf(path, sizeof(path), FILEBASE "%c/%c", drive, user < 10 ? '0' + user : 'A' + user - 10);
    if ((h = cmm2->dir_open(path)) < 0)
        return;
    while (cmm2->dir_read(h, &e) == 1) {
        if (e.is_dir || strlen(e.name) >= sizeof(found[0].name) || e.name[0] == '.')
            continue;
        if (nfound == found_room) {
            int room = found_room ? found_room * 2 : 128;
            found_t *n = realloc(found, room * sizeof(found_t));
            if (n == NULL)
                break;
            found = n;
            found_room = room;
        }
        strcpy(found[nfound].name, e.name);
        found[nfound].user = (uint8)user;
        found[nfound].size = e.size;
        nfound++;
    }
    cmm2->dir_close(h);
}

static void found_read(char drive, int allusers, int user) {
    int u;
    nfound = 0;
    dirPos = 0;
    cpm_files_sync();                                   /* (the sizes as written) */
    if (allusers) {
        for (u = 0; u < 16; u++)
            found_folder(drive, u);
    } else {
        found_folder(drive, user);
    }
    qsort(found, nfound, sizeof(found_t), found_cmp);
}

static char findNextDirName[128];
static uint16 fileRecords = 0;
static uint16 fileExtents = 0;
static uint16 fileExtentsUsed = 0;
static uint16 firstFreeAllocBlock;

static uint8 _findnext(uint8 isdir) {
    uint8 result = 0xff;
    uint32 bytes;

    if (allExtents && fileRecords) {
        // _SearchFirst was called with '?' in the FCB's EX field, so
        // we need to return all file extents.
        // The last found file was large enough that in CP/M it would
        // have another directory entry, so mock up the next entry
        // for the file.
        _mockupDirEntry(1);
        result = 0;
    } else {
        // Either we're only interested in the first directory entry
        // for each file, or the previously found file has had the
        // required number of dierctory entries returned already.
        while (dirPos < nfound) {
            found_t *e = &found[dirPos++];
            char u = e->user < 10 ? '0' + e->user : 'A' + e->user - 10;
            snprintf(findNextDirName, sizeof(findNextDirName), FILEBASE "%c/%c/%s", filename[0], u, e->name);
            char *shortName = &findNextDirName[strlen(FILEBASE)];   /* (disk.h's _mockupDirEntry takes the name
                                                                      from findNextDirName past FILEBASE too) */
            _HostnameToFCBname((uint8 *)shortName, fcbname);
            if (match(fcbname, pattern)) {
                if (allUsers)
                    currFindUser = e->user;
                if (isdir) {
                    // account for host files that aren't multiples of the block size
                    // by rounding their bytes up to the next multiple of blocks
                    bytes = e->size;
                    if (bytes & (BlkSZ - 1))
                        bytes = (bytes & ~(BlkSZ - 1)) + BlkSZ;
                    // calculate the number of 128 byte records and 16K
                    // extents for this file. _mockupDirEntry will use
                    // these values to populate the returned directory
                    // entry, and decrement the # of records and extents
                    // left to process in the file.
                    fileRecords = bytes / BlkSZ;
                    fileExtents = fileRecords / BlkEX + ((fileRecords & (BlkEX - 1)) ? 1 : 0);
                    fileExtentsUsed = 0;
                    firstFreeAllocBlock = firstBlockAfterDir;
                    _mockupDirEntry(1);
                } else {
                    fileRecords = 0;
                    fileExtents = 0;
                    fileExtentsUsed = 0;
                    firstFreeAllocBlock = firstBlockAfterDir;
                }
                _RamWrite(tmpFCB, filename[0] - '@');
                _HostnameToFCB(tmpFCB, (uint8 *)shortName);
                result = 0x00;
                break;
            }
        }
    }
    return (result);
}

static uint8 _findfirst(uint8 isdir) {
    _HostnameToFCBname(filename, pattern);
    fileRecords = 0;
    fileExtents = 0;
    fileExtentsUsed = 0;
    found_read(filename[0], 0, isxdigit(filename[2]) ? (isdigit(filename[2]) ? filename[2] - '0' : toupper(filename[2]) - 'A' + 10) : 0);
    return (_findnext(isdir));
}

static uint8 _findnextallusers(uint8 isdir) {
    return _findnext(isdir);
}

static uint8 _findfirstallusers(uint8 isdir) {
    strcpy((char *)pattern, "???????????");
    fileRecords = 0;
    fileExtents = 0;
    fileExtentsUsed = 0;
    found_read(filename[0], 1, 0);
    return (_findnextallusers(isdir));
}

/* Hardware abstraction functions */
/*===============================================================================*/
static void _HardwareInit(void) {
}

static void _HardwareOut(const uint32 Port, const uint32 Value) {
    (void)Port;
    (void)Value;
}

static uint32 _HardwareIn(const uint32 Port) {
    (void)Port;
    return 0;
}

#endif
