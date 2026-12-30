/* printer.c: printer.app, which prints text files, .BAS listings and pictures (JPEG, PNG and BMP) on a printer on the network.
   MIT License, as cmm2img.h.

       RUN "printer.app", "listing.bas"
       RUN "printer.app", "photo.jpg"

   Both firmwares run it as well, for a program's OPEN "LPT1:options" (the Colour Maximite 2's Src/Lpt.c, the PicoMite's misc/Lpt.c),
   with -q, -t and the BASIC program's name, then the options, then the file.

   This is the command line, the printer's address, and the job from its first page to its last: printer.h says what is in the
   other files. */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cmm2.h"
#include "printer.h"

#define COLS      TEXT_COLS

static const printer_type *type = &escpr;       /* the job's */
int paper = A4;                                 /* -s */
enum {ESCPR, ESCP2, PCL, PCL300};               /* -p: ESCP2 is an Epson that turns the paper over for ESC/P2, not for ESC/P-R */
static const char *const kinds[] = {"escpr", "escp2", "pcl", "pcl300"};
static int its_kind;

/* how the job is going, which -q leaves out: what goes wrong is printed by error(), and always is */
static int quiet;
static void say(const char *fmt, ...) {
    va_list ap;
    if(quiet) return;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

/* ---- printer.cfg, kept beside the program: the printer's address, then a line for each word that -p and -s set ---- */

static char address[128];

static const char *cfg_name(const char *app) {
    static char name[300];
    int n = 0, i;
    for(i = 0; app[i]; i++)
        if(app[i] == '/' || app[i] == '\\' || app[i] == ':') n = i + 1;
    snprintf(name, sizeof(name), "%.*sprinter.cfg", n, app);
    return name;
}

/* -p's word: 0, or -1 if it is not one */
static int kind(const char *w) {
    int i;
    for(i = 0; i < 4; i++)
        if(!strcasecmp(w, kinds[i])) {
            its_kind = i;
            return 0;
        }
    return -1;
}

static int size(const char *w) {
    paper = strcasecmp(w, "letter") ? A4 : LETTER;
    return paper == LETTER || !strcasecmp(w, "a4") ? 0 : -1;
}

static void cfg_read(const char *app) {
    FILE *f = fopen(cfg_name(app), "r");
    char w[16];
    if(f == NULL) return;
    if(fgets(address, sizeof(address), f) == NULL) address[0] = 0;
    address[strcspn(address, " \r\n")] = 0;
    while(fgets(w, sizeof(w), f)) {
        w[strcspn(w, " \r\n")] = 0;
        if(kind(w)) size(w);
    }
    fclose(f);
}

static int cfg_write(const char *app) {
    FILE *f = fopen(cfg_name(app), "w");
    int r;
    if(f == NULL) return error("%s cannot be written", cfg_name(app));
    r = fprintf(f, "%s\n%s%s%s", address, its_kind ? kinds[its_kind] : "", its_kind ? "\n" : "", paper == LETTER ? "letter\n" : "") > 0;
    if(fclose(f)) r = 0;
    if(!r) return error("%s cannot be written", cfg_name(app));
    say("Kept in %s: the printer is at %s%s%s, with %s paper\n", cfg_name(app), address, its_kind ? ", -p " : "", its_kind ? kinds[its_kind] : "",
        paper == LETTER ? "letter" : "A4");
    return 0;
}

/* ---- the program ---- */

static void usage(void) {
    printf("printer.app 1.11: prints text, .BAS listings and pictures (JPG, PNG, BMP)\n"
           "  printer [options] files...\n"
           "  -a ADDRESS  the printer's address or name, kept for the next time\n"
           "              (ipp:ADDRESS for one that has AirPrint; lpr:ADDRESS or\n"
           "              lpr:ADDRESS/QUEUE for one that takes LPR)\n"
           "  -s SIZE     the paper: a4, or letter. Kept too\n"
           "  -d          on both sides of the paper, turned over like a book\n"
           "  -ds         on both sides, turned over at the short edge like a notepad\n"
           "  -p pcl      a laser printer that takes PCL (pcl300: an old one). Kept too\n"
           "  -p escp2    an Epson that needs ESC/P2 to turn the paper over: -d and -ds send\n"
           "              that, and take only text\n"
           "  -p escpr    any other Epson, as at first\n"
           "  -w MM       pictures this wide across the page (else as big as fits)\n"
           "  -l          pictures turned sideways, so that a wide one fills the page\n"
           "  -b          pictures in black ink only\n"
           "  -o FILE     the job written to FILE, not sent to the printer\n"
           "  -t TITLE    the files are text, whatever is in them, and TITLE heads each page\n"
           "  -q          quiet: a message only if something is wrong\n"
           "  -h          this help\n"
           "Text has 80 columns, and 62 lines a page (letter: 58). Ctrl-C stops.\n");
}

static const char *base(const char *path) {
    const char *p = path, *b = path;
    for(; *p; p++)
        if(*p == '/' || *p == '\\' || *p == ':') b = p + 1;
    return b;
}

static const char *title;                       /* -t's, or NULL: the file's own name */

/* a second -t is from OPEN "LPT1:-t My results", after the firmware's own: its title is all the words from word[i] up to the
   next option or word[end], as only the file comes after them. The index of its last word */
static int long_title(char **word, int i, int end) {
    static char all[COLS + 1];
    size_t k = 0;
    for(;; i++) {
        const char *next = i + 1 < end ? word[i + 1] : NULL;
        if(k < sizeof(all)) k += snprintf(all + k, sizeof(all) - k, "%s%s", k ? " " : "", word[i]);
        if(next == NULL || (next[0] == '-' && (next[1] | 32) >= 'a' && (next[1] | 32) <= 'z')) break;
    }
    title = all;
    return i;
}

static void make_heading(uint8_t *h, const char *path, const int t[6], int n, int of) {
    static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char s[COLS + 1];
    const char *name = title ? title : base(path);
    int k, i;
    memset(h, ' ', COLS);
    k = (int)strlen(name);
    if(k > 38) k = 38;
    for(i = 0; i < k; i++) h[i] = text_char((uint8_t)name[i]);
    if(t[0] >= 2025 && t[1] >= 1 && t[1] <= 12) {
        k = snprintf(s, sizeof(s), "%d %.3s %d  %02d:%02d", t[2], mon + (t[1] - 1) * 3, t[0], t[3], t[4]);
        memcpy(h + 40, s, k);
    }
    k = snprintf(s, sizeof(s), "Page %d of %d", n, of);
    memcpy(h + COLS - k, s, k);
}

#define MAXFILES 32

typedef struct {
    const char *name;
    int picture;                                /* its kind, or 0: text */
    int utf8, pages;
} item;

/* every file looked at before any is printed: 0, or an exit code */
static int look(item *it, const picture_options *o) {
    FILE *f = fopen(it->name, "rb");
    int r = 0;
    if(f == NULL) return error("%s: not found", it->name);
    if(title == NULL && (it->picture = picture_kind(f)) != 0) {
        it->pages = 1;
        r = picture_open(f, it->name, it->picture, o, type, !quiet);
        picture_close();
    } else if((it->utf8 = text_kind(f)) < 0 && title == NULL) r = error("%s is not text, JPG, PNG or BMP", it->name);
    else if((it->pages = text_pages(f, it->utf8 > 0, type)) == 0) say("%s is empty: nothing to print\n", it->name);
    fclose(f);
    return stopped ? 130 : r;
}

/* the job's next page is the back of a sheet that the printer wants upside down */
static int sides, side;                         /* how it is printed; the pages so far */
static int turned(void) {
    return (side & 1) && (type->turned & sides);
}

/* a file's pages sent, after: the pages of the files that follow; tell: each is named as it goes. 0, 1 if something was wrong with it, or -1 if nothing more can be sent */
static int print_file(const item *it, const picture_options *options, const int t[6], int after, int tell) {
    uint8_t heading[COLS];
    picture_options o = *options;
    FILE *f = fopen(it->name, "rb");
    int n, r = 0;
    if(f == NULL) return error("%s: not found", it->name);
    o.upside_down = turned();
    if(it->picture) r = picture_open(f, it->name, it->picture, &o, type, 0);
    else text_start(f, it->utf8 > 0, type);
    for(n = 1; n <= it->pages && !stopped && r == 0; n++) {
        if(tell) say("%s: page %d of %d\n", base(it->name), n, it->pages);
        r = type->start_page(after + it->pages - n, it->picture != 0);
        if(r == 0 && it->picture) r = picture_page(type);
        else if(r == 0) {
            make_heading(heading, it->name, t, n, it->pages);
            r = text_page(type, heading, turned());
        }
        side++;
        if(r >= 0 && type->end_page(after + it->pages > n && !stopped)) r = -1;
    }
    if(it->picture) picture_close();
    fclose(f);
    return r;
}

/* the whole job, total pages. 0, 1 if something was wrong with a file, or -1 if it could not all be sent */
static int job(const item *it, int n, int total, const picture_options *o, const int t[6], int colour, int tell) {
    int i, r = 0, k = type->start_job(colour, sides, t);
    side = 0;
    for(i = 0; i < n && k >= 0 && !stopped; i++) {
        if(it[i].pages == 0) continue;
        total -= it[i].pages;
        if((k = print_file(&it[i], o, t, total, tell)) != 0) r = 1;
    }
    return k < 0 || type->end_job() || flush() ? -1 : r;
}

static int print(item *it, int n, const char *address, const char *outname, const picture_options *o, int black) {
    int i, r = 0, total = 0, colour = 0, pictures = 0, t[6] = {0};
    uint32_t size = 0;
    const int ipp = ipp_address(address) > 0;
    if(ipp) {                                   /* (a page's size and dots are as the printer says) */
        const char *format;
        int dpi;
        for(i = 0; i < n && title == NULL; i++) {
            FILE *f = fopen(it[i].name, "rb");
            if(f == NULL) return error("%s: not found", it[i].name);
            if(picture_kind(f)) pictures = 1;
            fclose(f);
        }
        if(ipp_ask() || airprint_choose(pictures)) return stopped ? 130 : 1;
        type = &airprint;
        format = airprint_format(&dpi);
        say("%s: %s at %d dpi%s%s\n", its.model[0] ? its.model : "AirPrint", format, dpi, its.says[0] ? ". It says: " : "",
            its.says);
    }
    if(!ipp && its_kind >= PCL) {
        type = &pcl;
        pcl_dpi(its_kind == PCL ? 600 : 300);
    }
    for(i = 0; i < n; i++) {
        if((r = look(&it[i], o)) != 0) return r;
        total += it[i].pages;
        if(it[i].picture) pictures = 1;
    }
    if(total == 0) return 0;
    colour = pictures && !black;
    cmm2->datetime(t);
    if(t[0] < 2025) t[0] = 0;                   /* (the clock has not been set: a PicoMite starts in 2024) */
    if(total == 1) sides = ONE_SIDE;
    if(sides && ipp && !(its.sides & sides)) return error("this printer does not print on both sides: leave out %s", sides == LONG_EDGE ? "-d" : "-ds");
    if(sides && its_kind == ESCP2 && !ipp) {
        if(pictures) return error("this printer takes only text on both sides (-p escp2): print pictures without -d");
        type = &escp2;
    }
    if(outname == NULL && out_is_lpr(address) > 0) {
        say("Measuring the job, as LPR needs its size first\n");
        count_start();
        job(it, n, total, o, t, colour, 0);
        size = count_end();
    }
    if(!stopped) {
        r = ipp && !outname ? ipp_open() : out_open(outname, address, type->port, size);
        if(r == 0) {
            say("%d page%s%s%s to %s\n", total, total == 1 ? "" : "s", paper == LETTER ? " of letter paper" : "",
                sides ? " on both sides" : "", outname ? outname : address);
            r = job(it, n, total, o, t, colour, 1);
            if(ipp && !outname && ipp_close(r)) r = 1;
        }
        if(out_close()) r = 1;
        r = r != 0;
    }
    if(stopped) {
        say("Stopped\n");
        return 130;
    }
    if(r == 0) say("%s: %lu KB\n", outname ? "Written" : "Sent", (unsigned long)((sent + 1023) / 1024));
    return r;
}

int main(int argc, char **argv) {
    static char *word[MAXFILES + 12];
    static item items[MAXFILES];
    const char *app = argc > 0 ? argv[0] : "", *outname = NULL;
    picture_options o = {0, 0, 0};
    int n = 0, i, given = 0, nfiles = 0, black = 0;
    /* the words after the program's name. On the CMM2 what is in quotes is one word, so one that starts with '-' and has
       spaces in it is options, and is taken apart here (as the PicoMite's RUN does) */
    for(i = 1; i < argc; i++) {
        char *p = argv[i];
        if(n == MAXFILES + 12) return error("too many files");
        if(argc == 2 && p[0] == '-' && strchr(p, ' ')) {
            for(p = strtok(p, " "); p && n < MAXFILES + 12; p = strtok(NULL, " ")) word[n++] = p;
        } else word[n++] = p;
    }
    cfg_read(app);
    for(i = 0; i < n; i++) {
        const char *w = word[i], *next = i + 1 < n ? word[i + 1] : NULL;
        if(w[0] != '-') {
            if(nfiles == MAXFILES) return error("too many files");
            items[nfiles++].name = w;
        } else if(!strcasecmp(w, "-a") && next) {
            if(strlen(next) >= sizeof(address)) return error("%s: too long", next);
            if(out_is_lpr(next) < 0 || ipp_address(next) < 0) return error("-a %s: the printer's address goes after that", next);
            strcpy(address, next);
            given = 1;
            i++;
        } else if(!strcasecmp(w, "-p") && next) {
            if(kind(next)) return error("-p %s: that is escpr, escp2, pcl or pcl300", next);
            given = 1;
            i++;
        } else if(!strcasecmp(w, "-s") && next) {
            if(size(next)) return error("-s %s: that is a4 or letter", next);
            given = 1;
            i++;
        } else if(!strcasecmp(w, "-w") && next) {
            if((o.width = atoi(next)) < 5) return error("-w %s: give the width in mm, 5 or more", next);
            i++;
        } else if(!strcasecmp(w, "-o") && next) {
            outname = next;
            i++;
        } else if(!strcasecmp(w, "-t") && next) {
            const int end = nfiles ? n : n - 1;
            i++;
            if(title == NULL) title = next;
            else if(i >= end) return error("-t: the title goes after that");
            else i = long_title(word, i, end);
        } else if(!strcasecmp(w, "-l")) o.turn = 1;
        else if(!strcasecmp(w, "-b")) black = 1;
        else if(!strcasecmp(w, "-d")) sides = LONG_EDGE;
        else if(!strcasecmp(w, "-ds")) sides = SHORT_EDGE;
        else if(!strcasecmp(w, "-q")) quiet = 1;
        else {
            usage();
            return strcasecmp(w, "-h") ? 1 : 0;
        }
    }
    if(given && address[0] && cfg_write(app)) return 1;
    if(nfiles == 0 && !given) {
        usage();
        return 1;
    }
    if(!address[0] && !outname) return error("which printer? Give its address once:  -a 192.168.1.20");
    if(nfiles == 0) return 0;
    return print(items, nfiles, address, outname, &o, black);
}
