# The clock in UTC on the PicoMite: design and implementation plan

*9 December 2026. A plan: nothing in the PicoMite has been changed.*

Written against PicoMite main at 5f4e6d9 (line numbers are that commit's) and the Colour Maximite 2's `threads` branch at 83bbfa3, where the same design is implemented, tested on a G3 and pushed (7b9d351 the clock in UTC, 3e62082 the fraction of the second). The proposal it carries out is `Time_proposal.md`, posted on The Back Shed.

## 1. Summary

**What changes.** The PicoMite's clock holds UTC. `OPTION TIMEZONE hours [, rule]` becomes the only offset, with an optional daylight saving rule, and is applied when the time is read. WEB NTP, a GPS and a clock chip all set and hold the same thing, to a fraction of a second.

**What does not.** A board whose zone has never been set behaves as it does today: no conversion, no question, no delay, no network traffic it does not already make. The plain RP2040 builds need not change at all (decision D1).

**Why it is a small change here.** The PicoMite's clock is already one number: the uptime plus `TimeOffsetToUptime`. Everything that reads the time goes through one function and everything that sets it through two. The work is to give those three a zone, and to stop each source adding its own offset.

**Decisions wanted before any code** are in section 8. The two that shape the rest:

- **D1.** Four of the six RP2040 builds have about 1 KB of flash free. The zone and its daylight rule need about 1.6 KB. Recommendation: every RP2350 build gets all of it; the RP2040 builds stay as they are.
- **D2.** The PicoMite's zone defaults to 0, not OFF, so "a zone is set" cannot be read from its value. Recommendation: one saved flag, set when `OPTION TIMEZONE` is first given, which is what turns on the firmware setting the clock by itself from a GPS.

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
- **It is missing from `OptionMap[]`** (core/MM_Misc.c:5053), as is `SDIO`: `OPTION DISK SAVE` does not write them and `OPTION DISK LOAD` puts them back to their defaults. To be fixed in step 2.
- `SaveOptions` (misc/FileIO.c:8811) erases and programs the sector every time it is called, changed or not.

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

- true after NTP or a GPS has set it, or after it was typed with a zone given;
- false at power-up (2024), after it was typed with no zone given, and after a read from a chip with no zone given.

### 4.2 The zone

```
OPTION TIMEZONE hours [, rule]
OPTION TIMEZONE OFF
```

- `hours`: the standard (winter) time's offset from UTC, -12 to 14 in quarter hours, as now.
- `rule`: `EU`, `US`, `AU`, `NZ`, or a rule written out as Linux's TZ has it, `"M3.5.0,M10.5.0/3"`. It adds an hour between its two dates. No rule means no daylight saving (China, Arizona, Darwin).
- `OFF`: no conversion, and the firmware never sets the clock by itself.
- Allowed in a program (a forum reader's vehicle clock steps through Australia's zones with two buttons). `SaveOptions` is changed to write the flash only when the record differs from what is saved, so a program that gives the same zone at every start costs nothing.

**Storage**, from the end of `extensions[]` in every arm of the option record (the PC3's has 54 bytes left), so every saved record reads them as 0:

| Field | Size | Meaning |
|---|---|---|
| `TimeZone` | exists | Quarter hours, or `TIMEZONE_OFF` |
| `DST[4]` | 4 bytes | The rule's two halves, 16 bits each, as the CMM2's: month, week, day of the week, hour 0-31, and a bit for a time in UTC (the EU's) |
| `ClockFlags` | 1 byte | Bit 0, `ZONE_GIVEN`: `OPTION TIMEZONE` has been given since the options were last reset |

**Why `ZONE_GIVEN`.** On the CMM2 the default is OFF, so any zone at all means the user has asked for one. Here the default is 0, kept so that a WiFi board with no zone set still gets its clock by NTP at boot and its certificates checked. So 0 cannot say whether the user chose UTC or chose nothing. The flag does. It is what "a zone is given" means below, and `OPTION LIST` shows `OPTION TIMEZONE 0` when the flag is set and the zone is 0.

**A zone for the session.** `WEB NTP offset` sets `ZoneSession`, in RAM, which stands in for the option until the next restart, with no daylight saving. `WEB NTP` with no offset and `OPTION TIMEZONE` both end it.

### 4.3 Reading the time

`gettimefromepoch` adds the offset in force, so everything in section 2's readers table gives local time with no other change. With zone 0 and no rule, or OFF, the offset is zero and the function is what it is today, less one test.

Added: `gettimeutc`, the same without the offset, for `EPOCH(UTC)`, `DATETIME$(UTC)` and the loader. TLS already reads `TimeOffsetToUptime` directly and becomes right by itself.

The offset is worked out from the rule each time the clock is read. On the CMM2 that is two calls of the date arithmetic per read; if `TIME$` in a tight loop shows it on an RP2040, cache the year's two change times (they move only when the year or the option does).

### 4.4 Setting the time by hand

`DATE$ =`, `TIME$ =`, `RTC SETTIME` and the loader's `datetime_set` take local time. With a zone in use it is converted to UTC (the hour that daylight saving skips is taken as standard time, the hour that comes twice as its first time round). `ClockUTC` becomes true if a zone is given, false if not.

`TIME$ = "hh:mm:ss"` and `TIME$ = n` go on starting the milliseconds at 0. `DATE$ =` goes on keeping them.

### 4.5 Giving and changing the zone

When `OPTION TIMEZONE` is given:

- **`ClockUTC` false** (typed, or from a chip, with no zone): the time shown stays as it is and the clock is moved to UTC. `ClockUTC` becomes true. With a chip configured it is rewritten in UTC.
- **`ClockUTC` true** (NTP, GPS, or a zone was already given): the clock is left alone and the time shown moves to the new zone, as on any computer or telephone.

### 4.6 The clock chip

**What it holds.** UTC once a zone is given; before that, whatever was put in it, as now. `RTC GETREG` and `RTC SETREG` stay raw, so a program that reads the chip's registers itself reads UTC once a zone is given, its day of the week and alarms included. The manual says so.

**The day of the week.** `RtcWriteTime` writes 1 whatever the date. It should write the real day (of the UTC date), 1 for Monday to 7 for Sunday, as the CMM2 does; a reader's programs use that register.

**Reading it** (boot, daily, `RTC GETTIME`, `OPTION RTC AUTO ENABLE`):

1. The whole seconds are taken at once, as now, so the clock is right to the second immediately and boot is not held up.
2. Then the chip's second is watched for its change: the seconds register read every 2 ms from the routine checks for at most a second (one register is 0.4 ms at 100 kHz, 0.1 ms at 400 kHz). When two reads 2 to 6 ms apart differ, the second started between them, and the clock is set from that if it is more than 8 ms out.
3. The watch gives up after 10 seconds if no two reads were close enough (a program of slow statements), and is tried again at the next daily read. The existing guards stay: not while a Wii controller is being read or a program holds the system I2C bus.

`RTC GETTIME` waits for the watch to finish (at most a second and a bit), so the statement after it sees the exact time.

**Writing it.** A chip's second starts when its seconds register is written (DS1307, DS3231 and RV-3028; the PCF8563 to be confirmed on the bench in step 5). So:

- `RTC SETTIME` with a date and time: written as the command runs, as now. That is what the user asked for: this second starts now.
- **New: `RTC SETTIME` with no arguments** writes the clock into the chip, waiting for the clock's next second to start (at most a second). This is the reader's request: today a program builds the arguments from `DATE$` and `TIME$` and the chip ends up to a second behind.
- After NTP or a GPS has set the clock, with a chip configured: the chip is written the same way, from the routine checks at the clock's next second, not inside the network or GPS code.

**A chip that has lost its time** is still not taken (#164). With this plan NTP or a GPS then repairs it, as each writes the chip.

**`OPTION RTC AUTO ENABLE` no longer blocks NTP** at boot or in the loader's `clock_ntp`. The chip gives the time at once; NTP then corrects the clock and the chip.

### 4.7 NTP

- WEB NTP sets UTC, to the microsecond as now, sets `ClockUTC`, and schedules the chip's write. No offset is added to the clock.
- `WEB NTP offset`: the offset becomes the session's zone (4.2). `TIME$` reads as it always did after it.
- The status line prints local time.
- **At boot:** on the PicoMitePicoCalc and WebMiteRP2350USB as now (zone not OFF). On every other WiFi build, once a zone is given (decision D3). Never with OFF.

The CMM2's `Src/net/picomite/MMntp.c` is this file already: it was the PicoMite's with these changes made, less `BootNTP`, which the CMM2 has in `Clock.c`.

### 4.8 GPS

With a zone given and not OFF, a valid fix sets the clock:

- at the first fix and then hourly;
- when the clock is 0.1 s or more out, or a second or more for a day after NTP set it;
- to the sentence's time plus how long ago the sentence began to arrive. `time_us_64()` is stamped in `GPSrxByte` (io/Serial.c:75), the one place where every input, the two UARTs' interrupts, a USB receiver and Bluetooth, hands over a finished line; on a UART the time its characters took is added;
- only from sentences arriving as they are made (section 3), and not one that waited over 0.8 s to be parsed;
- not a date before 2026 (a receiver whose week number has rolled over).

`OPEN ... AS GPS, offset` is unchanged: its offset moves only `GPS(TIME)` and `GPS(DATE)`. With `OPTION GPS` the receiver runs all the time, so a board with it and a zone keeps its own clock with nothing in the program.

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

`EPOCH(NOW)` and `DATETIME$(NOW)` stay local, so `DATETIME$(EPOCH(NOW))` still matches `DATE$` and `TIME$`. `UTC` in those two functions shadows a variable of that name, as `NOW` already does.

### 4.11 Loadable programs

Three services added at the end of the table in `loader/pmimg.h`, after `touch`, found by the table's size as the others added since RC2 are:

| Service | Gives |
|---|---|
| `clock_utc()` | Seconds since 1970, UTC |
| `clock_zone(tz, size)` | The seconds to add for local time now, and the zone as a POSIX TZ string (`LCL-1LDT,M3.5.0/2,M10.5.0/3`) |
| `clock_to_utc(local)` | A local time as UTC |

`datetime` stays local. In `tools/sdk/syscalls.c`: `time()` and `gettimeofday()` become UTC, TZ is put in the environment at the program's start so `localtime()` is the zone's, and `stat()`'s file times are converted. These are the CMM2 SDK's changes, with the test "is the service there" in place of the CMM2's version number. A program built before sees no difference: `datetime` is still local and it still reads it as if it were UTC.

### 4.12 Which builds get what

Flash free in the RC2 images, to the 256-byte block:

| Build | Free |
|---|---|
| PicoMiteRP2040 | 1.3 KB |
| PicoMiteRP2040VGA | 0.8 KB |
| WebMiteRP2040 | 0.8 KB |
| PicoMiteRP2040USB | 1.8 KB |
| PicoMiteRP2040MIN | 7.2 KB |
| PicoMiteRP2040VGAUSB | 10.8 KB |

The cost, taken from the CMM2's object (a different processor and optimisation, so to be measured in step 0): the zone and rule about 1.6 KB, the GPS's part 0.4 KB, the chip's watch and aligned write about 0.6 KB. Raising `FLASH_TARGET_OFFSET` to make room moves the options, the program and A:, which no update should do.

Recommendation (decision D1), behind two compile-time switches:

| Builds | `CLOCK_ZONE` (zone, rule, UTC functions, GPS and chip in UTC) | Chip's watch and aligned write |
|---|---|---|
| Every RP2350 build | Yes | Yes |
| PicoMiteRP2040, VGA, USB, MIN, VGAUSB | No: exactly as now | No |
| WebMiteRP2040 | No rule; WEB NTP sets UTC and the hours are added on reading (about 150 bytes) | No |

The WebMiteRP2040 already has `OPTION TIMEZONE`, NTP and TLS, so it must hold UTC: its certificate checks read the clock as UTC, and the option should mean the same thing on every WiFi build. Its daylight rule can wait for flash.

### 4.13 A board that never uses the time

Guaranteed, and checked in step 9:

- Zone never given: `gettimefromepoch` adds nothing; the clock starts at 1 January 2024 and holds what is put in it.
- Nothing new runs at power-up: no question, no message, no wait, no I2C or network traffic that is not there today.
- `TIMER`, `PAUSE`, `SETTICK` and pulse timing are not touched: they never used the clock.
- The plain RP2040 images are unchanged byte for byte in the code this plan touches, if D1 is accepted.

### 4.14 Upgrading

| Board | What the user sees |
|---|---|
| No zone ever given | Nothing |
| WiFi, zone already set by `OPTION TIMEZONE` in RC1 or RC2 | The saved record has no `ZONE_GIVEN` flag. A non-zero zone is taken as given. Zone 0 is taken as never given: type `OPTION TIMEZONE 0` to turn on GPS setting. |
| A program using `WEB NTP n` | Unchanged: `TIME$` is UTC + n |
| A chip holding local time, then a zone is given | The time shown stays; the chip is rewritten in UTC |
| WiFi, a chip, no zone given, NTP at boot (PicoCalc, WebUSB) | The clock and the chip become UTC, which with no zone is what `TIME$` shows. Giving a zone in a later session, with the network down, keeps the time shown and is an hour or more out until the next NTP. |
| A program that sets `TIME$` from `GPS(TIME)` itself | Unchanged until a zone is given. Then give `OPEN ... AS GPS` the same offset, or drop the code and let the firmware do it. |

## 5. Differences from the CMM2

1. **`TIME$ = n` and the milliseconds: the same on both again.** The PicoMite starts the milliseconds at 0 for `TIME$ = n`, on purpose (4a506b0, a user's request: `TIME$ = 0` at a GPS pulse). The CMM2 did the same until 3e62082, which made `TIME$ = n` keep the fraction. That was put back on 9 December: on both, `TIME$ =` in either form starts the second as the command runs, and `DATE$ =` and a zone change keep the fraction.
2. **The default.** 0 here, OFF on the CMM2. Hence `ZONE_GIVEN` here.
3. **The clock's state.** A RAM flag here; a backup register there, because that clock survives power-off.
4. **Setting the fraction.** Direct here (`set_time_epoch_us`); the RTC's shift register there.
5. **The chip.** Four kinds on the system I2C bus here, read and written by command; one DS3231 there, kept in step automatically.
6. **The start-up question** ("the clock has lost its time") is the CMM2's only.

## 6. Implementation steps

Each step builds every variant and leaves the firmware working. Steps 3 to 6 are separate commits so that any one can be reverted.

### Step 0. Decisions and measurements

- Settle D1 to D9 (section 8).
- Compile the zone module into a PicoMiteRP2040 and a WebMiteRP2040 build and read the cost from `tools/GetHighestHexAddress.py`. Adjust 4.12 if it differs much.

### Step 1. The zone module

- Split the CMM2's `Src/Clock.c`: the zone half into `Zone.c`, the same file in both repositories (`core/Zone.c` here). It needs only the option's fields, the clock in UTC seconds, and MMBasic's `error`, `getargs`, `getnumber`, `getCstring`.
- A `ZoneGiven()` each side: the flag here, "not OFF" on the CMM2.
- The CMM2's `tests/host/clock_host.c` then tests the shared file; copy the test here as `tests/host/`.

*Done when:* the host test passes against the PicoMite's copy, and the CMM2 builds and passes its board tests after the split.

### Step 2. The option

- `DST[4]` and `ClockFlags` in `struct option_s` (misc/FileIO.h), from `extensions[]` in each arm; the size assertion holds.
- `OPTION TIMEZONE` moved out of `#ifdef PICOMITEWEB` to `CLOCK_ZONE`, parsed by `Zone.c`, allowed in a program, setting `ZONE_GIVEN`.
- `OPTION LIST` and `MM.INFO(OPTION TIMEZONE)`.
- `OptionMap[]`: `TimeZone`, `DST`, `ClockFlags`, and the missing `SDIO`.
- `SaveOptions` writes only when the record differs from the flash.

*Done when:* the option survives a restart and `OPTION DISK SAVE` / `LOAD`; a record saved by RC2 reads as before; a program giving the same zone twice writes the flash once.

### Step 3. The clock core

- `gettimefromepoch` adds the zone; `gettimeutc` beside it.
- `cmd_date`, `cmd_time`, `ld_settime`: local to UTC, and `ClockUTC`.
- The first-zone rule of 4.5 in `OPTION TIMEZONE`.
- `EPOCH(UTC)`, `DATETIME$(UTC)`, `MM.INFO(TIMEZONE)`.

*Done when:* with `OPTION TIMEZONE 1, EU`, `TIME$` is an hour (two in summer) ahead of `DATETIME$(UTC)`; a clock set across each daylight change reads right either side of it; file dates and Print Screen's names are local.

### Step 4. NTP

- net/MMntp.c: the CMM2's version, with `BootNTP` kept here.
- PicoMite.c:4796 and misc/Loader.c:221: no test of `Option.RTC`; the boot rule of 4.7.
- The chip's write scheduled after NTP (it does nothing until step 5).
- In the CMM2's `tools/port_net.py`, take `MMntp.c` out of the `AHEAD` list once this is committed.

*Done when:* `WEB NTP` gives UTC in `DATETIME$(UTC)` and local time in `TIME$`; `WEB NTP 5.5` still shows UTC + 5.5 until a restart; an HTTPS fetch works with a zone west of Greenwich; the error against a PC's NTP-checked clock is within the network's.

### Step 5. The clock chip

- `RtcGetTime`: the UTC rule of 4.6, then the watch for the second.
- The watch and the scheduled write in the routine checks, replacing the daily read at PicoMite.c:1205.
- `RTC SETTIME`: local in, UTC to the chip; with no arguments, the clock at its next second; the real day of the week.
- `RTC GETTIME` waits for the watch.
- Check on the bench, for each of the four chips, that writing the seconds register starts its second.

*Done when:* for each chip fitted, the chip's second and `TIME$`'s milliseconds agree within 5 ms after `RTC SETTIME`, after `WEB NTP`, and after a restart; a chip that has lost its time is still not taken; a program running a tight loop loses no more than a few percent for the second the watch runs.

### Step 6. GPS

- io/Serial.c: the arrival stamp in `GPSrxByte`. `processgps`: the line and its stamp taken together.
- io/GPS.c: the call from the RMC branch; `Zone.c`'s rules of 4.8.

*Done when:* with a zone given, a clock put 5 s out is set by the first live fix and reads steadily within about 0.1 s; with no zone given, and with OFF, it is left alone; opening a USB receiver that has a backlog does not set the clock back.

### Step 7. Loadable programs

- The three services in `loader/pmimg.h` and misc/Loader.c.
- `tools/sdk/syscalls.c` and the start-up file: the CMM2 SDK's changes.
- Rebuild the apps that read the time: curl, radio, radiotouch, sql, and the emulators that stamp files.

*Done when:* a test program's `time()` is UTC and its `localtime()` matches `TIME$` across a daylight change; curl's certificate checks pass with a zone set; an app built before still runs.

### Step 8. Fold in while here

- The USB serial STALL gap: `tinyusb-patches/cdc_host.patch` leaves a stalled bulk IN endpoint dead; the CMM2's `cdc_host.c` has the fix (065e5e3). Noted on 9 December to be done when this work is.

### Step 9. Documents

- The manual: the CMM2's chapter `docs/manual/text/21d_time_date.md` carried into `PicoMite_User_Manual.docx` as a chapter "Time and Date". Its one hardware section is rewritten for the PicoMite's clock (starts in 2024, `OPTION RTC AUTO ENABLE`, `RTC GETTIME` and `SETTIME`); `RTC GETREG` and `SETREG` are named in "Programs That Read the Clock Chip Themselves"; every example is run on a board.
- The reference entries: `OPTION TIMEZONE`, `WEB NTP`, `RTC`, `TIME$`, `DATE$`, `EPOCH`, `DATETIME$`, `MM.INFO`, `OPEN ... AS GPS`, `OPTION GPS`, with applicability labels as `MANUAL_STYLE.md` has them.
- The help file regenerated (`tools/gen_help.py`).
- `docs/Loader_Plan.md` and the SDK's notes for the three services.
- The release notes, with section 4.14 as the upgrade notes.

### Step 10. Release checks

- All twenty variants build; `tools/release_preflight.py` passes.
- The plain RP2040 images: the map shows no change in the functions this plan touches.
- The test matrix of section 7 on each board to hand.

## 7. Testing

**On a PC.** The CMM2's host test, extended for `ZONE_GIVEN`: the four preset rules and the written-out ones against the zone database; local to UTC and back; the TZ string read by glibc; the option's errors and listing; the first-zone rule; the GPS's rules with simulated sentences; the chip's watch and aligned write with a simulated chip.

**On a board, measured.** The method used on the CMM2 works here unchanged: `PRINT TIME$` with `OPTION MILLISECONDS ON`, timed at the PC as the command is sent, the PC's own clock checked against an NTP server first. It is good to a millisecond or two.

| Test | Board |
|---|---|
| Zone, rule, both daylight changes, hand setting | Any RP2350 |
| WEB NTP, session zone, boot NTP, HTTPS west of Greenwich | PC3, PicoCalc, WebMiteRP2350 |
| Each clock chip: read, write, lost time, with and without WiFi | A board with DS3231, DS1307, PCF8563, RV-3028 in turn |
| GPS on a UART, on USB, on Bluetooth; `OPTION GPS` | PC3 or PicoMiteRP2350USB |
| A loadable program's `time()` and `localtime()`; curl | PC3 |
| No zone given: nothing differs | PicoMiteRP2040, WebMiteRP2040 |
| An RC2 option record read by the new firmware | WebMiteRP2350 |

## 8. Decisions wanted

| | Question | Recommendation |
|---|---|---|
| D1 | The RP2040 builds: the feature, or as they are? | As they are, bar the WebMiteRP2040's UTC and hours (4.12). Revisit if flash is found. |
| D2 | A saved flag for "a zone has been given"? | Yes (4.2). The other choice, taking any non-zero zone or rule as given, leaves a user who wants plain UTC from a GPS with no way to ask. |
| D3 | NTP at boot on every WiFi build? | Once a zone is given; the two builds that do it now keep doing it without. A WebMite on a network with no internet then sees no new five-second wait. |
| D4 | `TIME$ = n` starts the milliseconds at 0 on both platforms? | Decided, 9 December: yes. The CMM2 was put back (section 5). |
| D5 | The chip at boot: whole seconds at once and the exact second in the background? | Yes. The other choice, waiting for the chip's second at boot, adds up to a second to every start. |
| D6 | `RTC SETTIME` with no arguments? | Yes: it is what the reader asked for. |
| D7 | `EPOCH(NOW)` stays local, with `EPOCH(UTC)` added? | Yes, as on the CMM2. |
| D8 | `OPTION TIMEZONE` in a program, with `SaveOptions` writing only on a change? | Yes. |
| D9 | A hint when NTP sets a clock that a chip had set, with no zone given ("the clock is UTC: OPTION TIMEZONE sets your zone")? | Leave out for now. |

## 9. Risks

- **Flash on the RP2040.** The whole of D1. Measured in step 0 before anything else is written.
- **The PCF8563.** If writing its seconds register does not start its second, its aligned write needs its STOP bit, or it stays to the second.
- **The system I2C bus.** The watch makes up to 500 short reads in its second. It keeps the daily read's guards, and gives way to a program that holds the bus; it must be checked against an I2C keyboard and a Wii controller on the same bus.
- **`SaveOptions` in a program.** The erase stops interrupts for tens of milliseconds, as any `OPTION` does at the prompt today; a program that changes zone while sound is playing will hear it.
- **Two cores.** `TimeOffsetToUptime` is 64 bits and is not written atomically. That is so today; nothing here makes it worse, but the zone's cache (4.3), if added, must be safe to read from the second core.
- **The saved record's size** is fixed at 896 bytes. Five bytes come from `extensions[]`; the static assertion catches a slip.
