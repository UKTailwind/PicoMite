/* gz.h: gzip's format (RFC 1952) as a stream over an open file, by miniz's deflate (tdefl) and inflate (tinfl): what
   gzip.app writes and reads, and tar.app's z. MIT License, as pmimg.h. */
#ifndef GZ_H
#define GZ_H
#include <stdint.h>
#include <stddef.h>
#include <time.h>

typedef struct gzw gzw;
/* a gzip file begun on fd (written from where it is): name (its last part) and mtime go in its header; level 0-9 */
gzw *gzw_open(int fd, const char *name, time_t mtime, int level);
int gzw_write(gzw *g, const void *p, size_t n);     /* 0, or -1 (a write failed, or Ctrl-C) */
int gzw_close(gzw *g);                              /* the stream finished and its trailer written: 0 or -1; freed */
uint32_t gzw_out(gzw *g);                           /* bytes written so far (header and all) */

typedef struct gzr gzr;
/* a gzip file read from fd's start: NULL (and the reason in *why) if it is not one */
gzr *gzr_open(int fd, const char **why);
/* up to n bytes of what was compressed: the count, 0 at the end (each member's CRC and size checked), or -1 with the
   reason in gzr_why. Members one after another (gzip's concatenation) are one stream. */
int gzr_read(gzr *g, void *p, size_t n);
const char *gzr_why(gzr *g);
const char *gzr_name(gzr *g);                       /* the first member's stored name ("" if none) */
time_t gzr_mtime(gzr *g);
void gzr_close(gzr *g);                             /* (the file is left open) */
int gz_is(const uint8_t *p, size_t n);              /* 1 if p starts as a gzip file does */
#endif
