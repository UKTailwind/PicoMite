/* ui.c: radiocalc.app's screens, radio.app made for the PicoCalc: its 320 x 320 panel, its keyboard, no touch (Peter,
   24 December 2026: "Create a dedicated variant on the internet radio to run on the PicoCalc"). MIT License, as pmimg.h.

   Everything but the screens is radio.app's own (apps/radio): the stations, the sound, the searches, the favourites.
   Every key of radio.app does here what it does there, so its guide holds; what is new is what this machine has:

     the soft keys     F1 to F5 are just under the glass, so its last line says what each does now; while Shift is held it
                       says what F6 to F10 do, which are Shift with them on this keyboard
     the player        F3: the whole screen for what is playing, with a clock to be read from across the room. Up and
                       Down there go to the station before or after, and Left and Right 30 seconds back or on
     the battery       in the top line, from the keyboard's controller

   Two things are other than radio.app's. A favourite is dropped with D or F7 only, and asked about first: Del, which
   does it there, is beside Backspace on this keyboard, which goes back. And Space, which there only pauses an episode,
   stops a station too, and starts it again.

   The screen, from its top:
     y 0               Stations | Podcasts, the battery, the time                       TOP_H
     TOP_H             which list this is, and the line chosen of how many              HEAD_H
     Y_LIST            the list: ROWS lines, each ROW_H high
     Y_PANEL           what is playing: its state and format, its name, two lines of title, the bars
     Y_NOTE            a notice
     Y_KEYS            the soft keys
   While something is typed it is typed over the panel, in larger letters.

   The one loop is radio.app's: it pumps the source and the player, takes the keys and draws what has changed. A search
   or a feed is read by source_fetch, which waits; its idle hook pumps the sound meanwhile. What the text menus print is
   still printed, to the serial console only. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "radio.h"
#include "screen.h"

/* MMBasic's key codes, as con_getc gives them from the keyboard; take() makes them of a terminal's sequences */
#define K_UP    0x80
#define K_DOWN  0x81
#define K_LEFT  0x82
#define K_RIGHT 0x83
#define K_HOME  0x86
#define K_END   0x87
#define K_PUP   0x88
#define K_PDOWN 0x89
#define K_DEL   0x7F
#define K_F(n)  (0x90 + (n))                    /* F1 to F12 */
#define K_CTRLO 0x0F                            /* the Shift keys' names shown, for a terminal, whose Shift is not seen */
#define K_CTRLP 0x10                            /* the screen to a file, as F12: one a terminal can send */
#define K_CTRLU 0x15                            /* what is typed, gone */

enum { V_FAVS, V_FOUND, V_SUBS, V_PFOUND, V_EPS, VIEWS };
enum { T_NONE, T_STATIONS, T_ADDRESS, T_PODCASTS, T_BACK };
#define D_LIST  1
#define D_PANEL 2
#define D_ALL   4

#define TOP_H   20
#define HEAD_H  15
#define ROW_H   18
#define ROWS    9
#define NOTE_H  14
#define KEYS_H  18
#define MX      4                               /* the margin at the sides */
#define LX      13                              /* the list's names: past the mark of the one playing */
#define Y_LIST  (TOP_H + HEAD_H)
#define Y_PANEL (Y_LIST + ROWS * ROW_H)
#define Y_KEYS  (scr_h - KEYS_H)
#define Y_NOTE  (Y_KEYS - NOTE_H)
#define TAB_W   72

static const char *dir;
static char stations_txt[220], podcasts_txt[220];
static int *vol, muted, chatty;
static int view, count[VIEWS], sel[VIEWS], top[VIEWS], eps_from;
static char crumb[VIEWS][100];
static int dirty, quit, ended_program, shots;
static int big;                                 /* the player has the screen */
static int asked_drop;                          /* "Drop it?" waits for its Y */
static char note[160];
static int note_colour;
static uint64_t note_until;
static int typing, typed_len;
static char typed[300];
static int playing, paused, last_st, said_format;   /* playing: 0 nothing, 1 a station or an address, 2 an episode */
static int lost, last_fails, last_offline;      /* lost: dropped, and not yet joined again */
static entry now;                               /* the station playing, or the last that did */
static const char *wanted;                      /* -play: still to be found and played, or NULL */
static uint64_t wanted_at;
static int wanted_tries, wanted_told;

/* The screen is dimmed after a minute without a key, as radio.app's. The key that brings it back acts as well. */
#define DIM_AFTER 60000000u
static int dimmed;
static uint64_t input_at;                       /* the last key */

static void awake(void) {
    input_at = now_us();
    if(!dimmed) return;
    scr_dim(dimmed = 0);
    if(chatty) printf("[ui] screen bright\n");
}

static void dim(void) {
    if(dimmed || now_us() - input_at < DIM_AFTER) return;
    scr_dim(dimmed = 1);
    if(chatty) printf("[ui] screen dimmed\n");
}

static void say(int colour, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(note, sizeof note, fmt, ap);
    va_end(ap);
    note_colour = colour;
    note_until = now_us() + 8000000u;
    dirty |= D_PANEL;
    printf("%s\n", note);
}

/* ---- the battery: the keyboard's controller, at 0x1F on the system's I2C ----
   Its register is written, and answers 2 ms later. The firmware's own poll of the keyboard talks to it in the same two
   steps, 20 ms apart, and a reading put between them would take the key's answer: so its poll is let run once, after
   a gap in which it has fallen due, and 3 ms later given its answer; then the controller is free for 17 ms. It is
   done only when no key has come for two seconds, so that there is none in the queue. */
#define BATTERY_EVERY 30000000u
static int battery = -1, battery_shown = -2, battery_fails;     /* the charge in %, + 128 while charging; -1 not known */
static uint64_t battery_at;

static void battery_read(void) {
    uint8_t reg = 0x0B, r[2] = { 0, 0 };
    uint64_t t = now_us();
    if(battery_fails >= 3 || t < battery_at || t - input_at < 2000000u) return;
    battery_at = t + BATTERY_EVERY;
    cmm2->delay_us(22000);
    cmm2->poll();
    cmm2->delay_us(3000);
    cmm2->poll();
    if(cmm2->i2c_xfer(1, 0x1F, &reg, 1, NULL, 0, 1) != 0) { battery_fails++; return; }
    cmm2->delay_us(2500);
    if(cmm2->i2c_xfer(1, 0x1F, NULL, 0, r, 2, 1) != 0 || r[0] != reg) { battery_fails++; return; }
    battery_fails = 0;
    battery = r[1];
    if(chatty) printf("[ui] battery %d%%%s\n", battery & 127, battery & 128 ? ", charging" : "");
}

/* ---- drawing ---- */
static const entry *entries(int v) { return v == V_FAVS ? favs : v == V_SUBS ? subs : found; }
static int in_podcasts(void) { return view == V_SUBS || view == V_PFOUND || view == V_EPS; }
static int is_now(const entry *e) { return playing == 1 && now.url[0] && !strcmp(e->url, now.url); }

static void draw_battery(int x, int bg) {       /* 24 wide, in the top line */
    int pc = battery & 127, y = 5, c = battery < 0 ? C_DIM : battery & 128 ? C_ACCENT : pc > 40 ? C_GOOD : pc > 15 ? C_WARN : C_BAD;
    if(pc > 100) pc = 100;
    battery_shown = battery;
    scr_rect(x, 0, 24, TOP_H, bg);
    if(battery < 0) return;
    scr_rect(x, y, 20, 1, C_TEXT);
    scr_rect(x, y + 9, 20, 1, C_TEXT);
    scr_rect(x, y, 1, 10, C_TEXT);
    scr_rect(x + 19, y, 1, 10, C_TEXT);
    scr_rect(x + 20, y + 3, 2, 4, C_TEXT);
    scr_rect(x + 2, y + 2, (16 * pc + 50) / 100, 6, c);
}

static long clock_shown = -1;                   /* the minute it shows */

static struct tm *clock_now(char hm[8]) {       /* NULL, and dashes, if the clock has not been set */
    time_t t = time(NULL);
    struct tm *tm = radio_clock_unset() ? NULL : localtime(&t);
    clock_shown = (long)(t / 60);
    if(tm == NULL) strcpy(hm, "--:--");
    else snprintf(hm, 8, "%02d:%02d", tm->tm_hour % 24, tm->tm_min % 60);
    return tm;
}

static void tab(int x, const char *s, int on) {
    scr_rect(x, 0, TAB_W, 2, on ? C_ACCENT : C_BAR);
    scr_text(&TEXT, x, 2, TAB_W, s, on ? C_BACK : C_TEXT, on ? C_ACCENT : C_BAR, CENTRE);
    scr_rect(x, 18, TAB_W, TOP_H - 18, on ? C_ACCENT : C_BAR);
}

static void draw_top(void) {
    char hm[8];
    int unset = clock_now(hm) == NULL, x = scr_w - MX - 5 * TEXT.w;
    tab(0, "Stations", !in_podcasts());
    tab(TAB_W, "Podcasts", in_podcasts());
    scr_rect(2 * TAB_W, 0, x - 32 - 2 * TAB_W, TOP_H, C_BAR);
    draw_battery(x - 32, C_BAR);
    scr_rect(x - 8, 0, scr_w - x + 8, TOP_H, C_BAR);
    scr_text(&TEXT, x, 2, 5 * TEXT.w, hm, unset ? C_WARN : C_BRIGHT, C_BAR, LEFT);
}

static void draw_head(void) {                   /* which list, and where in it */
    static const char *const what[VIEWS] = { "Favourites", "Stations", "Podcasts followed", "Podcasts", "Episodes" };
    char s[140], n[24] = "";
    snprintf(s, sizeof s, "%s%s%s", what[view], crumb[view][0] ? ": " : "", crumb[view]);
    if(count[view]) snprintf(n, sizeof n, "%d of %d", sel[view] + 1, count[view]);
    scr_rect(0, TOP_H, scr_w, HEAD_H, C_BACK);
    scr_text(&SMALL, MX, TOP_H + 2, scr_w - 2 * MX - 11 * SMALL.w, s, C_ACCENT, C_BACK, LEFT);
    scr_text(&SMALL, scr_w - MX - 10 * SMALL.w, TOP_H + 2, 10 * SMALL.w, n, C_DIM, C_BACK, RIGHT);
}

static void draw_list(void) {
    static const char *const none[VIEWS] = {
        "No favourites yet. F1 searches the directory of stations; F2 keeps one found, or the one playing.",
        "Nothing found. F1 searches again.",
        "No podcasts followed yet. F1 searches for them; F2 follows one found.",
        "Nothing found. F1 searches again.",
        "It has no episodes that can be played." };
    int h = ROWS * ROW_H, right = scr_w - 7;    /* (what is past it: a margin, and the slider) */
    draw_head();
    if(count[view] == 0) {
        scr_rect(0, Y_LIST, scr_w, h, C_BACK);
        scr_wrap(&TEXT, LX, Y_LIST + ROW_H, right - LX, 5, none[view], C_DIM, C_BACK, LEFT);
        return;
    }
    for(int r = 0; r < ROWS; r++) {
        int i = top[view] + r, chosen = i == sel[view], bg = chosen ? C_SELECT : C_BACK, fg = chosen ? C_BRIGHT : C_TEXT;
        int dimmer = chosen ? C_BRIGHT : C_DIM, y = Y_LIST + r * ROW_H, mark = 0;
        char s[40];
        if(i >= count[view]) { scr_rect(0, y, scr_w, ROW_H, C_BACK); continue; }
        if(view == V_EPS) {                     /* "07 Dec  51:47", and its title */
            const episode *e = &eps[i];
            int w = 14 * SMALL.w;
            char len[12] = "";
            if(e->seconds) snprintf(len, sizeof len, "%d:%02d", e->seconds / 60, e->seconds % 60);
            snprintf(s, sizeof s, "%-6.6s %6s", e->date, len);
            scr_rect(LX, y, w, 3, bg);
            scr_text(&SMALL, LX, y + 3, w, s, dimmer, bg, LEFT);
            scr_rect(LX, y + 15, w, ROW_H - 15, bg);
            scr_fit(LX + w, y, right - LX - w, ROW_H, e->title, fg, bg, LEFT);
        } else {                                /* its name, and on the right "AAC 128 GB" or who makes it */
            const entry *e = &entries(view)[i];
            int w = e->info[0] ? 12 * SMALL.w : 0;
            mark = is_now(e);
            scr_fit(LX, y, right - LX - w, ROW_H, e->name, fg, bg, LEFT);
            if(w) {
                snprintf(s, sizeof s, "%.11s", e->info);
                scr_rect(right - w, y, w, 3, bg);
                scr_text(&SMALL, right - w, y + 3, w, s, dimmer, bg, RIGHT);
                scr_rect(right - w, y + 15, w, ROW_H - 15, bg);
            }
        }
        scr_rect(0, y, LX, ROW_H, bg);
        for(int k = 0; mark && k < 5; k++) scr_rect(4 + k, y + 4 + k, 1, 9 - 2 * k, C_ACCENT);     /* the one playing */
        scr_rect(right, y, scr_w - right, ROW_H, bg);
    }
    if(count[view] > ROWS) {                    /* where the lines shown are in the whole list */
        int len = h * ROWS / count[view], at;
        if(len < 8) len = 8;
        at = (h - len) * top[view] / (count[view] - ROWS);
        scr_rect(scr_w - 3, Y_LIST, 3, h, C_BACK);
        scr_rect(scr_w - 3, Y_LIST + at, 3, len, C_LINE);
    }
}

static void place(char *buf, size_t size) {     /* an episode: how far it has played, and how much is on the card */
    uint32_t have, total, at, bps = pinfo.frames_in && pinfo.rate ? (uint32_t)((uint64_t)pinfo.bytes_in * (uint32_t)pinfo.rate / pinfo.frames_in) : 0;
    buf[0] = 0;
    if(source_progress(&have, &total, &at) != 0 || bps == 0) return;
    if(total) snprintf(buf, size, "%lu:%02lu of about %lu:%02lu (%lu%% on the card)", (unsigned long)(at / bps / 60u), (unsigned long)(at / bps % 60u),
                       (unsigned long)(total / bps / 60u), (unsigned long)(total / bps % 60u), (unsigned long)((uint64_t)have * 100u / total));
    else snprintf(buf, size, "%lu:%02lu", (unsigned long)(at / bps / 60u), (unsigned long)(at / bps % 60u));
}

static const char *state(int *colour) {
    *colour = C_WARN;
    if(!playing) { *colour = C_DIM; return "Stopped"; }
    if(paused) return "Paused";
    if(lost) return sinfo.offline ? "No network" : "Rejoining";
    if(!said_format) return "Opening";
    if(!player_playing()) return "Buffering";
    *colour = C_GOOD;
    return "Playing";
}

/* What is said about what plays: its title; its format (or its address, while it is being opened); and where it is, an
   episode's place or how far a station is behind its live end */
static void facts(char title[260], char format[200], char where[100]) {
    int kept, behind;
    title[0] = format[0] = where[0] = 0;
    if(!playing) return;
    if(playing == 1) snprintf(title, 260, "%s", sinfo.title[0] ? sinfo.title : strcmp(sinfo.name, now.name) ? sinfo.name : "");
    if(pinfo.dec != NULL && said_format) {
        char *p;
        radio_format(format, 200);
        if((p = strstr(format, " (")) != NULL) *p = 0;      /* (without the decoder's name, which would not fit) */
    } else snprintf(format, 200, "%.190s", sinfo.url);
    if(playing == 2) place(where, 100);
    else if((behind = source_behind(&kept)) >= 90)
        snprintf(where, 100, "%d:%02d:%02d behind live, of %d:%02d kept", behind / 3600, behind / 60 % 60, behind % 60, kept / 3600, kept / 60 % 60);
}

static void draw_bars(int y, int bg) {          /* "Buf ====  Vol ====  50%", 12 high */
    int cw = SMALL.w, w = scr_w - 2 * MX, bw = (w - 13 * cw) / 2;
    char s[8];
    scr_rect(MX, y, w, 3, bg);
    scr_rect(MX, y + 9, w, 3, bg);
    scr_text(&SMALL, MX, y, 4 * cw, "Buf", C_DIM, bg, LEFT);
    scr_bar(MX + 4 * cw, y + 3, bw, 6, playing ? player_buffered_ms() / 3 : 0, playing && !player_playing() ? C_WARN : C_GOOD, C_LINE);
    scr_text(&SMALL, MX + 4 * cw + bw, y, 5 * cw, " Vol", C_DIM, bg, LEFT);
    scr_bar(MX + 9 * cw + bw, y + 3, bw, 6, muted ? 0 : *vol * 10, C_ACCENT, C_LINE);
    if(muted) snprintf(s, sizeof s, "off");
    else snprintf(s, sizeof s, "%d%%", *vol);
    scr_text(&SMALL, MX + 9 * cw + 2 * bw, y, 4 * cw, s, muted ? C_WARN : C_TEXT, bg, RIGHT);
}

static void draw_note(void) {
    int on = now_us() < note_until;
    const char *s = on ? note : "";
    scr_rect(0, Y_NOTE, scr_w, NOTE_H, C_BACK);
    if(on) scr_text(&SMALL, MX, Y_NOTE + 1, scr_w - 2 * MX, s, note_colour, C_BACK, big ? CENTRE : LEFT);
}

static void draw_typed(void) {                  /* over the panel */
    static const char *const ask[] = { "", "Search for a station", "The address of a station or a file", "Search for a podcast",
                                       "Go back: so many minutes, or to a time (19:00)" };
    char line[320];
    int w = scr_w - 2 * MX, room = (w - 12) / TEXT.w - 1, y = Y_PANEL;
    snprintf(line, sizeof line, "%s_", typed_len > room ? typed + typed_len - room : typed);
    scr_rect(0, y, scr_w, 1, C_ACCENT);
    scr_rect(0, y + 1, scr_w, 8, C_PANEL);
    scr_rect(0, y + 9, MX, 12, C_PANEL);
    scr_text(&SMALL, MX, y + 9, w + MX, ask[typing], C_ACCENT, C_PANEL, LEFT);
    scr_rect(0, y + 21, scr_w, 7, C_PANEL);
    scr_rect(0, y + 28, MX, 24, C_PANEL);
    scr_rect(MX, y + 28, w, 4, C_BACK);
    scr_rect(MX, y + 32, 6, 16, C_BACK);
    scr_text(&TEXT, MX + 6, y + 32, w - 6, line, C_BRIGHT, C_BACK, LEFT);
    scr_rect(MX, y + 48, w, 4, C_BACK);
    scr_rect(scr_w - MX, y + 28, MX, 24, C_PANEL);
    scr_rect(0, y + 52, scr_w, 8, C_PANEL);
    scr_rect(0, y + 60, MX, 12, C_PANEL);
    scr_text(&SMALL, MX, y + 60, w + MX, "Enter: go     Esc: cancel", C_DIM, C_PANEL, LEFT);
    scr_rect(0, y + 72, scr_w, Y_NOTE - y - 72, C_PANEL);
    draw_note();
}

static void draw_name(int y, int bg, int where) {   /* 24 high, in the largest letters it fits in */
    int w = scr_w - 2 * MX;
    int fg = playing ? C_ACCENT : C_DIM;        /* (stopped: what Space would start again) */
    if(scr_len(now.name) * NAME.w <= w) scr_text(&NAME, MX, y, w, now.name, fg, bg, where);
    else scr_fit(MX, y, w, NAME.h, now.name, fg, bg, where);
}

static void draw_panel(void) {
    char title[260], format[200], where[100];
    int colour, w = scr_w - 2 * MX, y = Y_PANEL, sw = 11 * SMALL.w;
    const char *st = state(&colour);
    if(typing) { draw_typed(); return; }
    facts(title, format, where);
    scr_rect(0, y, scr_w, 1, C_LINE);
    scr_rect(0, y + 1, scr_w, 2, C_PANEL);
    scr_rect(0, y + 3, MX, Y_NOTE - y - 3, C_PANEL);
    scr_rect(scr_w - MX, y + 3, MX, Y_NOTE - y - 3, C_PANEL);
    scr_text(&SMALL, MX, y + 3, sw, st, colour, C_PANEL, LEFT);
    scr_text(&SMALL, MX + sw, y + 3, w - sw, format, C_DIM, C_PANEL, RIGHT);
    scr_rect(MX, y + 15, w, 1, C_PANEL);
    draw_name(y + 16, C_PANEL, LEFT);
    scr_rect(MX, y + 40, w, 1, C_PANEL);
    if(where[0] && title[0]) {                  /* a station gone back in: a line for each */
        scr_text(&TEXT, MX, y + 41, w, title, C_BRIGHT, C_PANEL, LEFT);
        scr_text(&TEXT, MX, y + 57, w, where, C_TEXT, C_PANEL, LEFT);
    } else scr_wrap(&TEXT, MX, y + 41, w, 2, where[0] ? where : title, C_BRIGHT, C_PANEL, LEFT);
    scr_rect(MX, y + 73, w, 2, C_PANEL);
    draw_bars(y + 75, C_PANEL);
    scr_rect(MX, y + 87, w, Y_NOTE - y - 87, C_PANEL);
    draw_note();
}

/* The player: the whole screen but the soft keys */
static void draw_player(void) {
    static const char *const day[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    static const char *const month[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September",
                                           "October", "November", "December" };
    char title[260], format[200], where[100], s[48], hm[8];
    int colour, w = scr_w - 2 * MX;
    const char *st = state(&colour);
    struct tm *tm = clock_now(hm);
    facts(title, format, where);
    scr_rect(0, 0, scr_w - 72, 2, C_BAR);
    scr_rect(0, 2, MX, 16, C_BAR);
    scr_text(&TEXT, MX, 2, scr_w - 72 - MX, st, colour, C_BAR, LEFT);
    scr_rect(0, 18, scr_w - 72, 2, C_BAR);
    if(battery >= 0) snprintf(s, sizeof s, "%d%%", battery & 127);
    else s[0] = 0;
    if(battery != battery_shown || dirty & D_ALL) {
        scr_rect(scr_w - 72, 0, 72, TOP_H, C_BAR);
        scr_text(&TEXT, scr_w - 72, 2, 40, s, C_TEXT, C_BAR, RIGHT);
        draw_battery(scr_w - 28, C_BAR);
    }
    scr_text(&CLOCK, MX, 32, w, hm, tm ? C_BRIGHT : C_WARN, C_BACK, CENTRE);
    if(tm != NULL) snprintf(s, sizeof s, "%s %d %s", day[tm->tm_wday % 7], tm->tm_mday, month[tm->tm_mon % 12]);
    else snprintf(s, sizeof s, "The clock is not set");
    scr_text(&TEXT, MX, 100, w, s, C_DIM, C_BACK, CENTRE);
    scr_rect(MX, 126, w, 1, C_LINE);
    if(scr_len(now.name) * NAME.w > w) {        /* a long name: two lines of it */
        scr_wrap(&NAME, MX, 134, w, 2, now.name, playing ? C_ACCENT : C_DIM, C_BACK, CENTRE);
        scr_wrap(&TEXT, MX, 186, w, 2, title, C_BRIGHT, C_BACK, CENTRE);
    } else {
        scr_rect(MX, 134, w, 4, C_BACK);
        draw_name(138, C_BACK, CENTRE);
        scr_rect(MX, 162, w, 8, C_BACK);
        scr_wrap(&TEXT, MX, 170, w, 3, title, C_BRIGHT, C_BACK, CENTRE);
    }
    scr_text(&SMALL, MX, 224, w, where, C_TEXT, C_BACK, CENTRE);
    scr_text(&SMALL, MX, 240, w, playing ? format : now.url[0] ? "Space starts it again, Up and Down change it" : "Up and Down play a favourite", C_DIM, C_BACK, CENTRE);
    draw_bars(264, C_BACK);
    draw_note();
}

/* ---- the soft keys ---- */
typedef struct { const char *cap; int code, on; } softkey;      /* on: it would do something now */
static int shifted, shift_kept;                 /* Shift is held; Ctrl-O's */
static unsigned keys_drawn;                     /* what the bar shows, in a number */

static int in_list(const entry *e, const entry *list, int n) {     /* it is in the list already */
    for(int i = 0; i < n; i++) if(!strcmp(list[i].url, e->url)) return 1;
    return 0;
}

static int can_keep(void) {                     /* what F would keep: the line chosen, or what is playing */
    if(!big && (view == V_FOUND || view == V_PFOUND) && count[view])
        return view == V_FOUND ? !in_list(&found[sel[view]], favs, count[V_FAVS]) : !in_list(&found[sel[view]], subs, count[V_SUBS]);
    return playing == 1 && now.url[0] && !in_list(&now, favs, count[V_FAVS]);
}

static softkey soft(int n) {                    /* F1 to F10 */
    int station = view == V_FAVS || view == V_FOUND, rewinds = playing == 1 && source_behind(NULL) >= 0;
    switch(n) {
    case 1:  return (softkey){ "Search", 's', 1 };
    case 2:
        if(playing == 2 && (big || view == V_EPS)) return (softkey){ paused ? "Resume" : "Pause", ' ', 1 };
        if(!big && view == V_PFOUND) return (softkey){ "Follow", 'f', can_keep() };
        return (softkey){ "Keep", 'f', can_keep() };
    case 3:  return (softkey){ big ? "List" : "Player", 'p', 1 };
    case 4:  return (softkey){ "Vol -", '-', *vol > 0 };
    case 5:  return (softkey){ "Vol +", '+', *vol < 100 };
    case 6:  return (softkey){ "Address", 'a', 1 };
    case 7:  return (softkey){ "Drop", 'd', !big && (view == V_FAVS || view == V_SUBS) && count[view] > 0 };
    case 8:  return (softkey){ "Rewind", 'b', rewinds };
    case 9:  return (softkey){ "Live", 'l', rewinds && source_behind(NULL) >= 90 };
    default:
        if(!playing && now.url[0] && station) return (softkey){ "Start", ' ', 1 };
        return (softkey){ "Stop", 'x', playing };
    }
}

static void draw_keys(int always) {
    int base = shifted || shift_kept ? 5 : 0;
    softkey k[5];
    unsigned what = 1 + (unsigned)base;
    for(int i = 0; i < 5; i++) {
        k[i] = soft(base + i + 1);
        what = what * 31u + (unsigned)k[i].cap[0] * 7u + (unsigned)k[i].cap[1] + (unsigned)(k[i].on ? 1 : 0) * 113u;
    }
    if(what == keys_drawn && !always) return;
    keys_drawn = what;
    for(int i = 0; i < 5; i++) {
        int x = i * scr_w / 5, w = (i + 1) * scr_w / 5 - x, bg = base ? C_BAR : C_KEY, named = base + i == 9 ? 3 : 2;
        char f[4];
        snprintf(f, sizeof f, "F%d", base + i + 1);
        scr_rect(x, Y_KEYS, w, 1, C_LINE);
        scr_rect(x, Y_KEYS + 1, w, 2, bg);
        scr_rect(x, Y_KEYS + 3, 2, 12, bg);
        scr_text(&SMALL, x + 2, Y_KEYS + 3, named * SMALL.w, f, k[i].on ? C_ACCENT : C_KEYDIM, bg, LEFT);
        scr_text(&SMALL, x + 2 + named * SMALL.w, Y_KEYS + 3, w - 3 - named * SMALL.w, k[i].cap, k[i].on ? C_BRIGHT : C_KEYDIM, bg, CENTRE);
        scr_rect(x, Y_KEYS + 15, w, KEYS_H - 15, bg);
        scr_rect(x + w - 1, Y_KEYS + 1, 1, KEYS_H - 1, C_LINE);
    }
}

static void look_shift(void) {                  /* held or not, 50 times a second */
    int k[7];
    cmm2->keys_held(k);
    shifted = (k[6] & 0x88) != 0;               /* (either Shift) */
}

static void draw_all(void) {
    if(big) {
        scr_rect(0, 0, scr_w, Y_KEYS, C_BACK);
        draw_player();
    } else {
        draw_top();
        draw_list();
        draw_panel();
    }
    draw_keys(1);
}

/* ---- the lists ---- */
static void show(int v) {                       /* view v, and its lines to the serial console */
    view = v;
    if(sel[v] >= count[v]) sel[v] = count[v] ? count[v] - 1 : 0;
    if(top[v] > sel[v]) top[v] = sel[v];
    dirty |= D_ALL;
    printf("\n[%s%s%s] %d\n", v == V_FAVS ? "Stations" : v == V_FOUND ? "Stations found" : v == V_SUBS ? "Podcasts" : v == V_PFOUND ? "Podcasts found" : "Episodes",
           crumb[v][0] ? ": " : "", crumb[v], count[v]);
    for(int i = 0; i < count[v]; i++) {
        if(v == V_EPS) printf("%3d  %-11s %s\n", i + 1, eps[i].date, eps[i].title);
        else printf("%3d  %s%s%s%s\n", i + 1, entries(v)[i].name, entries(v)[i].info[0] ? "  [" : "", entries(v)[i].info, entries(v)[i].info[0] ? "]" : "");
    }
}

static void move_in(int v, int by) {
    if(count[v] == 0) return;
    sel[v] += by;
    if(sel[v] < 0) sel[v] = 0;
    if(sel[v] >= count[v]) sel[v] = count[v] - 1;
    if(sel[v] < top[v]) top[v] = sel[v];
    if(sel[v] >= top[v] + ROWS) top[v] = sel[v] - ROWS + 1;
    dirty |= D_LIST;
}
static void move(int by) { move_in(view, by); }

static void reload(void) {
    count[V_FAVS] = lib_load(stations_txt, favs, FAVS);
    count[V_SUBS] = lib_load(podcasts_txt, subs, FAVS);
}

/* ---- playing ---- */
static void stop(void) {
    if(!playing) return;
    source_close();
    player_flush();
    playing = paused = 0;
    dirty |= D_PANEL | D_LIST;
}

static void begin(const char *name) {
    stop();
    wanted = NULL;                              /* (something else was chosen first) */
    memset(&now, 0, sizeof now);
    snprintf(now.name, sizeof now.name, "%s", name);
    last_st = -1;
    said_format = 0;
    lost = last_fails = last_offline = 0;
    player_reset();
    player_volume(muted ? 0 : *vol);
    dirty |= D_PANEL | D_LIST;
    printf("\n%s\n", name);
}

static void play_station(const entry *chosen) {
    entry e = *chosen;                          /* (it may be `now` itself, which begin clears) */
    begin(e.name);
    now = e;
    playing = 1;
    source_open(e.url);
}

static void play_episode(const episode *e) {
    char path[260];
    radio_episode_path(e->url, dir, path, sizeof path);
    begin(e->title);
    playing = 2;
    source_open_episode(e->url, path);
}

/* The player's Up and Down: the station before or after the one playing (or last played), among those found if they are being looked
   at, or else the favourites; from the last to the first */
static void zap(int by) {
    int v = view == V_FOUND ? V_FOUND : V_FAVS, i;
    if(count[v] == 0) { say(C_DIM, "No favourites to change to yet: F2 keeps the one playing"); return; }
    for(i = 0; i < count[v] && strcmp(entries(v)[i].url, now.url); i++) ;
    i = i < count[v] ? (i + by + count[v]) % count[v] : sel[v];
    move_in(v, i - sel[v]);
    play_station(&entries(v)[i]);
}

static void pump(void) {
    char buf[160];
    int st;
    if(!playing) return;
    st = source_pump();
    player_step();
    if(st != last_st || (st == SRC_WAIT && (sinfo.fails != last_fails || sinfo.offline != last_offline))) {
        if(st == SRC_FAILED) { say(C_BAD, "Cannot play it: %s", sinfo.error); stop(); return; }
        if(st == SRC_WAIT) {
            if(!sinfo.offline) say(C_WARN, "Lost it (%s): trying again in %d s", sinfo.error, sinfo.wait_s);
            else if(!last_offline) say(C_WARN, "No network: waiting for it");
            lost = 1;
        } else if(st == SRC_STREAM && lost) {
            say(C_TEXT, "Joined again");
            lost = 0;
        }
        last_st = st;
        last_fails = sinfo.fails;
        last_offline = sinfo.offline;
        dirty |= D_PANEL;
    }
    if(!said_format && pinfo.dec != NULL && pinfo.decoded >= 3) {
        said_format = 1;
        printf("%s\n", radio_format(buf, sizeof buf));
        dirty |= D_PANEL;
    }
    if(sinfo.stepped) {
        say(C_WARN, "The link is too slow for it: its %d kbit/s stream now", sinfo.stepped);
        sinfo.stepped = 0;
    }
    if(sinfo.title_changed) {
        sinfo.title_changed = 0;
        printf("Title: %s\n", sinfo.title);
        dirty |= D_PANEL;
    }
    if(pinfo.why != NULL && !pinfo.ended) { say(C_BAD, "Cannot play it: %s", pinfo.why); stop(); return; }
    if(pinfo.ended) { say(C_TEXT, "%s has ended", playing == 2 ? "The episode" : "It"); stop(); }
}

/* ---- what the keys do ---- */
static void waiting(const char *what) {         /* a notice shown now: the next thing waits on the network */
    say(C_WARN, "%s", what);
    if(dirty & D_ALL) draw_all();
    else if(big) draw_player();
    else draw_panel();
    dirty = 0;
    cmm2->poll();                               /* (the panel's frame is sent from there) */
}

static void search(int what, const char *words) {
    char err[160];
    int v = what == T_STATIONS ? V_FOUND : V_PFOUND, m;
    waiting(what == T_STATIONS ? "Searching the directory of stations..." : "Searching for podcasts...");
    m = what == T_STATIONS ? lib_stations(words, found, FOUND, err, sizeof err) : lib_podcasts(words, found, FOUND, err, sizeof err);
    if(m < 0) { say(C_BAD, "The search failed: %s", err); return; }
    count[V_FOUND] = count[V_PFOUND] = 0;       /* (the two share found[]) */
    count[v] = m;
    sel[v] = top[v] = 0;
    snprintf(crumb[v], sizeof crumb[v], "found for \"%.60s\"", words);
    say(C_TEXT, "%d found", m);
    show(v);
}

static void feed(const entry *pod) {
    char err[160], title[128];
    int m;
    snprintf(err, sizeof err, "Reading %.100s...", pod->name);
    waiting(err);
    if((m = lib_feed(pod->url, eps, EPS, title, sizeof title, err, sizeof err)) < 0) { say(C_BAD, "Cannot read its feed: %s", err); return; }
    eps_from = view;
    count[V_EPS] = m;
    sel[V_EPS] = top[V_EPS] = 0;
    snprintf(crumb[V_EPS], sizeof crumb[V_EPS], "%.90s", title[0] ? title : pod->name);
    say(C_TEXT, "Its newest %d episodes", m);
    show(V_EPS);
}

/* -play's station (radio.h, lib_named): a favourite is played at once, and waits for the network by itself; the
   directory is asked when there is a network, five times if it does not answer. The player is shown for it: started so,
   by OPTION AUTORUN perhaps, this is a radio that has been switched on. */
static void play_named(void) {
    char err[160];
    entry e;
    int i, m;
    if(strstr(wanted, "://") != NULL) {
        memset(&e, 0, sizeof e);
        snprintf(e.url, sizeof e.url, "%s", wanted);
        snprintf(e.name, sizeof e.name, "%.90s", wanted);
        play_station(&e);
    } else if((i = lib_named(wanted, favs, count[V_FAVS], LIB_OWN)) >= 0) {
        sel[V_FAVS] = i;
        move(0);
        play_station(&favs[i]);
    } else if(cmm2->net_poll() == 1) {
        if(!wanted_told++) say(C_WARN, "No network: waiting for it, to find %s", wanted);
        note_until = now_us() + 3000000u;       /* (shown until there is one) */
        wanted_at = now_us() + 1000000u;
        return;
    } else {
        snprintf(err, sizeof err, "Looking for %.100s...", wanted);
        waiting(err);
        m = lib_stations(wanted, found, FOUND, err, sizeof err);
        if(m < 0 && ++wanted_tries < 5) {
            say(C_WARN, "The search failed: %s", err);
            wanted_at = now_us() + 5000000u;
            return;
        }
        if((i = lib_named(wanted, found, m, LIB_FOUND)) >= 0) {
            count[V_FOUND] = m;
            count[V_PFOUND] = 0;
            snprintf(crumb[V_FOUND], sizeof crumb[V_FOUND], "found for \"%.60s\"", wanted);
            top[V_FOUND] = 0;
            sel[V_FOUND] = i;
            show(V_FOUND);
            move(0);
            play_station(&found[i]);
        } else if((i = lib_named(wanted, favs, count[V_FAVS], LIB_LIKE)) >= 0) {
            sel[V_FAVS] = i;
            move(0);
            play_station(&favs[i]);
        } else {
            if(m < 0) say(C_BAD, "The search failed: %s", err);
            else say(C_BAD, "No station found called %s", wanted);
            wanted = NULL;
            return;
        }
    }
    big = 1;
    dirty |= D_ALL;
}

static void keep(void) {
    const entry *e = NULL;
    int podcast = !big && view == V_PFOUND, n;
    entry *list = podcast ? subs : favs;
    const char *file = podcast ? podcasts_txt : stations_txt;
    if(!big && (view == V_FOUND || view == V_PFOUND) && count[view]) e = &found[sel[view]];
    else if(playing == 1 && now.url[0]) e = &now;       /* (an address typed, or a station found earlier) */
    if(e == NULL) { say(C_DIM, "Nothing here to keep"); return; }
    reload();
    n = count[podcast ? V_SUBS : V_FAVS];
    if(in_list(e, list, n)) { say(C_TEXT, podcast ? "It is followed already" : "It is a favourite already"); return; }
    if(n >= FAVS) { say(C_BAD, "The list is full"); return; }
    list[n] = *e;
    if(lib_save(file, list, n + 1, podcast ? -1 : *vol) != 0) { say(C_BAD, "The list could not be written"); return; }
    reload();
    say(C_GOOD, podcast ? "Followed: %s" : "Kept as a favourite: %s", e->name);
    dirty |= D_LIST;
}

static int can_drop(void) { return !big && (view == V_FAVS || view == V_SUBS) && count[view] > 0; }

static void drop(void) {
    int podcast = view == V_SUBS, i = sel[view], n = count[view];
    entry *list = podcast ? subs : favs;
    if(!can_drop()) return;
    say(C_TEXT, "Dropped: %s", list[i].name);
    memmove(&list[i], &list[i + 1], sizeof(entry) * (size_t)(n - i - 1));
    if(lib_save(podcast ? podcasts_txt : stations_txt, list, n - 1, podcast ? -1 : *vol) != 0) say(C_BAD, "The list could not be written");
    reload();
    show(view);
}

static void enter(void) {
    if(count[view] == 0) return;
    if(view == V_FAVS || view == V_FOUND) play_station(&entries(view)[sel[view]]);
    else if(view == V_SUBS || view == V_PFOUND) feed(&entries(view)[sel[view]]);
    else play_episode(&eps[sel[view]]);
}

static void back(void) {
    if(view == V_FOUND) show(V_FAVS);
    else if(view == V_PFOUND) show(V_SUBS);
    else if(view == V_EPS) show(eps_from);
}

static void volume(int by) {
    if(by == 0) muted = !muted;
    else {
        *vol += by;
        if(*vol > 100) *vol = 100;
        if(*vol < 0) *vol = 0;
        muted = 0;
    }
    player_volume(muted ? 0 : *vol);
    printf("Volume %d%s\n", *vol, muted ? " (muted)" : "");
    dirty |= D_PANEL;
}

/* B's answer: so many minutes behind the live end, or the time of day (19:00, by this machine's clock) to go to */
static void go_back(const char *s) {
    int kept, behind = source_behind(&kept), want;
    const char *colon = strchr(s, ':');
    if(behind < 0) return;
    if(colon != NULL) {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        int now_s = tm ? tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec : 0;
        want = now_s - (atoi(s) * 3600 + atoi(colon + 1) * 60);
        if(want < 0) want += 86400;             /* (a time before midnight, asked for after it) */
    } else want = atoi(s) * 60;
    if(want > kept) { say(C_WARN, "It keeps only %d:%02d: going back as far as that", kept / 3600, kept / 60 % 60); want = kept; }
    source_seek(behind - want);
    dirty |= D_PANEL;
}

static void ask_for(int what) {                 /* something is to be typed: over the lists' panel */
    typing = what;
    typed[typed_len = 0] = 0;
    if(big) { big = 0; dirty |= D_ALL; }
    dirty |= D_PANEL;
}

static void typed_key(int c) {
    if(c == 27) typing = T_NONE;
    else if(c == '\r' || c == '\n') {
        int what = typing;
        typing = T_NONE;
        if(typed_len == 0) ;
        else if(what == T_BACK) go_back(typed);
        else if(what == T_ADDRESS) {
            entry e;
            memset(&e, 0, sizeof e);
            snprintf(e.url, sizeof e.url, "%s", typed);
            snprintf(e.name, sizeof e.name, "%.90s", typed);
            play_station(&e);
        } else search(what, typed);
    } else if(c == K_CTRLU) typed[typed_len = 0] = 0;
    else if((c == 8 || c == K_DEL) && typed_len > 0) typed[--typed_len] = 0;
    else if(c >= 32 && c < 127 && typed_len < (int)sizeof typed - 1) { typed[typed_len++] = (char)c; typed[typed_len] = 0; }
    dirty |= D_PANEL;
}

static void full(int on) {                      /* the player, or the lists */
    if(big == on) return;
    big = on;
    dirty |= D_ALL;
    printf("[%s]\n", on ? "Player" : "Lists");
}

static void key(int c) {
    char path[260];
    awake();
    if(c == K_F(12) || c == K_CTRLP) {
        snprintf(path, sizeof path, "%sshot%02d.bmp", dir, ++shots);
        if(scr_save(path) == 0) printf("The screen is in %s\n", path);  /* (not on the screen: the next picture would show it) */
        else say(C_BAD, "The screen could not be written to %s", path);
        return;
    }
    if(c == K_CTRLO) { shift_kept = !shift_kept; return; }
    if(typing) { typed_key(c); return; }
    if(asked_drop) {                            /* its answer: Y, and anything else is no */
        asked_drop = 0;
        note_until = 0;
        dirty |= D_PANEL;
        if(c == 'y' || c == 'Y') drop();
        else say(C_TEXT, "Kept");
        return;
    }
    if(c >= K_F(1) && c <= K_F(10)) {           /* a soft key: the key it stands for */
        softkey k = soft(c - K_F(0));
        c = k.code;
    }
    if(c == 's' || c == 'S' || c == 'a' || c == 'A' || c == 'x' || c == 'X') wanted = NULL;    /* (-play's: given up for this) */
    if(big) switch(c) {                         /* the player's own */
    case K_UP:    zap(-1); return;
    case K_DOWN:  zap(1); return;
    case K_LEFT:  c = ','; break;
    case K_RIGHT: c = '.'; break;
    case '\r': case '\n': case 27: case 8: case '\t': full(0); return;
    case K_PUP: case K_PDOWN: case K_HOME: case K_END: case 'd': case 'D': return;
    default: break;
    }
    switch(c) {
    case K_UP:    move(-1); break;
    case K_DOWN:  move(1); break;
    case K_PUP:   move(-ROWS); break;
    case K_PDOWN: move(ROWS); break;
    case K_HOME:  move(-10000); break;
    case K_END:   move(10000); break;
    case '\r': case '\n': enter(); break;
    case 27: case 8: back(); break;
    case '\t': case K_LEFT: case K_RIGHT:
        show(in_podcasts() ? V_FAVS : V_SUBS);
        break;
    case 'p': case 'P': full(!big); break;
    case 's': case 'S': ask_for(in_podcasts() ? T_PODCASTS : T_STATIONS); break;
    case 'a': case 'A': ask_for(T_ADDRESS); break;
    case 'f': case 'F': keep(); break;
    case 'd': case 'D':
        if(!can_drop()) break;
        say(C_WARN, "Drop %.34s? Y or N", entries(view)[sel[view]].name);
        note_until = now_us() + 3600000000u;    /* (until it is answered) */
        asked_drop = 1;
        break;
    case 'x': case 'X': stop(); break;
    case '+': case '=': volume(5); break;
    case '-': case '_': volume(-5); break;
    case 'm': case 'M': volume(0); break;
    case ' ':                                   /* an episode paused, and gone on with; a station stopped, and started */
        if(playing == 2 || (playing && !sinfo.live)) { player_pause(paused = !paused); dirty |= D_PANEL; }
        else if(playing) stop();
        else if(now.url[0]) play_station(&now);
        break;
    case ',': case '<': if(playing && source_seek(-30) == 0) dirty |= D_PANEL; break;
    case '.': case '>': if(playing && source_seek(30) == 0) dirty |= D_PANEL; break;
    case '[': if(playing && source_seek(-300) == 0) dirty |= D_PANEL; break;
    case ']': if(playing && source_seek(300) == 0) dirty |= D_PANEL; break;
    case 'l': case 'L':                         /* a station that was gone back in: its live end again */
        if(playing && source_behind(NULL) >= 0 && source_seek(100000) == 0) { say(C_TEXT, "At the live end"); dirty |= D_PANEL; }
        break;
    case 'b': case 'B':                         /* back by minutes, or to a time of day */
        if(playing && source_behind(NULL) >= 0) ask_for(T_BACK);
        else say(C_DIM, "Only a station that keeps what it has sent");
        break;
    case 'q': case 'Q': quit = 1; break;
    default: break;
    }
}

/* A terminal's keys: the serial console's arrows and the rest come as escape sequences (the PicoCalc's own keyboard
   gives MMBasic's codes), so a byte 27 waits a moment for what follows it. ESC [ A B C D H F, ESC O A... and P to S (F1
   to F4), ESC [ n ~. */
static char esc[32];
static int esc_n;
static uint64_t esc_at;

static void take(int c) {
    if(esc_n == 0) {
        if(c == 27) { esc[esc_n++] = 27; esc_at = now_us(); }
        else key(c);
        return;
    }
    if(esc_n == 1 && c != '[' && c != 'O') {    /* not a sequence: Esc itself, then this key */
        esc_n = 0;
        key(27);
        take(c);
        return;
    }
    if(esc_n < (int)sizeof esc - 1) esc[esc_n++] = (char)c;
    if(esc_n < 3 || (c >= '0' && c <= '9') || c == ';' || c == '<') return;
    esc[esc_n] = 0;
    esc_n = 0;
    if(c == '~') {
        int n = atoi(esc + 2);
        key(n == 1 || n == 7 ? K_HOME : n == 4 || n == 8 ? K_END : n == 5 ? K_PUP : n == 6 ? K_PDOWN : n == 3 ? K_DEL :
            n >= 11 && n <= 15 ? K_F(n - 10) : n >= 17 && n <= 21 ? K_F(n - 11) : n == 23 || n == 24 ? K_F(n - 12) : -1);
    } else if(esc[1] == 'O' && c >= 'P' && c <= 'S') key(K_F(1 + c - 'P'));
    else key(c == 'A' ? K_UP : c == 'B' ? K_DOWN : c == 'C' ? K_RIGHT : c == 'D' ? K_LEFT : c == 'H' ? K_HOME : c == 'F' ? K_END : -1);
}

int ui_run(const char *datadir, int *volume_kept, int verbose) {
    uint64_t t, t_poll = 0, t_keys = 0, t_panel = 0, t_stat = 0;
    int c;
    if(scr_open() != 0) { puts("radiocalc is for the PicoCalc's 320 x 320 panel (a buffered one): radio.app fits the others"); return -1; }
    dir = datadir;
    vol = volume_kept;
    chatty = verbose;
    snprintf(stations_txt, sizeof stations_txt, "%sstations.txt", dir);
    snprintf(podcasts_txt, sizeof podcasts_txt, "%spodcasts.txt", dir);
    cmm2->con_screen(0);                        /* what is printed goes to the serial console only from here */
    source_fetch_idle = pump;
    reload();
    show(V_FAVS);
    if(radio_clock_unset()) {                   /* (the searches and the HTTPS stations fail on their certificates' dates) */
        say(C_WARN, "Clock not set, so HTTPS will fail: OPTION TIMEZONE");
        note_until = now_us() + 60000000u;
    }
    wanted = ui_play;
    dimmed = 0;
    input_at = now_us() - 3000000u;             /* (so that the battery is read at once) */
    while(!quit) {
        pump();
        t = now_us();
        if(wanted != NULL && !(dirty & D_ALL) && t >= wanted_at) play_named();    /* (once the screen has been drawn) */
        if(t - t_poll >= 2000) {
            t_poll = t;
            if(cmm2->poll()) { ended_program = 1; break; }
        }
        if(t - t_keys >= 20000) {
            t_keys = t;
            while((c = cmm2->con_getc()) >= 0) take(c);
            if(esc_n && now_us() - esc_at > 80000) {                       /* Esc with nothing after it (or half a sequence) */
                int alone = esc_n == 1;
                esc_n = 0;
                if(alone) key(27);
            }
            look_shift();
            dim();
            battery_read();
        }
        if(dirty & D_ALL) draw_all();
        else if(big) {
            if((dirty & D_PANEL) || t - t_panel >= 250000) { draw_player(); t_panel = t; }
        } else {
            if(dirty & D_LIST) draw_list();
            if((dirty & D_PANEL) || t - t_panel >= 250000) {
                draw_panel();
                t_panel = t;
                if((long)(time(NULL) / 60) != clock_shown || battery != battery_shown) draw_top();
            }
        }
        draw_keys(0);
        dirty = 0;
        if(chatty && playing && t - t_stat >= 1000000u) {
            printf("[ui] stream %d KB, sound %d ms, underruns %lu%s\n", player_stream_bytes() >> 10, player_buffered_ms(), (unsigned long)pinfo.underruns,
                   player_playing() ? "" : " (not playing)");
            t_stat = t;
        }
    }
    stop();
    source_fetch_idle = NULL;
    cmm2->con_screen(1);
    return ended_program;
}
