/* atom_app.c: the Acorn Atom on the Colour Maximite 2 and the PicoMite, by the loader's services (Peter, 16 Dec 2026). Atomulator's sources, as
   patches/ makes them, are the machine: the 6502, the 8255, the 6522, the 6847's lines, the 8271 and its discs, the cassette, the RAM/ROM board and
   the AtoMMC. This file is what Allegro, OpenAL and Atomulator's windows are on a PC: the picture, the sound, the keyboard, the joystick, the menu
   and main. It is the same file in both repositories; PICOMITE (make.py's) is the PicoMite's display.

   - The picture: 256 x 192 in the middle of 320 x 240, drawn a line at a time as the 6502 comes to each, in the palette's 0-8. On the CMM2 that is
     MODE 7,8, a finished field going to the page by the DMA2D at the start of the display's blanking. On the PicoMite it is MODE 5 (320 x 240 or
     more: 320 x 320 on a PicoCalc), drawn in the page itself.
   - The sound: the loudspeaker's level, averaged over each of the Atom's half lines, 31,400 samples a second, through a ring to the firmware's
     sound stream at its rate, by a phase step trimmed to hold the ring's level.
   - The pace: the Atom's 59.92 fields a second (262 lines) by the clock. While a tape is read, as fast as it goes.
   - The keyboard: the USB keyboard's raw reports. What is printed on a key is what the Atom types, in any keyboard layout, or (Keys: by place, or
     -place) each key is the Atom's key in the same place. REPT is Alt or Tab, COPY is End or Insert, LOCK is Caps Lock, BREAK is F11 or Pause.
     Ctrl+Alt+End leaves.
   - The serial console types too: each character by the Atom's keys, small letters as capitals; Ctrl-] leaves, Ctrl-_ is BREAK, Ctrl-^ opens the
     menu, Ctrl-\ prints the text on the screen, Ctrl-T saves the screen as atomNN.png.
   - The menu (F12 or Alt+M): a tape or disc to run, the tape, the drives, the machine and the settings, in the 6847's own letters.

   The machines, by the ROMs in the folder: the AtoMMC's (ramrom.rom, the RAM/ROM board's, with its DISKROM link made: files are in mmc/), the one
   for tapes and discs (the same board without it, and dosrom.rom for the discs; or akernel.rom, abasic.rom, afloat.rom), and the board's BBC BASIC.

   The words after RUN's comma: a file to run (a tape or a disc), -disc or -bbc (the machine), -real (tapes at the Atom's speed), -place (the keys by
   place), -mono (no colour board), -pad keys (a gamepad as the keyboard's joystick, not the AtoMMC's), -nosound, -log (Atomulator's log on the
   console), and -stats, which prints the fields a second, the time to spare, the sound ring and the stack every 5 s.

   GPL-2.0, as Atomulator. The sound's ring, the keys' reports, the menu and the console follow apps/electron's. */
#include <sys/types.h>                          /* (first: newlib's dirent.h needs its ssize_t) */
#include <sys/stat.h>
#include <ctype.h>
#include <dirent.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "cmm2.h"
#include "allegro.h"
#include "zlib.h"
#include "atom.h"
#include "atommc.h"
#include "roms.h"
#include "atom_app.h"

static bool has_arg(const char *a) {
    for(int i = 1; i < cmm2_start->argc; i++) if(strcmp(cmm2_start->argv[i], a) == 0) return true;
    return false;
}

static int stats;
static uint32_t stat_fields, stat_drawn;
static uint64_t stat_idle, stat_from;
static volatile bool menu_open;                 /* (the menu, below: the Atom stopped, and silent) */

/* ---- what Atomulator's atom.c, config.c and the rest kept ---- */
extern uint8_t *ram, *rom;                      /* 6502.c's */
extern int tapeon;
extern uint32_t totcyc;
extern int hightone, bytevalid, bitvalid;       /* 8255.c's */
extern int textcol[4], semigrcol[8], grcol[4];  /* video.c's */
extern gzFile uef;                              /* uef.c's */
extern FILE *ssdf[2];                           /* ssd.c's */
char exedir[MAXPATH + 1];
int ramrom_enable = 1, main_ramflag = 5, vid_ramflag = 7, vid_top;
int fdc1770, GD_bank;
int fasttape = 1, joyst, snow, sndatomsid, spon = 1, tpon, colourboard = 1;
int defaultwriteprot;
static bool logging;

void rpclog(char *format, ...) {
    if(!logging) return;
    va_list ap;
    va_start(ap, format);
    vprintf(format, ap);
    va_end(ap);
}
static bool debugging;                          /* (-debug: its debugger's log too) */
void debuglog(char *format, ...) {
    if(!debugging) return;
    va_list ap;
    va_start(ap, format);
    vprintf(format, ap);
    va_end(ap);
}
void prtbuf(char *format, ...) { (void)format; }   /* (the printer) */
void setejecttext(int drive, char *fn) { (void)drive; (void)fn; }
void ddnoise_seek(int len) { (void)len; fdctime = 200; }   /* (ddnoise.c timed the seeks, by its sounds: this is its time without them) */
uint8_t sid_read(uint16_t addr) { (void)addr; return 0xFF; }
void sid_write(uint16_t addr, uint8_t val) { (void)addr; (void)val; }

char *get_extension(const char *name) {
    const char *dot = NULL, *p = name;
    for(; *p; p++) { if(*p == '.') dot = p + 1; else if(*p == '/' || *p == '\\' || *p == ':') dot = NULL; }
    return (char *)(dot ? dot : p);
}

/* newlib has none: the name with its . and .. and doubled slashes out; an A: or a first / stays */
char *realpath(const char *restrict path, char *restrict out) {
    char *seg[48];
    size_t n = strlen(path);
    int ns = 0;
    char *copy = malloc(n + 1), *o = out, *p;
    if(copy == NULL) return NULL;
    memcpy(copy, path, n + 1);
    p = copy;
    if(n >= 2 && p[1] == ':') { *o++ = p[0]; *o++ = ':'; p += 2; }
    if(*p == '/' || *p == '\\') *o++ = '/';
    for(char *t = strtok(p, "/\\"); t; t = strtok(NULL, "/\\")) {
        if(strcmp(t, ".") == 0) continue;
        if(strcmp(t, "..") == 0) { if(ns) ns--; continue; }
        if(ns < 48) seg[ns++] = t;
    }
    for(int i = 0; i < ns; i++) {
        size_t l = strlen(seg[i]);
        if(i) *o++ = '/';
        memcpy(o, seg[i], l);
        o += l;
    }
    *o = 0;
    free(copy);
    return out;
}

/* ---- the picture ----
   The view is 320 x 240, and the Atom's 256 x 192 is in its middle */
#define VIEW_W 320
#define VIEW_H 240
#define PIC_W 256
#define PIC_H 192
#define PIC_X ((VIEW_W - PIC_W) / 2)
#define PIC_Y ((VIEW_H - PIC_H) / 2)
#define MENU_COLOURS 9                          /* the palette's, after the Atom's nine */
#define COLOURS 13
static const uint8_t rgb_colour[COLOURS * 3] = {    /* (Atomulator's atompal, and the menu's) */
    0, 0, 0,  0, 255, 0,  255, 255, 0,  0, 0, 255,  255, 0, 0,  255, 255, 255,  0, 255, 255,  255, 0, 255,  255, 130, 0,
    0, 0, 96,  235, 235, 235,  0, 120, 0,  150, 150, 170 };
static const uint8_t rgb_mono[COLOURS * 3] = {      /* (its monopal, but for black) */
    0, 0, 0,  222, 222, 222,  255, 255, 255,  130, 130, 130,  130, 130, 130,  255, 255, 255,  222, 222, 222,  222, 222, 222,  222, 222, 222,
    0, 0, 96,  235, 235, 235,  0, 120, 0,  150, 150, 170 };
static const uint8_t *rgb = rgb_colour;
static uint8_t byte_of[COLOURS];                /* each colour's byte in the picture */
int atom_drawing = 1;
static cmm2_video video;

#ifdef PICOMITE
static uint8_t *view_at;                        /* the view's first byte in the page */
static uint8_t *view_row(int y) { return view_at + y * video.pitch; }
static const uint8_t *shown_row(int y) { return view_row(y); }
static void field_show(bool fast) { (void)fast; }

static int display_setup(void) {
    if(cmm2->video_mode(5, 8, &video) < 0 || video.width < VIEW_W || video.height < VIEW_H) return -1;
    view_at = video.fb + (video.height - VIEW_H) / 2 * video.pitch + ((video.width - VIEW_W) / 2 & ~3);
    return 0;
}
static void view_clear(void) { memset(video.fb, byte_of[0], (size_t)video.height * video.pitch); }
#else
#define NPIC 3
static uint8_t pic[NPIC][VIEW_H][VIEW_W] __attribute__((aligned(32)));   /* the fields: one being made, one waiting, one shown */
static int pic_n, pic_last;                     /* the one being made, and the one finished last */
static const uint8_t *volatile ready;           /* a finished one not yet on the page */
static uint8_t *view_row(int y) { return pic[pic_n][y]; }
static const uint8_t *shown_row(int y) { return video.fb + y * video.pitch; }   /* (from the display's page itself) */

/* in PendSV, at the start of each frame's blanking: a finished field to the page */
static void frame(void) {
    const uint8_t *s = ready;
    if(s == NULL) return;
    ready = NULL;
    cmm2->dma2d_copy(s, VIEW_W, video.fb, video.pitch, VIEW_W, VIEW_H);
    if(video.copies == 2) cmm2->dma2d_copy(s, VIEW_W, video.fb + video.width, video.pitch, VIEW_W, VIEW_H);
}

/* the field made goes to the page at the next blanking, once the one before it has been taken. fast (a tape read fast): not shown if the one before
   has not been taken */
static void field_show(bool fast) {
    uint64_t t0 = cmm2->micros(), t = t0;
    if(fast && ready) return;
    while(ready && (t = cmm2->micros()) - t0 < 50000) { }
    stat_idle += t - t0;
    pic_last = pic_n;
    ready = pic[pic_n][0];
    pic_n = (pic_n + 1) % NPIC;
}

static int display_setup(void) {
    if(cmm2->video_mode(7, 8, &video) < 0 || video.width != VIEW_W || video.height != VIEW_H) return -1;
    cmm2->frame_hook(frame);
    return 0;
}
/* the three pictures black: the border, which the lines do not draw (menu_close's: once the menu's last picture has gone to the page) */
static void view_clear(void) {
    uint64_t t0 = cmm2->micros();
    while(ready && cmm2->micros() - t0 < 50000) { }
    cmm2->delay_us(5000);
    memset(pic, 0, sizeof(pic));
}
#endif

/* the colours, and video.c's tables of them: the palette's numbers, or on a display with none (rgb332) its bytes */
static void colours_set(void) {
    static const uint8_t text[4] = { 0, 1, 0, 8 }, graphic[4] = { 0, 1, 0, 5 };
    bool map = cmm2->video_palette(0, COLOURS, rgb) == 0;
    for(int i = 0; i < COLOURS; i++) {
        const uint8_t *c = rgb + 3 * i;
        byte_of[i] = map ? (uint8_t)i : (uint8_t)((c[0] & 0xE0) | (c[1] >> 5) << 2 | c[2] >> 6);
    }
    for(int i = 0; i < 4; i++) { textcol[i] = byte_of[text[i]]; grcol[i] = byte_of[graphic[i]]; }
    for(int i = 0; i < 8; i++) semigrcol[i] = byte_of[i + 1];
}

uint8_t *atom_line(int line) { return view_row(PIC_Y + line) + PIC_X; }

/* ---- the sound ---- */
#define FIELD_LINES 262
#define FIELD_US 16688                          /* 262 lines of 63.695 us */
#define AUDIO_HZ (FIELD_LINES * 2 * 1000000 / FIELD_US)
#define RING 8192                               /* a power of 2 */
#define RING_LEVEL 2400                         /* samples: ~76 ms: a stream buffer and more than two fields */
static int16_t ring[RING];
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_phase, ring_step, underruns;
static int audio_on;
static bool sound_kept = true;                  /* (a tape read fast is not heard) */

/* in the firmware's interrupt: no services. The step is trimmed, by up to 1%, to hold the ring at RING_LEVEL */
static void fill(int16_t *buf, uint32_t frames) {
    static bool playing;
    static int16_t v;
    static int32_t smooth = RING_LEVEL << 4;
    uint32_t out = ring_out, in = ring_in, ph = ring_phase, level = in - out;
    if(menu_open) {                             /* (stopped: its last level, held) */
        playing = false;
        while(frames--) { *buf++ = v; *buf++ = v; }
        return;
    }
    smooth += (int32_t)level - (smooth >> 4);
    int32_t err = (smooth >> 4) - RING_LEVEL;
    if(err > RING_LEVEL) err = RING_LEVEL;
    if(err < -RING_LEVEL) err = -RING_LEVEL;
    uint32_t step = ring_step + (int32_t)(((int64_t)ring_step * err) / (RING_LEVEL * 100));
    if(!playing && level >= RING_LEVEL) playing = true;
    while(frames--) {
        if(playing) {
            if((int32_t)(in - out) < 2) { playing = false; underruns++; }   /* (empty: waits for RING_LEVEL again) */
            else {
                int32_t a = ring[out & (RING - 1)], b = ring[(out + 1) & (RING - 1)];
                v = (int16_t)(a + ((b - a) * (int32_t)(ph >> 1) >> 15));
                ph += step;
                out += ph >> 16;
                ph &= 0xFFFF;
            }
        }
        *buf++ = v;
        *buf++ = v;
    }
    ring_out = out;
    ring_phase = ph;
}

static void sound_start(void) {
    int r = has_arg("-nosound") ? -1 : cmm2->audio_start(fill);
    if(r <= 0) {
        audio_on = -1;
        printf("atom: no sound (the firmware's stream could not start: %d%s)\n", r, r == -3 ? ", no room in the memory" : "");
    } else {
        audio_on = 1;
        ring_step = (uint32_t)((uint64_t)AUDIO_HZ * 65536 / (uint32_t)r);
    }
}

/* the loudspeaker: how long it has been high since the last sample, in the 6502's cycles */
static int speaker_on;
static uint32_t speaker_since, speaker_high, sample_at;
static void speaker_to(void) {
    if(speaker_on) speaker_high += totcyc - speaker_since;
    speaker_since = totcyc;
}
void atom_speaker(int on) { speaker_to(); speaker_on = on; }

/* exec6502 calls it every half line: a sample, the loudspeaker's mean level since the last, its constant part taken out */
void pollsound(void) {
    static int32_t last, flat;                  /* (flat: in 1/256) */
    uint32_t span = totcyc - sample_at;
    speaker_to();
    int32_t v = span ? (int32_t)(speaker_high * 16000u / span) : last;
    sample_at = totcyc;
    speaker_high = 0;
    flat += (v - last) * 256 - (flat >> 8);
    last = v;
    if(audio_on <= 0 || !sound_kept) return;
    uint32_t in = ring_in;
    if(in - ring_out < RING - 1) {
        int32_t s = flat >> 8;
        ring[in & (RING - 1)] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
        ring_in = in + 1;
    }
}

/* ---- the machine: its ROMs, and what is in it ---- */
static char home[200];                          /* the program's own folder, "" or with its slash: where its ROMs, tapes and discs are */
enum { M_MMC, M_DISC, M_BBC, M_N };
static int machine;
static bool have_ramrom, have_dosrom, have_own;   /* the ROMs found: the board's, AtomDOS, the kernel and BASIC by themselves */
static bool by_place, pad_keys;                 /* the settings */
static char tape_name[64], disc_name[2][64];
/* what is done once the Atom has started, START_FIELDS after it was switched on: type_text typed. It runs as fast as it can until then */
#define START_FIELDS 60
static int start_wait, break_fields;
static char type_text[64];
static int load_then_run;                       /* a BASIC program's tape: 1, to be read; 2, being read; 3 and on, the fields since: then RUN typed */
static void typed_drop(void);
static void console_type(const char *s);

static const char *base_name(const char *p) {
    const char *s = p;
    for(; *p; p++) if(*p == '/' || *p == '\\' || *p == ':') s = p + 1;
    return s;
}

static void in_home(char *path, size_t n, const char *name) { snprintf(path, n, "%s%s", home, name); }

/* a ROM of size bytes to rom + offset, from roms/ in the program's folder, or the folder itself */
static bool rom_get(const char *name, uint32_t offset, uint32_t size) {
    for(int k = 0; k < 2; k++) {
        char path[300], in[64];
        snprintf(in, sizeof(in), "%s%s", k ? "" : "roms/", name);
        in_home(path, sizeof(path), in);
        FILE *f = fopen(path, "rb");
        if(f == NULL) continue;
        bool ok = fread(rom + offset, 1, size, f) == size && fgetc(f) == EOF;
        fclose(f);
        if(ok) return true;
        printf("atom: %s is not %lu bytes long\n", path, (unsigned long)size);
    }
    return false;
}

static bool roms_load(void) {
    memset(rom, 0xFF, ROM_MEM_SIZE + RAM_ROM_SIZE + ROM_SIZE_GDOS2015);
    have_ramrom = rom_get("ramrom.rom", ROM_OFS_RAMROM, RAM_ROM_SIZE);
    have_dosrom = rom_get("dosrom.rom", ROM_OFS_DOSROM, ROM_SIZE_ATOM);
    have_own = rom_get("akernel.rom", ROM_OFS_AKERNEL, ROM_SIZE_ATOM) && rom_get("abasic.rom", ROM_OFS_ABASIC, ROM_SIZE_ATOM);
    if(have_own) rom_get("afloat.rom", ROM_OFS_AFLOAT, ROM_SIZE_ATOM);
    if(have_own && !rom_get("utility.rom", ROM_OFS_UTILITY, ROM_SIZE_ATOM)) rom_get("axr1.rom", ROM_OFS_UTILITY, ROM_SIZE_ATOM);
    return have_ramrom || have_own;
}

static bool machine_there(int m) { return m == M_DISC ? have_ramrom || have_own : have_ramrom; }

/* BREAK, and the last of switching on */
static void machine_reset(void) {
    resetvia();
    InitMMC();
    reset8271();
    gfxmode = 0;
    tapeon = 0;
    reset6502();
}

/* the Atom off and on, as the machine it is */
static void power(void) {
    typed_drop();
    type_text[0] = 0;
    start_wait = break_fields = load_then_run = 0;
    ramrom_enable = have_ramrom && !(machine == M_DISC && have_own);
    RR_jumpers = machine == M_MMC ? RAMROM_FLAG_DISKROM : machine == M_BBC ? RAMROM_FLAG_DISKROM | RAMROM_FLAG_BBCMODE : 0;
    RR_enables = 0;
    main_ramflag = have_dosrom ? 4 : 5;         /* (without the board: all the RAM, but at #0A00 the 8271) */
    SET_VID_TOP();
    memset(ram, 0, 0x10000);
    uint32_t t = (uint32_t)cmm2->micros() * 2654435761u | 1;
    memcpy(ram + 8, &t, 4);                     /* (RND's seed, never 0) */
    css = 0;
    machine_reset();
}

/* ---- tapes ---- */
static struct { char name[16]; unsigned run; } first_file;   /* the first file on the tape in the recorder */

/* uef.c and csw.c, for each file as a tape is put in: its name in 13 characters, then " Size %04X Load %04X Run %04X" */
void cataddname(char *s) {
    if(logging) printf("atom: %s\n", s);
    if(first_file.name[0]) return;
    char *run = strstr(s, " Run ");
    int n = 13;
    memcpy(first_file.name, s, 13);
    while(n > 0 && first_file.name[n - 1] == ' ') n--;
    first_file.name[n] = 0;
    first_file.run = run ? (unsigned)strtoul(run + 5, NULL, 16) : 0;
}

static bool has_ext(const char *path, const char *exts) {    /* exts " ssd dsd " */
    const char *dot = strrchr(base_name(path), '.');
    char e[8];
    if(dot == NULL || dot[1] == 0 || strlen(dot) > 5) return false;
    snprintf(e, sizeof(e), " %s ", dot + 1);
    for(char *p = e; *p; p++) *p = (char)tolower((unsigned char)*p);
    return strstr(exts, e) != NULL;
}

static bool tape_there(void) { return tape_name[0] != 0; }

static void tape_rewind(void) {
    if(cswena) cswpoint = 0;
    else if(uef) rewindit();
    hightone = bytevalid = bitvalid = 0;
}

static void tape_out(void) {
    closeuef();
    closecsw();
    hightone = bytevalid = bitvalid = 0;
    tape_name[0] = 0;
    first_file.name[0] = 0;
}

static bool tape_put(const char *path) {
    bool ok = false;
    tape_out();
    if(has_ext(path, " uef ")) {
        char magic[10] = "";
        gzFile g = gzopen(path, "rb");
        if(g) { ok = gzread(g, magic, 10) == 10 && memcmp(magic, "UEF File!", 10) == 0; gzclose(g); }
        if(ok) { openuef((char *)path); ok = uef != NULL; }
    } else if(has_ext(path, " csw ")) { opencsw((char *)path); ok = cswena != 0; }
    if(!ok) return false;
    tape_rewind();
    snprintf(tape_name, sizeof(tape_name), "%.63s", base_name(path));
    return true;
}

static int tape_percent(void) {
    if(cswena) return cswsize > 0 ? (int)((int64_t)cswpoint * 100 / cswsize) : 0;
    return uef && gzlength(uef) ? (int)((int64_t)gztell(uef) * 100 / gzlength(uef)) : 0;
}

/* ---- discs ---- */
static void disc_out(int d) { closedisc(d); disc_name[d][0] = 0; }

static const char *disc_put(int d, const char *path) {
    FILE *f = fopen(path, "rb");
    if(f == NULL) return "IT CANNOT BE OPENED";
    fclose(f);
    disc_out(d);
    loaddisc(d, (char *)path);
    snprintf(disc_name[d], sizeof(disc_name[d]), "%.63s", base_name(path));
    return NULL;
}

/* a file run: a tape's first file loaded and run, or a disc's catalogue shown. NULL, or what is wrong */
static const char *run_file(const char *path) {
    if(!machine_there(M_DISC)) return "IT NEEDS THE ATOM'S ROMS";
    if(has_ext(path, " uef csw ")) {
        if(!tape_put(path)) return "NOT A TAPE THE ATOM CAN READ";
        machine = M_DISC;
        power();
        if(first_file.name[0]) {
            bool basic = first_file.run == 0xC2B2;   /* (BASIC's own address: SAVE's) */
            snprintf(type_text, sizeof(type_text), "%s\"%s\"\r ", basic ? "LOAD" : "*RUN", first_file.name);   /* (the space: for PLAY TAPE) */
            load_then_run = basic;
        }
    } else {
        if(!have_dosrom) return "DISCS NEED DOSROM.ROM";
        const char *e = disc_put(0, path);
        if(e) return e;
        machine = M_DISC;
        power();
        snprintf(type_text, sizeof(type_text), "*DOS\r*CAT\r");
    }
    start_wait = START_FIELDS;
    return NULL;
}

/* what has been written to the discs goes to the card within a second, and as the program ends */
static void media_flush(void) {
    static int fields;
    if(++fields < 60) return;
    fields = 0;
    for(int d = 0; d < 2; d++) if(ssdf[d] && ssd_written[d]) { ssd_written[d] = 0; fflush(ssdf[d]); fsync(fileno(ssdf[d])); }
}

static void at_end(void) {
    for(int d = 0; d < 2; d++) closedisc(d);
    FinalizeMMC();
}

/* ---- the keyboard ----
   Every field the keys held, the console's typing and the gamepad make the Atom's matrix afresh. HOW says what a key does with SHIFT and CTRL:
   as they are, or as its character needs. The rows and bits are Atomulator's table's */
#define AK(row, bit) ((row) * 8 + (bit))
enum { AK_UPDOWN = AK(2, 0), AK_SIDE = AK(3, 0), AK_LOCK = AK(4, 0), AK_CARET = AK(5, 0), AK_RBRACKET = AK(6, 0), AK_BSLASH = AK(7, 0),
       AK_LBRACKET = AK(8, 0), AK_SPACE = AK(9, 0), AK_3 = AK(0, 1), AK_2 = AK(1, 1), AK_1 = AK(2, 1), AK_0 = AK(3, 1), AK_DELETE = AK(4, 1),
       AK_COPY = AK(5, 1), AK_RETURN = AK(6, 1), AK_MINUS = AK(0, 2), AK_COMMA = AK(1, 2), AK_SEMICOLON = AK(2, 2), AK_COLON = AK(3, 2),
       AK_9 = AK(4, 2), AK_8 = AK(5, 2), AK_7 = AK(6, 2), AK_6 = AK(7, 2), AK_5 = AK(8, 2), AK_4 = AK(9, 2), AK_AT = AK(7, 3),
       AK_SLASH = AK(8, 3), AK_STOP = AK(9, 3), AK_ESC = AK(0, 5), REPT_KEY = 0xFD, BREAK_KEY = 0xFE, NO_KEY = 0xFF };
enum { AS_IS, PLAIN, SHIFTED, CTRLED };
typedef struct { uint8_t key, how; } akey;

static uint8_t letter_key(int n) {              /* 0-25: A-G are bit 3 of rows 6-0, H-Q bit 4 of 9-0, R-Z bit 5 of 9-1 */
    return (uint8_t)(n < 7 ? AK(6 - n, 3) : n < 17 ? AK(16 - n, 4) : AK(26 - n, 5));
}
static const uint8_t digit_key[10] = { AK_0, AK_1, AK_2, AK_3, AK_4, AK_5, AK_6, AK_7, AK_8, AK_9 };

/* a character's key; NO_KEY if no key types it */
static akey key_of_char(int c) {
    static const char over[] = "!\"#$%&'()";    /* SHIFT and 1-9 */
    static const struct { char c; uint8_t key, how; } sym[] = {
        { ' ', AK_SPACE, AS_IS }, { '-', AK_MINUS, PLAIN }, { '=', AK_MINUS, SHIFTED }, { ',', AK_COMMA, PLAIN }, { '<', AK_COMMA, SHIFTED },
        { ';', AK_SEMICOLON, PLAIN }, { '+', AK_SEMICOLON, SHIFTED }, { ':', AK_COLON, PLAIN }, { '*', AK_COLON, SHIFTED },
        { '.', AK_STOP, PLAIN }, { '>', AK_STOP, SHIFTED }, { '/', AK_SLASH, PLAIN }, { '?', AK_SLASH, SHIFTED },
        { '@', AK_AT, PLAIN }, { '`', AK_AT, SHIFTED }, { '^', AK_CARET, PLAIN }, { '~', AK_CARET, SHIFTED },
        { '[', AK_LBRACKET, PLAIN }, { '{', AK_LBRACKET, SHIFTED }, { '\\', AK_BSLASH, PLAIN }, { '|', AK_BSLASH, SHIFTED },
        { ']', AK_RBRACKET, PLAIN }, { '}', AK_RBRACKET, SHIFTED } };
    const char *q;
    if(c >= 'a' && c <= 'z') c -= 32;
    if(c >= 'A' && c <= 'Z') return (akey){ letter_key(c - 'A'), PLAIN };
    if(c >= '0' && c <= '9') return (akey){ digit_key[c - '0'], PLAIN };
    if(c > 0 && (q = strchr(over, c)) != NULL) return (akey){ digit_key[q - over + 1], SHIFTED };
    for(unsigned i = 0; i < sizeof(sym) / sizeof(sym[0]); i++) if(sym[i].c == c) return (akey){ sym[i].key, sym[i].how };
    switch(c) {
    case 163: return (akey){ AK_3, SHIFTED };            /* (the pound sign: the Atom's #) */
    case 13: return (akey){ AK_RETURN, PLAIN };
    case 8: case 127: return (akey){ AK_DELETE, PLAIN };
    case 27: return (akey){ AK_ESC, PLAIN };
    case 0x80: return (akey){ AK_UPDOWN, PLAIN };        /* (MMBasic's codes, from a terminal's keys) */
    case 0x81: return (akey){ AK_UPDOWN, SHIFTED };
    case 0x82: return (akey){ AK_SIDE, SHIFTED };
    case 0x83: return (akey){ AK_SIDE, PLAIN };
    case 0x84: case 0x87: return (akey){ AK_COPY, PLAIN };
    }
    if(c >= 1 && c <= 26) return (akey){ letter_key(c - 1), CTRLED };
    return (akey){ NO_KEY, AS_IS };
}

/* a USB key by its place: letters, digits and punctuation where a PC's keyboard has them (Atomulator's: = is @, ' is :), ` the Atom's ^; and the keys
   that are the same either way */
static akey key_of_place(uint8_t h) {
    static const uint8_t from_enter[] = {       /* usages 0x28-0x38 */
        AK_RETURN, AK_ESC, AK_DELETE, REPT_KEY, AK_SPACE, AK_MINUS, AK_AT, AK_LBRACKET, AK_RBRACKET, AK_BSLASH, AK_BSLASH, AK_SEMICOLON, AK_COLON,
        AK_CARET, AK_COMMA, AK_STOP, AK_SLASH };
    if(h >= 0x04 && h <= 0x1D) return (akey){ letter_key(h - 0x04), AS_IS };
    if(h >= 0x1E && h <= 0x27) return (akey){ digit_key[(h - 0x1D) % 10], AS_IS };
    if(h >= 0x28 && h <= 0x38) return (akey){ from_enter[h - 0x28], AS_IS };
    if(h >= 0x59 && h <= 0x62) return (akey){ digit_key[(h - 0x58) % 10], PLAIN };   /* the keypad */
    switch(h) {
    case 0x39: return (akey){ AK_LOCK, AS_IS };          /* Caps Lock */
    case 0x44: case 0x48: return (akey){ BREAK_KEY, AS_IS };   /* F11, Pause */
    case 0x49: case 0x4D: return (akey){ AK_COPY, AS_IS };     /* Insert, End */
    case 0x4C: return (akey){ AK_DELETE, AS_IS };
    case 0x4F: return (akey){ AK_SIDE, PLAIN };
    case 0x50: return (akey){ AK_SIDE, SHIFTED };
    case 0x51: return (akey){ AK_UPDOWN, SHIFTED };
    case 0x52: return (akey){ AK_UPDOWN, PLAIN };
    case 0x54: return (akey){ AK_SLASH, PLAIN };
    case 0x55: return (akey){ AK_COLON, SHIFTED };
    case 0x56: return (akey){ AK_MINUS, PLAIN };
    case 0x57: return (akey){ AK_SEMICOLON, SHIFTED };
    case 0x58: return (akey){ AK_RETURN, AS_IS };
    case 0x63: return (akey){ AK_STOP, PLAIN };
    case 0x64: return (akey){ AK_BSLASH, AS_IS };
    }
    return (akey){ NO_KEY, AS_IS };
}

static bool in_report(const uint8_t *r, uint8_t h) {
    for(int i = 2; i < 8; i++) if(r[i] == h) return true;
    return false;
}

/* the console's characters: each pressed HOLD fields with what it needs, then GAP fields of nothing. OSRDCH (#FE94) waits for every key to be up, then
   six fields, and only then reads the keys */
#define HOLD 7
#define GAP 2
/* after a RETURN, the next waits until the Atom is waiting for a key (the kernel's #FE71-#FE93 at the end of three fields together), as what is typed
   while it runs a command is lost; but not for ever: a program may read the keys itself */
#define PATIENCE 600
static int typed_wait, kernel_waits;
static uint8_t typed_q[4096];
static uint32_t typed_in, typed_out;
static int typed_phase;
static akey typed_now;
static akey late_q[8];                          /* (USB keys let go of before SHIFT or CTRL had been up long enough for them: pressed after all) */
static uint32_t late_in, late_out;

static void typed_char(uint8_t c) { if(typed_in - typed_out < sizeof(typed_q)) typed_q[typed_in++ % sizeof(typed_q)] = c; }
static void console_type(const char *s) { while(*s) typed_char((uint8_t)*s++); }
static void typed_drop(void) { typed_in = typed_out = late_in = late_out = 0; typed_phase = typed_wait = 0; }

static void with(uint8_t *m, akey k, bool *shift, bool *ctrl) {   /* (a key pressed, and SHIFT and CTRL as it needs them) */
    if(k.key >= REPT_KEY) return;
    m[k.key >> 3] |= (uint8_t)(1 << (k.key & 7));
    if(k.how == AS_IS) return;
    *shift = k.how == SHIFTED;
    *ctrl = k.how == CTRLED;
}

/* the first gamepad: its stick or its d-pad, and any of its buttons */
int joy_left, joy_right, joy_up, joy_down;
struct atom_joy joy[1];
static void pad_read(void) {
    joy_left = joy_right = joy_up = joy_down = joy[0].button[0].b = 0;
    for(int n = 1; n <= 4; n++) {
        int lx = 128, ly = 128, b = cmm2->gamepad(n, &lx, &ly);
        if(b < 0) continue;
        joy_left = lx < 64 || (b >> 8 & 1);
        joy_right = lx > 192 || (b >> 6 & 1);
        joy_up = ly < 64 || (b >> 7 & 1);
        joy_down = ly > 192 || (b >> 5 & 1);
        joy[0].button[0].b = (b & 0x3C0B) != 0;   /* (a b x y, start, select, and the left shoulder) */
        break;
    }
}

static void menu_show(void);
static void menu_key(int k);
static int usb_menu_key(uint8_t h);
static bool usb_held;

/* once a field, or every 10 ms with the menu open */
static void keys_field(void) {
    static uint8_t was[8];
    static akey held[256];                      /* (what each key held is: decided as it goes down) */
    static int shift_up = 3, ctrl_up = 3;       /* (fields each has been up: a key that needs it up waits for the kernel to have seen that) */
    static uint8_t waits;                       /* (the key that is waiting so, or 0) */
    static bool was_brk;
    uint8_t r[8], m[16] = { 0 };
    int keys[7], total = 0;
    memset(r, 0, sizeof(r));
    cmm2->keys_raw(r);
    for(int i = 2; i < 8 && r[i]; i++) total++;
    memset(keys, 0, sizeof(keys));
    cmm2->keys_held(keys);
    usb_held = r[0] || r[2] || was[0] || was[2];
    if((r[0] & 0x11) && (r[0] & 0x44) && (in_report(r, 0x4D) || in_report(r, 0x59))) exit(0);   /* Ctrl+Alt+End leaves */
    bool shift = (r[0] & 0x22) != 0, ctrl = (r[0] & 0x11) != 0, rept = (r[0] & 0x44) != 0, was_open = menu_open, brk = false, up = false, up_ctrl = false;
    for(int i = 0; i < total; i++) {
        uint8_t h = r[i + 2];
        if(in_report(was, h)) continue;
        if(menu_open) { int mk = usb_menu_key(h); if(mk) menu_key(mk); held[h] = (akey){ NO_KEY, AS_IS }; continue; }
        if(h == 0x45 || ((r[0] & 0x44) && h == 0x10)) { menu_show(); break; }   /* F12, Alt+M */
        akey k = key_of_place(h);
        bool main_block = (h >= 0x1E && h <= 0x27) || (h >= 0x2D && h <= 0x38) || h == 0x64;   /* (the digits and punctuation) */
        if(!by_place && main_block) {
            akey c = key_of_char(keys[total - 1 - i] & 0xFF);   /* (keys_held has the report's last key first) */
            if(c.key != NO_KEY && !(ctrl && !(r[0] & 0x40))) k = c;
        }
        held[h] = k;
    }
    memcpy(was, r, sizeof(was));
    if(waits && !in_report(r, waits)) {         /* (let go of too soon) */
        if(late_in - late_out < 8) late_q[late_in++ % 8] = held[waits];
        waits = 0;
    }
    if(menu_open || was_open) {
        waits = 0;                 /* (nothing held in the Atom; the keys that closed the menu are not its) */
        for(int i = 0; i < total; i++) held[r[i + 2]] = (akey){ NO_KEY, AS_IS };
        memset(atom_keys, 0, sizeof(atom_keys));
        atom_shift = atom_ctrl = atom_rept = 0;
        return;
    }
    for(int i = 0; i < total; i++) {
        akey k = held[r[i + 2]];
        if(k.key == BREAK_KEY) { brk = true; continue; }
        if(k.key == REPT_KEY) { rept = true; continue; }
        if((k.how == PLAIN || k.how == CTRLED) && shift && shift_up < 3) up = true;
        if((k.how == PLAIN || k.how == SHIFTED) && ctrl && ctrl_up < 3) up_ctrl = true;
        waits = up || up_ctrl ? r[i + 2] : 0;
        with(m, k, &shift, &ctrl);
    }
    if(up || up_ctrl) memset(m, 0, sizeof(m));  /* (the next fields offer it again) */
    if(start_wait > 0 && --start_wait == 0) { console_type(type_text); type_text[0] = 0; }
    if(load_then_run == 1 && tapeon) load_then_run = 2;
    else if(load_then_run == 2 && !tapeon) load_then_run = 3;
    else if(load_then_run > 2 && tapeon) load_then_run = 2;
    else if(load_then_run > 2 && ++load_then_run > 30) { console_type("RUN\r"); load_then_run = 0; }
    kernel_waits = pc >= 0xFE71 && pc < 0xFE94 ? kernel_waits + 1 : 0;
    if(typed_wait > 0 && typed_phase == 0) typed_wait = kernel_waits >= 3 ? 0 : typed_wait - 1;
    if(typed_phase > 0) typed_phase--;
    else if(late_out != late_in) { typed_now = late_q[late_out++ % 8]; typed_phase = HOLD + GAP - 1; }
    else if(typed_out != typed_in && typed_wait == 0) {
        uint8_t c = typed_q[typed_out++ % sizeof(typed_q)];
        typed_now = key_of_char(c);
        typed_phase = HOLD + GAP - 1;
        if(c == 13) typed_wait = machine == M_BBC ? 30 : PATIENCE;
    }
    if(typed_phase >= GAP) with(m, typed_now, &shift, &ctrl);
    pad_read();
    joyst = !pad_keys;                          /* (the AtoMMC's port, which programs read) */
    if(pad_keys) {                              /* (or row 0 of the keyboard, as the keyboard's joystick is) */
        if(joy_left) m[0] |= 2;
        if(joy_right) m[0] |= 8;
        if(joy_up) m[0] |= 0x10;
        if(joy_down) m[0] |= 4;
        if(joy[0].button[0].b) m[0] |= 1;
    }
    shift_up = shift ? 0 : shift_up < 3 ? shift_up + 1 : 3;
    ctrl_up = ctrl ? 0 : ctrl_up < 3 ? ctrl_up + 1 : 3;
    memcpy(atom_keys, m, sizeof(atom_keys));
    atom_shift = shift;
    atom_ctrl = ctrl;
    atom_rept = rept;
    if(break_fields > 0) { break_fields--; brk = true; }
    if(brk && !was_brk) { typed_drop(); load_then_run = 0; machine_reset(); }
    was_brk = brk;
}

/* ---- the menu ----
   F12 or Alt+M (Ctrl-^, RS, on the serial console) opens it over the Atom's picture, which stops while it is open, silent: a tape or disc of the
   program's folder to run; the tape in the recorder; the disc in each drive, a new blank one, or none; the machine; the settings; BREAK; leaving. */
#define M_COLS 38
#define M_ROWS 20
#define CELL_W 8                                /* the 6847's letters, 8 x 12, without their first and last rows */
#define CELL_H 10
enum { C_BG, C_FG, C_SEL, C_DIM };
static bool menu_dirty;
enum { P_MAIN, P_RUN, P_TAPE, P_DISC };
static int menu_page, menu_sel, menu_top, menu_slot;
static char menu_msg[M_COLS + 1];
enum { R_RUN, R_TAPE, R_REWIND, R_EJECT, R_SPEED, R_FD0, R_FD1, R_MACHINE, R_COLOUR, R_KEYS, R_PAD, R_BREAK, R_RESTART, R_EXIT, R_N };
#define LIST_ROWS 16                            /* (rows 2-17: the main page's R_N, or a list's window) */
static char **files;                            /* (a list page: its entries, the first ones the page's own) */
static int nfiles, nspecial;
static const char *const machine_names[M_N] = { "SD CARD, ATOMMC", "TAPE AND DISC", "BBC BASIC" };

static void glyph(int x, int y, char ch, int fg, int bg) {
    int c = toupper((unsigned char)ch);
    const uint8_t *g = fontdata + (c >= 32 && c < 96 ? c & 0x3F : '?' & 0x3F) * 12 + 1;
    for(int r = 0; r < CELL_H; r++) {
        uint8_t *o = view_row(y + r) + x;
        for(int p = 7; p >= 0; p--) *o++ = byte_of[MENU_COLOURS + (g[r] >> p & 1 ? fg : bg)];
    }
}

/* a row's text: the title, the rows, the message and the help */
static void menu_row(int row, char *t, int *fg, int *bg) {
    static const char *const titles[] = { " THE ACORN ATOM", " RUN A TAPE OR DISC", " THE TAPE IN THE RECORDER", " THE DISC IN DRIVE %d" };
    *fg = C_FG; *bg = C_BG; t[0] = 0;
    if(row == 0) { snprintf(t, M_COLS + 1, titles[menu_page], menu_slot); return; }
    if(row == M_ROWS - 2) { snprintf(t, M_COLS + 1, " %.36s", menu_msg); return; }
    if(row == M_ROWS - 1) {
        *fg = C_DIM;
        snprintf(t, M_COLS + 1, menu_page == P_MAIN ? " ARROWS MOVE, ENTER CHOOSES, ESC" : " ENTER CHOOSES, ESC GOES BACK");
        return;
    }
    int i = row - 2;
    if(i < 0 || i >= LIST_ROWS) return;
    if(menu_page == P_MAIN) {
        switch(i) {
        case R_RUN: snprintf(t, M_COLS + 1, " RUN A TAPE OR DISC"); break;
        case R_TAPE: snprintf(t, M_COLS + 1, " TAPE        %.23s", tape_there() ? tape_name : "(NONE)"); break;
        case R_REWIND:
            if(tape_there()) snprintf(t, M_COLS + 1, "   REWIND IT (AT %d%%)", tape_percent());
            else snprintf(t, M_COLS + 1, "   REWIND IT");
            break;
        case R_EJECT: snprintf(t, M_COLS + 1, "   TAKE IT OUT"); break;
        case R_SPEED: snprintf(t, M_COLS + 1, " TAPE SPEED  < %s >", fasttape ? "FAST" : "THE ATOM'S"); break;
        case R_FD0: case R_FD1: snprintf(t, M_COLS + 1, " DRIVE %d     %.23s", i - R_FD0, disc_name[i - R_FD0][0] ? disc_name[i - R_FD0] : "(EMPTY)"); break;
        case R_MACHINE: snprintf(t, M_COLS + 1, " MACHINE     < %s >", machine_names[machine]); break;
        case R_COLOUR: snprintf(t, M_COLS + 1, " SCREEN      < %s >", colourboard ? "COLOUR" : "MONO"); break;
        case R_KEYS: snprintf(t, M_COLS + 1, " KEYS        < %s >", by_place ? "BY PLACE" : "AS PRINTED"); break;
        case R_PAD: snprintf(t, M_COLS + 1, " GAMEPAD     < %s >", pad_keys ? "KEYBOARD 3 G Q -" : "ATOMMC JOYSTICK"); break;
        case R_BREAK: snprintf(t, M_COLS + 1, " PRESS BREAK"); break;
        case R_RESTART: snprintf(t, M_COLS + 1, " SWITCH OFF AND ON"); break;
        case R_EXIT: snprintf(t, M_COLS + 1, " EXIT TO MMBASIC"); break;
        }
        if(i == menu_sel) *bg = C_SEL;
    } else {
        int e = menu_top + i;
        if(e >= nfiles) {
            if(i == nspecial && nfiles == nspecial) { *fg = C_DIM; snprintf(t, M_COLS + 1, " (NO FILES OF THIS KIND HERE)"); }
            return;
        }
        snprintf(t, M_COLS + 1, " %.36s", files[e]);
        if(e < nspecial) *fg = C_DIM;
        if(e == menu_sel) { *bg = C_SEL; *fg = C_FG; }
    }
}

static void menu_draw(void) {
    if(!menu_dirty) return;
    menu_dirty = false;
#ifndef PICOMITE                                /* (over the field shown last, or this menu as it was) */
    if(pic_n != pic_last) memcpy(pic[pic_n], pic[pic_last], sizeof(pic[0]));
#endif
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        int fg, bg;
        menu_row(row, t, &fg, &bg);
        size_t n = strlen(t);
        for(int c = 0; c < M_COLS; c++) glyph((VIEW_W - M_COLS * CELL_W) / 2 + c * CELL_W, (VIEW_H - M_ROWS * CELL_H) / 2 + row * CELL_H, c < (int)n ? t[c] : ' ', fg, bg);
    }
    field_show(false);
}

static void menu_print(void) {                  /* (FS on the console while it is open: the menu as text) */
    for(int row = 0; row < M_ROWS; row++) {
        char t[M_COLS + 2];
        int fg, bg;
        menu_row(row, t, &fg, &bg);
        printf("%c%-*s|\n", bg == C_SEL ? '>' : '|', M_COLS, t);
    }
}

static int files_cap;
static void files_free(void) {
    for(int i = 0; i < nfiles; i++) free(files[i]);
    free(files);
    files = NULL;
    nfiles = nspecial = files_cap = 0;
}

static int by_name(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }

static void files_add(const char *name) {
    if(nfiles == files_cap) {
        char **more = realloc(files, (size_t)(files_cap + 64) * sizeof(char *));
        if(more == NULL) return;
        files = more;
        files_cap += 64;
    }
    if((files[nfiles] = strdup(name)) != NULL) nfiles++;
}

/* the page's own entries, then the files of these kinds in the program's folder and in the folders there of these names */
static void files_list(const char *const *special, const char *const *dirs, const char *exts) {
    files_free();
    for(; special && *special; special++) files_add(*special);
    nspecial = nfiles;
    for(; *dirs; dirs++) {
        char path[256], name[300];
        snprintf(path, sizeof(path), "%s%s", home, *dirs);
        DIR *dir = opendir(path[0] ? path : ".");
        struct dirent *e;
        while(dir && (e = readdir(dir)) != NULL && nfiles < 1000) {
            if(e->d_name[0] == '.' || !has_ext(e->d_name, exts)) continue;
            snprintf(name, sizeof(name), "%s%s", *dirs, e->d_name);
            files_add(name);
        }
        if(dir) closedir(dir);
    }
    if(nfiles > nspecial) qsort(files + nspecial, (size_t)(nfiles - nspecial), sizeof(char *), by_name);
}

static void menu_go(int page) {
    static const char *const disc_special[] = { "(EMPTY THE DRIVE)", "(A NEW DISC, 100K)", NULL };
    static const char *const all_dirs[] = { "", "tapes/", "discs/", NULL }, *const tape_dirs[] = { "", "tapes/", NULL },
                      *const disc_dirs[] = { "", "discs/", NULL };
    menu_page = page;
    menu_sel = menu_top = 0;
    menu_msg[0] = 0;
    if(page == P_RUN) files_list(NULL, all_dirs, " uef csw ssd dsd dsk 40t ");
    else if(page == P_TAPE) files_list(NULL, tape_dirs, " uef csw ");
    else if(page == P_DISC) files_list(disc_special, disc_dirs, " ssd dsd dsk 40t ");
    else files_free();
    menu_dirty = true;
}

static void back_to(int row, const char *msg) {
    menu_go(P_MAIN);
    menu_sel = row;
    snprintf(menu_msg, sizeof(menu_msg), "%s", msg);
}

static void menu_show(void) { menu_open = true; menu_go(P_MAIN); }
static void menu_close(void) {
    files_free();
    view_clear();
    menu_open = false;
}

/* the next free name of a pattern ("DISC%02d.dsk") in the program's folder */
static bool free_name(char *path, size_t n, const char *pattern) {
    for(int i = 1; i < 100; i++) {
        char name[32];
        struct stat st;
        snprintf(name, sizeof(name), pattern, i);
        in_home(path, n, name);
        if(stat(path, &st) != 0) return true;
    }
    return false;
}

/* Enter (dir 0), or left and right (-1, 1) on the rows that have values, on the main page */
static void main_choose(int dir) {
    switch(menu_sel) {
    case R_RUN: if(!dir) menu_go(P_RUN); break;
    case R_TAPE: if(!dir) menu_go(P_TAPE); break;
    case R_REWIND: if(!dir && tape_there()) { tape_rewind(); snprintf(menu_msg, sizeof(menu_msg), "REWOUND"); } break;
    case R_EJECT: if(!dir) tape_out(); break;
    case R_SPEED: fasttape = !fasttape; break;
    case R_FD0: case R_FD1: if(!dir) { menu_slot = menu_sel - R_FD0; menu_go(P_DISC); } break;
    case R_MACHINE:
        for(int i = 1; i < M_N; i++) {
            int n = (machine + (dir < 0 ? M_N - i : i)) % M_N;
            if(!machine_there(n)) continue;
            machine = n;
            power();
            snprintf(menu_msg, sizeof(menu_msg), "THE ATOM WAS SWITCHED OFF AND ON");
            break;
        }
        if(!have_ramrom) snprintf(menu_msg, sizeof(menu_msg), "THE OTHERS NEED RAMROM.ROM");
        break;
    case R_COLOUR: colourboard = !colourboard; rgb = colourboard ? rgb_colour : rgb_mono; colours_set(); break;
    case R_KEYS: by_place = !by_place; break;
    case R_PAD: pad_keys = !pad_keys; break;
    case R_BREAK: if(!dir) { menu_close(); break_fields = 2; } return;
    case R_RESTART: if(!dir) { menu_close(); power(); } return;
    case R_EXIT: if(!dir) exit(0); break;
    }
    menu_dirty = true;
}

static void list_choose(void) {
    char path[256], msg[M_COLS + 1] = "";
    if(menu_sel >= nfiles) return;
    in_home(path, sizeof(path), files[menu_sel]);   /* (the list is freed by menu_go) */
    int page = menu_page, choice = menu_sel, n = menu_slot;
    if(page == P_RUN) {
        const char *e = run_file(path);
        if(e) { snprintf(menu_msg, sizeof(menu_msg), "%s", e); menu_dirty = true; } else menu_close();
    } else if(page == P_TAPE) {
        if(!tape_put(path)) snprintf(msg, sizeof(msg), "NOT A TAPE THE ATOM CAN READ");
        else if(first_file.name[0]) snprintf(msg, sizeof(msg), "ITS FIRST FILE: \"%s\"", first_file.name);
        back_to(R_TAPE, msg);
    } else if(page == P_DISC) {
        const char *e = NULL;
        if(choice == 0) disc_out(n);
        else {
            if(choice == 1) {
                if(!free_name(path, sizeof(path), "DISC%02d.dsk")) e = "NO NEW DISC: THE CARD?";
                else { disc_out(n); newdisc(n, path); }
            }
            if(e == NULL) e = disc_put(n, path);
            if(e == NULL && !have_dosrom) e = "DISCS NEED DOSROM.ROM";
            if(e == NULL && machine != M_DISC) e = "FOR THE TAPE AND DISC MACHINE";
            snprintf(msg, sizeof(msg), "%s", e ? e : choice == 1 ? "FORMATTED, AND EMPTY" : "*DOS, THEN *CAT");
        }
        back_to(R_FD0 + n, msg);
    }
}

enum { K_UP = 1, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_PGUP, K_PGDN, K_HOME, K_END, K_MENU };
static void menu_key(int k) {
    int n = menu_page == P_MAIN ? R_N : nfiles;
    switch(k) {
    case K_MENU: menu_close(); return;
    case K_ESC:
        if(menu_page == P_MAIN) menu_close();
        else back_to(menu_page == P_RUN ? R_RUN : menu_page == P_TAPE ? R_TAPE : R_FD0 + menu_slot, "");
        return;
    case K_UP: if(menu_sel > 0) menu_sel--; break;
    case K_DOWN: if(menu_sel < n - 1) menu_sel++; break;
    case K_PGUP: menu_sel = menu_sel > LIST_ROWS ? menu_sel - LIST_ROWS : 0; break;
    case K_PGDN: menu_sel = menu_sel + LIST_ROWS < n ? menu_sel + LIST_ROWS : n - 1; break;
    case K_HOME: menu_sel = 0; break;
    case K_END: menu_sel = n - 1; break;
    case K_LEFT: case K_RIGHT:
        if(menu_page == P_MAIN) main_choose(k == K_LEFT ? -1 : 1);
        else if(k == K_LEFT) menu_key(K_ESC);
        return;
    case K_ENTER:
        if(menu_page == P_MAIN) main_choose(0); else list_choose();
        return;
    }
    if(menu_sel < 0) menu_sel = 0;
    if(menu_page != P_MAIN) {
        if(menu_sel < menu_top) menu_top = menu_sel;
        if(menu_sel >= menu_top + LIST_ROWS) menu_top = menu_sel - LIST_ROWS + 1;
    }
    menu_msg[0] = 0;
    menu_dirty = true;
}

static int usb_menu_key(uint8_t h) {
    switch(h) {
    case 0x52: return K_UP;   case 0x51: return K_DOWN;  case 0x50: return K_LEFT; case 0x4F: return K_RIGHT;
    case 0x28: case 0x58: return K_ENTER; case 0x29: return K_ESC; case 0x4B: return K_PGUP; case 0x4E: return K_PGDN;
    case 0x4A: return K_HOME; case 0x4D: return K_END; case 0x45: return K_MENU;
    }
    return 0;
}

/* ---- the serial console ---- */
/* Ctrl-T: what the display's page holds, read back from it, as atomNN.png, from 00 each run, 320 x 240 by its palette, in the program's folder */
static void screenshot(void) {
    static int shot;
    char path[300], name[16];
    uint8_t plte[256 * 3] = { 0 }, *px = malloc(VIEW_W * VIEW_H);
    if(px == NULL) return;
    for(int c = 0; c < COLOURS; c++) memcpy(plte + byte_of[c] * 3, rgb + c * 3, 3);
    for(int y = 0; y < VIEW_H; y++) memcpy(px + y * VIEW_W, shown_row(y), VIEW_W);
    snprintf(name, sizeof(name), "atom%02d.png", shot++ % 100);
    in_home(path, sizeof(path), name);
    printf("atom: %s%s\n", name, atom_png(path, px, VIEW_W, VIEW_H, plte) ? "" : " could not be written");
    free(px);
}

/* Ctrl-\: the text on the screen, from the video memory: letters shown inverse as small ones, a block of graphics as # */
static void screen_dump(void) {
    printf("gfxmode %d, css %d, pc %04X, machine %s\n", gfxmode, css, pc, machine_names[machine]);
    if(gfxmode & 1) return;
    for(int row = 0; row < 16; row++) {
        char t[33];
        for(int c = 0; c < 32; c++) {
            uint8_t b = ram[0x8000 + row * 32 + c];
            char ch = (char)(0x20 + ((b + 0x20) & 0x3F));
            t[c] = b & 0x40 ? '#' : b & 0x80 ? (b == 0xA0 ? '_' : (char)tolower((unsigned char)ch)) : ch;
        }
        t[32] = 0;
        printf("|%s|\n", t);
    }
}

static void console_poll(void) {
    static bool quiet;
    static int last;
    bool ok = !usb_held && quiet;               /* (a key of the keyboard's reaches the console too) */
    int ch;
    quiet = !usb_held;
    while((ch = cmm2->con_getc()) >= 0) {
        if(ch == 0x1D) exit(0);                 /* Ctrl-] leaves */
        if(!ok) continue;
        if(ch == 0x1C) { if(menu_open) menu_print(); else screen_dump(); continue; }
        if(ch == 0x14) { screenshot(); continue; }
        if(ch == 0x1E) { if(menu_open) menu_close(); else menu_show(); continue; }   /* Ctrl-^: the menu */
        if(menu_open) {                         /* (the arrows, or Ctrl-P, N, B and F; Enter, Esc) */
            int k = ch == 0x10 || ch == 0x80 ? K_UP : ch == 0x0E || ch == 0x81 ? K_DOWN : ch == 0x02 || ch == 0x82 ? K_LEFT :
                    ch == 0x06 || ch == 0x83 ? K_RIGHT : ch == '\r' || ch == '\n' ? K_ENTER : ch == 0x1B ? K_ESC : 0;
            if(k) menu_key(k);
            continue;
        }
        if(ch == 0x1F) { break_fields = 2; continue; }   /* Ctrl-_: BREAK */
        if(ch == '\n' && last == '\r') { last = ch; continue; }   /* (CR LF: one RETURN) */
        last = ch;
        typed_char(ch == '\n' ? '\r' : (uint8_t)ch);
    }
}

/* ---- -stats ---- */
static uint32_t *stack_floor, stack_top;
static void stack_paint(void) {                 /* (its floor: the M33's limit on the PicoMite; on the CMM2 by its STACK_BYTES, make.py's) */
    uint32_t sp;
    __asm volatile("mov %0, sp" : "=r"(sp));
#ifdef PICOMITE
    uint32_t lim;
    __asm volatile("mrs %0, psplim" : "=r"(lim));
    stack_floor = (uint32_t *)lim;
    if(lim == 0) return;
#else
    stack_floor = (uint32_t *)((sp - STACK_BYTES + 1024) & ~7u);
#endif
    stack_top = sp;
    for(uint32_t *p = stack_floor; (uint32_t)p < sp - 256; p++) *p = 0x5AA5C33Cu;
}
static uint32_t stack_used(void) {
    uint32_t *p = stack_floor;
    if(!p) return 0;
    while(*p == 0x5AA5C33Cu) p++;
    return stack_top - (uint32_t)p;
}

static void stats_print(uint64_t now) {
    uint32_t ms = (uint32_t)((now - stat_from) / 1000);
    printf("atom: gfxmode %d, %lu.%lu fields a second (%lu drawn), %lu%% spare, sound ring %lu (%lu underruns), heap %lu, stack %lu of %lu%s\n",
           gfxmode, (unsigned long)(stat_fields * 1000 / ms), (unsigned long)(stat_fields * 10000 / ms % 10), (unsigned long)(stat_drawn * 1000 / ms),
           (unsigned long)(stat_idle / 10 / ms), (unsigned long)(ring_in - ring_out), (unsigned long)underruns, (unsigned long)mallinfo().uordblks,
           (unsigned long)stack_used(), (unsigned long)(stack_top - (uint32_t)stack_floor), tapeon ? ", reading the tape" : "");
    stat_fields = stat_drawn = 0;
    stat_idle = 0;
    stat_from = now;
}

#ifdef ATOM_CPUTEST
/* a build for a test (make.py -DATOM_CPUTEST): Klaus Dormann's 6502_functional_test.bin, in the program's folder, all of the memory RAM: it runs from #0400
   until it stops in a loop of one instruction, at #3469 if every one did what it should */
static int cpu_test(void) {
    char path[256];
    in_home(path, sizeof(path), "6502_functional_test.bin");
    FILE *f = fopen(path, "rb");
    if(f == NULL || fread(ram, 1, 0x10000, f) != 0x10000) { printf("atom: no %s\n", path); return 1; }
    fclose(f);
    pages_flat();
    resetvia();
    pc = 0x0400;
    atom_drawing = 0;
    uint16_t was = 0;
    uint64_t t0 = cmm2->micros(), runs = 0;
    for(int same = 0; same < 20; runs++) {
        exec6502(FIELD_LINES, 64);
        same = pc == was ? same + 1 : 0;
        was = pc;
        if(runs % 600 == 0) { cmm2->poll(); printf("%04X ", pc); }
    }
    printf("\natom: stopped at #%04X, %s, after %lu fields in %lu ms\n", pc, pc == 0x3469 ? "PASSED" : "FAILED", (unsigned long)runs, (unsigned long)((cmm2->micros() - t0) / 1000));
    return 0;
}
#endif

/* ---- main ---- */
int main(int argc, char **argv) {
    const char *file = NULL;
    (void)argc; (void)argv;
    stats = has_arg("-stats");
    if(stats) stack_paint();
    const char *self = cmm2_start->argc ? cmm2_start->argv[0] : "", *name = base_name(self);
    if((size_t)(name - self) < sizeof(home)) memcpy(home, self, (size_t)(name - self));
    debugging = has_arg("-debug");
    logging = debugging || has_arg("-log");
    fasttape = !has_arg("-real");
    by_place = has_arg("-place");
    colourboard = !has_arg("-mono");
    if(!colourboard) rgb = rgb_mono;
    machine = has_arg("-disc") ? M_DISC : has_arg("-bbc") ? M_BBC : M_MMC;
    for(int i = 1; i < cmm2_start->argc; i++) {
        const char *a = cmm2_start->argv[i], *v = i + 1 < cmm2_start->argc ? cmm2_start->argv[i + 1] : "";
        if(strcmp(a, "-pad") == 0) { pad_keys = strcmp(v, "keys") == 0; i++; }
        else if(a[0] != '-') file = a;
    }
    initmem();
    if(ram == NULL || rom == NULL) { fprintf(stderr, "atom: no memory\n"); return 1; }
    if(!roms_load()) {
        fprintf(stderr, "atom: the Atom's ROMs are not in its folder: ramrom.rom, or akernel.rom and abasic.rom\n");
        return 1;
    }
    if(!machine_there(machine)) machine = M_DISC;
    in_home(BaseMMCPath, MAXPATH, DEF_MMC_DIR);
    struct stat st;
    if(stat(BaseMMCPath, &st) != 0) mkdir(BaseMMCPath, 0777);
    char path[256] = "";
    if(file) {                                  /* (as given, or in the program's folder) */
        snprintf(path, sizeof(path), "%s", file);
        if(stat(path, &st) != 0) in_home(path, sizeof(path), file);
        if(stat(path, &st) != 0) { fprintf(stderr, "atom: cannot open %s\n", file); return 1; }
    }
    init8255();
    disc_reset();
    power();
#ifdef ATOM_CPUTEST
    return cpu_test();
#endif
    const char *e = file ? run_file(path) : NULL;
    if(e) { fprintf(stderr, "atom: %s\n", e); return 1; }
    if(has_arg("-check")) printf("atom: %d addresses read otherwise by their pages\n", pages_check());
    if(display_setup() < 0) {
        fprintf(stderr, "atom: it needs a display mode of 320 x 240\n");
        return 1;
    }
    colours_set();
    view_clear();
    cmm2->con_screen(0);                        /* (its messages to the serial console alone, from here on) */
    atexit(at_end);
    sound_start();
    uint64_t next = cmm2->micros();
    uint32_t count = 0;
    bool late = false;
    stat_from = next;
    for(;;) {
        cmm2->poll();
        cmm2->break_take();                     /* (Ctrl-C is the Atom's) */
        keys_field();
        console_poll();
        if(menu_open) {
            menu_draw();
            cmm2->delay_us(10000);
            next = cmm2->micros();
            stat_from = next;
            stat_fields = stat_drawn = 0;
            stat_idle = 0;
            continue;
        }
        bool fast = (fasttape && tapeon && tape_there()) || start_wait > 0 || typed_in - typed_out > 12;   /* (one field in 10 drawn) */
        count++;
        atom_drawing = fast ? count % 10 == 0 : !late;
        late = false;
        sound_kept = !fast;
        exec6502(FIELD_LINES, 64);
        media_flush();
        stat_fields++;
        if(atom_drawing) { stat_drawn++; field_show(fast); }
        uint64_t now = cmm2->micros();
        if(fast) next = now;
        else {
            next += FIELD_US;
            if(next > now) { cmm2->delay_us((uint32_t)(next - now)); stat_idle += next - now; }
            else if(now - next > 100000) next = now;   /* (far behind: a file being read or written) */
            else late = atom_drawing && now - next > FIELD_US;   /* (a field behind: the next one not drawn, never two in a row) */
        }
        now = cmm2->micros();
        if(stats && now - stat_from >= 5000000) stats_print(now);
    }
}
