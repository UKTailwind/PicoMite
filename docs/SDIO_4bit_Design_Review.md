# 4-bit SDIO for the RP2350 PicoMite on PIO1: design review and plan

Status, 2026-12-05: **implemented and working on the test rig; still a development build.** Sections 1
to 10 are the design as proposed, before any code was written, and their throughput figures are
estimates. Section 11 records what was built, where it departs from the proposal, and what was
measured.

## 1. Summary

- **What:** a second SD card driver that runs the card in native 4-bit SD mode
  from two PIO1 state machines with DMA, selected by a new
  `OPTION SDCARD SDIO CLKpin, CMDpin, D0pin`.
- **Why:** the SPI driver tops out at 1.5 MB/s raw at its 12 MHz default. 4-bit
  High Speed mode is 25 MB/s raw at 50 MHz, the most a card will do at 3.3 V.
- **Expected result:** 17-22 MB/s for large sequential reads through FatFS at
  clk_sys of 200 MHz or more, against roughly 1 MB/s today. Writes become
  card-limited (8-15 MB/s on a good card). Small reads gain little.
- **Pin rule:** only D0-D3 must be consecutive GPIOs, lowest first. CLK and CMD
  can be any pins. All six must sit in one PIO window (GP0-31 or GP16-47).
- **Scope:** RP2350 builds only. 3.3 V signalling only; 1.8 V (UHS-I) is ruled
  out in section 3.
- **Main risks:** read sampling margin at 50 MHz on user-built wiring, the
  32-instruction PIO budget, and flash space in the builds that are already
  near their limit.

## 2. Where the firmware is now

| Fact | Where |
|---|---|
| SD runs in SPI mode at `Option.SDspeed` MHz, default 12 | [SDCard.c:2037](../misc/SDCard.c), [MM_Misc.c:8389](../core/MM_Misc.c) |
| SD on its own pins (`Option.SD_CLK_PIN` set) is bit-banged | [SDCard.c:3059-3084](../misc/SDCard.c) |
| Reads already use CMD17 (1 sector) or CMD18 (several) | [SDCard.c:2049-2081](../misc/SDCard.c) |
| `disk_read` and friends are thin dispatchers on `pdrv` (0 = SD, 1 = USB MSC) | [SDCard.c:2253-2351](../misc/SDCard.c) |
| `OPTION SDCARD` parsing; `OPTION LIST` output | [MM_Misc.c:8339-8432](../core/MM_Misc.c), [MM_Misc.c:3427-3478](../core/MM_Misc.c) |
| Each open file reads through a 512-byte buffer (`SDbufferSize`) | [FileIO.c:157](../misc/FileIO.c), [FileIO.c:5787](../misc/FileIO.c) |
| FatFS: FAT12/16/32 only (`FF_FS_EXFAT 0`), fast seek on, 512-byte sectors | [ffconf.h](../third_party_mod/ffconf.h) |
| User PIO access is gated per block by `PIO0`/`PIO1`/`PIO2` flags | [Custom.c:110-169](../misc/Custom.c) |
| PIO GPIO-window bookkeeping is in `piomap[]` | [Custom.c:183](../misc/Custom.c), [MM_Misc.c:8003](../core/MM_Misc.c) |
| Fixed DMA channels 0-1, 4-12 are taken on RP2350; the radio claims 2-3 on wireless HDMI builds | [configuration.h:1000-1016](../configuration.h) |
| Spare option bytes exist in `extensions[]` | [FileIO.h:382-395](../misc/FileIO.h) |
| clk_sys ranges from 48 MHz (PicoMite minimum) to 444 MHz | [configuration.h:432-443](../configuration.h) |

PIO1 is free in every RP2350 build except when the VGA222 display type is in
use, which takes PIO0 and PIO1 ([VGA222.c:170-192](../graphics/VGA222.c)). I2S
audio uses PIO2, or PIO0 on the VGA build ([PicoMite.c:4604-4616](../PicoMite.c)).

An earlier bit-banged 4-bit experiment is in `D:\Dropbox\PicoMite\sdtest`. It
has the SD-mode init sequence, CRC7 and CRC16 in C, which can seed Phase 1. Its
notes project 5-10 MB/s; I found no measured results there.

## 3. Background: bus modes and speed

### 3.1 One socket, two pin meanings

| microSD pin | SD mode | SPI mode |
|---|---|---|
| 1 | DAT2 | unused |
| 2 | DAT3 / CD | CS |
| 3 | CMD | DI (MOSI) |
| 4 | VDD 3.3 V | VDD |
| 5 | CLK | SCLK |
| 6 | VSS | VSS |
| 7 | DAT0 | DO (MISO) |
| 8 | DAT1 | unused |

The card picks its mode at CMD0: DAT3 low means SPI, DAT3 high means SD mode.
SD-mode wiring is a superset of SPI wiring, which section 5.7 uses for a
fallback.

### 3.2 Modes compared

| Mode | Data lines | Max clock | Raw rate |
|---|---|---|---|
| SPI, today's default | 1 each way | 12 MHz | 1.5 MB/s |
| SPI or SD 1-bit | 1 | 25 / 50 MHz | 3.1 / 6.25 MB/s |
| SD 4-bit Default Speed | 4 | 25 MHz | 12.5 MB/s |
| SD 4-bit High Speed | 4 | 50 MHz | 25 MB/s |
| UHS-I SDR50, DDR50 (1.8 V) | 4 | 100 MHz, 50 MHz both edges | 50 MB/s |
| UHS-I SDR104 (1.8 V) | 4 | 208 MHz | 104 MB/s |

- **1-bit SD mode** has the same raw rate as SPI. It matters only as the state
  every card starts in.
- **4-bit** carries a nibble per clock. Each line has its own CRC16, so a block
  ends with 64 bits of CRC that no RP2350 peripheral can compute.

### 3.3 Why not 1.8 V

1.8 V is a signalling level, not a supply; the card is always powered at 3.3 V.
It is needed only for clocks above 50 MHz. It is ruled out here because:

- RP2350 bank 0 has one I/O voltage for all pins, so a level translator would
  be needed.
- A PIO cannot hold the sampling window of a 100 MHz SD clock.
- Only a power cycle returns a card to 3.3 V, so a load switch on the card
  supply would be mandatory.

### 3.4 How the speed is negotiated

The host does all of it. It reads what the card supports, tells the card to
switch, then raises its own clock.

| Step | Command | Clock |
|---|---|---|
| Reset into SD mode | CMD0 with DAT3 high | 400 kHz or less |
| Voltage check | CMD8 (0x1AA) | 400 kHz or less |
| Power-up loop, capacity type | CMD55 + ACMD41 with HCS, up to 1 s | 400 kHz or less |
| Identity and address | CMD2, CMD3 | 400 kHz or less |
| Card data, select | CMD9, CMD7 | 25 MHz |
| Capabilities | ACMD51 (SCR) | 25 MHz |
| 4-bit bus | ACMD6, argument 2 | 25 MHz |
| High Speed: check, then switch | CMD6 `0x00FFFFF1`, then `0x80FFFFF1` | 25 MHz |
| Raise clock after 8 idle clocks | | up to 50 MHz |

CMD6 returns a 64-byte status block on the data lines. Bit 1 of byte 13 says
High Speed is supported. The low nibble of byte 16 is the function selected;
0xF means refused.

## 4. What limits throughput

| Layer | Limit | Consequence |
|---|---|---|
| Card at 3.3 V | 50 MHz, 4 bits: 25 MB/s raw | Hard ceiling |
| Block framing | 1042 clocks carry 1024 data nibbles | 98.3% of raw at best |
| clk_sys | SD clock is clk_sys divided by a whole number | 37.5-50 MHz depending on CPU speed (section 5.4) |
| Read timing | About 8 ns valid window at 50 MHz | Sample point must be calibrated |
| CRC16 on four lines | Software, an estimated 1500-2500 CPU cycles per block | Roughly half of one core at full rate at 252 MHz; must overlap the next block's transfer |
| Card latency | A few hundred microseconds to start any read | Single-sector reads stay slow whatever the bus speed |
| FatFS | `f_read` splits a transfer at each cluster boundary | One CMD18/CMD12 pair per cluster unless the driver keeps the stream open |
| MMBasic file layer | 512-byte per-file buffer | Character and line input issue one single-sector read per 512 bytes |
| Interpreter | Per-statement overhead | BASIC-level loops will not see bus speed; bulk loaders will |

Published reference point: carlk3's FatFS library measured 12.9 MB/s read and
11.0 MB/s write over PIO SDIO on a 125 MHz Pico, against 2.9 and 3.1 MB/s for
SPI on the same card. Its SDIO clock for that test is not stated.

## 5. Design

### 5.1 Architecture

| Part | Choice |
|---|---|
| PIO block | PIO1, dedicated. `PIO1 = false` hides it from user PIO commands. |
| SM0 | Commands and responses on CMD. Drives CLK while a command runs. |
| SM1 | Data on D0-D3: a receive program and a transmit program. Drives CLK while data moves. |
| Clock | **Gated.** CLK only toggles while one of the SMs is working. |
| Data movement | DMA between the SM1 FIFO and the caller's buffer, a byte per transfer. |
| CRC | CRC7 by table for commands. CRC16 for four lines in software, 32 bits at a time. |
| Interrupts | None. The driver polls with timeouts, as the SPI driver does. |

**Why a gated clock.** ZuluSCSI and carlk3 run the clock continuously. Gating
it gives three things:

- **Flow control for free.** A full receive FIFO stalls SM1, which stops the
  clock, which pauses the card. An overrun cannot happen, whatever interrupts
  are doing.
- **An open read stream can be paused** between `disk_read` calls (section 5.5).
- **Less interference.** There is no 50 MHz signal when the card is idle.

**Why byte-wide DMA.** With the shift direction set so each byte arrives in
wire order, a byte-sized DMA transfer writes the buffer directly. No byte swap
is needed and FatFS buffers need not be word-aligned. If byte-rate DMA proves
too slow at low clk_sys, the fallback is 32-bit pushes with a swap folded into
the CRC pass.

**CRC16 for four lines.** This is the classic table-free CRC-CCITT byte update
with every shift widened four times, on a 64-bit state. Nibble *i* of the state
holds bit *i* of each line's CRC. `w` is 8 nibbles in wire order:

```c
uint32_t x = (uint32_t)(crc >> 32) ^ w;
x ^= x >> 16;
crc = (crc << 32) ^ ((uint64_t)x << 48) ^ ((uint64_t)x << 20) ^ x;
```

The final 64-bit value is the 16 CRC nibbles in the order they go on the wire.
Read CRC checking stays on permanently: it is the only defence against a
marginal sample point on home-built wiring.

**Licence.** I believe the SDIO code in both ZuluSCSI and carlk3's library is
GPL-3. Check before reading either closely, and write this driver from the SD
specification, not from their source.

### 5.2 GPIO rules

Each PIO pin group and what it requires:

| Signal | PIO use | Rule |
|---|---|---|
| CLK | Side-set base of SM0 and SM1 (1 pin) | Any GPIO |
| CMD | SM0 OUT, SET, IN base and JMP pin (1 pin) | Any GPIO |
| D0-D3 | SM1 IN base and OUT base (4 pins), SET base, JMP pin = D0 | **Four consecutive GPIOs, D0 lowest** |

The rules in full:

1. **D0, D1, D2, D3 are GPn, GPn+1, GPn+2, GPn+3.** `in pins, 4` and
   `out pins, 4` take consecutive pins upward from a base. This is the only
   contiguity the PIO needs.
2. **CLK and CMD are free.** Nothing ties them to each other or to the data
   pins, because each program generates its own clock and never synchronises
   to the CLK pin. (carlk3's library fixes CLK at D0 - 2 for that reason, as I
   recall.)
3. **All six pins must be in one PIO window:** GP0-31 or GP16-47. On the
   RP2350B the window is set per PIO block, so pins either side of it cannot
   mix. The driver sets PIO1's base to 16 if any pin is above GP31.
4. **The data run must not wrap the window.** D0 is at most GP28 in the lower
   window and GP44 in the upper.
5. **All six pins must exist on the board and be unused.** On a Pico 2 that
   leaves GP0-GP19 for D0, since GP23-25 and GP29 are not brought out and
   GP26-28 is a run of only three.
6. **Pull-ups only.** CMD and D0-D3 get the internal pull-ups, with external
   10-47 kΩ recommended. No pull-downs anywhere, which also keeps clear of
   RP2350 erratum E9.

Reversed data order (D3 lowest) could be supported later with one bit-reverse
instruction per word in software. It is left out of the first version.

### 5.3 The option

```
OPTION SDCARD SDIO CLKpin, CMDpin, D0pin
```

Example: `OPTION SDCARD SDIO GP10, GP11, GP12` puts CLK on GP10, CMD on GP11
and D0-D3 on GP12-GP15.

Three arguments, because there are three independent groups and only the last
is a run. A two-argument form (CLK with CMD implied next to it) would save
typing but adds a constraint the PIO does not need.

**Storage.** The existing fields map onto the SPI meaning of the same wires,
and one new byte from `extensions[]` selects the mode:

| Field | SDIO meaning | Same wire in SPI |
|---|---|---|
| `Option.SD_CLK_PIN` | CLK | SCK |
| `Option.SD_MOSI_PIN` | CMD | MOSI |
| `Option.SD_MISO_PIN` | D0 | MISO |
| `Option.SD_CS` | D3 | CS |
| `Option.SDIO` (new) | 1 = SDIO mode | |

Keeping `Option.SD_CS` non-zero means every existing "is an SD card
configured?" test keeps working unchanged.

**Checks at the command:**

- no SD card already configured;
- all six pins valid, unused and in one PIO window;
- PIO1 not needed elsewhere (VGA222 display type).

Then `SaveOptions()` and a soft reset, as now.

**At boot** (`InitReservedIO`): mark the six pins `EXT_BOOT_RESERVED`, set
`PIO1 = false`, record the pins in `piomap[1]`, claim the DMA channels and load
the PIO programs.

`OPTION SDCARD DISABLE` and `OPTION LIST` need the matching changes.

### 5.4 Clock and sample point

**Clock.** The PIO runs at clk_sys with no divider, and the delay fields of the
clock instructions set the period, so the sample point can move in single
clk_sys steps. The driver builds the programs at mount time from clk_sys:

- T = the smallest whole number of clk_sys cycles giving 50 MHz or less;
- high and low phases of at least 7 ns each (10 ns in Default Speed).

| clk_sys | T | SD clock | Raw rate |
|---|---|---|---|
| 150 MHz | 4 | 37.5 MHz | 18.8 MB/s |
| 200 MHz | 4 | 50.0 MHz | 25.0 MB/s |
| 252 MHz | 6 | 42.0 MHz | 21.0 MB/s |
| 315 MHz | 7 | 45.0 MHz | 22.5 MB/s |
| 378 MHz | 8 | 47.25 MHz | 23.6 MB/s |
| 404 MHz | 9 | 44.9 MHz | 22.4 MB/s |
| 444 MHz | 9 | 49.3 MHz | 24.7 MB/s |

At 252 MHz, T = 5 gives 50.4 MHz, 0.8% over the limit. Worth trying once the
rest works; not the default.

**Sample point.** The card's timing differs by mode:

| | Default Speed | High Speed |
|---|---|---|
| Card changes its outputs on | falling edge | rising edge |
| Output delay | up to 14 ns | up to 14 ns |
| Output hold after next rising edge | half a period | 2.5 ns |
| Card input setup / hold | 5 / 5 ns | 6 / 2 ns |

In High Speed at 50 MHz the data is valid at the RP2350 from about 14 ns after
one rising edge until 2.5 ns after the next, both shifted by the round-trip
delay of the pads and traces (a few ns). The best sample instant is therefore
just after the next rising edge. The input synchroniser adds two clk_sys cycles
of delay, which the calibration absorbs.

A receive loop with a free-standing sample instruction (sketch):

```
.side_set 1 opt
rx_nibble:
    nop               side 1 [RH]   ; rising edge
    in   pins, 4             [RS]   ; sample, RH+1 cycles after the edge
    jmp  x-- rx_nibble side 0 [RL]  ; falling edge
```

RH, RS and RL are filled in at load time. At low clk_sys, where T is only 3 or
4 cycles, the `in` moves onto the falling-edge instruction instead.

**Calibration at mount**, after the switch to High Speed:

1. For each legal sample setting, read a known block that carries a CRC several
   times (the 64-byte SD Status, then sector 0).
2. Use the middle of the run of settings that pass.
3. If no setting passes, drop the clock one step and repeat. The card stays in
   High Speed mode, whose timing is valid at any clock up to 50 MHz.

Any CRC error later triggers one retry, then a recalibration. Anything that
changes clk_sys without a reboot must mark the card for remount.

Transmit needs no calibration: data changes on the falling edge, which gives
the card half a period of setup and hold.

### 5.5 Data path

**Read, per block.**

1. SM1 clocks until D0 goes low (the start nibble), then shifts in 1024 data
   nibbles, 16 CRC nibbles and the end nibble, and stops.
2. DMA puts the 512 data bytes straight into the caller's buffer. The 8 CRC
   bytes stay in the FIFO for the CPU to collect.
3. The CPU starts the next block, then checks the CRC of the one just finished
   while the next is arriving.

Restarting per block costs about a microsecond against a 21 microsecond block.
If the measured gaps matter, a DMA control-block chain removes the CPU from the
loop (Phase 5).

**Open read stream.** After a multi-block read the driver leaves CMD18 running
with the clock stopped and remembers the next sector. If the next `disk_read`
starts there, it simply continues. Otherwise, or before any write or ioctl, it
sends CMD12 first. This removes the per-cluster restart FatFS would otherwise
cause. Mount starts with CMD12 so that a warm reboot finds the card in a known
state.

**Write.**

1. ACMD23 with the block count, then CMD25.
2. For each block: start nibble, data by DMA, the 64-bit CRC, end nibble.
3. The card answers on D0 with a status token (010 accepted, 101 CRC error,
   110 write error), then holds D0 low while it programs.
4. The CRC of block n+1 is computed while block n is being sent and programmed.
5. CMD12 after the last block, then wait for D0 high.

Writes are closed at the end of every `disk_write` in the first version.

**File layer.** Raise `SDbufferSize` from 512 so sequential character and line
input reads several sectors at a time. 4096 is the starting point; it costs
heap per open file, so measure both.

### 5.6 Resources and scope

| Resource | Use |
|---|---|
| PIO1 | Both SMs used, about 30 of 32 instructions |
| DMA | 2 channels; 13 and 14 are unallocated. Claim them at boot, before the radio driver claims its own. |
| GPIO | 6 |
| Flash | Estimated 5-7 KB. The flash budgets have been raised several times for smaller additions (see the comments in `configuration.h`), so each build's margin needs checking. |
| RAM | About 1 KB of code in RAM for the hot paths, plus the larger file buffers |

If the three programs do not fit in 32 instructions, load the receive or
transmit program on demand before each data phase. That is about ten register
writes.

Builds: all `rp2350` builds, under one compile flag so a build short of flash
can leave it out. Not RP2040: it has two PIO blocks and too little spare.

### 5.7 Fallbacks and errors

- **SPI fallback on the same pins.** Because D3 is CS, CMD is MOSI and D0 is
  MISO, a card that fails SD-mode start-up (MMC, some very old cards) can be
  retried with the existing bit-banged SPI driver on the same wiring. The same
  mapping lets one board run both drivers for back-to-back benchmarks.
- **Speed fallback.** High Speed refused by the card: stay at 25 MHz.
  Calibration fails: step the clock down.
- **Errors** map to the existing FatFS results: timeout to `RES_NOTRDY` or
  `RES_ERROR`, CRC failure after retry to `RES_ERROR`.
- **Card removal** is detected as now, by the next operation failing.

## 6. Hardware guidance

- 22-33 Ω in series with CLK at the RP2350 end.
- 10-47 kΩ pull-ups on CMD and D0-D3.
- Traces short and over ground; at 50 MHz length matching is not critical
  below about 50 mm.
- 10 µF and 100 nF at the socket.
- Optional load switch on the card supply to recover a locked card.
- Many SPI-only breakouts do not connect DAT1 and DAT2. Check before reusing
  one.

## 7. Risks and open questions

| Risk | Mitigation |
|---|---|
| Two SMs side-setting the same CLK pin. The PIO keeps one output latch per pin, so it should work when only one SM is active. | Confirm on a logic analyser in Phase 1. Fallback: one SM for everything, re-pointing its pin mapping between phases, which the gated clock allows. |
| Sample margin at 50 MHz varies with wiring and CPU speed. | Calibration, permanent CRC checking, automatic step-down. |
| 32-instruction limit. | Load data programs on demand. |
| Flash space. | Compile flag per build. |
| CRC cost at low clk_sys caps throughput. | Measure in Phase 2. At 150 MHz expect CPU-limited reads; acceptable. |
| Byte-rate DMA alongside HDMI scanout DMA. | Measure in Phase 3 on an HDMI build. The gated clock means the worst case is a slowdown, not corruption. |
| 50 MHz edges coupling into audio or video. | Gated clock, series resistor; listen and look in Phase 6. |
| clk_sys changing at run time. | Find every path and force a remount. Not yet surveyed. |
| Leaving a read stream open across calls. | Always close before any other command; CMD12 at mount. |

## 8. Implementation plan

Each phase ends with something measured. Phases 1-3 run in the stand-alone
`sdtest` project so the PicoMite tree is untouched until the driver works.

**Phase 0: rig and baseline.**
- Breakout with all six lines, pull-ups and the CLK series resistor.
- One benchmark program used unchanged for every later measurement (section 9).
- Record SPI numbers on at least three cards.

**Phase 1: commands at low speed.**
- SM0 program; command framing with CRC7; R1, R2, R3, R6, R7 parsing.
- Start-up sequence through CMD7 and ACMD6 at 400 kHz, then 25 MHz.
- Logic-analyser check of the shared CLK side-set.
- *Done when:* CID, CSD and SCR read correctly from every test card.

**Phase 2: data at 25 MHz.**
- Receive program, byte DMA, four-line CRC16, single-block read.
- Transmit program, status token, busy wait, single-block write.
- CMD18, CMD25 with ACMD23, CMD12.
- *Done when:* FatFS mounts, and a 100 MB write, read-back and compare shows
  no errors. Record the CRC cost per block.

**Phase 3: High Speed.**
- CMD6 check and switch; program construction from clk_sys.
- Sample-point calibration and step-down.
- *Done when:* stable on every test card at each clk_sys in the table of
  section 5.4, with the throughput table filled in.

**Phase 4: PicoMite integration.**

| File | Change |
|---|---|
| `misc/SDIO.c`, `misc/SDIO.h`, PIO header (new) | The driver |
| [misc/SDCard.c](../misc/SDCard.c) | Dispatch `pdrv` 0 to the SDIO driver when `Option.SDIO`; pin reservation in `InitReservedIO`; `disable_sd` |
| [core/MM_Misc.c](../core/MM_Misc.c) | Parse `OPTION SDCARD SDIO`; `OPTION LIST`; window check |
| [misc/FileIO.h](../misc/FileIO.h) | `Option.SDIO` byte from `extensions[]` |
| [misc/Custom.c](../misc/Custom.c) | `PIO1 = false` when SDIO is configured |
| [configuration.h](../configuration.h) | DMA channel numbers; compile flag |
| `CMakeLists.txt` | New source file |

- SPI fallback on the same pins.
- *Done when:* every RP2350 build compiles, SPI behaviour is unchanged with
  the option unset, and the Phase 3 numbers are reproduced inside PicoMite.

**Phase 5: throughput work**, measuring after each step.
1. Open read stream across `disk_read` calls.
2. Larger `SDbufferSize`.
3. DMA control-block chain, only if inter-block gaps are significant.
4. Optional: let `f_read` cross contiguous clusters using the fast-seek
   cluster map.
5. Optional: open write stream, closed at `CTRL_SYNC`.

**Phase 6: soak and documentation.**
- Long mixed read/write run; card removal and re-insertion; warm reboot mid
  transfer.
- Audio and video interference check on HDMI and VGA builds.
- Manual entry and help file.

## 9. Benchmarks

Run each on SPI (baseline) and SDIO, on the same cards:

| Test | Shows |
|---|---|
| Raw `disk_read`, 64 sectors per call, 16 MB | Bus and driver ceiling |
| `f_read` in 1 MB calls, 32 MB file | FatFS sequential read |
| `f_write` in 1 MB calls, 32 MB file | Card-limited write |
| `f_read` in 512-byte calls | Per-sector latency |
| Random 4 KB reads | Card latency |
| BASIC: load a large program, load an image, play a WAV, `COPY` a 10 MB file | What a user sees |

Cards: an old Class 4 or Class 10 SDHC, a current A1 card, a current U3 card,
and one 64 GB or larger card formatted FAT32.

## 10. References

- SD Association, Physical Layer Simplified Specification (bus timing, CMD6,
  clock control).
- carlk3, no-OS-FatFS-SD-SDIO-SPI-RPi-Pico: measured SDIO and SPI figures.
- ZuluSCSI firmware, `sdio.cpp`: confirms software CRC16 on both directions.
- RP2350 datasheet: PIO pin mapping, GPIO base, input synchroniser, erratum E9.

## 11. Implementation and results (2026-12-05)

The driver was written straight into the PicoMite tree (not `sdtest`) and
brought up on a Pico Computer 2 (RP2350B) with a 32 GB U3 card, D0-D3 on
GP0-GP3, CLK on GP4, CMD on GP5. All code is original, written from the SD
specification.

### 11.1 What was built

| File | Content |
|---|---|
| [misc/SDIO.c](../misc/SDIO.c), [misc/SDIO.h](../misc/SDIO.h) | The driver |
| [misc/SDCard.c](../misc/SDCard.c) | Dispatch to it when `Option.SDIO`; boot pin set-up |
| [core/MM_Misc.c](../core/MM_Misc.c) | `OPTION SDCARD SDIO CLKpin, CMDpin, D0pin`; `OPTION LIST`; `disable_sd` |
| [misc/FileIO.h](../misc/FileIO.h) | `Option.SDIO`, one byte from `extensions[]` |
| [misc/FileIO.c](../misc/FileIO.c) | Card-to-card `COPY` uses a 32 KB heap buffer when one is free (builds with the driver); `FileGetChar` and `FileEOF` call `InitSDCard` only when the read buffer is empty; `INPUT$` copies from the read buffer in one piece |
| [graphics/VGA222.c](../graphics/VGA222.c) | Refuses the VGA222 display types when the SD card has PIO1 |
| [configuration.h](../configuration.h) | `SDIOCARD`, DMA channels 13 and 14, `SDIO_DEBUG` (commented out), flash limits |
| `CMakeLists.txt` | The new source file |

The design of section 5 stands, with these changes:

- **Command program:** 15 instructions, clocked through the PIO divider at
  25 MHz or less in every mode. Each command is preceded by 16 idle clocks.
- **CMD is driven high whenever it is idle** and released only from the end of
  a command to the end of its response.
- **Transmit changes the data just after the rising clock edge**, not with the
  falling edge. The write status token and busy are clocked by hand.
- **Receive is a chained pair of DMA channels** (512 data bytes to the caller,
  8 CRC bytes to a side buffer, repeat), up to 32 blocks without the CPU.
- **Calibration** tries every sample point on the SD Status and then on 32
  sectors from the start of the FAT. It needs three adjacent passing points;
  otherwise the data clock is slowed one PIO cycle and it tries again.
- **Mount does not depend on Default Speed data reads.** The switch to High
  Speed is attempted even if the status read before it fails its CRC, and is
  confirmed afterwards with High Speed timing.
- **Recovery** always ends with CMD13 confirming the card is back in the
  transfer state.
- **Pads:** 4 mA, slow slew, on all six pins.
- **Not built:** SPI fallback on the same pins; the larger `SDbufferSize`; the
  write stream held open between calls.

### 11.2 Measured results

Rig after rewiring (short power and ground leads), 4 mA pads.

| CPU speed | SD clock | Good sample points | File write | File read | Raw read |
|---|---|---|---|---|---|
| 150 MHz | 37.5 MHz | 3 of 4 | 7.9 MB/s | 17.6 MB/s | 17.9 MB/s |
| 200 MHz | 50 MHz | 3 of 4 | 10.6 MB/s | 23.8 MB/s | 23.9 MB/s |
| 252 MHz | 42 MHz | 5 of 6 | 9.0 MB/s | 19.7 MB/s | 20.2 MB/s |
| 300 MHz | 50 MHz | 5 of 6 | 9.9 MB/s | 23.4 MB/s | 24.0 MB/s |
| 378 MHz | 47.25 MHz | 7 of 8 | 9.2 MB/s | 22.2 MB/s | 22.7 MB/s |
| 400 MHz | 50 MHz | 6 of 8 | 10.2 MB/s | 23.5 MB/s | 24.0 MB/s |

File figures are `f_write` and `f_read` of 64 KB at a time through FatFS (32 MB
at 200 MHz, 1 MB at the other speeds). Reads reach 95% of the bus rate.

From BASIC at 200 MHz:

| Test | Bit-banged SPI | SDIO |
|---|---|---|
| Read 1.48 MB with `INPUT$(255, #1)` | 8.4 s | 6.1 s at first; 0.39 s after the two file-layer changes below |
| `COPY` 1.48 MB, card to card | 4.9 s | 0.41 s |
| `COPY` 32 MB, card to card | not run | 8.0 s |

Soak on the rewired rig at 200 MHz: 60 MB written and verified, then 360 MB (100 MB of it with 8 mA pads)
read and verified, with no CRC error, timeout or retry.

`INPUT$` at first gained little because it was no longer limited by the card.
It cost about 4 microseconds a byte, most of it in `FileGetChar` and `FileEOF`,
which each called `InitSDCard` (and through it `f_chdrive`) for every
character. Both now call it only when the 512-byte read buffer is empty: a
character already in the buffer needs nothing from the card, and a card that
has gone is found at the next fill. The same read then takes 1.5 s, a
3216-line `LINE INPUT` loop 0.28 s instead of 0.52 s, with identical
checksums. That left about 1 microsecond a byte in the per-character calls
themselves, so `INPUT$` now copies whatever is waiting in the read buffer in
one piece (`FileGetBuffered`) and calls `FileGetChar` only to have the buffer
filled. The 1.48 MB read then takes 0.39 s, about 3.8 MB/s, which is the
interpreter's own cost for 5800 `INPUT$` statements. The bytes returned were
checked identical for string lengths of 1, 7, 100, 200 and 255, across `SEEK`
and end of file, on a file open for random access and on a file on A:.
`LINE INPUT` and single-character reads are unchanged by this second step.

### 11.3 What the first, patch-wired rig showed

These came from wiring with long power and ground leads and are the reason
for several of the changes in 11.1.

- **Default Speed 4-bit reads lost a nibble** whenever all four data lines
  rose together. The same block read in 1-bit mode was perfect. A Default
  Speed card changes its outputs just after the falling clock edge, and the
  disturbance then looks like a clock edge to the card.
- **With CMD left on its pull-up, the card saw false commands** while data was
  being written.
- **Long writes were refused or failed their CRC** until the data was moved
  off the falling clock edge.
- **At 50 MHz with 8 mA fast pads there were about 0.4 CRC errors per MB**, and
  after each one the card ignored commands for 2-3 ms.
- **Twice in about 1 GB the card returned wrong data with a correct CRC** (a
  stray byte once, a single bit once), with no error anywhere. The host cannot
  detect that. A second read of the same place was correct both times.
- With 4 mA slow pads the same rig ran clean at 40 MHz for 100 MB.

The conclusion for the driver is that CRC errors are a warning about the
wiring, not something retries make safe. A retry that fails, or a third CRC
error since calibration, slows the data clock a step.

### 11.4 Notes for users and board designers

- **A card that has been used in SPI mode stays in SPI mode until its power is
  removed.** After changing from `OPTION SDCARD` to `OPTION SDCARD SDIO` the
  card must be re-inserted or the board power-cycled.
- **Sample resolution is one clk_sys cycle.** CPU speeds that are a multiple
  of 50 MHz give exactly 50 MHz on the card: 200, 250, 300, 350, 400 MHz.
- **Ground matters more than anything else.** Unbroken ground under the six
  signals, and 100 nF plus about 10 uF directly across the socket's supply
  pins.
- **Supply filter:** a series resistor to the card is fine but keep it to 1
  ohm or less; 2.2 ohm drops 0.44 V at the 200 mA a card may draw.
- **Pull-ups:** 10 k on CMD and D0-D3 (10 k to 100 k is in specification). No
  pull-up on CLK; a 22-33 ohm series resistor at the RP2350 end is worth
  having.
- **`OPTION SDCARD SDIO TEST`** is a development command, compiled out. It
  reports the clock, the sample points that passed and the error counts, and
  times reads and writes. Uncomment `SDIO_DEBUG` in `configuration.h` to build
  it in (about 1.5 KB); its forms are listed above `sdio_debug` in `SDIO.c`.

### 11.5 Not yet done

- A warm reboot in the middle of a transfer.
- An SD version 1 card and a card without High Speed, for the paths that stay
  in Default Speed. MMC cards are not supported at all (the SPI driver takes
  MMC v3).
- The VGA builds on hardware, and any interference with audio or video. The
  HDMIUSB build has run the card with video throughout.
- A user-visible way to see the negotiated speed and error counts, now that
  the test command is compiled out.
- Writing with `PRINT #` goes to the card a sector at a time (about 1.2 ms a
  sector on the 32 GB card, 4 ms on the 4 GB one); a larger write buffer in
  the file layer would do for it what the 32 KB buffer did for `COPY`.

Cards tried, all on a Pico Computer 2 at 315 MHz with a 45 MHz card clock and
no CRC error, timeout or retry: a 32 GB U3 card, a 4 GB card (block addressed)
swapped in with the board running, and a 1 GB card (version 2, byte
addressed), which is the address-conversion path. All three switched to High
Speed. A self-contained benchmark (it makes every file it reads):

| Test | 4 GB card | 1 GB card |
|---|---|---|
| Write 1 MB with `PRINT #1` | 8.05 s | 2.56 s |
| Read it back with `INPUT$` | 0.19 s | 0.20 s |
| Write 3216 lines with `PRINT #1` | 0.65 s | 0.32 s |
| Read them with `LINE INPUT` | 0.15 s | 0.15 s |
| `COPY` 1 MB | 2.6 s | 0.23 s |
| Write 8 MB with `PRINT #1` | 42.7 s | 16.7 s |
| `COPY` 8 MB | 14.1 s | 3.0 s |
| 200 `SEEK`s and reads across 8 MB | 0.35 s | 0.12 s |

### 11.6 Pins above GP31 and the PC2 benchmark

Tested on a Pico Computer 2 (HDMIUSB, `OPTION RESET HDMIUSBI2S`, 315 MHz) with the second socket moved to
D0-D3 = GP37-GP40, CMD = GP41, CLK = GP42. PIO1's `GPIOBASE` reads 16, the card clock is 45 MHz with six of
seven sample points good, and the benchmark runs with no CRC errors, timeouts or retries, at the same speeds as
on GP0-GP5. An earlier attempt on GP33-GP38 read correctly but could not write: on that board the RP2350
cannot pull GP35 low (the pad reads high with the output enabled and driving 0, even at 12 mA), which is the
board and not the driver.

That test found two things in the option code, both fixed:

- `OPTION SDCARD DISABLE` does not restart, so the PIO1 pin record still held the old pins and a new set in the
  other range was refused. The range check now looks only at the six pins asked for, and `disable_sd` clears
  the record.
- `LIST PINS` showed the SPI names and NOT KNOWN for D1 and D2. It now shows SDIO D0 to D3, SDIO CMD and
  SDIO CLK.

A set of pins with some below GP16 and some above GP31 is refused, as is a data run that would pass GP47.

| Test | V8.00.00b6, SPI | New firmware, SPI | New firmware, SDIO |
|---|---|---|---|
| Read 1.48 MB with `INPUT$(255, #1)` | 5.62 s | 1.97 s | 0.29 s |
| Read back 1 MB with `INPUT$` | 3.98 s | 1.37 s | 0.20 s |
| `COPY` 8 MB card to card | 23.8 s | 11.5 s | 1.9 s |
| `COPY` 1.48 MB card to card | 4.21 s | 2.15 s | 0.41 s |
| `LINE INPUT` a 70 KB program | 0.37 s | 0.23 s | 0.14 s |
| 200 `SEEK`s and reads across 8 MB | 0.40 s | 0.28 s | 0.15 s |
| `DIR$` over 126 entries | 10.9 ms | 11.0 ms | 4.0 ms |
| Write 1 MB with `PRINT #1` | 3.1 s | 3.0 s | 2.5 s |

SPI is the board's own socket (GP29-GP32, driven in software).

### 11.7 Builds and flash

The driver and its hooks cost about 7.2 KB of flash and 0.9 KB of RAM. It is
compiled with `-Os`; only the CRC routine is in RAM, which measured the same
speed as having the transfer loops there too.

It is in every RP2350 build except the PicoMitePicoCalc, whose SD card is
fixed. Seven builds did not have the room and had `FLASH_TARGET_OFFSET` raised
one 16 KB step on 2026-12-05, which moves their options and saved programs on
the upgrade:

| Build | Limit before | Limit now |
|---|---|---|
| PICORP2350 | 1168 KB | 1184 KB |
| PICOBTRP2350 | 1472 KB | 1488 KB |
| VGARP2350 | 1088 KB | 1104 KB |
| VGAUSBRP2350 | 1136 KB | 1152 KB |
| HDMI | 1120 KB | 1136 KB |
| HDMIBTH | 1536 KB | 1552 KB |
| PC3 | 1808 KB | 1824 KB |

PICOUSBRP2350, PICOBTHRP2350, HDMIUSB, HDMIWEB and WEBRP2350 took it within
their existing limits. The RP2040 builds do not have the driver or the larger
`COPY` buffer; they gain only the `FileGetChar` and `INPUT$` changes.
