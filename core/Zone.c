/* Zone.c: OPTION TIMEZONE and its daylight saving rule. The same file in the Colour Maximite 2's and the PicoMite's
   repositories (Peter, 10 December 2026: the two as compatible as possible): change both together. What each platform
   gives it is listed in Zone.h. tests/host/clock_host.c runs it on a PC against the system's time zone database.

   The clock holds UTC. OPTION TIMEZONE is the only offset: the standard (winter) time's hours from UTC, and a rule
   that adds an hour between its two dates. They are applied when the time is read (ZoneOffset) and taken off when a
   local time is typed (ZoneToUTC). With OPTION TIMEZONE OFF, or 0 with no rule, local time and UTC are the same
   thing and nothing here runs when the time is read.

   This file works the rule out, reads and lists the option, and writes the zone as a TZ string for a loadable
   program's C library. It never touches the clock or the flash: OPTION TIMEZONE's values go to the platform's
   ZoneApply.

   On the CMM2 all of it runs in the foreground, so it is in bank 2 (the linker script's .bank2). */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include <time.h>
#include "Zone.h"

extern time_t timegm(const struct tm *tm);

#ifdef CLOCK_DST
// a daylight saving rule's two halves (Option.DST): the month (1 to 12), the week of it (1 to 4, 5 the last), the day
// of the week (0 Sunday) and the hour (0 to 31), as POSIX's Mm.w.d/h; DST_UTC if the hour is UTC's (the EU's rule), else it is
// the local time in force until then (standard time at the start, daylight time at the end)
#define DSTR(m, w, d, h) ((m) | (w) << 4 | (d) << 7 | (h) << 10)
#define DST_UTC 0x8000
static const struct { const char *name; uint16_t start, end; } ZoneRules[] = {
    {"EU", DSTR(3, 5, 0, 1) | DST_UTC, DSTR(10, 5, 0, 1) | DST_UTC},    // last Sunday of March to last Sunday of October, 01:00 UTC
    {"US", DSTR(3, 2, 0, 2), DSTR(11, 1, 0, 2)},                        // second Sunday of March to first Sunday of November
    {"AU", DSTR(10, 1, 0, 2), DSTR(4, 1, 0, 3)},                        // first Sunday of October to first Sunday of April
    {"NZ", DSTR(9, 5, 0, 2), DSTR(4, 1, 0, 3)},                         // last Sunday of September to first Sunday of April
};
#define NRULES ((int)(sizeof(ZoneRules) / sizeof(ZoneRules[0])))

// 1 if a rule is held whose halves OPTION TIMEZONE takes (month 1 to 12, week 1 to 5, day 0 to 6: damaged options could
// have any). Functions, and not in line: the PicoMite's smallest build has no room for this at each use
static int __attribute__((noinline)) HalfOK(const uint8_t *p) {
    const unsigned r = p[0] | p[1] << 8;
    return (r & 15) - 1 < 12 && ((r >> 4) & 7) - 1 < 5 && ((r >> 7) & 7) < 7;
}
int ZoneHasRule(void) {
    return HalfOK(Option.DST) && HalfOK(Option.DST + 2);
}

// a rule's moment in the year y, in UTC. std: the zone's standard time, seconds from UTC
static long long RuleUTC(unsigned r, int y, int std, int end) {
    static const uint8_t len[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int mo = r & 15, wk = (r >> 4) & 7, dw = (r >> 7) & 7, hr = (r >> 10) & 31, days, wd, d;
    struct tm t;
    long long first, at;
    memset(&t, 0, sizeof(t));
    t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = 1;
    first = (long long)timegm(&t);                                  // the 1st of the month
    wd = (int)((first / 86400 + 4) % 7);                            // its day of the week (1 January 1970 was a Thursday)
    days = len[mo - 1] + (mo == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    d = 1 + (dw - wd + 7) % 7 + (wk - 1) * 7;                       // the wk'th such day of the month,
    if(d > days) d -= 7;                                            // or its last
    at = first + (long long)(d - 1) * 86400 + hr * 3600;
    if(r & DST_UTC) return at;
    return at - std - (end ? 3600 : 0);
}

// 1 if OPTION TIMEZONE's rule has daylight saving in force at utc
static int ZoneDaylight(long long utc, int std) {
    struct tm t;
    time_t s = (time_t)(utc + std);
    long long a, b;
    gmtime_r(&s, &t);                                               // (the year, in the zone's standard time)
    a = RuleUTC(DstStart(), t.tm_year + 1900, std, 0);
    b = RuleUTC(DstEnd(), t.tm_year + 1900, std, 1);
    return a < b ? (utc >= a && utc < b) : (utc >= a || utc < b);  // (the southern hemisphere's runs over the new year)
}
#endif

// the seconds to add to UTC for the local time at utc: OPTION TIMEZONE's, with its rule
int ZoneOffset(long long utc) {
    const int q = ZONE_QUARTERS();
    int std;
    if(q == TIMEZONE_OFF) return 0;
    std = q * 900;
#ifdef CLOCK_DST
    if(ZoneHasRule() && ZoneDaylight(utc, std)) std += 3600;
#endif
    return std;
}

// a local time (in seconds, as if it were UTC) as UTC. The hour that daylight saving skips is taken as standard time,
// and the hour that comes twice as its first time round
long long ZoneToUTC(long long local) {
    const int q = ZONE_QUARTERS();
    int std;
    if(q == TIMEZONE_OFF) return local;
    std = q * 900;
#ifdef CLOCK_DST
    if(ZoneHasRule() && ZoneDaylight(local - std - 3600, std)) return local - std - 3600;
#endif
    return local - std;
}

// t, a UTC date and time, as the local one (the reader of the clock's, when a zone is in use)
void ZoneLocal(struct tm *t) {
    time_t s = timegm(t);
    s += ZoneOffset((long long)s);
    gmtime_r(&s, t);
}

// MM.INFO(TIMEZONE): the hours from UTC in force now, daylight saving included
MMFLOAT ZoneHours(void) {
    return (MMFLOAT)ZoneOffset(ClockUTC()) / 3600.0;
}

/* ---- OPTION TIMEZONE ---- */
#ifdef CLOCK_DST
// one half of a rule written out, Mm.w.d[/h] (h 2 if it is not given, as POSIX; up to 31, as Egypt's /24 and Israel's
// /26 run into the next day)
static unsigned RulePart(char **pp) {
    char *p = *pp;
    int m, w, d, h = 2;
    while(*p == ' ') p++;
    if(toupper((unsigned char)*p) != 'M') error("Invalid daylight saving rule");
    m = (int)strtol(p + 1, &p, 10);
    if(*p != '.') error("Invalid daylight saving rule");
    w = (int)strtol(p + 1, &p, 10);
    if(*p != '.') error("Invalid daylight saving rule");
    d = (int)strtol(p + 1, &p, 10);
    if(*p == '/') h = (int)strtol(p + 1, &p, 10);
    while(*p == ' ') p++;
    if(m < 1 || m > 12 || w < 1 || w > 5 || d < 0 || d > 6 || h < 0 || h > 31) error("Invalid daylight saving rule");
    *pp = p;
    return (unsigned)DSTR(m, w, d, h);
}
#endif

/* OPTION TIMEZONE hours [, rule] | OFF: the standard (winter) time's offset from UTC, -12 to 14 hours in whole quarters
   (Nepal's 5.75), and the daylight saving rule, which adds an hour between its two dates: EU, US, AU or NZ, or written
   out as Linux's TZ has it, "M3.5.0,M10.5.0" (month.week.day, with /hour if it is not 2). 1 if the command was this
   one: its values have then gone to the platform's ZoneApply, which stores and saves them (and moves a clock that
   does not hold UTC, so that the time shown stays as it was).
   In a program too (a forum reader, 9 Dec 2026: a clock in a vehicle that crosses Australia's zones, set by two
   buttons): it is saved like any option, and the platform writes the flash only when the setting has changed, so a
   program that gives the same zone at every start costs nothing.
   A build without the rule (CLOCK_DST) refuses one: a clock an hour out all summer with nothing said would be worse */
int ZoneOption(ZONE_TEXT *cmdline) {
    ZONE_TEXT *tp = checkstring(cmdline, (ZONE_TEXT *)"TIMEZONE");
    int zone = TIMEZONE_OFF;
    unsigned a = 0, b = 0;
    if(!tp) return 0;
    if(!checkstring(tp, (ZONE_TEXT *)"OFF")) {
        getargs(&tp, 3, (ZONE_TEXT *)",");
        MMFLOAT h;
        if(argc != 1 && argc != 3) error("Syntax");
        h = getnumber(argv[0]);
        if(h < -12.0 || h > 14.0) error("Invalid Time Offset");
        if(h * 4 != floor(h * 4)) error("Time offset must be in quarter hours");
        zone = (int)(h * 4);
        if(argc == 3) {
#ifdef CLOCK_DST
            int i;
            for(i = 0; i < NRULES; i++) {
                ZONE_TEXT *e = checkstring(argv[2], (ZONE_TEXT *)ZoneRules[i].name);
                if(e && !*e) break;
            }
            if(i < NRULES) { a = ZoneRules[i].start; b = ZoneRules[i].end; }
            else {
                char *p = (char *)getCstring(argv[2]);
                a = RulePart(&p);
                if(*p++ != ',') error("Invalid daylight saving rule");
                b = RulePart(&p);
                if(*p) error("Invalid daylight saving rule");
            }
#else
            error("No daylight saving rule in this firmware");
#endif
        }
    }
    ZoneApply(zone, a, b);
    return 1;
}

#ifdef CLOCK_DST
// a rule's half written out, as RulePart reads it
static char *RuleText(char *s, unsigned r) {
    s += sprintf(s, "M%d.%d.%d", (int)(r & 15), (int)((r >> 4) & 7), (int)((r >> 7) & 7));
    if(((r >> 10) & 31) != 2) s += sprintf(s, "/%d", (int)((r >> 10) & 31));
    return s;
}
#endif

// the option as it is typed, for OPTION LIST and MM.INFO(OPTION TIMEZONE): "1, EU", "9.5", "2, \"M3.5.0/0,M10.5.0/0\"",
// or "OFF". tz holds 48 characters
void ZoneOptionText(char *tz) {
    static const char *const quarter[4] = {"", ".25", ".5", ".75"};
    const int z = ZONE_QUARTERS();
    char *s = tz;
    int q = z < 0 ? -z : z;
    if(z == TIMEZONE_OFF) { strcpy(tz, "OFF"); return; }
    s += sprintf(s, "%s%d%s", z < 0 ? "-" : "", q / 4, quarter[q % 4]);
#ifdef CLOCK_DST
    if(ZoneHasRule()) {
        const unsigned a = DstStart(), b = DstEnd();
        int i;
        for(i = 0; i < NRULES && !(ZoneRules[i].start == a && ZoneRules[i].end == b); i++);
        if(i < NRULES) sprintf(s, ", %s", ZoneRules[i].name);
        else {
            s += sprintf(s, ", \"");
            s = RuleText(s, a);
            *s++ = ',';
            s = RuleText(s, b);
            strcpy(s, "\"");
        }
    }
#endif
}

/* ---- for the loadable programs (the loader's clock_zone) ---- */
// h:mm:ss as POSIX's TZ takes an offset or a time, without what is zero at its end
static char *TzTime(char *s, int secs) {
    if(secs < 0) { *s++ = '-'; secs = -secs; }
    s += sprintf(s, "%d", secs / 3600);
    if(secs % 3600) s += sprintf(s, ":%02d", secs % 3600 / 60);
    if(secs % 60) s += sprintf(s, ":%02d", secs % 60);
    return s;
}

#ifdef CLOCK_DST
// a rule's half for TZ: ,Mm.w.d/time, the time being the local time in force until then. A rule in UTC (the EU's) is
// put into the zone's. A time before midnight is given as midnight, as not every C library reads a negative one:
// Greenland's (-2, EU: 23:00 on the Saturday), where a loadable program's local time is an hour out for that hour.
// TIME$ and DATE$ are right there (ZoneOffset)
static char *TzRule(char *s, unsigned r, int std, int end) {
    int at = (int)((r >> 10) & 31) * 3600;
    if(r & DST_UTC) at += std + (end ? 3600 : 0);
    if(at < 0) at = 0;
    s += sprintf(s, ",M%d.%d.%d/", (int)(r & 15), (int)((r >> 4) & 7), (int)((r >> 7) & 7));
    return TzTime(s, at);
}
#endif

// the seconds to add to UTC for the local time now; and in tz, if it is not NULL, the zone as a POSIX TZ string for the
// C library's tzset(): "LCL-1LDT,M3.5.0/2,M10.5.0/3" for OPTION TIMEZONE 1, EU (TZ's offset is west of UTC), "UTC0"
// with none. size is at least 48
int ZoneTZ(char *tz, int size) {
    const int q = ZONE_QUARTERS(), std = q == TIMEZONE_OFF ? 0 : q * 900, rule = q != TIMEZONE_OFF && ZoneHasRule();
    char b[64], *s = b;
    if(tz && size > 0) {
        if(std == 0 && !rule) strcpy(b, "UTC0");
        else {
            strcpy(s, "LCL"); s += 3;
            s = TzTime(s, -std);
#ifdef CLOCK_DST
            if(rule) {
                strcpy(s, "LDT"); s += 3;
                s = TzRule(s, DstStart(), std, 0);
                s = TzRule(s, DstEnd(), std, 1);
            }
#endif
        }
        strncpy(tz, b, size - 1);
        tz[size - 1] = 0;
    }
    return ZoneOffset(ClockUTC());
}
