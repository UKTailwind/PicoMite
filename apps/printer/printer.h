/* printer.h: the parts of printer.app (MIT License, as cmm2img.h):

     printer.c   the command line, the printer's address, and the job from its first page to its last
     text.c      text files and listings            } each makes a page as rows of dots, red, green and blue, the same for
     picture.c   JPEG, PNG and BMP pictures         } every printer
     escpr.c     a type of printer: ESC/P-R (Epson's inkjets). It is given the rows, and sends them as its printer takes them
     escp2.c     another: ESC/P2, for the Epsons that turn the paper over only for that. Text only
     airprint.c  another: AirPrint and IPP Everywhere, for most printers of any make
     ipp.c       IPP: how such a printer is asked what it takes, and sent the job
     pcl.c       another: PCL 5e, for laser printers. Black only
     sheet.c     whole sheets of a printer's own dots, for those two
     out.c       what is sent, to the printer's own TCP port, by LPR or IPP, or to a file

   Another type of printer is another file like escpr.c: nothing else knows how a page is sent.
   One source for the Colour Maximite 2 and the PicoMite; only make.py is each one's own. */
#ifndef PRINTER_H
#define PRINTER_H
#include <stdio.h>
#include <stdint.h>

#define PAPER360  3060                          /* the widest paper at 360 dpi */
#define PAGE_W    2976                          /* the most dots across any type's page */
#define TEXT_COLS 80

/* out.c */
extern int stopped;                             /* Ctrl-C has been pressed: the page ends where it is, and the job with it */
extern uint32_t sent;                           /* the bytes sent so far */
int error(const char *fmt, ...);                /* "printer: ..." and a new line; returns 1 */
void pump(void);                                /* the network, keyboard and Ctrl-C seen to: call it often */
int out_is_lpr(const char *address);            /* 1: it is lpr:something (-1: nothing), and out_open must be told the job's size,
                                                   so before it */
void count_start(void);                         /* the job is made once with nothing sent, */
uint32_t count_end(void);                       /* and this is how long it was */
int out_open(const char *name, const char *address, int port, uint32_t size);
int put(const void *p, int n);                  /* 0, or -1 with the reason printed */
int flush(void);
int net_open(const char *address, int port);    /* the connection made: 0, or 1 with the reason printed */
int net_send(const void *p, int n);             /* at once, and not in a chunk: 0 or -1 */
int net_get(int seconds);                       /* the next byte; -1 the connection is closed, -2 none in time, -3 it failed */
int net_end(void);                              /* the last chunk sent: 0 or -1 */
int net_failed(void);                           /* why one of those, or a put, did not: printed */
void net_close(int wait);
extern int chunked;                             /* 1: put() sends in HTTP's chunks */
int out_close(void);

/* the paper (-s) */
enum {A4 = 0, LETTER = 1, PAPERS = 2};
extern int paper;

/* printed on both sides: how the sheet is turned over to read the back */
enum {ONE_SIDE = 0, LONG_EDGE = 1, SHORT_EDGE = 2};     /* (as a book; as a notepad) */

/* a type of printer. Each function returns 0, or -1 once nothing more can be sent */
typedef struct {
    int port;                                   /* TCP's */
    int turned;                                 /* the backs it must be given upside down: LONG_EDGE, SHORT_EDGE, both or 0 */
    int dpi;                                    /* a picture's dots, */
    struct {int w, h;} text[PAPERS];            /* and how many there are on each paper: of text, always at 360 dpi, */
    struct {int w, h;} picture[PAPERS];         /* and of a picture at dpi */
    int (*start_job)(int colour, int sides, const int t[6]);    /* colour 0: black ink only. t: the date and time (year 0:
                                                   not set). Two-sided, the pages are given front, back, front... */
    int (*start_page)(int left, int picture);   /* left: the pages after this one. picture: it is one, not text */
    int (*row)(const uint8_t *rgb);             /* the next row down, a page's width of R, G, B; NULL: a white one */
    int (*end_page)(int more);                  /* (a page may end before its last row). more: another follows */
    int (*end_job)(void);
} printer_type;
extern const printer_type escpr, escp2, pcl;
extern printer_type airprint;

/* ipp.c */
#define MAXDPI 8
enum {URF, PWG};
enum {NORMAL, FLIPPED, ROTATED, TUMBLE};        /* how a sheet's back is wanted */
typedef struct {
    int ok, grey, colour, back, n, dpi[MAXDPI]; /* it takes this; in grey, in colour; its resolutions */
} raster;
typedef struct {                                /* what a printer has said about itself */
    char model[80], says[96];                   /* its name; what is wrong with it, or "" */
    raster as[2];
    int sides, modes;                           /* LONG_EDGE and SHORT_EDGE; 1 colour, 2 black */
    int paper[PAPERS];                          /* it knows these */
    int side, end;                              /* what it may leave white there, in 1/100 mm */
    int unscaled;                               /* it can be told not to change a page's size */
} ipp_printer;
extern ipp_printer its;
int ipp_address(const char *address);           /* 1: it is ipp:something, and kept; 0: it is not; -1: nothing after that */
int ipp_ask(void);                              /* 0, or 1 with the reason printed */
int ipp_open(void);                             /* the same */
int ipp_job(const char *format, int colour, int sides);
int ipp_early(void);                            /* the printer says something before it has everything. 1: it wants no more */
int ipp_close(int r);                           /* the end of the job (r -1: it was not all sent), as ipp_ask */

/* sheet.c */
#define SHEET_MAXW 10200                        /* 8.5 inches at 1200 dpi */
typedef struct {
    int dpi, W, H, bpp;                         /* sheet_size's: the printer's dots, the sheet's size in them, bytes a dot: 1 grey
                                                   (0 black), 3 colour */
    int picture_dpi, pw, ph;                    /* a picture's dots, which dpi is a multiple of, and how many: it is centred */
    int tw;                                     /* how wide a row of text is, at 360 dpi */
    int hard;                                   /* text has no greys */
    int mirror;                                 /* this page's rows go from right to left */
    int (*send)(const uint8_t *row, int white, int n);          /* the next n rows, all the same (white: with nothing on them) */
} sheet_type;
extern sheet_type sheet;
extern const int paper_size[PAPERS][2];         /* in 1/100 mm */
void sheet_size(int dpi, int bytes);
void sheet_start(int picture);
int sheet_row(const uint8_t *rgb);              /* a printer_type's row() */
int sheet_end(void);                            /* what is left of the sheet, white */

/* pcl.c */
void pcl_dpi(int dpi);                          /* 600 or 300, before a job */

/* airprint.c */
int airprint_choose(int pictures);
const char *airprint_format(int *dpi);          /* what was chosen */

/* text.c */
int text_char(int c);                           /* a character as the font has it: itself, or the nearest */
int text_kind(FILE *f);                         /* 0 text in Latin-1 (or ASCII), 1 text in UTF-8, -1 not text */
int text_pages(FILE *f, int utf8, const printer_type *p);
void text_start(FILE *f, int utf8, const printer_type *p);
int text_page(const printer_type *p, const uint8_t *heading, int turned);   /* turned: upside down, its last row first */

/* picture.c */
typedef struct {
    int turn;                                   /* -l: turned a quarter, so that a wide picture fills a tall page */
    int width;                                  /* -w: mm across the page, or 0: as big as fits */
    int upside_down;                            /* (the page is: the back of a sheet, for a type that wants it so) */
} picture_options;
int picture_kind(FILE *f);                      /* 0 not a picture this program knows; else its kind */
int picture_open(FILE *f, const char *name, int kind, const picture_options *o, const printer_type *p, int tell);
                                                /* 0, or 1 with the reason printed. tell: its sizes printed */
int picture_page(const printer_type *p);        /* the page's rows. 0, 1 if the file is damaged (the page goes on white),
                                                   or -1 */
void picture_close(void);
#endif
