/* Zone.h: OPTION TIMEZONE and its daylight saving rule (Zone.c). The same file in the Colour Maximite 2's and the
   PicoMite's repositories: change both together.

   Each platform gives, before this file is read:
     Option.TimeZone      the standard time's offset from UTC in quarters of an hour (int8_t), or TIMEZONE_OFF
     Option.DST[4]        the rule's two halves, 16 bits each, low byte first (all 0: no rule)
     TIMEZONE_OFF         -128
     CLOCK_DST            defined if the build has the daylight saving rule. Without it a rule given to OPTION
                          TIMEZONE is an error, and one in Option.DST is not used
     ZONE_QUARTERS()      Option.TimeZone as it is to be read (the PicoMite's takes a value out of range as 0). If it
                          is not defined, Option.TimeZone itself
     ZONE_TEXT            what MMBasic's text pointers point to (the PicoMite's: unsigned char). If it is not defined,
                          char
   and these functions:
     long long ClockUTC(void)                          the clock: seconds since 1 January 1970, UTC
     void ZoneApply(int zone, unsigned start, unsigned end)
                                                       OPTION TIMEZONE's values, read and checked, to be put into the
                                                       option's fields and saved, the clock moved first if it must be
                                                       (zone: quarters, or TIMEZONE_OFF; start and end: the rule's
                                                       halves, 0 for none). Zone.c never touches the clock or the flash
     time_t timegm(const struct tm *tm), and the C library's gmtime_r */
#ifndef ZONE_H
#define ZONE_H
#include <time.h>

#ifndef ZONE_QUARTERS
#define ZONE_QUARTERS() (Option.TimeZone)
#endif
#ifndef ZONE_TEXT
#define ZONE_TEXT char
#endif

// a rule's two halves as they are held
#define DstStart() ((unsigned)(Option.DST[0] | Option.DST[1] << 8))
#define DstEnd()   ((unsigned)(Option.DST[2] | Option.DST[3] << 8))
// 1 if a rule is held and the build uses it
#ifdef CLOCK_DST
#define ZoneHasRule() (DstStart() && DstEnd())
int ZoneRuleOK(void);   // 1 if the rule in the options is one that OPTION TIMEZONE takes, or none
#else
#define ZoneHasRule() 0
#endif
// 1 if local time is not the clock's own: a zone other than 0, or a rule
#define ZoneInUse() (ZONE_QUARTERS() != TIMEZONE_OFF && (ZONE_QUARTERS() || ZoneHasRule()))

extern int ZoneOffset(long long utc);                   // the seconds to add to UTC for the local time then
extern long long ZoneToUTC(long long local);            // a local time (seconds, as if it were UTC) as UTC
extern void ZoneLocal(struct tm *t);                    // a UTC date and time as the local one
extern MMFLOAT ZoneHours(void);                         // MM.INFO(TIMEZONE): the hours from UTC in force now
extern int ZoneOption(ZONE_TEXT *cmdline);              // OPTION TIMEZONE hours [, rule] | OFF: 1 if the command was it
extern void ZoneOptionText(char *tz);                   // the option as it is typed, or OFF (tz holds 48 characters)
extern int ZoneTZ(char *tz, int size);                  // the zone as a POSIX TZ string, and the seconds to add now
extern void ZoneApply(int zone, unsigned start, unsigned end);     // (the platform's: see above)
#endif
