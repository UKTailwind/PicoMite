/* ui.c: radio.app's screens (step 4 of docs/Internet_Radio_Study.md). MIT License, as pmimg.h.

   One screen, the same on every machine (320 pixels wide: screen.h), drawn on the machine's own display and worked
   from its keyboard or the serial console:

     Stations | Podcasts, and where one is within them (a search's results, a podcast's episodes)
     the list: the favourites, the stations found, the podcasts followed or found, a podcast's episodes
     what is playing: its state, name, title or place, format, the sound in hand and the volume
     a line for notices and for what is typed
     the keys

   What plays goes on while the lists are looked through: the one loop here pumps the source and the player, takes
   the keys and draws what has changed. A search or a feed is read by source_fetch, which waits; its idle hook pumps
   the sound meanwhile. What the text menus print is still printed, to the serial console only (con_screen). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "radio.h"
#include "screen.h"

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
static entry now;

/* The rows of the grid (screen.h: 53 cells across; 20 rows on 320x240, 26 on the PicoCalc's 320x320):
     0                 Stations | Podcasts, and where one is within them
     1 ...             the list (11 rows of 20, 17 of 26)
     rows - 8          a rule
     rows - 7 ... - 4  what is playing: state and name; title or place; format; the sound in hand and the volume
     rows - 3          a notice, or what is typed
     rows - 2, - 1     the keys */
static int list_rows(void) { return scr_rows - 9; }
#define R_TABS  0
#define R_LIST  1
#define R_PANEL (scr_rows - 7)
#define R_NOTE  (scr_rows - 3)
#define R_KEYS  (scr_rows - 2)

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

static void draw_tabs(void) {
    int podcasts = view == V_SUBS || view == V_PFOUND || view == V_EPS;
    scr_text(0, R_TABS, 10, " Stations", podcasts ? C_DIM : C_BACK, podcasts ? C_BAR : C_ACCENT);
    scr_text(10, R_TABS, 10, " Podcasts", podcasts ? C_BACK : C_DIM, podcasts ? C_ACCENT : C_BAR);
    scr_fill(20, R_TABS, 1, 1, C_BAR);
    scr_text(21, R_TABS, scr_cols - 21, crumb[view], C_TEXT, C_BAR);
}

/* s over as many rows as it needs (three at most), broken at its spaces */
static void wrapped(int row, const char *s, int fg) {
    int w = scr_cols - 2;
    for(int r = 0; r < 3 && *s; r++) {
        char line[80];
        int n = (int)strlen(s);
        if(n > w) { for(n = w; n > 0 && s[n] != ' '; n--) ; if(n == 0) n = w; }
        snprintf(line, sizeof line, "%.*s", n, s);
        scr_text(1, row + r, w, line, fg, C_BACK);
        s += n;
        while(*s == ' ') s++;
    }
}

static void draw_list(void) {
    char line[200];
    int rows = list_rows(), w = scr_cols - 2;
    static const char *const none[VIEWS] = {
        "No favourites yet. S searches the directory; F keeps a station found, or the one playing.",
        "Nothing found.", "No podcasts followed yet. S searches for them; F follows one found.", "Nothing found.",
        "It has no episodes that can be played." };
    if(count[view] == 0) {
        scr_fill(0, R_LIST, scr_cols, rows, C_BACK);
        wrapped(R_LIST + 1, none[view], C_DIM);
        return;
    }
    for(int r = 0; r < rows; r++) {
        int i = top[view] + r, chosen = i == sel[view], bg = chosen ? C_SELECT : C_BACK, fg = chosen ? C_SELTEXT : C_TEXT;
        if(i >= count[view]) { scr_fill(0, R_LIST + r, scr_cols, 1, C_BACK); continue; }
        scr_fill(0, R_LIST + r, 1, 1, bg);
        scr_fill(scr_cols - 1, R_LIST + r, 1, 1, bg);
        if(view == V_EPS) {                     /* "07 Dec  51:47  its title" */
            const episode *e = &eps[i];
            char len[12] = "";
            if(e->seconds) snprintf(len, sizeof len, "%d:%02d", e->seconds / 60, e->seconds % 60);
            snprintf(line, sizeof line, "%-6.6s %6s  %s", e->date, len, e->title);
            scr_text(1, R_LIST + r, w, line, fg, bg);
        } else {                                /* its name, and on the right "AAC 128 GB" or who makes it */
            const entry *e = &entries(view)[i];
            int iw = e->info[0] ? 12 : 0;
            scr_text(1, R_LIST + r, w - iw, e->name, fg, bg);
            if(iw) {
                snprintf(line, sizeof line, "%12.11s", e->info);
                scr_text(1 + w - iw, R_LIST + r, iw, line, chosen ? C_SELTEXT : C_DIM, bg);
            }
        }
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

static void draw_panel(void) {
    char line[300];
    const char *state = "Stopped";
    int colour = C_DIM, w = scr_cols - 2, bw = (w - 13) / 2;
    if(playing) {
        if(paused) state = "Paused", colour = C_WARN;
        else if(!said_format) state = last_st == SRC_WAIT ? "Rejoining" : "Opening", colour = C_WARN;
        else if(player_playing()) state = "Playing", colour = C_GOOD;
        else state = "Buffering", colour = C_WARN;
    }
    scr_hline(R_PANEL - 1, C_LINE, C_BACK);
    scr_fill(0, R_PANEL, 1, 4, C_PANEL);
    scr_fill(scr_cols - 1, R_PANEL, 1, 4, C_PANEL);
    scr_text(1, R_PANEL, 10, state, colour, C_PANEL);
    scr_text(11, R_PANEL, w - 10, playing ? now.name : "", C_ACCENT, C_PANEL);
    line[0] = 0;
    if(playing == 2) place(line, sizeof line);
    else if(playing) {                          /* a station: its title; and how far behind its live end, if it is */
        int kept, behind = source_behind(&kept);
        if(behind >= 90) snprintf(line, sizeof line, "%d:%02d:%02d behind live (of %d:%02d kept)  %s", behind / 3600, behind / 60 % 60, behind % 60,
                                  kept / 3600, kept / 60 % 60, sinfo.title);
        else snprintf(line, sizeof line, "%s", sinfo.title[0] ? sinfo.title : sinfo.name);
    }
    scr_text(1, R_PANEL + 1, w, line, C_BRIGHT, C_PANEL);
    line[0] = 0;
    if(playing && pinfo.dec != NULL && said_format) radio_format(line, sizeof line);
    else if(playing) snprintf(line, sizeof line, "%s", sinfo.url);
    scr_text(1, R_PANEL + 2, w, line, C_TEXT, C_PANEL);
    /* "Buf ====      Vol ====   50%": 4 + bw + 5 + bw + 4 cells */
    scr_text(1, R_PANEL + 3, 4, "Buf", C_DIM, C_PANEL);
    scr_fill(5, R_PANEL + 3, bw, 1, C_PANEL);
    scr_bar(5, R_PANEL + 3, bw, playing ? player_buffered_ms() / 3 : 0, playing && !player_playing() ? C_WARN : C_GOOD, C_LINE);
    scr_text(5 + bw, R_PANEL + 3, 5, " Vol", C_DIM, C_PANEL);
    scr_fill(10 + bw, R_PANEL + 3, bw, 1, C_PANEL);
    scr_bar(10 + bw, R_PANEL + 3, bw, muted ? 0 : *vol * 10, C_ACCENT, C_LINE);
    if(muted) snprintf(line, sizeof line, " off");
    else snprintf(line, sizeof line, "%3d%%", *vol);
    scr_text(10 + 2 * bw, R_PANEL + 3, scr_cols - 1 - (10 + 2 * bw), line, C_TEXT, C_PANEL);

    if(typing) {
        static const char *const ask[] = { "", "Station: ", "Address: ", "Podcast: ", "Back (minutes, or a time 19:00): " };
        int room = scr_cols - 3 - (int)strlen(ask[typing]);
        snprintf(line, sizeof line, "%s%s_", ask[typing], typed_len > room ? typed + typed_len - room : typed);
        scr_text(1, R_NOTE, scr_cols - 2, line, C_BRIGHT, C_BACK);
    } else scr_text(1, R_NOTE, scr_cols - 2, now_us() < note_until ? note : "", note_colour, C_BACK);
    scr_fill(0, R_NOTE, 1, 1, C_BACK);
    scr_fill(scr_cols - 1, R_NOTE, 1, 1, C_BACK);
}

static void draw_keys(void) {
    static const char *const keys[VIEWS][2] = {     /* (51 characters at most) */
        { "Enter play   S search   A address   D drop",     "Tab podcasts  X stop  +-M vol  B back  L live  Q" },
        { "Enter play   F keep it   Esc back   S search",   "X stop  +-M vol  B back  L live  Q quit" },
        { "Enter episodes   S search   D drop",             "Tab stations  X stop  +-M vol  B back  L live  Q" },
        { "Enter episodes   F follow it   Esc back",        "S search  X stop  +-M vol  B back  L live  Q quit" },
        { "Enter play   Esc back   Space pause   , . 30 s", "X stop   + - M volume   Q quit" } };
    for(int r = 0; r < 2; r++) {
        scr_fill(0, R_KEYS + r, 1, 1, C_BAR);
        scr_text(1, R_KEYS + r, scr_cols - 1, keys[view][r], C_TEXT, C_BAR);
    }
}

static void draw_all(void) {
    draw_tabs();
    draw_list();
    draw_panel();
    draw_keys();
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
    memset(&now, 0, sizeof now);
    snprintf(now.name, sizeof now.name, "%s", name);
    last_st = -1;
    said_format = 0;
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
    if(st != last_st) {
        if(st == SRC_FAILED) { say(C_BAD, "Cannot play it: %s", sinfo.error); stop(); return; }
        if(st == SRC_WAIT) say(C_WARN, "Lost it (%s): trying again", sinfo.error);
        last_st = st;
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
    draw_panel();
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
    } else if((c == 8 || c == K_DEL) && typed_len > 0) typed[--typed_len] = 0;
    else if(c >= 32 && c < 127 && typed_len < (int)sizeof typed - 1) { typed[typed_len++] = (char)c; typed[typed_len] = 0; }
    dirty |= D_PANEL;
}

static void key(int c) {
    char path[260];
    if(typing) { typed_key(c); return; }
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
        show(view == V_SUBS || view == V_PFOUND || view == V_EPS ? V_FAVS : V_SUBS);
        break;
    case 's': case 'S':
        typing = view == V_SUBS || view == V_PFOUND || view == V_EPS ? T_PODCASTS : T_STATIONS;
        typed[typed_len = 0] = 0;
        dirty |= D_PANEL;
        break;
    case 'a': case 'A': typing = T_ADDRESS; typed[typed_len = 0] = 0; dirty |= D_PANEL; break;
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
        if(playing && source_behind(NULL) >= 0) { typing = T_BACK; typed[typed_len = 0] = 0; dirty |= D_PANEL; }
        else say(C_DIM, "Only a station that keeps what it has sent can be gone back in");
        break;
    case 'q': case 'Q': quit = 1; break;
    case K_F12: case K_CTRLP:
        snprintf(path, sizeof path, "%sshot%02d.bmp", dir, ++shots);
        if(scr_save(path) == 0) printf("The screen is in %s\n", path);  /* (not on the screen: the next picture would show it) */
        else say(C_BAD, "The screen could not be written to %s", path);
        break;
    default: break;
    }
}

/* A terminal's keys: the serial console's arrows and the rest come as escape sequences (a keyboard on the machine
   gives MMBasic's codes), so a byte 27 waits a moment for what follows it. ESC [ A B C D H F, ESC O A..., ESC [ n ~. */
static char esc[8];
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
    if(esc_n < 3 || (c >= '0' && c <= '9') || c == ';') return;
    esc[esc_n] = 0;
    esc_n = 0;
    if(c == '~') {
        int n = atoi(esc + 2);
        key(n == 1 || n == 7 ? K_HOME : n == 4 || n == 8 ? K_END : n == 5 ? K_PUP : n == 6 ? K_PDOWN : n == 3 ? K_DEL : n == 24 ? K_F12 : -1);
    } else key(c == 'A' ? K_UP : c == 'B' ? K_DOWN : c == 'C' ? K_RIGHT : c == 'D' ? K_LEFT : c == 'H' ? K_HOME : c == 'F' ? K_END : -1);
}

int ui_run(const char *datadir, int *volume_kept, int verbose) {
    uint64_t t, t_keys = 0, t_panel = 0, t_stat = 0;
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
    show(V_FAVS);
    while(!quit) {
        pump();
        t = now_us();
        if(t - t_keys >= 20000) {
            t_keys = t;
            if(cmm2->poll()) { ended_program = 1; break; }
            while((c = cmm2->con_getc()) >= 0) take(c);
            if(esc_n && now_us() - esc_at > 80000) {                       /* Esc with nothing after it (or half a sequence) */
                int alone = esc_n == 1;
                esc_n = 0;
                if(alone) key(27);
            }
        }
        if(dirty & D_ALL) draw_all();
        else {
            if(dirty & D_LIST) draw_list();
            if((dirty & D_PANEL) || t - t_panel >= 250000) { draw_panel(); t_panel = t; }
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
