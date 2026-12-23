/* ui.c: radio.app's screens (step 4 of docs/Internet_Radio_Study.md). MIT License, as pmimg.h.

   One screen, the same on every machine (320 pixels wide: screen.h), drawn on the machine's own display and worked
   from its keyboard, from the serial console, or by touching it:

     the top line      Stations | Podcasts, where one is within them (a search's results, a podcast's episodes), and
                       the time of day
     the list          the favourites, the stations found, the podcasts followed or found, a podcast's episodes
     what is playing   its state, name, title or place, format, the sound in hand and the volume
     a line for notices and, at a keyboard, for what is typed
     the keys          two lines saying what the keys do

   With a touch screen (Peter, 8 December 2026: "remove the need for a keyboard by utilising the existing OSK"; this
   was the fork radiotouch.app for a day, and then "we probably replace the original with this") the list's lines
   are taller, two rows of buttons take the place of the keys' two lines, and everything the keys do is done by
   touch as well:

     the top line      Stations and Podcasts are touched to change between them
     the list          a line is touched to choose it, and touched again to play it (or open the podcast); a finger
                       drawn up or down the list moves it
     what is playing   the volume's bar is touched, or a finger drawn along it, to set the volume
     the buttons       what the keys do: the top row changes with the list shown
     the keyboard      when a button asks for a search, an address or a time to be typed, it takes the place of what
                       is playing and the buttons (osk.c: the firmware's on-screen keyboard, redrawn for a small
                       screen)

   The touch screen is read through the loader's touch service (the PicoMite's after 8.00.00RC2: a USB touch screen
   or an LCD panel's own; the Colour Maximite 2's services 25: a USB one). Older firmware has no such service, and
   the screen is then the keyboard's.

   For the tests, and for a program at the other end of the serial console, a terminal's mouse report is taken as a
   touch: ESC [ < 0 ; x ; y M is a finger put down at x, y (the screen's pixels, from 0), the same with 32 for 0 a
   finger moved, and ESC [ < 0 ; x ; y m the finger lifted.

   What plays goes on while the lists are looked through: the one loop here pumps the source and the player, takes
   the keys and the touches and draws what has changed. A search or a feed is read by source_fetch, which waits; its
   idle hook pumps the sound meanwhile. What the text menus print is still printed, to the serial console only. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "radio.h"
#include "screen.h"
#include "osk.h"

/* MMBasic's key codes, as con_getc gives them from the keyboard and from a terminal's escape sequences */
#define K_UP    0x80
#define K_DOWN  0x81
#define K_LEFT  0x82
#define K_RIGHT 0x83
#define K_HOME  0x86
#define K_END   0x87
#define K_PUP   0x88
#define K_PDOWN 0x89
#define K_DEL   0x7F
#define K_F12   0x9C
#define K_CTRLP 0x10                            /* the screen to a file, as F12: one a terminal can send */

enum { V_FAVS, V_FOUND, V_SUBS, V_PFOUND, V_EPS, VIEWS };
enum { T_NONE, T_STATIONS, T_ADDRESS, T_PODCASTS, T_BACK };
#define D_LIST  1
#define D_PANEL 2
#define D_ALL   4

static const char *dir;
static char stations_txt[220], podcasts_txt[220];
static int *vol, muted, chatty;
static int view, count[VIEWS], sel[VIEWS], top[VIEWS], eps_from;
static char crumb[VIEWS][100];
static int dirty, quit, ended_program, shots;
static char note[160];
static int note_colour;
static uint64_t note_until;
static int typing, typed_len;
static char typed[300];
static int playing, paused, last_st, said_format;   /* playing: 0 nothing, 1 a station or an address, 2 an episode */
static int lost, last_fails, last_offline;      /* lost: dropped, and not yet joined again */
static entry now;
static const char *wanted;                      /* -play: still to be found and played, or NULL */
static uint64_t wanted_at;
static int wanted_tries, wanted_told;

/* The screen, in pixels from its top:
     0                 Stations | Podcasts, and where one is within them      TAB_H
     y_list            the list, each line ROW_H high
     y_panel           a rule, and what is playing: four lines of text        PANEL_H
     y_note            a notice                                               NOTE_H
     y_btn             the keys' two lines, or two rows of buttons sharing their outlines
   and while something is typed on the screen, in place of all from y_panel down:
     y_typed           what is typed                                          TYPED_H
     y_osk             the keyboard                                           KEYS_H
   For a keyboard the lines are the characters' height, 12 pixels: 11 lines of the list on 320 x 240 and 18 on the
   PicoMitePicoCalc's 320 x 320. For a finger they are taller: 7 lines on 320 x 240. */
#define PANEL_H 51
#define BTN_H   21
#define TYPED_H 16
#define KEYS_H   89
#define MX      4                               /* the text's margin at the sides */
#define TAB_W   66
static int TAB_H = CH, ROW_H = CH, NOTE_H = CH; /* (layout sets them) */
static int y_list, n_rows, y_panel, y_note, y_btn, y_typed, y_osk, vol_x, vol_w;
static int osk_shown;
static int have_touch;                          /* a touch screen is there (or a touch has come from the console) */

static void layout(void) {
    if(have_touch) TAB_H = 18, ROW_H = 16, NOTE_H = 13, y_btn = scr_h - 2 * BTN_H - 1;
    else TAB_H = ROW_H = NOTE_H = CH, y_btn = scr_h - 2 * CH;
    y_note = y_btn - NOTE_H;
    y_panel = y_note - PANEL_H;
    y_list = TAB_H;
    n_rows = (y_panel - y_list) / ROW_H;
    y_osk = scr_h - KEYS_H;
    y_typed = y_osk - TYPED_H;
}
static int list_rows(void) { return n_rows; }

/* The screen is dimmed after a minute without a key or a touch, to spare it: the radio plays for hours on the same
   picture. The next one brings its colours back (Peter, 23 December 2026). */
#define DIM_AFTER 60000000u
static int dimmed;
static uint64_t input_at;                       /* the last key or touch */

static int awake(void) {                        /* a key or a touch has come: 1 if the screen was dimmed */
    int was = dimmed;
    input_at = now_us();
    if(was) {
        scr_dim(dimmed = 0);
        if(chatty) printf("[ui] screen bright\n");
    }
    return was;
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

/* ---- drawing ---- */
static const entry *entries(int v) { return v == V_FAVS ? favs : v == V_SUBS ? subs : found; }
static int in_podcasts(void) { return view == V_SUBS || view == V_PFOUND || view == V_EPS; }

/* a box in bg with s from its left edge, in the middle of its height */
static void field(int x, int y, int w, int h, const char *s, int fg, int bg) {
    int ty = y + (h - CH + 1) / 2;
    scr_rect(x, y, w, ty - y, bg);
    scr_str(x, ty, w, s, fg, bg);
    scr_rect(x, ty + CH, w, y + h - ty - CH, bg);
}

/* a band right across the screen, s within the margins */
static void band(int y, int h, const char *s, int fg, int bg) {
    scr_rect(0, y, MX, h, bg);
    field(MX, y, scr_w - 2 * MX, h, s, fg, bg);
    scr_rect(scr_w - MX, y, MX, h, bg);
}

/* The time of day, by the machine's clock, at the right of the top line (Peter, 8 December 2026: "room to squeeze a
   rtc display into the status area?"): a time to go back to is typed by the same clock. */
static long clock_shown = -1;                   /* the minute it shows */

static void draw_clock(void) {
    char hm[8] = "";
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    int unset = radio_clock_unset();            /* (a clock never set counts from midnight: not a time to show) */
    if(unset) snprintf(hm, sizeof hm, "--:--");
    else if(tm != NULL) snprintf(hm, sizeof hm, "%02d:%02d", tm->tm_hour % 24, tm->tm_min % 60);
    clock_shown = (long)(t / 60);
    field(scr_w - 6 * CW, 0, 6 * CW, TAB_H, hm, unset ? C_WARN : C_BRIGHT, C_BAR);
}

static void draw_tabs(void) {
    int podcasts = in_podcasts();
    scr_label(0, 0, TAB_W, TAB_H, "Stations", podcasts ? C_DIM : C_BACK, podcasts ? C_BAR : C_ACCENT);
    scr_label(TAB_W, 0, TAB_W, TAB_H, "Podcasts", podcasts ? C_BACK : C_DIM, podcasts ? C_ACCENT : C_BAR);
    scr_rect(2 * TAB_W, 0, CW, TAB_H, C_BAR);
    field(2 * TAB_W + CW, 0, scr_w - 2 * TAB_W - 7 * CW, TAB_H, crumb[view], C_TEXT, C_BAR);
    draw_clock();
}

/* s over as many lines as it needs (three at most), broken at its spaces */
static void wrapped(int y, const char *s, int fg) {
    int w = (scr_w - 2 * MX) / CW;
    for(int r = 0; r < 3 && *s; r++) {
        char line[100];
        int n = (int)strlen(s);
        if(n > w) { for(n = w; n > 0 && s[n] != ' '; n--) ; if(n == 0) n = w; }
        snprintf(line, sizeof line, "%.*s", n, s);
        scr_str(MX, y + r * CH, scr_w - 2 * MX, line, fg, C_BACK);
        s += n;
        while(*s == ' ') s++;
    }
}

static void draw_list(void) {
    char line[200];
    int rows = list_rows(), tw = scr_w - MX - 6, h = rows * ROW_H;  /* (6 at the right: a margin, and the slider) */
    static const char *const none[2][VIEWS] = { {
        "No favourites yet. S searches the directory; F keeps a station found, or the one playing.",
        "Nothing found.", "No podcasts followed yet. S searches for them; F follows one found.", "Nothing found.",
        "It has no episodes that can be played." }, {
        "No favourites yet. Search finds stations in the directory; Keep keeps one found, or the one playing.",
        "Nothing found.", "No podcasts followed yet. Search finds them; Follow follows one found.", "Nothing found.",
        "It has no episodes that can be played." } };
    scr_rect(0, y_list + h, scr_w, y_panel - y_list - h, C_BACK);
    if(count[view] == 0) {
        scr_rect(0, y_list, scr_w, h, C_BACK);
        wrapped(y_list + ROW_H, none[have_touch][view], C_DIM);
        return;
    }
    for(int r = 0; r < rows; r++) {
        int i = top[view] + r, chosen = i == sel[view], bg = chosen ? C_SELECT : C_BACK, fg = chosen ? C_SELTEXT : C_TEXT;
        int y = y_list + r * ROW_H, ty = y + (ROW_H - CH) / 2;
        if(i >= count[view]) { scr_rect(0, y, scr_w, ROW_H, C_BACK); continue; }
        scr_rect(0, y, scr_w, ty - y, bg);
        scr_rect(0, ty + CH, scr_w, y + ROW_H - ty - CH, bg);
        scr_rect(0, ty, MX, CH, bg);
        scr_rect(MX + tw, ty, scr_w - MX - tw, CH, bg);
        if(view == V_EPS) {                     /* "07 Dec  51:47  its title" */
            const episode *e = &eps[i];
            char len[12] = "";
            if(e->seconds) snprintf(len, sizeof len, "%d:%02d", e->seconds / 60, e->seconds % 60);
            snprintf(line, sizeof line, "%-6.6s %6s  %s", e->date, len, e->title);
            scr_str(MX, ty, tw, line, fg, bg);
        } else {                                /* its name, and on the right "AAC 128 GB" or who makes it */
            const entry *e = &entries(view)[i];
            int iw = e->info[0] ? 12 * CW : 0;
            scr_str(MX, ty, tw - iw, e->name, fg, bg);
            if(iw) {
                snprintf(line, sizeof line, "%12.11s", e->info);
                scr_str(MX + tw - iw, ty, iw, line, chosen ? C_SELTEXT : C_DIM, bg);
            }
        }
    }
    if(count[view] > rows) {                    /* where the lines shown are in the whole list */
        int len = h * rows / count[view], at;
        if(len < 8) len = 8;
        at = (h - len) * top[view] / (count[view] - rows);
        scr_rect(scr_w - 3, y_list + at, 3, len, C_LINE);
    }
}

static void place(char *buf, size_t size) {     /* an episode: how far it has played, and how much is on the card */
    uint32_t have, total, at, bps = pinfo.frames_in && pinfo.rate ? (uint32_t)((uint64_t)pinfo.bytes_in * (uint32_t)pinfo.rate / pinfo.frames_in) : 0;
    buf[0] = 0;
    if(source_progress(&have, &total, &at) != 0 || bps == 0) return;
    if(total) snprintf(buf, size, "%lu:%02lu of about %lu:%02lu  (%lu%% on the card)", (unsigned long)(at / bps / 60u), (unsigned long)(at / bps % 60u),
                       (unsigned long)(total / bps / 60u), (unsigned long)(total / bps % 60u), (unsigned long)((uint64_t)have * 100u / total));
    else snprintf(buf, size, "%lu:%02lu", (unsigned long)(at / bps / 60u), (unsigned long)(at / bps % 60u));
}

static const char *const ask[] = { "", "Station: ", "Address: ", "Podcast: ", "Back (minutes, or a time 19:00): " };

static void draw_typed(void) {                  /* what is typed, above the keyboard */
    char line[400];
    int room = (scr_w - 2 * MX) / CW - 1 - (int)strlen(ask[typing]);
    snprintf(line, sizeof line, "%s%s_", ask[typing], typed_len > room ? typed + typed_len - room : typed);
    scr_rect(0, y_panel, scr_w, y_typed - y_panel, C_BACK);
    band(y_typed, TYPED_H, line, C_BRIGHT, C_PANEL);
}

static void draw_panel(void) {
    char line[400];
    const char *state = "Stopped";
    int colour = C_DIM, tw = scr_w - 2 * MX, bw = (tw - 14 * CW) / 2, y = y_panel + 2;
    if(osk_shown) { draw_typed(); return; }
    if(playing) {
        if(paused) state = "Paused", colour = C_WARN;
        else if(lost) state = sinfo.offline ? "No network" : "Rejoining", colour = C_WARN;
        else if(!said_format) state = "Opening", colour = C_WARN;
        else if(player_playing()) state = "Playing", colour = C_GOOD;
        else state = "Buffering", colour = C_WARN;
    }
    scr_rect(0, y_panel, scr_w, 1, C_LINE);
    scr_rect(0, y_panel + 1, scr_w, 1, C_PANEL);
    scr_rect(0, y, MX, 4 * CH, C_PANEL);
    scr_rect(scr_w - MX, y, MX, 4 * CH, C_PANEL);
    scr_rect(0, y + 4 * CH, scr_w, y_note - y - 4 * CH, C_PANEL);
    scr_str(MX, y, 10 * CW, state, colour, C_PANEL);
    scr_str(MX + 10 * CW, y, tw - 10 * CW, playing ? now.name : "", C_ACCENT, C_PANEL);
    line[0] = 0;
    if(playing == 2) place(line, sizeof line);
    else if(playing) {                          /* a station: its title; and how far behind its live end, if it is */
        int kept, behind = source_behind(&kept);
        if(behind >= 90) snprintf(line, sizeof line, "%d:%02d:%02d behind live (of %d:%02d kept)  %s", behind / 3600, behind / 60 % 60, behind % 60,
                                  kept / 3600, kept / 60 % 60, sinfo.title);
        else snprintf(line, sizeof line, "%s", sinfo.title[0] ? sinfo.title : sinfo.name);
    }
    scr_str(MX, y + CH, tw, line, C_BRIGHT, C_PANEL);
    line[0] = 0;
    if(playing && pinfo.dec != NULL && said_format) radio_format(line, sizeof line);
    else if(playing) snprintf(line, sizeof line, "%s", sinfo.url);
    scr_str(MX, y + 2 * CH, tw, line, C_TEXT, C_PANEL);
    /* "Buf ====  Vol ====  50%": 4 characters, a bar, 5, a bar (the one that is touched), 5 */
    y += 3 * CH;
    scr_str(MX, y, 4 * CW, "Buf", C_DIM, C_PANEL);
    scr_rect(MX + 4 * CW, y, bw, CH, C_PANEL);
    scr_bar(MX + 4 * CW, y, bw, playing ? player_buffered_ms() / 3 : 0, playing && !player_playing() ? C_WARN : C_GOOD, C_LINE);
    scr_str(MX + 4 * CW + bw, y, 5 * CW, " Vol", C_DIM, C_PANEL);
    vol_x = MX + 9 * CW + bw, vol_w = bw;
    scr_rect(vol_x, y, bw, CH, C_PANEL);
    scr_bar(vol_x, y, bw, muted ? 0 : *vol * 10, C_ACCENT, C_LINE);
    if(muted) snprintf(line, sizeof line, " off");
    else snprintf(line, sizeof line, "%3d%%", *vol);
    scr_str(vol_x + bw, y, MX + tw - vol_x - bw, line, C_TEXT, C_PANEL);

    if(typing) {                                /* (with no touch screen there is no keyboard: typed here, as radio.app) */
        int room = tw / CW - 1 - (int)strlen(ask[typing]);
        snprintf(line, sizeof line, "%s%s_", ask[typing], typed_len > room ? typed + typed_len - room : typed);
        band(y_note, NOTE_H, line, C_BRIGHT, C_BACK);
    } else band(y_note, NOTE_H, now_us() < note_until ? note : "", note_colour, C_BACK);
}

/* ---- the buttons: what radio.app's keys do, each a key's code ---- */
typedef struct { const char *cap; int code; } button;
#define ROW_MAX 7
static const button row_view[VIEWS][ROW_MAX] = {
    { { "Play", '\r' }, { "Search", 's' }, { "Address", 'a' }, { "Keep", 'f' }, { "Drop", 'd' }, { "Up", K_PUP }, { "Down", K_PDOWN } },
    { { "Play", '\r' }, { "Keep", 'f' }, { "Search", 's' }, { "Close", 27 }, { "Up", K_PUP }, { "Down", K_PDOWN } },
    { { "Open", '\r' }, { "Search", 's' }, { "Drop", 'd' }, { "Up", K_PUP }, { "Down", K_PDOWN } },
    { { "Open", '\r' }, { "Follow", 'f' }, { "Search", 's' }, { "Close", 27 }, { "Up", K_PUP }, { "Down", K_PDOWN } },
    { { "Play", '\r' }, { "Pause", ' ' }, { "-30 s", ',' }, { "+30 s", '.' }, { "Close", 27 }, { "Up", K_PUP }, { "Down", K_PDOWN } } };
static const button row_all[ROW_MAX] = {
    { "Stop", 'x' }, { "Vol -", '-' }, { "Vol +", '+' }, { "Mute", 'm' }, { "Rewind", 'b' }, { "Live", 'l' }, { "Quit", 'q' } };
static int btn_pressed = -1, btn_live;          /* row * 8 + its place, or -1; the buttons drawn as usable, a bit each */

static const button *buttons(int row, int *n) {
    const button *b = row ? row_all : row_view[view];
    for(*n = 0; *n < ROW_MAX && b[*n].cap != NULL; (*n)++) ;
    return b;
}

static int usable(int code) {                   /* would it do anything now? (one that would not is drawn dim) */
    switch(code) {
    case '\r': return count[view] > 0;
    case 'f':  return ((view == V_FOUND || view == V_PFOUND) && count[view]) || (playing == 1 && now.url[0] && view == V_FAVS);
    case 'd':  return count[view] > 0;
    case K_PUP: return top[view] > 0;
    case K_PDOWN: return top[view] + list_rows() < count[view];
    case 'x':  return playing;
    case ' ':  return playing && !sinfo.live;
    case ',': case '.': return playing == 2;
    case 'b': case 'l': return playing && source_behind(NULL) >= 0;
    default:   return 1;
    }
}

static void btn_box(int row, int i, int n, int *x, int *y, int *w, int *h) {
    int x0 = i * (scr_w - 1) / n, x1 = (i + 1) * (scr_w - 1) / n;
    *x = x0 + 1, *w = x1 - x0 - 1, *y = y_btn + row * BTN_H + 1, *h = BTN_H - 1;
}

static int live_now(void) {
    int n, bits = 0;
    for(int row = 0; row < 2; row++) {
        const button *b = buttons(row, &n);
        for(int i = 0; i < n; i++) if(usable(b[i].code)) bits |= 1 << (row * 8 + i);
    }
    return bits;
}

static void draw_button(int row, int i) {
    int n, x, y, w, h;
    const button *b = buttons(row, &n);
    btn_box(row, i, n, &x, &y, &w, &h);
    scr_label(x, y, w, h, b[i].cap, btn_pressed == row * 8 + i ? C_SELTEXT : btn_live & 1 << (row * 8 + i) ? C_TEXT : C_DIM,
              btn_pressed == row * 8 + i ? C_SELECT : C_BAR);
}

static void draw_buttons(void) {
    static const char *const keys[VIEWS][2] = {     /* the keys, for a keyboard (51 characters at most) */
        { "Enter play   S search   A address   D drop",     "Tab podcasts  X stop  +-M vol  B back  L live  Q" },
        { "Enter play   F keep it   Esc back   S search",   "X stop  +-M vol  B back  L live  Q quit" },
        { "Enter episodes   S search   D drop",             "Tab stations  X stop  +-M vol  B back  L live  Q" },
        { "Enter episodes   F follow it   Esc back",        "S search  X stop  +-M vol  B back  L live  Q quit" },
        { "Enter play   Esc back   Space pause   , . 30 s", "X stop   + - M volume   Q quit" } };
    int n;
    if(osk_shown) return;
    if(!have_touch) {
        for(int r = 0; r < 2; r++) band(y_btn + r * CH, CH, keys[view][r], C_TEXT, C_BAR);
        return;
    }
    btn_live = live_now();
    scr_rect(0, y_btn, scr_w, 2 * BTN_H + 1, C_LINE);       /* the outlines: what the faces leave */
    for(int row = 0; row < 2; row++) {
        buttons(row, &n);
        for(int i = 0; i < n; i++) draw_button(row, i);
    }
}

static void draw_all(void) {
    draw_tabs();
    draw_list();
    draw_panel();
    if(osk_shown) osk_draw();
    else draw_buttons();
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

static void move(int by) {
    int v = view, rows = list_rows();
    if(count[v] == 0) return;
    sel[v] += by;
    if(sel[v] < 0) sel[v] = 0;
    if(sel[v] >= count[v]) sel[v] = count[v] - 1;
    if(sel[v] < top[v]) top[v] = sel[v];
    if(sel[v] >= top[v] + rows) top[v] = sel[v] - rows + 1;
    dirty |= D_LIST;
}

static void scroll_to(int t) {                  /* the list drawn from its line t: the line chosen stays in sight */
    int v = view, rows = list_rows(), most = count[v] > rows ? count[v] - rows : 0;
    if(t > most) t = most;
    if(t < 0) t = 0;
    if(t == top[v]) return;
    top[v] = t;
    if(sel[v] < t) sel[v] = t;
    if(sel[v] >= t + rows) sel[v] = t + rows - 1;
    dirty |= D_LIST;
}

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
    dirty |= D_PANEL;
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
    dirty |= D_PANEL;
    printf("\n%s\n", name);
}

static void play_station(const entry *e) {
    begin(e->name);
    now = *e;
    playing = 1;
    source_open(e->url);
}

static void play_episode(const episode *e) {
    char path[260];
    radio_episode_path(e->url, dir, path, sizeof path);
    begin(e->title);
    playing = 2;
    source_open_episode(e->url, path);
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

/* ---- the keyboard, when something is to be typed and there is a touch screen to type it on ---- */
/* The keyboard is for a finger: it comes up when what is to be typed was asked for by a touch (the Search, Address
   and Rewind buttons), or when the screen is touched while something is being typed. Asked for from a keyboard's
   key (S, A, B), it is typed at that keyboard, in the notice's line as in radio.app, and the screen is left as it
   is (Peter, 8 December 2026: "If I enter search with the physical keyboard then can we not pop the OSK?"). */
static int by_touch, osk_wanted;

static void settle(void) {                      /* the keyboard put up or taken down, as typing now asks */
    int want = typing && have_touch && osk_wanted;
    if(want == osk_shown) return;
    osk_shown = want;
    if(want) {
        btn_pressed = -1;
        draw_typed();
        osk_open(0, y_osk, scr_w, KEYS_H, typing == T_BACK);
    } else dirty |= D_ALL;
}

/* ---- what the keys do ---- */
static void waiting(const char *what) {         /* a notice shown now: the next thing waits on the network */
    say(C_WARN, "%s", what);
    settle();
    if(dirty & D_ALL) draw_all();
    else draw_panel();
    dirty = 0;
    cmm2->poll();                               /* (a buffered panel's frame is sent from there) */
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
   directory is asked when there is a network, five times if it does not answer. */
static void play_named(void) {
    char err[160];
    entry e;
    int i, m;
    if(strstr(wanted, "://") != NULL) {
        memset(&e, 0, sizeof e);
        snprintf(e.url, sizeof e.url, "%s", wanted);
        snprintf(e.name, sizeof e.name, "%.90s", wanted);
        play_station(&e);
        return;
    }
    if((i = lib_named(wanted, favs, count[V_FAVS], LIB_OWN)) >= 0) {
        sel[V_FAVS] = i;
        move(0);
        play_station(&favs[i]);
        return;
    }
    if(cmm2->net_poll() == 1) {
        if(!wanted_told++) say(C_WARN, "No network: waiting for it, to find %s", wanted);
        note_until = now_us() + 3000000u;       /* (shown until there is one) */
        wanted_at = now_us() + 1000000u;
        return;
    }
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
    }
}

static void keep(void) {
    const entry *e = NULL;
    int podcast = view == V_PFOUND, n;
    entry *list = podcast ? subs : favs;
    const char *file = podcast ? podcasts_txt : stations_txt;
    if((view == V_FOUND || view == V_PFOUND) && count[view]) e = &found[sel[view]];
    else if(playing == 1 && now.url[0]) e = &now;       /* (an address typed, or a station found earlier) */
    if(e == NULL) { say(C_DIM, "Nothing here to keep"); return; }
    reload();
    n = count[podcast ? V_SUBS : V_FAVS];
    for(int i = 0; i < n; i++) if(!strcmp(list[i].url, e->url)) { say(C_TEXT, podcast ? "It is followed already" : "It is a favourite already"); return; }
    if(n >= FAVS) { say(C_BAD, "The list is full"); return; }
    list[n] = *e;
    if(lib_save(file, list, n + 1, podcast ? -1 : *vol) != 0) { say(C_BAD, "The list could not be written"); return; }
    reload();
    say(C_GOOD, podcast ? "Followed: %s" : "Kept as a favourite: %s", e->name);
    dirty |= D_LIST;
}

static void drop(void) {
    int podcast = view == V_SUBS, i = sel[view], n = count[view];
    entry *list = podcast ? subs : favs;
    if((view != V_FAVS && view != V_SUBS) || n == 0) return;
    say(C_TEXT, "Dropped: %s", list[i].name);
    memmove(&list[i], &list[i + 1], sizeof(entry) * (size_t)(n - i - 1));
    lib_save(podcast ? podcasts_txt : stations_txt, list, n - 1, podcast ? -1 : *vol);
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
    } else if(c == OSK_CLEAR) typed[typed_len = 0] = 0;
    else if((c == 8 || c == K_DEL) && typed_len > 0) typed[--typed_len] = 0;
    else if(c >= 32 && c < 127 && typed_len < (int)sizeof typed - 1) { typed[typed_len++] = (char)c; typed[typed_len] = 0; }
    dirty |= D_PANEL;
}

static void key(int c) {
    char path[260];
    awake();
    if(c == K_F12 || c == K_CTRLP) {            /* (while something is typed too: the keyboard's picture) */
        snprintf(path, sizeof path, "%sshot%02d.bmp", dir, ++shots);
        if(scr_save(path) == 0) printf("The screen is in %s\n", path);  /* (not on the screen: the next picture would show it) */
        else say(C_BAD, "The screen could not be written to %s", path);
        return;
    }
    if(typing) { typed_key(c); return; }
    if(c == 's' || c == 'S' || c == 'a' || c == 'A' || c == 'x' || c == 'X') wanted = NULL;    /* (-play's: given up for this) */
    switch(c) {
    case K_UP:    move(-1); break;
    case K_DOWN:  move(1); break;
    case K_PUP:   move(-list_rows()); break;
    case K_PDOWN: move(list_rows()); break;
    case K_HOME:  move(-10000); break;
    case K_END:   move(10000); break;
    case '\r': case '\n': enter(); break;
    case 27: case 8: back(); break;
    case '\t': case K_LEFT: case K_RIGHT:
        show(in_podcasts() ? V_FAVS : V_SUBS);
        break;
    case 's': case 'S':
        typing = in_podcasts() ? T_PODCASTS : T_STATIONS;
        osk_wanted = by_touch;
        typed[typed_len = 0] = 0;
        dirty |= D_PANEL;
        break;
    case 'a': case 'A': typing = T_ADDRESS; osk_wanted = by_touch; typed[typed_len = 0] = 0; dirty |= D_PANEL; break;
    case 'f': case 'F': keep(); break;
    case 'd': case 'D': case K_DEL: drop(); break;
    case 'x': case 'X': stop(); break;
    case '+': case '=': volume(5); break;
    case '-': case '_': volume(-5); break;
    case 'm': case 'M': volume(0); break;
    case ' ':
        if(playing && !sinfo.live) { player_pause(paused = !paused); dirty |= D_PANEL; }
        break;
    case ',': case '<': if(playing && source_seek(-30) == 0) dirty |= D_PANEL; break;
    case '.': case '>': if(playing && source_seek(30) == 0) dirty |= D_PANEL; break;
    case '[': if(playing && source_seek(-300) == 0) dirty |= D_PANEL; break;
    case ']': if(playing && source_seek(300) == 0) dirty |= D_PANEL; break;
    case 'l': case 'L':                         /* a station that was gone back in: its live end again */
        if(playing && source_behind(NULL) >= 0 && source_seek(100000) == 0) { say(C_TEXT, "At the live end"); dirty |= D_PANEL; }
        break;
    case 'b': case 'B':                         /* back by minutes, or to a time of day */
        if(playing && source_behind(NULL) >= 0) { typing = T_BACK; osk_wanted = by_touch; typed[typed_len = 0] = 0; dirty |= D_PANEL; }
        else say(C_DIM, "Only a station that keeps what it has sent can be gone back in");
        break;
    case 'q': case 'Q': quit = 1; break;
    default: break;
    }
}

/* ---- the touch screen ----
   One finger. Where it lands says what it is on (P_...), and that holds until it is lifted: a button or a key acts
   when the finger leaves it, if it is still on it; the buttons and the key that repeat (the volume's, Up and Down;
   Bsp) act at once and again while they are held. */
enum { P_NONE, P_TAB, P_LIST, P_VOL, P_BUTTON, P_KEY };
#define HOLD_FIRST 450000u                      /* a held button's first repeat, and the rest */
#define HOLD_NEXT  150000u
#define DRAG_START 8                            /* a finger has to move this far to be drawing the list along */

static int t_down, t_on, t_arg, t_x, t_y, t_x0, t_y0, t_top0, t_drag, t_acted, t_gone;
static uint64_t t_hold;
static struct { uint8_t down; int16_t x, y; } sim[16];      /* touches from the console, each taken in its turn */
static int sim_n, sim_down, sim_x, sim_y;

static void touch_key(int code) {               /* a button's key: what it asks to be typed is typed on the screen */
    by_touch = 1;
    key(code);
    by_touch = 0;
}

static int repeats(int code) { return code == '+' || code == '-' || code == K_PUP || code == K_PDOWN; }

static void set_volume(int x) {
    int v = vol_w > 0 ? (x - vol_x) * 100 / vol_w : 0;
    v = (v + 2) / 5 * 5;
    *vol = v < 0 ? 0 : v > 100 ? 100 : v;
    muted = 0;
    player_volume(*vol);
    dirty |= D_PANEL;
}

static void touch_down(int x, int y) {
    int n;
    t_down = 1, t_on = P_NONE, t_x0 = x, t_y0 = y, t_drag = t_acted = 0;
    t_hold = now_us() + HOLD_FIRST;
    if(chatty) printf("[touch] down %d, %d\n", x, y);
    if(osk_shown) {
        if(osk_press(x, y)) t_on = P_KEY;
    } else if(typing) { osk_wanted = 1; dirty |= D_PANEL; }    /* (being typed at a keyboard: a touch brings the keyboard up) */
    else if(y < TAB_H) { if(x < 2 * TAB_W) t_on = P_TAB, t_arg = x >= TAB_W; }
    else if(y >= y_list && y < y_list + list_rows() * ROW_H) t_on = P_LIST, t_top0 = top[view];
    else if(y >= y_btn) {
        int row = y >= y_btn + BTN_H, i;
        const button *b = buttons(row, &n);
        i = x * n / scr_w;
        t_on = P_BUTTON, t_arg = row * 8 + i;
        btn_pressed = t_arg;
        draw_button(row, i);
        if(repeats(b[i].code)) { touch_key(b[i].code); t_acted = 1; }
    } else if(y >= y_note - 2 * CH && y < y_note + NOTE_H / 2 && x >= vol_x - 2 * CW && x < vol_x + vol_w + 2 * CW) {
        t_on = P_VOL;                           /* (the bar is 4 pixels high: its line and half the next are its target) */
        set_volume(x);
    }
}

static void touch_held(int x, int y) {
    int n;
    uint64_t t = now_us();
    if(t_on == P_LIST) {
        int dy = y - t_y0;
        if(!t_drag && (dy >= DRAG_START || dy <= -DRAG_START)) t_drag = 1;
        if(t_drag) scroll_to(t_top0 - (dy >= 0 ? dy + ROW_H / 2 : dy - ROW_H / 2) / ROW_H);
    } else if(t_on == P_VOL) set_volume(x);
    else if(t >= t_hold) {
        if(t_on == P_BUTTON) {
            const button *b = buttons(t_arg >> 3, &n);
            if(!repeats(b[t_arg & 7].code)) return;
            touch_key(b[t_arg & 7].code);
        } else if(t_on == P_KEY && osk_held()) { typed_key(osk_held()); t_acted = 1; }
        else return;
        t_hold = t + HOLD_NEXT;
    }
}

static void touch_up(void) {
    int n, x = t_x, y = t_y;
    t_down = 0;
    if(chatty) printf("[touch] up %d, %d\n", x, y);
    if(t_on == P_TAB) {
        if(y < TAB_H + ROW_H && x < 2 * TAB_W && (x >= TAB_W) == t_arg) show(t_arg ? V_SUBS : V_FAVS);
    } else if(t_on == P_LIST && !t_drag) {      /* a line touched: chosen; the one chosen touched: played */
        int i = top[view] + (t_y0 - y_list) / ROW_H;
        if(i < count[view]) {
            if(i == sel[view]) enter();
            else { sel[view] = i; dirty |= D_LIST; }
        }
    } else if(t_on == P_VOL) printf("Volume %d\n", *vol);
    else if(t_on == P_BUTTON) {
        int row = t_arg >> 3, i = t_arg & 7, bx, by, bw, bh;
        const button *b = buttons(row, &n);
        int code = i < n ? b[i].code : 0;       /* (taken before the key changes the list, and with it the buttons) */
        btn_box(row, i, n, &bx, &by, &bw, &bh);
        btn_pressed = -1;
        if(i < n) draw_button(row, i);
        if(code && !t_acted && x >= bx - 1 && x <= bx + bw && y >= by - 1 && y <= by + bh) touch_key(code);
    } else if(t_on == P_KEY) {
        int c = osk_release(x, y);
        if(c && !t_acted) typed_key(c);
    }
    t_on = P_NONE;
}

static void set_touch(int on) {                 /* the screen laid out for a finger, or for a keyboard */
    if(on == have_touch) return;
    have_touch = on;
    layout();
    for(int v = 0; v < VIEWS; v++) {            /* (fewer lines, or more: the line chosen stays in sight) */
        if(sel[v] >= top[v] + list_rows()) top[v] = sel[v] - list_rows() + 1;
        if(top[v] + list_rows() > count[v]) top[v] = count[v] > list_rows() ? count[v] - list_rows() : 0;
    }
    dirty |= D_ALL;
}

static void touches(void) {                     /* 50 times a second */
    int t[3] = { -1, -1, 0 }, from_sim = 0;
    if(sim_n) {                                 /* one from the console */
        sim_down = sim[0].down, sim_x = sim[0].x, sim_y = sim[0].y;
        memmove(&sim[0], &sim[1], sizeof sim[0] * (size_t)--sim_n);
        from_sim = 1;
        if(!have_touch) { set_touch(1); return; }       /* (the first of them only changes the screen to a finger's) */
    }
    if(sim_down || from_sim) t[0] = sim_x, t[1] = sim_y, t[2] = sim_down;
    else if(have_touch && cmm2->size > offsetof(struct cmm2_services, touch)) cmm2->touch(t);
    if(t[2]) {
        t_gone = 0;
        t_x = t[0] < 0 ? 0 : t[0] >= scr_w ? scr_w - 1 : t[0];
        t_y = t[1] < 0 ? 0 : t[1] >= scr_h ? scr_h - 1 : t[1];
        if(awake() && !t_down) t_down = 1, t_on = P_NONE;       /* (a touch on a dimmed screen only brings it back: it may
                                                                   have landed on Stop or Quit) */
        else if(!t_down) touch_down(t_x, t_y);
        else touch_held(t_x, t_y);
    } else if(t_down && (from_sim || ++t_gone >= 2)) touch_up();     /* (a screen's own: gone for two readings) */
}

static int touch_uncal;                         /* the panel's touch is set up and not calibrated (the service's -3) */

static void find_touch(void) {                  /* is there a touch screen? (one on USB may be plugged in later) */
    int t[3], r = 0;
    if(ui_keys_only) return;
    if(cmm2->size > offsetof(struct cmm2_services, touch)) r = cmm2->touch(t);
    if(r > 0) set_touch(1);
    touch_uncal = r == -3;
}

/* A terminal's keys: the serial console's arrows and the rest come as escape sequences (a keyboard on the machine
   gives MMBasic's codes), so a byte 27 waits a moment for what follows it. ESC [ A B C D H F, ESC O A..., ESC [ n ~;
   and a terminal's mouse report, ESC [ < b ; x ; y M or m, which is a touch (the head of this file). */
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
    if(esc[2] == '<') {
        int b = 0, x = 0, y = 0;
        if((c == 'M' || c == 'm') && sscanf(esc + 3, "%d;%d;%d", &b, &x, &y) == 3 && sim_n < (int)(sizeof sim / sizeof sim[0])) {
            sim[sim_n].down = c == 'M', sim[sim_n].x = (int16_t)x, sim[sim_n].y = (int16_t)y;
            sim_n++;
        }
    } else if(c == '~') {
        int n = atoi(esc + 2);
        key(n == 1 || n == 7 ? K_HOME : n == 4 || n == 8 ? K_END : n == 5 ? K_PUP : n == 6 ? K_PDOWN : n == 3 ? K_DEL : n == 24 ? K_F12 : -1);
    } else key(c == 'A' ? K_UP : c == 'B' ? K_DOWN : c == 'C' ? K_RIGHT : c == 'D' ? K_LEFT : c == 'H' ? K_HOME : c == 'F' ? K_END : -1);
}

int ui_run(const char *datadir, int *volume_kept, int verbose) {
    uint64_t t, t_poll = 0, t_keys = 0, t_panel = 0, t_stat = 0, t_find = 0;
    int c;
    if(scr_open() != 0) return -1;
    dir = datadir;
    vol = volume_kept;
    chatty = verbose;
    snprintf(stations_txt, sizeof stations_txt, "%sstations.txt", dir);
    snprintf(podcasts_txt, sizeof podcasts_txt, "%spodcasts.txt", dir);
    cmm2->con_screen(0);                        /* what is printed goes to the serial console only from here */
    source_fetch_idle = pump;
    reload();
    find_touch();
    layout();
    show(V_FAVS);
    if(touch_uncal) {                           /* (said until something else is: the screen is dead until it is done) */
        say(C_BAD, "Touch not calibrated: Quit, then GUI CALIBRATE");
        note_until = now_us() + 3600000000u;
    } else if(radio_clock_unset()) {            /* (the searches and the HTTPS stations fail on their certificates' dates) */
        say(C_WARN, "Clock not set, so HTTPS will fail: OPTION TIMEZONE");
        note_until = now_us() + 60000000u;
    }
    wanted = ui_play;
    dimmed = 0;
    input_at = now_us();
    while(!quit) {
        pump();
        t = now_us();
        if(wanted != NULL && !(dirty & D_ALL) && t >= wanted_at) play_named();    /* (once the screen has been drawn) */
        if(t - t_poll >= 2000) {                /* (often: a Bluetooth speaker is fed by the firmware's poll) */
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
            touches();
            dim();
        }
        if(!have_touch && t - t_find >= 1000000u) { find_touch(); t_find = t; }
        settle();
        if(dirty & D_ALL) draw_all();
        else {
            if(dirty & D_LIST) draw_list();
            if((dirty & D_PANEL) || t - t_panel >= 250000) {
                draw_panel();
                t_panel = t;
                if((long)(time(NULL) / 60) != clock_shown) draw_clock();
            }
            if(have_touch && !osk_shown && live_now() != btn_live) draw_buttons();
        }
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
