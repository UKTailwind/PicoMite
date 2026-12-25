/* ipf.h: IPF disk images (the Software Preservation Society's), a track at a time as the bit cells the disk holds, for the
   core's raw drives (patches/0005). See ipf.c. */
#ifndef IPF_H
#define IPF_H
#include "amiga.h"

#define IPF_CYLS 84
typedef struct {
    const uint8_t *file;                        /* the whole image, kept by the caller while it is in use */
    uint32_t size;
    int      sps;                               /* the newer encoder's descriptors: gaps described, sizes in bits */
    uint32_t imge[IPF_CYLS][2], data[IPF_CYLS][2];   /* each track's records in the file (0: none) */
} ipf_t;

int ipf_is(const uint8_t *file, uint32_t size);                     /* an IPF, by its first record */
const char *ipf_open(ipf_t *f, const uint8_t *file, uint32_t size); /* NULL, or what is wrong with it */
/* cylinder cyl's side as bit cells in t (t->bits the caller's, AMIGA_RAW_BITS of them): 1, or 0 if its data is damaged (it
   is then an unformatted track, as one the image does not have is) */
int ipf_track(const ipf_t *f, int cyl, int side, amiga_raw_track_t *t);
#endif
