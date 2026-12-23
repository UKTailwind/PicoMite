# The clock in UTC on the PicoMite: design and implementation plan

*9 December 2026. A plan: nothing in the PicoMite has been changed.*

*Reviewed the same day against main at ac23075, after the day's fixes, and brought up to date on 10 December when the WebMiteRP2040's flash boundary was raised. **Every decision of section 8 was settled with Peter on 10 December, and this text is the design as decided.** What changed is listed in section 10; line numbers are still 5f4e6d9's.*

Written against PicoMite main at 5f4e6d9 (line numbers are that commit's) and the Colour Maximite 2's `threads` branch at 83bbfa3, where the same design is implemented, tested on a G3 and pushed (7b9d351 the clock in UTC, 3e62082 the fraction of the second). The proposal it carries out is `Time_proposal.md`, posted on The Back Shed.

## 1. Summary

**What changes.** The PicoMite's clock holds UTC, on every build. `OPTION TIMEZONE hours [, rule]` becomes the only offset, with an optional daylight saving rule, and is applied when the time is read. WEB NTP, a GPS and a clock chip all set and hold the same thing, to a fraction of a second. The offsets that `WEB NTP` and `OPEN ... AS GPS` took are removed: `OPTION TIMEZONE` replaces them.

**What does not.** A board whose zone has never been set behaves as it does today: no conversion, no question, no delay, no network traffic it does not already make.

**Why it is a small change here.** The PicoMite's clock is already one number: the uptime plus `TimeOffsetToUptime`. Everything that reads the time goes through one function and everything that sets it through two. The work is to give those three a zone, and to stop each source adding its own offset.

**The decisions** are in section 8, all settled. The ones that shape the rest:

- **Every build** gets `OPTION TIMEZONE`, the time and date reported relative to it, and `EPOCH(UTC)` and `DATETIME$(UTC)`. Flash is not a reason to leave a build out: "All variants that need more flash get it" (Peter). A build that has not the room has its flash boundary raised by one 16 KB step when the code that needs it goes in, with a line in the release notes.
- **Whatever uses much RAM or flash is behind a build switch** (the daylight rule, the chip's watch and aligned write, the GPS setting the clock, NTP at boot), so that a build can be tuned afterwards. There is no measuring stage first: "Do the change but put any large ram or flash users behind a gate so we can tune retrospectively."
- **Two saved flags:** `ZONE_GIVEN`, set when `OPTION TIMEZONE` is first given, without which the firmware never sets the clock by itself; and `CHIP_UTC`, which says that the clock chip holds UTC.

One finding for the CMM2 came out of this survey and was put right the same day: section 5, item 1.

## 2. Where the PicoMite is today

### The clock

| What | Where | Note |
|---|---|---|
| The clock itself | `TimeOffsetToUptime`, `TimeSubSecondUs`, core/MM_Misc.c:96-99 | Seconds to add to the uptime, and the uptime's phase when the time was last set. Starts at 1 January 2024. |
| Read | `gettimefromepoch`, core/MM_Misc.c:575 | The only reader of the date and time. Returns the uptime less the phase, for the milliseconds. |
| Set, whole seconds | `set_time_epoch(epoch, zero_ms)`, core/MM_Misc.c:558 | `zero_ms` starts the milliseconds at 0. |
| Set, microseconds | `set_time_epoch_us`, core/MM_Misc.c:567 | WEB NTP only. |
| Date and time to seconds | `get_epoch`, core/MM_Misc.c:632 | |

### Everything that reads it

| Reader | Where |
|---|---|
| `DATE$`, `TIME$`, `DAY$(NOW)` | core/MM_Misc.c:1776, 1930, 1834 |
| `DATETIME$(NOW)`, `EPOCH(NOW)` | core/MM_Misc.c:597, 691 |
| File dates on B: and C: (`get_fattime`) | misc/SDCard.c:2388 |
| File dates on A: (the `'A'` attribute) | misc/FileIO.c:6238, PicoMite.c:3363, through `get_fattime` |
| Print Screen's file name | misc/FileIO.c:8915 |
| The loader's `datetime` service | misc/Loader.c:192 |
| TLS: `picomite_mbedtls_time`, `mbedtls_ms_time` | net/WiFi.c:69-82. These read `TimeOffsetToUptime` directly, as UTC. |

### Everything that sets it

| Source | Where | What it does now |
|---|---|---|
| `DATE$ =` | core/MM_Misc.c:1750-1766 | As typed. Keeps the milliseconds. |
| `TIME$ = "hh:mm:ss"`, `TIME$ = n` | core/MM_Misc.c:1874-1922 | As typed. Both start the milliseconds at 0, deliberately (4a506b0: `TIME$ = 0` at an external pulse lines the clock up with it). |
| Clock chip: `RtcGetTime` | io/I2C.c:1036 | The chip's time as it is, milliseconds at 0. At boot (misc/SDCard.c:2977), daily (PicoMite.c:1205), `RTC GETTIME`, after `RTC SETTIME`, `OPTION RTC AUTO ENABLE`. A lost time is not taken (#164). |
| `RTC SETTIME` | io/I2C.c:1148-1202, `RtcWriteTime` :874 | Writes the chip as typed, then reads it back. The day of the week written is always 1. |
| WEB NTP | net/MMntp.c:58-73, 150-175 | UTC plus an offset: the command's, else `OPTION TIMEZONE`'s. Does not write the chip; puts off its daily read for a day. |
| NTP at boot: `BootNTP` | net/MMntp.c:281, PicoMite.c:4796 | PicoMitePicoCalc and WebMiteRP2350USB only, and not with `OPTION RTC AUTO ENABLE`. |
| The loader's `datetime_set`, `clock_ntp` | misc/Loader.c:199, 218 | `clock_ntp` does nothing with an RTC configured. |
| GPS | io/GPS.c:842-856 | Never sets the clock. `GPSadjust` moves only `GPS(TIME)` and `GPS(DATE)`. |

### The option

- `Option.TimeZone`, an `int8_t` of quarter hours, `TIMEZONE_OFF` -128 (misc/FileIO.h:417). Read through `OptionTimeZone()` (:551), which takes anything out of range as 0. The default is 0.
- Set by `OPTION TIMEZONE hours | OFF`, WEB builds only, not in a program (core/MM_Misc.c:6978). Listed when it is not 0 (:3409).
- It is in every build's option record, taken from the end of `extensions[]`, so a record saved by an older firmware reads 0.
- It was missing from `OptionMap[]` (core/MM_Misc.c:5053), as was `SDIO`, so `OPTION DISK SAVE` and `LOAD` lost both. Fixed on 9 December (ac23075). The new fields of step 2 must be added to it too.
- `SaveOptions` (misc/FileIO.c:8811) erases and programs the sector every time it is called, changed or not. Since d8ff753 it does not always write `Option` as it stands: while `MODE 800` is in force on a buffered SSD1963 panel it writes the buffered panel's type and touch calibration.

### The faults this removes

From the review behind the proposal, all present at 5f4e6d9:

- Three offsets that know nothing of each other: `OPTION TIMEZONE`, WEB NTP's own, and `OPEN ... AS GPS`'s.
- TLS reads the clock as UTC while it holds local time, so certificate dates are checked wrong by the zone.
- `OPTION RTC AUTO ENABLE` stops NTP at boot, even when the chip has lost its time: the clock then sits in 2024 and every HTTPS site is refused.
- WEB NTP does not correct the chip, so a day later the chip's time, drift and all, replaces the network's.
- No daylight saving. No way to read UTC. A GPS cannot set the clock.
- A clock chip is read and written at whatever point in the second the command runs, so either way the time is up to a second out (a forum reader, 9 December 2026).

## 3. What the CMM2 implementation showed

- **The zone code is portable as it stands.** `Src/Clock.c`'s zone half (the rule's dates, the offset in force, local to UTC, the option's parsing and listing, the TZ string for loadable programs) uses nothing of the hardware. It passes 120 checks on a PC against the Linux zone database, every half hour from 2024 to 2040 for 24 zones.
- **Rule hours need 0 to 31,** not 0 to 23: Egypt ends at 24:00 and Israel starts at 26:00 on a Thursday.
- **A state is needed beside the clock:** whether it holds UTC. Without it, giving a zone cannot tell a time that was typed in (keep what is shown) from one that came from NTP (move what is shown).
- **A WEB NTP offset as a zone for the session** keeps old programs showing the time they always did, with the clock itself in UTC.
- **A burst of old GPS sentences can set the clock back.** A USB receiver's backlog arrives all at once when its port is opened, with sentences marked valid. The clock is set only from sentences that arrive as far apart as their own times say.
- **NTP's time went in to the whole second** on the CMM2 and was 0.1 to 1 s slow. The PicoMite already keeps the microseconds here.
- **A GPS-set clock is steadily slow by the receiver's own delay** (0.07 s measured with a u-blox 7), so NTP's time should outrank it.
- **Copying a clock chip's whole seconds** in or out loses up to a second each way. Watching for the chip's second to change, a read every millisecond or two for at most a second from the routine checks, brings it in to 3 ms without stalling a program.

What does not carry over: the CMM2's battery-backed processor clock, its RTC shift register and backup register, and its DS3231 on a bit-banged bus. The PicoMite's clock is software and forgets everything at power-off, which makes its side simpler.

## 4. Design

### 4.1 One clock, in UTC

`TimeOffsetToUptime` and `TimeSubSecondUs` stay as they are and hold UTC. No new clock, no new timer.

A RAM flag, `ClockUTC`, says whether the clock is known to hold UTC:

- true after NTP or a GPS has set it, after it was typed with a zone given, and after a read from a chip with a zone given or from a chip marked as holding UTC (4.6);
- false at power-up (2024), after it was typed with no zone given, and after a read from a chip with no zone given and no such mark.

### 4.2 The zone

```
OPTION TIMEZONE hours [, rule]
OPTION TIMEZONE OFF
```

- `hours`: the standard (winter) time's offset from UTC, -12 to 14 in quarter hours, as now. On every build.
- `rule`: the daylight saving rule: `EU`, `US`, `AU`, `NZ`, or a rule written out as Linux's TZ has it, `"M3.5.0,M10.5.0/3"`. It adds an hour between its two dates.
  - **The time of day of each change is part of the rule** (Peter: "the option timezone command may also need a time of day for the change as this can vary"). Written out, it follows the date after a `/`: `M10.5.0/3` is the last Sunday of October at 03:00; with none it is 02:00 local. The hour runs from 0 to 31 (Egypt ends at 24:00, Israel starts at 26:00 on a Thursday), and a bit says that the time is in UTC, as the EU's is (01:00 UTC everywhere). The four presets have their times built in.
  - **No rule means no daylight saving** (China, Arizona, Darwin, and most of the world). The southern hemisphere, where summer time starts late in one year and ends early in the next, is the rule's two dates in that order.
  - One limit, for the manual: the rule adds exactly one hour. Lord Howe Island, which moves by 30 minutes, is the only place known that it does not fit.
  - **The rule is behind a build switch** (`CLOCK_DST`), to be set build by build later (4.12). On a build without it, a rule given to `OPTION TIMEZONE`, at the prompt or in a program, is an error that says so, and `OPTION DISK LOAD` of a record that holds one says the same: a clock an hour out all summer with nothing said would be worse.
- `OFF`: no conversion, and the firmware never sets the clock by itself.
- **Allowed in a program, and saved as at the prompt** (decision D8): a program that gave `WEB NTP` or `OPEN ... AS GPS` an offset now gives its zone this way, and a forum reader's vehicle clock steps through Australia's zones with two buttons. `SaveOptions` is changed to write the flash only when the record differs from what is saved, so a program that gives the same zone at every start costs nothing. What is compared is the record as it would be written: after the version's hash is put in it, and after `MODE 800`'s substitution (section 2). A program's `OPTION TIMEZONE` changes the board's saved zone, as any `OPTION` in a program does.

**Storage**, from the end of `extensions[]` in every arm of the option record (the PC3's has 54 bytes left), so every saved record reads them as 0:

| Field | Size | Meaning |
|---|---|---|
| `TimeZone` | exists | Quarter hours, or `TIMEZONE_OFF` |
| `DST[4]` | 4 bytes | The rule's two halves, 16 bits each, as the CMM2's: month, week, day of the week, hour 0-31, and a bit for a time in UTC (the EU's) |
| `ClockFlags` | 1 byte | Bit 0, `ZONE_GIVEN`: `OPTION TIMEZONE` has been given since the options were last reset. Bit 1, `CHIP_UTC`: the clock chip holds UTC (4.6) |

**Why `ZONE_GIVEN`.** On the CMM2 the default is OFF, so any zone at all means the user has asked for one. Here the default is 0, kept so that a WiFi board with no zone set still gets its clock by NTP at boot and its certificates checked. So 0 cannot say whether the user chose UTC or chose nothing. The flag does. It is what "a zone is given" means below, and `OPTION LIST` shows `OPTION TIMEZONE 0` when the flag is set and the zone is 0.

There is no zone for the session: the first draft kept `WEB NTP offset` working by making the offset a zone until the next restart. The offset is removed (4.7), and with it that.

### 4.3 Reading the time

`gettimefromepoch` adds the offset in force, so everything in section 2's readers table gives local time with no other change. With zone 0 and no rule, or OFF, the offset is zero and the function is what it is today, less one test.

Added: `gettimeutc`, the same without the offset, for `EPOCH(UTC)`, `DATETIME$(UTC)` and the loader. TLS already reads `TimeOffsetToUptime` directly and becomes right by itself.

The offset is worked out from the rule each time the clock is read. On the CMM2 that is two calls of the date arithmetic per read. No cache of the year's two change times to begin with: the clock is read from threads and from the second core, and with no cache there is nothing new to make safe. `TIME$` in a tight loop is timed when the rule goes in; a cache is added only if that shows a cost worth it (decision D11).

### 4.4 Setting the time by hand

`DATE$ =`, `TIME$ =`, `RTC SETTIME` and the loader's `datetime_set` take local time. With a zone in use it is converted to UTC (the hour that daylight saving skips is taken as standard time, the hour that comes twice as its first time round). `ClockUTC` becomes true if a zone is given, false if not.

`TIME$ = "hh:mm:ss"` and `TIME$ = n` go on starting the milliseconds at 0. `DATE$ =` goes on keeping them.

### 4.5 Giving and changing the zone

When `OPTION TIMEZONE` is given:

- **`ClockUTC` false** (typed, or from a chip not marked as UTC, with no zone): the time shown stays as it is and the clock is moved to UTC. `ClockUTC` becomes true. With a chip configured it is rewritten in UTC and marked (`CHIP_UTC`).
- **`ClockUTC` true** (NTP, GPS, or a zone was already given): the clock is left alone and the time shown moves to the new zone, as on any computer or telephone.

### 4.6 The clock chip

**What it holds.** UTC once the firmware has written it with the clock known to be UTC; before that, whatever was put in it, as now. The saved flag `CHIP_UTC` says which:

- set when the chip is written from a clock that holds UTC: after NTP or a GPS, when a zone is first given (4.5), and by `RTC SETTIME` with a zone given;
- cleared by `RTC SETTIME` with no zone given, and by a reset of the options.

Without the flag, a board with no zone given whose chip NTP had corrected would, at the next start, read the chip as a time typed in; a zone given later would then keep the time shown and be out by the zone (section 4.14 had this as a known fault). The flag costs one write of the options, the first time the chip's state changes, made with the chip's own write from the routine checks.

`RTC GETREG` and `RTC SETREG` stay raw, so a program that reads the chip's registers itself reads UTC once the chip holds it, its day of the week and alarms included. The manual says so.

**The day of the week.** `RtcWriteTime` writes 1 whatever the date. It should write the real day (of the UTC date), 1 for Monday to 7 for Sunday, as the CMM2 does; a reader's programs use that register.

**Reading it** (boot, daily, `RTC GETTIME`, `OPTION RTC AUTO ENABLE`):

1. The whole seconds are taken at once, as now, so the clock is right to the second immediately and boot is not held up. With `CHIP_UTC` set they are UTC. With it clear and a zone given (a board coming from RC1 or RC2 with a zone and a chip, 4.14) they are local time: converted, and the chip rewritten in UTC and marked. With it clear and no zone given they are taken as they are, and `ClockUTC` is false.
2. Then the chip's second is watched for its change: the seconds register read every 2 ms from the routine checks for at most a second (one register is 0.4 ms at 100 kHz, 0.1 ms at 400 kHz). When two reads 2 to 6 ms apart differ, the second started between them, and the clock is set from that if it is more than 8 ms out.
3. The watch gives up after 10 seconds if no two reads were close enough (a program of slow statements), and is tried again at the next daily read. The existing guards stay: not while a Wii controller is being read or a program holds the system I2C bus.
4. Nothing in the watch, or in the scheduled write below, may raise an MMBasic error: they run from the routine checks in the middle of a program. Today's daily read can: `RtcGetTime(0)` stops a running program with an error when the chip does not answer (io/I2C.c:1081), against its own comment. Step 5 makes the background paths silent: a chip that does not answer is tried again in an hour, and `RTC GETTIME` is where it is reported.

`RTC GETTIME` waits for the watch to finish (at most a second and a bit), so the statement after it sees the exact time.

**Writing it.** A chip's second starts when its seconds register is written (DS1307, DS3231 and RV-3028; the PCF8563 to be confirmed on the bench in step 5). So:

- `RTC SETTIME` with a date and time: written as the command runs, as now. That is what the user asked for: this second starts now.
- **New: `RTC SETTIME` with no arguments** writes the clock into the chip, waiting for the clock's next second to start (at most a second). This is the reader's request: today a program builds the arguments from `DATE$` and `TIME$` and the chip ends up to a second behind.
- After NTP or a GPS has set the clock, with a chip configured: the chip is written the same way, from the routine checks at the clock's next second, not inside the network or GPS code.

**A chip that has lost its time** is still not taken (#164). With this plan NTP or a GPS then repairs it, as each writes the chip.

**`OPTION RTC AUTO ENABLE` no longer blocks NTP** at boot or in the loader's `clock_ntp`. The chip gives the time at once; NTP then corrects the clock and the chip.

### 4.7 NTP

- WEB NTP sets UTC, to the microsecond as now, sets `ClockUTC`, and schedules the chip's write. No offset is added to the clock.
- **The time offset is removed from the command** (decision D1): `OPTION TIMEZONE` is the zone. The command is `WEB NTP [, server [, timeout]]`: the server and the timeout keep their places, so `WEB NTP , "pool.ntp.org"` reads as before, and a value where the offset was is an error that names `OPTION TIMEZONE`. A program that ran `WEB NTP 10` stops there, with the remedy in the message, and does not go on showing UTC.
- The status line prints local time.
- **At boot** (decision D3), behind a build switch:
  - on the PicoMitePicoCalc and WebMiteRP2350USB as now (zone not OFF); on every other WiFi build once a zone is given; never with OFF;
  - a clock chip no longer stops it (4.6), nor the loader's `clock_ntp`;
  - **the start waits for the answer only when the clock has no time yet** (no chip, or one that has lost its time): anything that uses TLS needs it, and the wait is `BootNTP`'s 5 seconds at most, as now. When a chip has given the time, the request is sent and not waited for: the clock is corrected when the answer comes, and nothing is said if it does not. A board with a chip on a network with no internet then starts as fast as it does now.

The CMM2's `Src/net/picomite/MMntp.c` is close to this file: it was the PicoMite's with the clock in UTC, less `BootNTP`, which the CMM2 has in `Clock.c`. It keeps the offset as a zone for the session, which the PicoMite now has not (section 5).

### 4.8 GPS

On every build that has a GPS, behind a build switch, with a zone given and not OFF, a valid fix sets the clock:

- at the first fix and then hourly;
- when the clock is 0.1 s or more out, or a second or more for a day after NTP set it;
- to the sentence's time plus how long ago the sentence began to arrive. `time_us_64()` is stamped in `GPSrxByte` (io/Serial.c:75), the one place where every input, the two UARTs' interrupts, a USB receiver and Bluetooth, hands over a finished line; on a UART the time its characters took is added;
- only from sentences arriving as they are made (section 3), and not one that waited over 0.8 s to be parsed;
- not a date before 2026 (a receiver whose week number has rolled over).

**`GPS(TIME)` and `GPS(DATE)` return local time by `OPTION TIMEZONE`** (decision D1), the daylight hour included where the rule is in the build, so they agree with `TIME$` and `DATE$`. **The offset is removed from `OPEN ... AS GPS`**: the command is `OPEN comspec AS GPS [, , monitor]`, the monitor keeping its place, and a value where the offset was is an error that names `OPTION TIMEZONE`.

With `OPTION GPS` the receiver runs all the time, so a board with it and a zone keeps its own clock with nothing in the program.

### 4.9 How exact each path is

| Path | Now | After |
|---|---|---|
| WEB NTP | Network's precision | The same |
| GPS | Does not set the clock | About 0.1 s slow, steadily: the receiver's own delay |
| `TIME$ = "hh:mm:ss"`, `TIME$ = n` | That second starts as the command runs | The same |
| Chip to clock | Up to 1 s slow | A few milliseconds |
| Clock to chip | Up to 1 s slow (program-built `RTC SETTIME`) | A few milliseconds (`RTC SETTIME` alone, NTP, GPS) |

### 4.10 BASIC additions

| New | Gives |
|---|---|
| `EPOCH(UTC)` | Seconds since 1970, UTC: Unix time |
| `DATETIME$(UTC)` | The UTC date and time |
| `MM.INFO(TIMEZONE)` | The hours from UTC in force now, daylight saving included |
| `MM.INFO(OPTION TIMEZONE)` | The option as typed, or "OFF" |
| `RTC SETTIME` (no arguments) | The clock written into the chip at the start of a second |

`EPOCH(NOW)` and `DATETIME$(NOW)` stay local, so `DATETIME$(EPOCH(NOW))` still matches `DATE$` and `TIME$`.

`NOW` shadows a variable of that name (a plain `checkstring`, core/MM_Misc.c:594). `UTC` must not do the same in `DATETIME$`: that function takes a number of seconds, and a variable called `utc` holding one is likely in just the programs this is for, which would silently print the present time. So in `DATETIME$`, `UTC` gives way to a variable of that name where the program has one (decision D7). `EPOCH` takes a string, so the bare word cannot be a variable there.

Changed, as 4.7 and 4.8 have it: `WEB NTP` and `OPEN ... AS GPS` take no offset, `GPS(TIME)` and `GPS(DATE)` are local time by `OPTION TIMEZONE`, and `OPTION TIMEZONE` is on every build and allowed in a program.

### 4.11 Loadable programs

Three services added at the end of the table in `loader/pmimg.h`, after `touch`, found by the table's size as the others added since RC2 are:

| Service | Gives |
|---|---|
| `clock_utc()` | Seconds since 1970, UTC |
| `clock_zone(tz, size)` | The seconds to add for local time now, and the zone as a POSIX TZ string (`LCL-1LDT,M3.5.0/2,M10.5.0/3`) |
| `clock_to_utc(local)` | A local time as UTC |

`datetime` stays local. In `tools/sdk/syscalls.c`: `time()` and `gettimeofday()` become UTC, TZ is put in the environment at the program's start so `localtime()` is the zone's, and `stat()`'s file times are converted. These are the CMM2 SDK's changes, with the test "is the service there" in place of the CMM2's version number. A program built before sees no difference: `datetime` is still local and it still reads it as if it were UTC.

### 4.12 Which builds get what

Flash free on 10 December, in bytes, from the build's own check, with the WebMiteRP2040's boundary at 1360 KB:

| Build | Free | | Build | Free |
|---|---|---|---|---|
| PicoMiteRP2040 | 776 | | WebMiteRP2350 | 400 |
| PicoMiteRP2040VGA | 888 | | PicoMiteHDMIUSB | 704 |
| PicoMiteRP2040USB | 1,296 | | PicoMiteRP2350USB | 5,336 |
| PicoMiteRP2040MIN | 6,924 | | PicoMiteHDMIWEB | 6,180 |
| PicoMiteRP2040VGAUSB | 10,912 | | PicoMiteRP2350BTH | 7,264 |
| WebMiteRP2040 | 16,256 | | Every other RP2350 build | 7,420 or more |

The WebMiteRP2040 had 80 bytes until that day. Its boundary was raised because a display fix would not fit and, in Peter's words, "you can't leave bugs in"; the room that leaves is what this plan needs there. Its RAM is the tighter side now: 1.4 KB between the heap and the stack.

The cost, taken from the CMM2's object (a different processor and optimisation, so an estimate only): the zone and rule about 1.6 KB, the GPS's part 0.4 KB, the chip's watch and aligned write about 0.6 KB: about 2.6 KB in all. The real figures are read from the all-variant build as each part goes in.

**Decided (Peter, 10 December).**

- **Every build gets the core** (D1): `OPTION TIMEZONE`, the time and date reported relative to it, `EPOCH(UTC)` and `DATETIME$(UTC)`, and the values of NTP, a GPS and a clock chip held in UTC. It has no build switch.
- **Whatever uses much RAM or flash is behind a build switch** (D13: "put any large ram or flash users behind a gate so we can tune retrospectively"), each set build by build in configuration.h:

| Switch | What it holds | To begin with |
|---|---|---|
| `CLOCK_DST` | The daylight rule: its parsing, its dates, the hour it adds | **On in every build** (Peter, 10 December: "switch it on in every build"). Measured: 984 bytes of flash on a PicoMitePC3, 1,096 on a PicoMiteRP2040, no RAM |
| `CLOCK_RTC_ALIGN` | The chip's watch for its second, and the aligned write (4.6) | On where there is an `RTC` command |
| `CLOCK_GPS_SET` | A GPS setting the clock (4.8) | On where there is a GPS |
| `CLOCK_BOOT_NTP` | NTP at boot (4.7) | On in the WiFi builds |

- **No measuring stage first** (D13). The code goes in step by step; every step builds all twenty variants, and their margins are read then.
- **"All variants that need more flash get it"** (D10): a build whose image would pass its boundary has `FLASH_TARGET_OFFSET` raised by one 16 KB step, "only when needed of course", in the commit that needs it. **A plain raise:** everything above the boundary moves up. By the estimate the builds nearest to one are the WebMiteRP2350 (400 bytes), the PicoMiteHDMIUSB (704), the PicoMiteRP2040 (776), its VGA build (888) and its USB build (1,296).

**What a step costs its users.** The options, the saved program, the flash slots and the A: drive move, so the first start after the update clears them, and A: is 16 KB smaller. The release notes say so for each build it is done to, as they do for the WebMiteRP2040. V8 has moved almost every build's boundary from V7's already, so an update from V7 resets the board whatever is done here; a step adds a reset only for those who ran a beta or a release candidate on that build.

**Why every build, the ones with no WiFi included.** They have the clock chip and the GPS, which are half of what this is for (the forum reader's vehicle clock needs no WiFi), and one behaviour on every build means `OPTION TIMEZONE` and `EPOCH(UTC)` need no list of builds in the manual. The WebMiteRP2040 has TLS, so it must hold UTC whatever else: today, with a zone set, its certificate checks read local time as UTC.

**RAM on the RP2040.** Flash can be given; RAM cannot. The WebMiteRP2040 has 1.4 KB between its heap and its stack and the PicoMiteRP2040USB 1.6 KB. The feature's own variables are a few tens of bytes, but the rule's date arithmetic and the chip's watch use stack. A build found too short has a switch turned off: the chip's watch first.

### 4.13 A board that never uses the time

Guaranteed, and checked in step 9:

- Zone never given: `gettimefromepoch` adds nothing; the clock starts at 1 January 2024 and holds what is put in it.
- Nothing new runs at power-up: no question, no message, no wait, no I2C or network traffic that is not there today.
- `TIMER`, `PAUSE`, `SETTICK` and pulse timing are not touched: they never used the clock.
- This is so on every build, by the design and not by leaving the code out: with no zone given the new code adds nothing to a reading and starts nothing.

### 4.14 Upgrading

| Board | What the user sees |
|---|---|
| No zone ever given | Nothing |
| WiFi, zone already set by `OPTION TIMEZONE` in RC1 or RC2 | The saved record has no `ZONE_GIVEN` flag. A non-zero zone is taken as given. Zone 0 is taken as never given: type `OPTION TIMEZONE 0` to turn on GPS setting. |
| The same, with a clock chip | The chip holds local time and is not marked as UTC: at the first read it is converted, rewritten in UTC and marked (4.6). The time shown does not change. |
| A program using `WEB NTP n` | It stops at that line with an error that names `OPTION TIMEZONE`. Take the offset out (`WEB NTP`, or `WEB NTP , server`) and give the zone with `OPTION TIMEZONE n`, in the program or once at the prompt. |
| A program using `OPEN ... AS GPS, n` | The same: the offset out (`AS GPS`, or `AS GPS, , monitor`), and `OPTION TIMEZONE n`. `GPS(TIME)` and `GPS(DATE)` then give the same local time as before. |
| A chip holding local time, then a zone is given | The time shown stays; the chip is rewritten in UTC |
| WiFi, a chip, no zone given, NTP at boot (PicoCalc, WebUSB) | The clock and the chip become UTC, which with no zone is what `TIME$` shows, and the chip is marked as UTC. Giving a zone in a later session, with the network down, moves the time shown to the zone, rightly. |
| A program that sets `TIME$` from `GPS(TIME)` itself | It goes on working: `GPS(TIME)` and `TIME$` are both local by `OPTION TIMEZONE`. Once a zone is given the firmware sets the clock from the GPS itself and the code can be dropped. |
| A build without the daylight rule, given one | An error that says the build has none (4.2). |

## 5. Differences from the CMM2

1. **`TIME$ = n` and the milliseconds: the same on both again.** The PicoMite starts the milliseconds at 0 for `TIME$ = n`, on purpose (4a506b0, a user's request: `TIME$ = 0` at a GPS pulse). The CMM2 did the same until 3e62082, which made `TIME$ = n` keep the fraction. That was put back on 9 December: on both, `TIME$ =` in either form starts the second as the command runs, and `DATE$ =` and a zone change keep the fraction.
2. **The default.** 0 here, OFF on the CMM2. Hence `ZONE_GIVEN` here.
3. **The clock's state.** A RAM flag here, and a saved flag for what the chip holds; a backup register there, because that clock survives power-off.
4. **Setting the fraction.** Direct here (`set_time_epoch_us`); the RTC's shift register there.
5. **The chip.** Four kinds on the system I2C bus here, read and written by command; one DS3231 there, kept in step automatically.
6. **The start-up question** ("the clock has lost its time") is the CMM2's only.
7. **The offsets.** Removed here from `WEB NTP` and `OPEN ... AS GPS`, a value there an error; the CMM2 keeps `WEB NTP offset` as a zone for the session. To be brought into line there or left, as Peter decides for the CMM2.
8. **`UTC` in `DATETIME$`** gives way to a variable of that name here (D7). The CMM2 needs the same change to stay in step.
9. **The build switches** (4.12) are the PicoMite's: the CMM2 has the room for all of it.

## 6. Implementation steps

Each step builds every variant and leaves the firmware working. Steps 3 to 6 are separate commits so that any one can be reverted.

### Step 0. The switches

There is no measuring stage (D13). What comes first is small:

- The four switches of 4.12 in configuration.h, set for each build, with `CLOCK_DST` off everywhere until Peter says which builds have it.
- The decisions of section 8 are settled; nothing waits on them.

At every later step the margins of all twenty variants are read from the build. A build that will not fit has its flash boundary raised a step in that commit (D10), or, for RAM, a switch turned off.

### Step 1. The zone module

- Split the CMM2's `Src/Clock.c`: the zone half into `Zone.c`, the same file in both repositories (`core/Zone.c` here). It needs only the option's fields, the clock in UTC seconds, and MMBasic's `error`, `getargs`, `getnumber`, `getCstring`.
- A `ZoneGiven()` each side: the flag here, "not OFF" on the CMM2.
- The CMM2's `tests/host/clock_host.c` then tests the shared file; copy the test here as `tests/host/`.

*Done when:* the host test passes against the PicoMite's copy, and the CMM2 builds and passes its board tests after the split.

### Step 2. The option

- `DST[4]` and `ClockFlags` in `struct option_s` (misc/FileIO.h), from `extensions[]` in each arm; the size assertion holds.
- `OPTION TIMEZONE` moved out of `#ifdef PICOMITEWEB` to every build, parsed by `Zone.c`, allowed in a program, setting `ZONE_GIVEN`. The rule's half of the parser under `CLOCK_DST`; without it a rule is an error, at the prompt, in a program and in `OPTION DISK LOAD`.
- `OPTION LIST` and `MM.INFO(OPTION TIMEZONE)`.
- `OptionMap[]`: `DST` and `ClockFlags` (`TimeZone` and `SDIO` are there since ac23075).
- `SaveOptions` writes only when the record as it would be written differs from the flash (4.2).

*Done when:* the option survives a restart and `OPTION DISK SAVE` / `LOAD`; a record saved by RC2 reads as before; a program giving the same zone twice writes the flash once.

### Step 3. The clock core

- `gettimefromepoch` adds the zone; `gettimeutc` beside it.
- `cmd_date`, `cmd_time`, `ld_settime`: local to UTC, and `ClockUTC`.
- The first-zone rule of 4.5 in `OPTION TIMEZONE`.
- `EPOCH(UTC)`, `DATETIME$(UTC)`, `MM.INFO(TIMEZONE)`.

*Done when:* with `OPTION TIMEZONE 1, EU`, `TIME$` is an hour (two in summer) ahead of `DATETIME$(UTC)`; a clock set across each daylight change reads right either side of it; file dates and Print Screen's names are local.

### Step 4. NTP

- net/MMntp.c: the clock set in UTC; the offset's argument kept as a place and refused as a value (4.7); `BootNTP` in every WiFi build under `CLOCK_BOOT_NTP`.
- PicoMite.c:4796 and misc/Loader.c:221: no test of `Option.RTC`; the boot rule of 4.7: waited for only when the clock has no time yet.
- The chip's write scheduled after NTP (it does nothing until step 5).
- The CMM2's `tools/port_net.py` has `MMntp.c` on its `AHEAD` list: the two files now differ in the offset (section 5), so it stays there until that is settled for the CMM2.

*Done when:* `WEB NTP` gives UTC in `DATETIME$(UTC)` and local time in `TIME$`; `WEB NTP 5.5` is an error that names `OPTION TIMEZONE` and `WEB NTP , "pool.ntp.org"` works; with no chip the start waits for the answer and with one it does not; an HTTPS fetch works with a zone west of Greenwich; the error against a PC's NTP-checked clock is within the network's.

### Step 5. The clock chip

- `RtcGetTime`: the UTC rule of 4.6 and `CHIP_UTC`, then the watch for the second.
- The background read, the watch and the scheduled write raise no error (4.6, item 4).
- The watch and the scheduled write in the routine checks, replacing the daily read at PicoMite.c:1205.
- `RTC SETTIME`: local in, UTC to the chip; with no arguments, the clock at its next second; the real day of the week.
- `RTC GETTIME` waits for the watch.
- Check on the bench, for each of the four chips, that writing the seconds register starts its second.

*Done when:* for each chip fitted, the chip's second and `TIME$`'s milliseconds agree within 5 ms after `RTC SETTIME`, after `WEB NTP`, and after a restart; a chip that has lost its time is still not taken; a program running a tight loop loses no more than a few percent for the second the watch runs; a running program is not stopped when the chip is unplugged; a chip that NTP corrected with no zone given reads right after a restart and a zone given then; a chip left in local time by RC2 with a zone reads right at the first start.

### Step 6. GPS

- io/Serial.c: the arrival stamp in `GPSrxByte`. `processgps`: the line and its stamp taken together.
- io/GPS.c: the call from the RMC branch, under `CLOCK_GPS_SET`; `Zone.c`'s rules of 4.8. `GPS(TIME)` and `GPS(DATE)` by `OPTION TIMEZONE`.
- misc/FileIO.c (`OPEN ... AS GPS`): the offset's argument kept as a place and refused as a value; `GPSadjust` goes.

*Done when:* with a zone given, a clock put 5 s out is set by the first live fix and reads steadily within about 0.1 s; with no zone given, and with OFF, it is left alone; opening a USB receiver that has a backlog does not set the clock back.

### Step 7. Loadable programs

- The three services in `loader/pmimg.h` and misc/Loader.c.
- `tools/sdk/syscalls.c` and the start-up file: the CMM2 SDK's changes.
- Rebuild the apps that read the time: curl, radio, radiotouch, sql, and the emulators that stamp files.

*Done when:* a test program's `time()` is UTC and its `localtime()` matches `TIME$` across a daylight change; curl's certificate checks pass with a zone set; an app built before still runs.

### Step 8. In the same release, on its own

- The USB serial STALL gap: `tinyusb-patches/cdc_host.patch` leaves a stalled bulk IN endpoint dead; the CMM2's `cdc_host.c` has the fix (065e5e3). A task and a commit of its own, so that either can be reverted without the other, **and out in the same release as this work** (decision D12: that is what the note of 9 December meant). Before step 6 is tested with a USB receiver, which is one of the devices that can meet the stall.

### Step 9. Documents

- The manual: the CMM2's chapter `docs/manual/text/21d_time_date.md` carried into `PicoMite_User_Manual.docx` as a chapter "Time and Date". Its one hardware section is rewritten for the PicoMite's clock (starts in 2024, `OPTION RTC AUTO ENABLE`, `RTC GETTIME` and `SETTIME`); `RTC GETREG` and `SETREG` are named in "Programs That Read the Clock Chip Themselves"; every example is run on a board.
- The reference entries: `OPTION TIMEZONE`, `WEB NTP`, `RTC`, `TIME$`, `DATE$`, `EPOCH`, `DATETIME$`, `MM.INFO`, `OPEN ... AS GPS`, `OPTION GPS`, with applicability labels as `MANUAL_STYLE.md` has them.
- The help file regenerated (`tools/gen_help.py`).
- `docs/Loader_Plan.md` and the SDK's notes for the three services.
- The release notes, with section 4.14 as the upgrade notes.

### Step 10. Release checks

- All twenty variants build; `tools/release_preflight.py` passes.
- The release notes name every build whose flash boundary moved, and what its users lose at the update.
- The test matrix of section 7 on each board to hand.

## 7. Testing

**On a PC.** The CMM2's host test, extended for `ZONE_GIVEN`: the four preset rules and the written-out ones against the zone database; local to UTC and back; the TZ string read by glibc; the option's errors and listing; the first-zone rule; the GPS's rules with simulated sentences; the chip's watch and aligned write with a simulated chip.

**On a board, measured.** The method used on the CMM2 works here unchanged: `PRINT TIME$` with `OPTION MILLISECONDS ON`, timed at the PC as the command is sent, the PC's own clock checked against an NTP server first. It is good to a millisecond or two.

| Test | Board |
|---|---|
| Zone, rule, both daylight changes, hand setting | Any RP2350 |
| WEB NTP, the refused offset, boot NTP with and without a chip, HTTPS west of Greenwich | PC3, PicoCalc, WebMiteRP2350, WebMiteRP2040 |
| Each clock chip: read, write, lost time, with and without WiFi | A board with DS3231, DS1307, PCF8563, RV-3028 in turn |
| GPS on a UART, on USB, on Bluetooth; `OPTION GPS` | PC3 or PicoMiteRP2350USB |
| A loadable program's `time()` and `localtime()`; curl | PC3 |
| No zone given: nothing differs | PicoMiteRP2040, WebMiteRP2040 |
| A build with no WiFi: zone, hand setting, a clock chip, a GPS | PicoMiteRP2040, PicoMiteRP2040VGA |
| A build without `CLOCK_DST`: a rule is refused, and the rest works | Whichever has it off |
| A build whose flash boundary moved: it starts, resets its options and formats A: | Each such build |
| An RC2 option record read by the new firmware | WebMiteRP2350 |

## 8. The decisions

All settled with Peter on 10 December 2026 (D4 the day before). His words are quoted where they are the decision.

| | Question | Decided |
|---|---|---|
| D1 | Which builds get it? | "Every build gets option timezone and every build reports the time and date relative to it, every build gets EPOCH(UTC) / DATETIME$(UTC). Make the daylight savings auto correction gated so we can later decide on a case by case basis. All builds that support GPS can update the time from it and the offset parameter for the gps is removed and replaced by option timezone. The time offset is removed from the WEB NTP command and option timezone used instead." And: "GPS(date) and GPS(time) return local time using option timezone." |
| D1a | The removed offsets' arguments | Their places are kept (`WEB NTP , server`; `AS GPS, , monitor`). A value there is an error that names `OPTION TIMEZONE`. |
| D2 | The saved flags | Both: `ZONE_GIVEN` (nothing automatic until `OPTION TIMEZONE` has been given once, 0 included) and `CHIP_UTC`. |
| D3 | NTP at boot | Every WiFi build once a zone is given (the PicoMitePicoCalc and WebMiteRP2350USB as now); a clock chip does not stop it; the start waits for the answer only when the clock has no time yet. |
| D4 | `TIME$ = n` and the milliseconds | They start at 0, on both platforms (9 December). |
| D5 | The chip at boot | The whole seconds at once, then the watch for its second in the background, behind its switch. |
| D6 | Writing the chip | All three: `RTC SETTIME` with no arguments, the chip written after NTP or a GPS sets the clock, and the real day of the week. |
| D7 | `EPOCH` and `DATETIME$` | `NOW` stays local and `UTC` is added, as on the CMM2. In `DATETIME$`, `UTC` gives way to a variable of that name. |
| D8 | `OPTION TIMEZONE` in a program | Allowed, and saved; `SaveOptions` writes the flash only on a change. |
| D8a | A rule on a build without the daylight rule | An error that says so. |
| D9 | A hint when NTP corrects a chip-set clock | None. |
| D10 | A build with no flash for it | "All variants that need more flash get it": a plain raise of one 16 KB step, "only when needed of course". |
| D11 | A cache of the year's daylight changes | None to begin with. Noted with it: the rule carries the time of day of each change, and no rule is no daylight saving (4.2). |
| D12 | The USB serial STALL fix | Its own task and commit, in the same release as this work. |
| D13 | Measuring first | No: "Do the change but put any large ram or flash users behind a gate so we can tune retrospectively." |

Settled since: `CLOCK_DST` is on in every build (Peter, 10 December, once its size was known and its rules had been run on a board), and the CMM2 took the PicoMite's way on the offsets, on `UTC` in `DATETIME$`, on NTP at the start-up and on the GPS's rules.

## 9. Risks

- **Flash.** No longer a limit (D10), but each step of a boundary clears its users' boards once, and with no measuring stage the steps are found as the code goes in: they should still go out together, in one release with one set of warnings, and not one build at a time.
- **RAM on the RP2040.** It cannot be given as flash can. 1.4 KB is left between heap and stack on the WebMiteRP2040 and 1.6 KB on the PicoMiteRP2040USB. Read from the build at each step; the switches are the remedy.
- **Programs that stop.** Every program that gave `WEB NTP` or `OPEN ... AS GPS` an offset stops at that line until it is changed (D1a). That is the decision, the message says what to do, and the release notes and the manual must say it first.
- **Four switches are sixteen combinations.** Every build's own combination is built at each step, and the host test covers the zone with and without the rule; a combination no build uses is not tested.
- **The PCF8563.** If writing its seconds register does not start its second, its aligned write needs its STOP bit, or it stays to the second.
- **The system I2C bus.** The watch makes up to 500 short reads in its second. It keeps the daily read's guards, and gives way to a program that holds the bus; it must be checked against an I2C keyboard and a Wii controller on the same bus.
- **`SaveOptions` in a program.** The erase stops interrupts for tens of milliseconds, as any `OPTION` does at the prompt today; a program that changes zone while sound is playing will hear it.
- **Two cores and threads.** `TimeOffsetToUptime` is 64 bits and is not written atomically. That is so today; nothing here makes it worse, but the zone's cache (4.3), if ever added, must be safe to read from a thread and from the second core.
- **The options written from the routine checks.** `CHIP_UTC` is saved the first time the chip's state changes, with the chip's scheduled write: one erase, interrupts off for tens of milliseconds, in the middle of whatever is running. Once per board in practice; the scheduled write must wait for a moment when a flash write is allowed (not during a file transfer or while sound is playing).
- **The saved record's size** is fixed at 896 bytes. Five bytes come from `extensions[]`; the static assertion catches a slip.

## 10. The review of 9 December

The plan was reviewed against main at ac23075. Its survey of the code stood: no reader or setter of the clock was found that section 2 does not list. What changed:

1. **Flash (4.12, D1, D10).** The table was RC2's and covered only the RP2040 builds. Two RP2350 builds have no room, and the WebMiteRP2040 has 72 bytes, not 0.8 KB. D10 is new.
2. **The day's commits.** `TimeZone` and `SDIO` are in `OptionMap[]` already; `SaveOptions` now writes a substituted record in `MODE 800`, which the "only when it differs" comparison must allow for (4.2, step 2).
3. **`CHIP_UTC` (4.2, 4.6, 4.14).** A saved flag for what the chip holds. It removes the fault 4.14 listed (a zone given after NTP had corrected the chip of a board with no zone), and it brings a board from RC2 with a zone and a chip in local time over without a wrong hour. D9's hint is no longer wanted.
4. **No error from the background (4.6, step 5).** The chip's watch and scheduled write must not raise an MMBasic error; today's daily read can.
5. **`UTC` and a variable of that name (4.10, D7).**
6. **NTP at boot without a wait on the builds new to it (4.7, D3).**
7. **No cache to begin with (4.3, D11); the USB STALL fix on its own (step 8, D12); step 0 measures four builds (D13).**

**10 December.** The WebMiteRP2040's flash boundary was raised by 16 KB (it had 80 bytes; a display fix would not fit), and Peter asked for the time work on that build, which has TLS. Changed for it: the summary, 4.12 (the table of flash, and the WebMiteRP2040 now with every RP2350 build), 4.13, step 0, the tests, D1, D10 (the same step has now been taken once), D13 and the risks (flash no longer, RAM instead).

**10 December, later.** Peter: "All variants that need more flash get it." D1 and D10 are decided by it: no build is left out for flash, and a build that needs a step of its boundary gets one. Changed: the summary, 4.12 (every build now gets the feature; three RP2040 builds with no WiFi join the two RP2350 ones expected to need a step), 4.13, step 0, the release checks, the tests, D1, D10, D13 and the risks. No boundary but the WebMiteRP2040's has been moved: the others move when the code that needs it goes in.

**10 December, the decisions.** Peter went through D1 to D13 one at a time; section 8 has each as decided. What they changed in the design: every build gets the core, and the four build switches of 4.12 take the place of the measuring stage (step 0); the offsets of `WEB NTP` and `OPEN ... AS GPS` are removed, a value in their place an error, and with them the zone for the session (4.2, 4.7, 4.8, 4.14); `GPS(TIME)` and `GPS(DATE)` are local by `OPTION TIMEZONE`; NTP at boot waits only when the clock has no time (4.7); the daylight rule is behind `CLOCK_DST` and refused where it is not built (4.2); a flash step is a plain raise, when needed (4.12); the USB STALL fix is on its own and in the same release (step 8).

**10 December, the work so far.** Step 1 and the GPS step are in main (c38d33e, 99091b0, 4e924ca, 1527234, a2976cf). `core/Zone.c` and `Zone.h` are the CMM2's files, byte for byte; `core/Clock.c` is the PicoMite's half. The core needed a flash step on five builds, as 4.12 expected (PicoMiteRP2040, its USB and VGA builds, WebMiteRP2350, PicoMiteHDMIUSB). The GPS's rules changed after a receiver was found 2 seconds ahead of NTP for the first eight minutes of its fix (the leap second count not yet received): for an hour after NTP a GPS does not set the clock, and its second look is a quarter of an hour after the first, not an hour. The daylight rule was run on a PC3, 22 cases with each change watched a second at a time, and is on in every build. Still to do: NTP at the start-up (step 4), the clock chip (step 5), the loader's services (step 7), the host test for this copy, and the manual.
