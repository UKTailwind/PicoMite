/***********************************************************************************************************************
PicoMite MMBasic

Clock.c

The PicoMite's clock in UTC (docs/Time_UTC_Plan.md; Peter, 10 December 2026): the PicoMite's own half. The zone's
arithmetic, OPTION TIMEZONE's parser and its text are core/Zone.c, the same file as the Colour Maximite 2's.

The clock (TimeOffsetToUptime, MM_Misc.c) holds UTC, on every build. OPTION TIMEZONE is the only offset: its hours
from UTC, and where the build has it (CLOCK_DST) a daylight saving rule, are added when the time is read
(gettimefromepoch), so TIME$, DATE$, DATETIME$(NOW), EPOCH(NOW), DAY$(NOW) and the files' dates are local time.
TIME$ =, DATE$ =, the clock chip and a loadable program's datetime_set take local time. WEB NTP sets UTC, with no
offset. TLS reads the clock itself and so gets UTC; EPOCH(UTC) and DATETIME$(UTC) give it to a program.

With the zone never given (0, the default) or OFF, local time and UTC are the same thing: the clock is what was last
put into it, as it always was.

The clock's state is kept beside it, in RAM (ClockIsUTC): whether the clock is known to hold UTC. It is once NTP has
set it, or the time was typed or read from the clock chip with a zone given. It is not at power-up, nor when the time
was typed with no zone given: the clock is then the local time of a zone nobody has named. OPTION TIMEZONE given then
keeps the time shown and moves the clock to UTC; given when the clock holds UTC it leaves the clock alone and the
time shown moves to the new zone, as on any computer. That is also how daylight saving is done by hand, where there
is no rule or none is wanted: OPTION TIMEZONE 1 in winter and OPTION TIMEZONE 2 in summer move the time shown by the
hour and leave the clock, NTP, a GPS and the clock chip alone.

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1.	Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2.	Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
    in the documentation and/or other materials provided with the distribution.
3.	The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
    on the console at startup (additional copyright messages may be added).
4.	All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
    by the <copyright holder>.
5.	Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
    without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include <time.h>

bool ClockIsUTC = false; // the clock is known to hold UTC (see the top)
uint64_t ClockNtpAt = 0; // time_us_64() when NTP last set the clock (0: it has not, or a time was typed since)

// the clock, in seconds since 1 January 1970, UTC (Zone.c's, for MM.INFO(TIMEZONE))
long long ClockUTC(void)
{
    return (long long)((time_us_64() - TimeSubSecondUs) / 1000000) + TimeOffsetToUptime;
}

// "a zone is given": OPTION TIMEZONE has been typed, or a firmware before the flag left a zone that is not 0. It is
// what lets the firmware set the clock by itself and hold UTC in the clock chip; never with OFF
bool ZoneGiven(void)
{
    int q = OptionTimeZone();
    if (q == TIMEZONE_OFF)
        return false;
    return (Option.ClockFlags & CLOCK_ZONE_GIVEN) || q != 0 || (DstStart() && DstEnd());
}

// the clock set to a local time: TIME$ =, DATE$ =, the clock chip and a loadable program's datetime_set. With a zone
// given the clock then holds UTC; with none, what was put into it
void ClockSetLocal(long long local, bool zero_ms)
{
    set_time_epoch(ZoneToUTC(local), zero_ms);
    ClockIsUTC = ZoneGiven();
    ClockNtpAt = 0; // (the time is no longer NTP's: a GPS may set the clock, ClockGPS)
}

// TIME$ = n: the clock moved by n seconds, and the second it is then in started afresh (so TIME$ = 0 lines the
// seconds up with a pulse). In UTC: the date goes with the time, and the hour that daylight saving repeats is not
// read back as its first time round, which by way of local time would put the clock back an hour
void ClockMove(long long secs)
{
    set_time_epoch(ClockUTC() + secs, true);
    ClockIsUTC = ZoneGiven(); // (as ClockSetLocal: it is a time that was typed)
    ClockNtpAt = 0;
}

#ifdef CLOCK_GPS_SET
/* A GPS's time (UTC, from a valid RMC sentence: io/GPS.c) into the clock, once a zone is given (ZoneGiven: without
   one, and with OPTION TIMEZONE OFF, the firmware never sets the clock itself). Not on every sentence: when the
   receiver's sentences start coming, a quarter of an hour after that, and then hourly; and only if the clock is a
   tenth of a second or more out.
   utc and ms: the sentence's time. age: the microseconds since the sentence began to arrive (processgps), so the time
   now is the sentence's and that. The clock is then late by what the receiver took to work out the fix and start
   sending it, which only its 1PPS pin would tell: a tenth or two of a second, and much the same each time.

   A receiver that has just been started can be whole seconds out with its fix marked valid: until it has the leap
   second count, which the satellites send once in 12.5 minutes, it uses the count it was built with. One on a PC3
   gave UTC 2 seconds ahead for the first eight minutes of its fix, then the right time (10 December 2026, against
   NTP). The sentence does not say so. Hence (Peter, the same day):
   - for an hour after NTP has set the clock a GPS does not set it at all: NTP's time is the better one, and the
     PicoMite's clock keeps it well for that long (it was "only if a second or more out, for a day", which that
     receiver would have passed, putting NTP's time 2 seconds wrong);
   - the clock is looked at again a quarter of an hour after the first time, when the count must have come, and not
     an hour after.
   A time typed since (ClockSetLocal) ends NTP's hour.

   A sentence that waited over 0.8 s to be parsed is passed over for the next: a program that held it that long may
   have held the USB up too. Not a date before 2026: a receiver whose week number has rolled over.
   Only from sentences that are arriving as they are made: one whose time is as far on from the last one's as the
   time between their arrivals, within a second (half a second to ten seconds apart). What a USB serial device held
   while its port was closed comes in at OPEN all at once, old sentences marked valid among them, and would set the
   clock back by however long the port had been closed (found on the Colour Maximite 2). Sentences that start again
   after a gap are a receiver opened or plugged in again, and are taken as its first. */
void ClockGPS(long long utc, int ms, uint32_t age)
{
    static uint64_t next, lastus;
    static long long lastutc;
    static bool first = true; // the receiver's sentences have just started: the next look is a quarter of an hour on
    const uint64_t now = time_us_64(), came = now - age;
    const long long gap = (long long)(came - lastus), step = utc - lastutc;
    const int live = lastus != 0 && gap >= 500000 && gap <= 10000000 && step * 1000000 - gap <= 1000000 &&
                     gap - step * 1000000 <= 1000000;
    lastus = came;
    lastutc = utc;
    if (!live)
    {
        first = true;
        next = 0;
        return;
    }
    if (age > 800000)
        return;
    if (!ZoneGiven() || utc < 1767225600LL) // (1 January 2026)
        return;
    if (ClockNtpAt && now - ClockNtpAt < 3600000000ull)
        return; // NTP's hour
    if (next && now < next)
        return;
    next = now + (first ? 900000000ull : 3600000000ull);
    first = false;
    long long us = utc * 1000000 + ms * 1000 + age; // the time at now
    long long d = us - ((long long)(now - TimeSubSecondUs) + TimeOffsetToUptime * 1000000);
    if (d >= 100000 || d <= -100000)
    {
        set_time_epoch_us(us + (long long)(time_us_64() - now));
        clocktimer = RTC_REREAD_MS; // OPTION RTC AUTO: the clock chip's time does not replace this one for a day
    }
    ClockIsUTC = true;
}
#endif

/* OPTION TIMEZONE's values, read and checked by Zone.c (ZoneOption), stored and saved: zone in quarters of an hour or
   TIMEZONE_OFF, and the rule's two halves, 0 for none (so the zone given again without a rule takes a rule off).
   A clock not known to hold UTC (see the top) is moved so that the time shown stays as it was, to the fraction of the
   second; one that is, is left, and the time shown moves to the new zone.
   Saved like any option, with no restart, and from a program too: SaveOptions writes the flash only when the record
   has changed, so a program that gives the same zone at every start costs nothing. */
void ZoneApply(int zone, unsigned start, unsigned end)
{
    long long utc = ClockUTC();
    long long shown = utc + ZoneOffset(utc); // (by the zone as it was)
    SetOptionTimeZone(zone);
    Option.DST[0] = start & 0xFF;
    Option.DST[1] = start >> 8;
    Option.DST[2] = end & 0xFF;
    Option.DST[3] = end >> 8;
    Option.ClockFlags |= CLOCK_ZONE_GIVEN;
    if (!ClockIsUTC)
    {
        TimeOffsetToUptime += ZoneToUTC(shown) - utc;
        ClockIsUTC = zone != TIMEZONE_OFF;
    }
    SaveOptions();
}
