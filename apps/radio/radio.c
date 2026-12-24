/* radio.c: radio.app, an internet radio and podcast player for the PicoMite and the Colour Maximite 2
   (docs/Internet_Radio_Study.md). MIT License, as pmimg.h; the decoders and libcurl, mbedTLS and zlib keep their own.

     RUN "radio.app"                                               its menus: favourites, search, podcasts
     RUN "radio.app", "http://stream.example.com/live.mp3"         (the PicoMite: the arguments are one string)
     RUN "radio.app", https://example.com/station.pls -vol 60      (the CMM2: as typed)
     RUN "radio.app", "-play BBC Radio 4"                          its menus, and that station playing (both machines)

     radio [ADDRESS|FILE | -play STATION] [-vol 0-100] [-back MINUTES] [-text] [-keys] [-v] [-k] [-ca FILE] [-t SECONDS] [-n] [-f] [-w OUT.WAV] [-bw BITS]

   ADDRESS is a station's stream (MP3 or AAC, over HTTP or HTTPS, with or without ICY titles; or HLS), a .m3u or
   .pls playlist that leads to one, or an MP3 or AAC file on a server; FILE is one on the card. With neither, the
   screens (ui.c; -text: the same as questions at the console, which is all a PC build has): the favourite stations
   (stations.txt beside the app, with the volume as it was left), the directory's search, and podcasts (those followed
   in podcasts.txt; an episode is downloaded to the folder pod beside the app and played as it arrives).
   While it plays:  + and -  the volume      M  mute       Space  pause (a file or an episode)
                    , and .  back and on 30 s (an episode)  F  keep the station as a favourite
                    I  what is playing      Q or Esc  stop (Ctrl-C ends the program)
     -play STATION  the screens, with that station playing: a favourite of that name, or else the directory's (the words
               up to the next option; or an address). With no network yet it is waited for: for OPTION AUTORUN
     -v        a line of figures each second (-v -v: libcurl's own account of each connection as well)
     -k        certificates are not checked
     -ca FILE  the CA bundle (default: cacert.pem beside the app, then A:/, B:/, A:/curl/, B:/curl/); with none
               found, certificates are not checked, and it says so
     -bw BITS  the highest bit rate taken from an HLS station that offers several (default 400000)
     -back N   an HLS station that keeps what it has sent (the BBC's keep six hours) is begun N minutes behind its
               live end: a concert from its start. While it plays, , and . go back and on 30 s, [ and ] five minutes,
               and L goes to the live end
     -t N      stops after N seconds, with the totals: for tests
     -n        no sound, but the stream taken at the rate sound would take it; -f as fast as it comes (a file)
     -w FILE   what is played is also written as a WAV */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <sys/stat.h>
#include "radio.h"

#ifdef HOST
static int stop_asked(void) { return 0; }
static int key(void) { return -1; }
static uint32_t heap_room(void) { return 64u << 20; }
#define mallinfo mallinfo2
#else
static int stop_asked(void) { return cmm2->poll(); }
static int key(void) { return cmm2->con_getc(); }
static uint32_t heap_room(void) { return cmm2_start->heap_size; }
#endif
extern int hls_max;                             /* source.c */

#ifndef HOST
/* The clock, by NTP in OPTION TIMEZONE's hours from UTC (the firmware's clock_ntp, on both machines; Peter, 8 December
   2026), before anything plays: B's "19:00" reads it, and so do the certificates' dates. The firmware leaves it alone
   with OPTION TIMEZONE OFF (and the PicoMite with an RTC configured); one older than the service (the PicoMite's
   8.00.00RC2, the CMM2's services 23) has none, and the clock is as it was. */
static void clock_by_ntp(void) {
    if(cmm2->size > offsetof(struct cmm2_services, clock_ntp) && cmm2->clock_ntp(3000) == -4)
        printf("The clock was not set by NTP: %s\n", cmm2->io_error());
    if(radio_clock_unset())
        puts("The clock is not set, so HTTPS stations and the searches will fail (their certificates' dates are checked): "
             "set it with OPTION TIMEZONE, an RTC, or DATE$ and TIME$");
}
#endif

/* Has the machine's clock been set? A board with no RTC and no NTP at power-up (OPTION TIMEZONE OFF) starts at
   1 January 2024, and every certificate then "starts in the future": the searches and the HTTPS stations fail, with
   nothing to say why (Peter's WebMiteRP2350USB, 8 December 2026). The screens say so. */
int radio_clock_unset(void) {
#ifdef HOST
    return 0;
#else
    int t[6];
    cmm2->datetime(t);
    return t[0] < 2026;
#endif
}

/* The stack's high-water mark, for sizing it (the PicoComputer 3 takes it from 90 KB of SRAM that the sound and the
   hot code also want): the stack below main is painted at the start, and read with the totals. */
#ifndef APP_STACK
#define APP_STACK 0
#endif
static uintptr_t stack_top, stack_low;

static void __attribute__((noinline)) stack_paint(void) {
    volatile uint8_t here = 0;
    volatile uint8_t *p = (volatile uint8_t *)((uintptr_t)&here - 256);
    while(stack_low && (uintptr_t)p >= stack_low) *p-- = 0xA5;
    (void)here;
}

static unsigned stack_used(void) {
    volatile uint8_t *p = (volatile uint8_t *)stack_low;
    if(!stack_low) return 0;
    while((uintptr_t)p < stack_top && *p == 0xA5) p++;
    return (unsigned)(stack_top - (uintptr_t)p);
}

#ifndef VOLUME_FIRST                            /* the volume before any is kept in stations.txt (radiocalc's: its make.py) */
#define VOLUME_FIRST 50
#endif
static int volume = -1, muted, verbose, limit, out = OUT_SOUND, ended_program, text_only;
int ui_keys_only;                               /* -keys: the screens as a keyboard's, though there is a touch screen */
const char *ui_play;                            /* -play */
static char datadir[200], stations_txt[220], podcasts_txt[220], play_name[300];
entry favs[FAVS], subs[FAVS], found[FOUND];     /* (ui.c's too) */
episode eps[EPS];

static const char *find_ca(const char *given) {
    static char path[300];
    static const char *const places[] = { "A:/cacert.pem", "B:/cacert.pem", "A:/curl/cacert.pem", "B:/curl/cacert.pem" };
    struct stat st;
    if(given != NULL) return given;
    snprintf(path, sizeof path, "%scacert.pem", datadir);
    if(stat(path, &st) == 0) return path;
    for(size_t i = 0; i < sizeof places / sizeof places[0]; i++)
        if(stat(places[i], &st) == 0) return places[i];
    return NULL;
}

/* a line typed at the console: its length, or -1 if Ctrl-C ended the program */
static int readline(const char *prompt, char *buf, int size) {
    int n = 0;
    printf("%s", prompt);
    fflush(stdout);
#ifdef HOST
    if(fgets(buf, size, stdin) == NULL) { ended_program = 1; return -1; }
    buf[n = (int)strcspn(buf, "\r\n")] = 0;
#else
    for(;;) {
        int c = cmm2->con_getc();
        if(c < 0) {
            if(cmm2->poll()) { ended_program = 1; puts(""); return -1; }
            continue;
        }
        if(c == '\r' || c == '\n') break;
        if((c == 8 || c == 127) && n > 0) { n--; printf("\b \b"); }
        else if(c >= 32 && c < 127 && n < size - 1) { buf[n++] = (char)c; putchar(c); }
        fflush(stdout);
    }
    buf[n] = 0;
    puts("");
#endif
    return n;
}

const char *radio_format(char *buf, size_t size) {
    int kbps = pinfo.frames_in > 0 && pinfo.rate > 0 ? (int)((uint64_t)pinfo.bytes_in * 8u * (uint32_t)pinfo.rate / pinfo.frames_in / 1000u) : 0;
    const char *what = pinfo.dec->kind == KIND_MP3 ? "MP3" : (pinfo.flags & FLAG_PS) ? "HE-AAC v2" : (pinfo.flags & FLAG_SBR) ? "HE-AAC" : "AAC";
    snprintf(buf, size, "%s, %d Hz %s, %d kbit/s (%s)", what, pinfo.rate, pinfo.channels == 1 ? "mono" : "stereo",
             sinfo.icy_br > 0 ? sinfo.icy_br : kbps, pinfo.dec->name);
    return buf;
}

/* how far an episode has got: played, in all (from the bytes and the mean bit rate), and how much is on the card */
static void progress(void) {
    uint32_t have, total, at, bps = pinfo.frames_in && pinfo.rate ? (uint32_t)((uint64_t)pinfo.bytes_in * (uint32_t)pinfo.rate / pinfo.frames_in) : 0;
    int kept, behind = source_behind(&kept);
    if(behind >= 0) {                           /* a live HLS station: how far behind its live end, of what it keeps */
        printf("%d:%02d behind the live end (it keeps %d:%02d:%02d)\n", behind / 60, behind % 60, kept / 3600, kept / 60 % 60, kept % 60);
        return;
    }
    if(source_progress(&have, &total, &at) != 0 || bps == 0) return;
    printf("%lu:%02lu played", (unsigned long)(at / bps / 60u), (unsigned long)(at / bps % 60u));
    if(total) printf(" of about %lu:%02lu, %lu%% of it on the card", (unsigned long)(total / bps / 60u), (unsigned long)(total / bps % 60u), (unsigned long)((uint64_t)have * 100u / total));
    puts("");
}

static void keep(const entry *e) {
    int n = lib_load(stations_txt, favs, FAVS);
    for(int i = 0; i < n; i++) if(!strcmp(favs[i].url, e->url)) { puts("It is a favourite already"); return; }
    if(n >= FAVS) { puts("The favourites are full"); return; }
    favs[n] = *e;
    puts(lib_save(stations_txt, favs, n + 1, volume) == 0 ? "Kept as a favourite" : "The favourites could not be written");
}

/* Plays an address or a file (path NULL), or an episode (its address downloaded to path), until it ends, fails or
   is stopped. fav: what F keeps, or NULL. Returns 0, or 1 if it could not be played. */
static int play(const char *url, const char *path, const entry *fav) {
    char buf[160];
    int st, last_st = -1, said_format = 0, said_playing = -1, pause = 0, c, failed = 0, lost = 0, last_fails = 0, last_offline = 0;
    uint64_t t0, now, t_poll = 0, t_stat = 0, last_us = 0, gap, worst_gap = 0, t_loop;
    uint32_t last_bytes = 0;

    player_reset();
    player_volume(muted ? 0 : volume);
    if(path != NULL) source_open_episode(url, path);
    else source_open(url);
    t0 = t_loop = now_us();
    for(;;) {
        st = source_pump();
        player_step();
        now = now_us();
        gap = now - t_loop;                     /* the longest the loop was away: what the sound ring must cover */
        t_loop = now;
        if(gap > worst_gap && player_playing()) worst_gap = gap;
        if(st != last_st || (st == SRC_WAIT && (sinfo.fails != last_fails || sinfo.offline != last_offline))) {
            if(st == SRC_OPENING && last_st != SRC_WAIT) printf("Opening %s\n", sinfo.url);
            else if(st == SRC_STREAM && lost) { puts("Joined again"); lost = 0; }
            else if(st == SRC_STREAM && sinfo.connects <= 1 && sinfo.name[0]) printf("Station: %s%s%s%s\n", sinfo.name, sinfo.genre[0] ? " (" : "", sinfo.genre, sinfo.genre[0] ? ")" : "");
            else if(st == SRC_WAIT) {
                if(!sinfo.offline) printf("Lost it (%s): trying again in %d s\n", sinfo.error, sinfo.wait_s);
                else if(!last_offline) puts("No network: waiting for it");
                lost = 1;
            } else if(st == SRC_FAILED) { printf("Cannot play it: %s\n", sinfo.error); failed = 1; break; }
            last_st = st;
            last_fails = sinfo.fails;
            last_offline = sinfo.offline;
        }
        if(!said_format && pinfo.dec != NULL && pinfo.decoded >= 3) { printf("%s\n", radio_format(buf, sizeof buf)); said_format = 1; if(path || source_behind(NULL) >= 90) progress(); }
        if(sinfo.title_changed) { sinfo.title_changed = 0; printf("Title: %s\n", sinfo.title); }
        if(sinfo.stepped) { printf("The link is too slow for it: its %d kbit/s stream now\n", sinfo.stepped); sinfo.stepped = 0; }
        if(out != OUT_NONE && player_playing() != said_playing && said_format) {
            if(verbose || (said_playing == 1 && !pinfo.ended)) puts(player_playing() ? "Playing" : "Buffering");   /* (not the first wait) */
            said_playing = player_playing();
        }
        if(pinfo.why != NULL && !pinfo.ended) { printf("Cannot play it: %s\n", pinfo.why); failed = 1; break; }
        if(pinfo.ended) break;
        if(now - t_poll >= 2000) {              /* (often: a Bluetooth speaker is fed by the firmware's poll) */
            t_poll = now;
            if(stop_asked()) { ended_program = 1; break; }
            while((c = key()) >= 0) {
                if(c == '+' || c == '=') volume = volume >= 95 ? 100 : volume + 5;
                else if(c == '-' || c == '_') volume = volume <= 5 ? 0 : volume - 5;
                else if(c == 'm' || c == 'M') muted = !muted;
                else if(c == 'q' || c == 'Q' || c == 27) { pinfo.ended = 2; break; }
                else if(c == ' ' && !sinfo.live) { player_pause(pause = !pause); puts(pause ? "Paused" : "Playing"); continue; }
                else if((c == ',' || c == '<' || c == 0x82) && source_seek(-30) == 0) { progress(); continue; }
                else if((c == '.' || c == '>' || c == 0x83) && source_seek(30) == 0) { progress(); continue; }
                else if(c == '[' && source_seek(-300) == 0) { progress(); continue; }
                else if(c == ']' && source_seek(300) == 0) { progress(); continue; }
                else if((c == 'l' || c == 'L') && source_seek(100000) == 0) { progress(); continue; }
                else if((c == 'f' || c == 'F') && fav != NULL) { keep(fav); continue; }
                else if(c == 'i' || c == 'I') {
                    if(sinfo.name[0]) printf("Station: %s\n", sinfo.name);
                    if(sinfo.title[0]) printf("Title: %s\n", sinfo.title);
                    if(pinfo.dec != NULL) printf("%s\n", radio_format(buf, sizeof buf));
                    progress();
                    continue;
                } else continue;
                player_volume(muted ? 0 : volume);
                printf("Volume %d%s\n", volume, muted ? " (muted)" : "");
            }
            if(pinfo.ended) break;
        }
        if(now - t_stat >= 1000000u) {
            if(verbose && t_stat)
                printf("[%4lu s] in %3lu KB/s, stream %3d KB, sound %4d ms, cpu %2lu%%, trim %+d, underruns %lu%s\n",
                       (unsigned long)((now - t0) / 1000000u), (unsigned long)((sinfo.bytes - last_bytes) / 1024u), player_stream_bytes() >> 10,
                       player_buffered_ms(), (unsigned long)((pinfo.decode_us - last_us) / 10000u), pinfo.trim_ppm, (unsigned long)pinfo.underruns,
                       player_playing() ? "" : " (not playing)");
            last_bytes = sinfo.bytes;
            last_us = pinfo.decode_us;
            t_stat = now;
        }
        if(limit && now - t0 >= (uint64_t)limit * 1000000u) break;
    }
    now = now_us();
    if(limit || verbose) {
        struct mallinfo mi = mallinfo();
        uint32_t ms = (uint32_t)((now - t0) / 1000u);
        printf("Totals: %lu.%lu s, %lu bytes in, %lu frames decoded (%lu.%lu s of sound), %lu s played\n", (unsigned long)(ms / 1000u), (unsigned long)(ms / 100u % 10u),
               (unsigned long)sinfo.bytes, (unsigned long)pinfo.decoded,
               (unsigned long)(pinfo.rate ? pinfo.frames_in / (uint32_t)pinfo.rate : 0), (unsigned long)(pinfo.rate ? pinfo.frames_in * 10u / (uint32_t)pinfo.rate % 10u : 0),
               (unsigned long)((pinfo.frames_out - (uint32_t)((uint64_t)player_buffered_ms() * (uint32_t)pinfo.out_rate / 1000u)) / (uint32_t)pinfo.out_rate));
        printf("  decoder errors %lu, bytes passed over %lu, underruns %lu, fill calls %lu, connections %lu, drops %lu\n", (unsigned long)pinfo.errors,
               (unsigned long)pinfo.junk, (unsigned long)pinfo.underruns, (unsigned long)pinfo.fills, (unsigned long)sinfo.connects, (unsigned long)sinfo.drops);
        printf("  decoding took %lu.%lu%% of the time, the loop's longest gap %lu ms, heap %lu KB, sound at %d Hz\n",
               (unsigned long)(pinfo.decode_us * 100u / (now - t0 + 1)), (unsigned long)(pinfo.decode_us * 1000u / (now - t0 + 1) % 10u),
               (unsigned long)(worst_gap / 1000u), (unsigned long)(mi.uordblks >> 10), pinfo.out_rate);
        if(stack_low) printf("  stack %u bytes of %d\n", stack_used(), APP_STACK);
    }
    if(path != NULL && !failed) progress();
    source_close();
    player_flush();
    return failed;
}

/* ---- the menus ---- */
static void list(const entry *e, int n, const char *none) {
    if(n == 0) printf("  %s\n", none);
    for(int i = 0; i < n; i++) printf("%3d  %s%s%s%s\n", i + 1, e[i].name, e[i].info[0] ? "  [" : "", e[i].info, e[i].info[0] ? "]" : "");
}

/* a number typed, 1 to n: its index, or -1 */
static int pick(const char *s, int n) {
    int i = atoi(s);
    return i >= 1 && i <= n ? i - 1 : -1;
}

static void drop(const char *file, entry *e, int n, int i, int vol) {
    if(i < 0) { puts("No such number"); return; }
    memmove(&e[i], &e[i + 1], sizeof(entry) * (size_t)(n - i - 1));
    lib_save(file, e, n - 1, vol);
}

/* an episode's file: the folder pod beside the app, named by its address's hash (the part before any ?) */
void radio_episode_path(const char *url, const char *dir, char *path, size_t size) {
    uint32_t h = 2166136261u;
    for(const char *p = url; *p && *p != '?'; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    snprintf(path, size, "%spod", dir);
    mkdir(path, 0777);
    snprintf(path, size, "%spod/%08lx.mp3", dir, (unsigned long)h);
}

/* the volume kept in stations.txt, if it has changed */
static void keep_volume(void) {
    int n = lib_load(stations_txt, favs, FAVS);
    if(lib_volume != volume) lib_save(stations_txt, favs, n, volume);
}

static void episodes(const entry *pod) {
    char line[80], err[160], title[128], path[260];
    int n, i;
    printf("Reading %s\n", pod->name);
    if((n = lib_feed(pod->url, eps, EPS, title, sizeof title, err, sizeof err)) < 0) { printf("Cannot read its feed: %s\n", err); return; }
    while(!ended_program) {
        printf("\n%s: the newest %d episodes\n", title[0] ? title : pod->name, n);
        for(i = 0; i < n; i++) {
            printf("%3d  %-11s", i + 1, eps[i].date);
            if(eps[i].seconds) printf(" %3d:%02d", eps[i].seconds / 60, eps[i].seconds % 60);
            if(eps[i].bytes) printf(" %4lu MB", (unsigned long)(eps[i].bytes >> 20));
            printf("  %s\n", eps[i].title);
        }
        if(readline("A number to play it, or Enter to go back: ", line, sizeof line) <= 0) return;
        if((i = pick(line, n)) < 0) { puts("No such number"); continue; }
        radio_episode_path(eps[i].url, datadir, path, sizeof path);
        printf("\n%s\n", eps[i].title);
        play(eps[i].url, path, NULL);
    }
}

static void podcasts(void) {
    char line[120], err[160];
    int n, m, i;
    while(!ended_program) {
        n = lib_load(podcasts_txt, subs, FAVS);
        puts("\nPodcasts");
        list(subs, n, "(none followed yet: S and some words finds them)");
        if(readline("A number for its episodes, S words to search, D number to drop one, Enter to go back: ", line, sizeof line) <= 0) return;
        if((line[0] == 'd' || line[0] == 'D') && (line[1] == ' ' || (line[1] >= '0' && line[1] <= '9'))) drop(podcasts_txt, subs, n, pick(line + 1, n), -1);
        else if((line[0] == 's' || line[0] == 'S') && line[1] == ' ') {
            if((m = lib_podcasts(line + 2, found, FOUND, err, sizeof err)) < 0) { printf("The search failed: %s\n", err); continue; }
            while(!ended_program) {
                puts("");
                list(found, m, "(nothing found)");
                if(m == 0 || readline("A number for its episodes, +number to follow it, Enter to go back: ", line, sizeof line) <= 0) break;
                if((i = pick(line + (line[0] == '+'), m)) < 0) { puts("No such number"); continue; }
                if(line[0] != '+') { episodes(&found[i]); continue; }
                n = lib_load(podcasts_txt, subs, FAVS);
                if(n < FAVS) { subs[n] = found[i]; puts(lib_save(podcasts_txt, subs, n + 1, -1) == 0 ? "Followed" : "The list could not be written"); }
            }
        } else if((i = pick(line, n)) >= 0) episodes(&subs[i]);
        else puts("No such number");
    }
}

static void menu(void) {
    char line[600], err[160];
    entry typed;
    int n, m, i;
    while(!ended_program) {
        n = lib_load(stations_txt, favs, FAVS);
        puts("\nRadio");
        list(favs, n, "(no favourites yet: S and some words searches the directory, and F keeps what is playing)");
        if(readline("A number to play, S words to search, P for podcasts, A address, D number to drop one, Q to end: ", line, sizeof line) < 0) return;
        if(!strcasecmp(line, "q")) return;
        if(!strcasecmp(line, "p")) podcasts();
        else if((line[0] == 'd' || line[0] == 'D') && (line[1] == ' ' || (line[1] >= '0' && line[1] <= '9'))) drop(stations_txt, favs, n, pick(line + 1, n), volume);
        else if((line[0] == 'a' || line[0] == 'A') && line[1] == ' ') {
            memset(&typed, 0, sizeof typed);
            snprintf(typed.url, sizeof typed.url, "%s", line + 2);
            snprintf(typed.name, sizeof typed.name, "%.90s", line + 2);
            play(typed.url, NULL, &typed);
        } else if((line[0] == 's' || line[0] == 'S') && line[1] == ' ') {
            if((m = lib_stations(line + 2, found, FOUND, err, sizeof err)) < 0) { printf("The search failed: %s\n", err); continue; }
            while(!ended_program) {
                puts("");
                list(found, m, "(nothing found)");
                if(m == 0 || readline("A number to play (F then keeps it), or Enter to go back: ", line, sizeof line) <= 0) break;
                if((i = pick(line, m)) < 0) { puts("No such number"); continue; }
                printf("\n%s\n", found[i].name);
                play(found[i].url, NULL, &found[i]);
            }
        } else if((i = pick(line, n)) >= 0) {
            printf("\n%s\n", favs[i].name);
            play(favs[i].url, NULL, NULL);
        } else if(line[0]) puts("No such number");
    }
}

/* The arguments a word each. On the CMM2 a string in quotes is one word, spaces and all, where the PicoMite takes it
   apart: one that starts with an option is taken apart here, so that "-play BBC Radio 4 -vol 30" does on both. */
static int split(int argc, char **argv, char **word, int max) {
    static char text[600];
    size_t used = 0;
    int n = 0;
    for(int i = 0; i < argc && n < max; i++) {
        size_t len = strlen(argv[i]) + 1;
        if(i == 0 || argv[i][0] != '-' || strchr(argv[i], ' ') == NULL || used + len > sizeof text) { word[n++] = argv[i]; continue; }
        memcpy(text + used, argv[i], len);
        for(char *p = strtok(text + used, " "); p != NULL && n < max; p = strtok(NULL, " ")) word[n++] = p;
        used += len;
    }
    return n;
}

/* -play at the console (-text, and a PC): as the screens' (ui.c, play_named), but tried once */
static int play_named(const char *words) {
    char err[160];
    entry typed;
    const entry *e = NULL;
    int i, n = lib_load(stations_txt, favs, FAVS);
    if(strstr(words, "://") != NULL) {
        memset(&typed, 0, sizeof typed);
        snprintf(typed.url, sizeof typed.url, "%s", words);
        snprintf(typed.name, sizeof typed.name, "%.90s", words);
        e = &typed;
    } else if((i = lib_named(words, favs, n, LIB_OWN)) >= 0) e = &favs[i];
    else {
        int m = lib_stations(words, found, FOUND, err, sizeof err);
        if((i = lib_named(words, found, m, LIB_FOUND)) >= 0) e = &found[i];
        else if((i = lib_named(words, favs, n, LIB_LIKE)) >= 0) e = &favs[i];
        else { printf(m < 0 ? "The search failed: %s\n" : "No station found called %s\n", m < 0 ? err : words); return 1; }
    }
    printf("\n%s\n", e->name);
    return play(e->url, NULL, e);
}

int main(int argc, char **argv) {
    const char *url = NULL, *ca = NULL, *wav = NULL, *slash;
    char *word[64];
    int verify = 1, rate, bad = 0, r = 0;
    volatile uint8_t top = 0;

    if(APP_STACK > 8192) {
        stack_top = (uintptr_t)&top;
        stack_low = stack_top - (APP_STACK - 4096);
        stack_paint();
    }
    (void)top;

    argc = split(argc, argv, word, 64);
    argv = word;
    for(int i = 1; i < argc; i++) {
        if(!strcmp(argv[i], "-play")) {         /* a station's name: every word up to the next option */
            while(i + 1 < argc && !(argv[i + 1][0] == '-' && argv[i + 1][1] != 0)) {
                size_t n = strlen(play_name);
                snprintf(play_name + n, sizeof play_name - n, "%s%s", n ? " " : "", argv[++i]);
            }
            if(play_name[0]) ui_play = play_name;
            else bad = 1;
        }
        else if(!strcmp(argv[i], "-vol") && i + 1 < argc) volume = atoi(argv[++i]);
        else if(!strcmp(argv[i], "-ca") && i + 1 < argc) ca = argv[++i];
        else if(!strcmp(argv[i], "-t") && i + 1 < argc) limit = atoi(argv[++i]);
        else if(!strcmp(argv[i], "-w") && i + 1 < argc) wav = argv[++i];
        else if(!strcmp(argv[i], "-bw") && i + 1 < argc) hls_max = atoi(argv[++i]);
        else if(!strcmp(argv[i], "-back") && i + 1 < argc) hls_back = atoi(argv[++i]) * 60;
        else if(!strcmp(argv[i], "-v")) verbose++;
        else if(!strcmp(argv[i], "-text")) text_only = 1;
        else if(!strcmp(argv[i], "-keys")) ui_keys_only = 1;
        else if(!strcmp(argv[i], "-k")) verify = 0;
        else if(!strcmp(argv[i], "-n")) out = OUT_PACED;
        else if(!strcmp(argv[i], "-f")) out = OUT_NONE;
        else if(argv[i][0] != '-' && url == NULL) url = argv[i];
        else bad = 1;
    }
    if(bad || (url != NULL && ui_play != NULL)) {
        puts("radio [ADDRESS|FILE | -play STATION] [-vol 0-100] [-back MINUTES] [-text] [-keys] [-v] [-k] [-ca FILE] [-t SECONDS] [-n] [-f] [-w OUT.WAV] [-bw BITS]");
        return 2;
    }
#ifdef HOST
    if(out == OUT_SOUND) out = OUT_NONE;
#endif
    slash = argc > 0 ? strrchr(argv[0], '/') : NULL;                /* the app's own folder: its lists and episodes */
    if(slash != NULL && (size_t)(slash - argv[0]) + 2 < sizeof datadir) snprintf(datadir, sizeof datadir, "%.*s", (int)(slash - argv[0] + 1), argv[0]);
    snprintf(stations_txt, sizeof stations_txt, "%sstations.txt", datadir);
    snprintf(podcasts_txt, sizeof podcasts_txt, "%spodcasts.txt", datadir);
    if(volume < 0) {                                                /* (no -vol: as it was left, kept in stations.txt) */
        lib_load(stations_txt, favs, FAVS);
        volume = lib_volume >= 0 ? lib_volume : VOLUME_FIRST;
    }
    volume = volume > 100 ? 100 : volume;
#ifndef HOST
    clock_by_ntp();
#endif
#ifndef HOST                                                         /* (a PC checks against its system's own) */
    if(verify && (ca = find_ca(ca)) == NULL) {
        verify = 0;
        puts("No cacert.pem found: certificates are not checked");
    }
#endif
    if((rate = player_init(out, heap_room() > (3u << 20) ? 512u << 10 : 192u << 10, heap_room() > (3u << 20) ? 131072 : 65536)) < 0) {
        printf("%s\n", rate == -12 ? "Not enough memory" : rate == -1 ? "No sound output for a program: OPTION AUDIO with PWM, an SPI DAC, I2S or Bluetooth (not a VS1053; Bluetooth needs firmware newer than V8.00.00RC6)" :
               rate == -2 ? "Sound is already playing" : "The sound could not start");
        return 1;
    }
    if(wav != NULL && player_wav(wav) != 0) printf("%s: cannot write\n", wav);
    if(source_init(ca, verify, verbose) != 0) { puts("The network library could not start"); return 1; }
    if(url != NULL) r = play(url, NULL, NULL);
#ifndef HOST
    else if(!text_only && out == OUT_SOUND && ui_run(datadir, &volume, verbose) >= 0) ;    /* the screens (ui.c) */
#endif
    else if(ui_play != NULL) r = play_named(ui_play);
    else menu();
    if(url == NULL) keep_volume();
    source_close();
    player_close();
    return r;
}
