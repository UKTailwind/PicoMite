/* zlib.h: the part of zlib's gz files that Atomulator's uef.c reads tapes with, on miniz (atom_gz.c). GPL-2.0, as Atomulator. */
#ifndef ATOM_STUB_ZLIB_H
#define ATOM_STUB_ZLIB_H
#include <stdio.h>
#define ZLIB_VERNUM 0x1300

typedef struct atom_gz *gzFile;
gzFile gzopen(const char *path, const char *mode);   /* for reading alone: a gzipped file, or one as it is */
int gzread(gzFile f, void *buf, unsigned len);
int gzgetc(gzFile f);
long gzseek(gzFile f, long to, int whence);
long gztell(gzFile f);
int gzeof(gzFile f);                            /* (a read has come to the end, as zlib's) */
int gzclose(gzFile f);
long gzlength(gzFile f);                        /* (not zlib's: its size, unpacked) */

#endif
