/* arc.h: what zip.app, unzip.app, gzip.app and tar.app share (apps/zip): messages, Ctrl-C, a key asked for, paths,
   wildcards and the walk through the files named on the command line. MIT License, as pmimg.h. */
#ifndef ARC_H
#define ARC_H
#include <stdint.h>
#include <stddef.h>
#include <time.h>

#define ARC_PATH 264                    /* the longest path: FatFs's 255 with "A:/" and the end (the SDK's PATH_LEN) */
#define ARC_BUF  32768                  /* a file's data is read and written so much at a time */

/* the exit codes: as Info-ZIP's and GNU's tools mostly have them */
#define ARC_OK      0
#define ARC_WARN    1                   /* done, with warnings (a file skipped) */
#define ARC_FAIL    2                   /* an error: what was asked for was not done */
#define ARC_BREAK   130                 /* Ctrl-C */

extern const char *arc_prog;            /* the program's name, for its messages: "zip" */
extern int arc_quiet;                   /* -q: only errors */

void arc_say(const char *fmt, ...);     /* to the console, unless -q */
void arc_warn(const char *fmt, ...);    /* "zip warning: ..." and a new line */
void arc_error(const char *fmt, ...);   /* "zip error: ..." and a new line */
int arc_stopped(void);                  /* 1 once Ctrl-C has been pressed (the services seen to every 20 ms at most) */
int arc_ask(const char *prompt, const char *keys);   /* the prompt, then one of keys typed: that key, or 0 at Ctrl-C */

int arc_kind(const char *path, uint32_t *size, time_t *mtime);   /* 0 nothing there, 1 a file, 2 a directory */
time_t arc_time(time_t t);              /* a file's time, or now if it has none (A: keeps none: year 0) */
int arc_mkdirs(const char *path, int whole);   /* path's folders made, up to its last '/' (whole: all of it). 0 or -1 */
const char *arc_stored(const char *path);   /* the name an archive keeps: no drive, no leading slashes or "./" */
void arc_slashes(char *s);              /* '\' made '/' */
int arc_unsafe(const char *name);       /* 1 for a name from an archive that would go outside the folder: "/x", "C:x",
                                           a ".." part */
int arc_wild(const char *s);            /* 1 if it has * or ? */
int arc_match(const char *pat, const char *s);   /* * and ? as the PicoMite's FILES has them, case ignored as FAT
                                                    ignores it; * crosses '/' (a pattern matches a whole name) */
const char *arc_base(const char *path); /* the part after the last '/' (or "X:") */
int arc_join(char *out, const char *dir, const char *name);   /* dir/name into out[ARC_PATH]: 0, or -1 if too long */
int arc_write_all(int fd, const void *p, size_t n);   /* 0, or -1 */
int arc_read_all(int fd, void *p, size_t n);          /* bytes read (fewer only at the end of the file), or -1 */

/* The names on the command line made files: a wildcard in the last part of one stands for the names it matches in
   that folder; a folder, with recurse, is followed by everything in it, depth first (the folder's names are read and
   it is closed before any is gone into: a program has four directories open at most). cb is called for each, with
   the path as given ("B:/games/x.bas"); a non-zero return stops the walk. arc_walk returns 0, 1 if the name matched
   nothing (and says so), or -1 if cb stopped it or Ctrl-C was pressed. */
typedef int (*arc_walk_cb)(const char *path, int kind, uint32_t size, time_t mtime, void *opaque);
int arc_walk(const char *arg, int recurse, arc_walk_cb cb, void *opaque);
#endif
