/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

configuration.h

<COPYRIGHT HOLDERS>  Geoff Graham, Peter Mather
Copyright (c) 2021, <COPYRIGHT HOLDERS> All rights reserved.
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
   in the documentation and/or other materials provided with the distribution.
3. The name MMBasic be used when referring to the interpreter in any documentation and promotional material and the original copyright message be displayed
   on the console at startup (additional copyright messages may be added).
4. All advertising materials mentioning features or use of this software must display the following acknowledgement: This product includes software developed
   by the <copyright holder>.
5. Neither the name of the <copyright holder> nor the names of its contributors may be used to endorse or promote products derived from this software
   without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY <COPYRIGHT HOLDERS> AS IS AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDERS> BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

************************************************************************************************************************/

#ifndef __CONFIGURATION_H
#define __CONFIGURATION_H

/* A CYW43 radio on the board (Pico W, Pico 2 W, Pico Plus 2 W): its pins, its PIO, the heartbeat LED on it. Every
   WiFi and Bluetooth build has one, except HDMIUSBWIFI (USBWIFI), whose network is a USB adapter (net/USBWiFi.c) and
   whose pins are a Pico Computer's, as on the PicoMiteHDMIUSB. */
#if (defined(PICOMITEWEB) && !defined(USBWIFI)) || defined(PICOMITEBT) || defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
#define CYW43_ON_BOARD 1
#endif

#ifdef __cplusplus
extern "C"
{
#endif
#define CALCPROMPT

/* ============================================================================
 * Cut-down HDMI display builds
 * ----------------------------------------------------------------------------
 * HDMICUTDOWN marks the HDMI variants that use the reduced scanout pipeline:
 * the 96000-byte framebuffer pool (vs 153600), the limited resolution set,
 * the RGB332 R640x480x8 special mode, and the live (no-reboot) RESOLUTION
 * switch. Currently HDMIBTH and HDMIWEB. This is purely the *display* concern;
 * the BLE-HID-host concern stays gated separately on
 * (PICOMITEBTH || PICOMITEHDMIBTH) so HDMIWEB (WiFi, no Bluetooth) does not
 * drag in btstack.
 *
 * HDMICUTDOWN is defined via target_compile_definitions in CMakeLists.txt
 * (NOT here) so it is a global -D visible to every translation unit regardless
 * of include order — AllCommands.h, for one, is pulled in before this file.
 * ============================================================================ */

/* ============================================================================
 * Platform-specific configuration - PICOMITEVGA
 * ============================================================================ */
#ifdef PICOMITEVGA

   /* RP2350 configuration */
#ifdef rp2350
#define MAXSUBFUN 512
   /* 192 local entries since the local region became a stack (P6); the globals
      keep the total they had (544 + 192 = 480 + 256), so a program that lowers
      OPTION LOCAL VARIABLES to get more globals gets as many as before. */
#if defined(USE_THREADS) && defined(PICOMITEPC3)
   /* Threads (Peter, 26 Nov: "Up the local variable slots to 256 on the PC3"): a thread's locals are a range of the
      local region, eight threads of LOCALS 24 take 200 slots, so it is 256 again, the split it had before P6. The
      total is the same (no RAM): 480 globals unless a program sets OPTION LOCAL VARIABLES 192 for the 544. */
#define MAXGLOBALVARS 480 // Configurable split
#define MAXLOCALVARS 256
#else
#define MAXGLOBALVARS 544 // Configurable split
#define MAXLOCALVARS 192
#endif
#define MAXVARS (MAXGLOBALVARS + MAXLOCALVARS)

#ifdef HDMI // RP2350 HDMI
#define MAXMODES 5
#define MAX_CPU 496000 // 640x480 at 496 MHz (graphics/Screens.h)
#define MIN_CPU FreqX
#ifdef USBKEYBOARD
#if defined(PICOMITEPC3)
   /* PC3 (branch pc3-all): HDMIWEB + HDMIBTH on the full HDMI pipeline
      (153600-byte pool); docs/PC3_All_In_Build_Design_Review.md.
      The flash map: firmware to 1744 KB (1728 until 2026-10-17: the RC2 PC3 had 48 bytes left), options, saved variables, three
      256 KB flash slots and the 256 KB program, ending at 2788 KB under the
      16 MB fixed map's 3 MB system top.  There is no Route B flash stream
      (RB_STREAM_FLASH_SLOTS below): this build has PSRAM, and the stream
      lives in the PSRAM reserve, which is 2.5 MB here (PSRAM_RESERVE). */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash).  Not linked here: estimated from the builds that were
      (243-254 KB over their old offsets), so the link check may ask for more. */
#define FLASH_TARGET_OFFSET (2128 * 1024)
   /* 108 KB: the SRAM heap the review's budget gives with the full 153600-byte
      pool (4.2 KB of RAM margin left for the stack); the boot-time resize for
      800x600, 848x480 and 800x480 takes its pool from this, as on HDMIUSB. */
#define HEAP_MEMORY_SIZE (104 * 1024)
#define MAX_PROG_SIZE (228 * 1024) // Four 228 KiB regions keep the system flash below 3 MiB
#define MagicKey 0x7C3B11E3
#elif defined(PICOMITEHDMIBTH)
   /* HDMIBTH: HDMIUSB-style display stack + CYW43 wireless + BLE HID
      host. The CYW43 firmware blob (~220 KB linked via the IS_BTH
      block) pushes the firmware image well past HDMIUSB's 1056 KB
      limit, so FLASH_TARGET_OFFSET matches PICOMITEBTH's 1408 KB.
      HEAP_MEMORY_SIZE = 180 KB — reclaimed from the framebuffer-pool
      shrink (HDMIBTH only needs 96000 B vs HDMIUSB's 153600 B). Leaves
      ~11 KB RAM margin after BSS + PICO_HEAP_SIZE (0x4000) + stack
      (0x4000); shrink if a future BSS bump narrows it further
      (see [[heap-bss-overlap-on-rp2350]]). Bump MagicKey when Option
      layout or defaults change.
      2026-10-02, back in the build to tune before Peter decides on it:
      FLASH_TARGET_OFFSET +48 KB (the firmware had grown 38 KB past 1392 KB);
      heap +56 KB (the variable table's records and the SUB/FUNCTION table
      moved into the heap: compact-vars and the name index), ~4.5 KB of RAM
      margin left for the stack; MAX_PROG_SIZE pinned at the old heap size
      (a bigger one would not leave RB_STREAM_SLOTS of it in the PSRAM
      reserve); new MagicKey for the new layout.
      +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 0.6 KB over.
      +16 KB (2026-10-09): Bluetooth Classic keyboards (BTClassicKeyboard.c and
      btstack's hid_host.c, ~7.1 KB) went 4.4 KB over.
      +16 KB (2026-10-10): the RC0 build went over.
      +16 KB (2026-10-10): BLE serial devices on COM7 (BTSerial.c, 4.3 KB) went
      1.8 KB over, the Classic ones (12.8 KB) having taken the rest. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash).  Not linked here: estimated from the builds that were
      (243-254 KB over their old offsets), so the link check may ask for more. */
   /* +48 KiB (2026-11-02): image ends at 0x101BF57C (1789.37 KiB),
      leaving 35,460 bytes before 1824 KiB flash storage. */
   /* +16 KB (2026-12-23, fork RC9): 5.9 KB left; the firmware ends at 1850.1 KB. */
#define FLASH_TARGET_OFFSET (1872 * 1024)
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~5.2 KB of RAM margin left for the stack. */
   /* -12 KB (2026-10-06, bt-audio): dual-mode btstack for Bluetooth speaker
      output added ~12.6 KB of BSS (less what dropping VS1053 and PWM/SPI
      audio gave back); ~4.8 KB of RAM margin left for the stack. */
   /* -4 KB (2026-10-09, Peter): Bluetooth Classic keyboards - a third HCI
      connection (2.3 KB), the HID descriptor buffer and the HID host took
      the margin to 1.6 KB. MAX_PROG_SIZE is pinned, so nothing in flash moves. */
   /* -4 KB (2026-10-10, Peter): the Bluetooth serial device on COM7 - a fourth
      HCI connection (2.3 KB), RFCOMM and a second GATT client - took the margin
      to 2.4 KB. MAX_PROG_SIZE is pinned, so nothing in flash moves. */
#define HEAP_MEMORY_SIZE (220 * 1024)
#define MAX_PROG_SIZE (180 * 1024)
#define MagicKey 0x8DEDA3E9
#elif defined(PICOMITEHDMIWEB)
   /* HDMIWEB: HDMIUSB-style display stack + USB host + WebMite WiFi /
      lwIP / mbedtls TLS (no Bluetooth). The cyw43 WiFi firmware blob plus
      the lwIP + mbedtls code push the firmware image past HDMIUSB's 1072 KB
      limit, so FLASH_TARGET_OFFSET is set well above it (16 KB-aligned per
      [[flash-target-offset-16-kb-alignment]]). HEAP_MEMORY_SIZE is smaller
      than HDMIBTH's 180 KB because the lwIP MEM_SIZE pool + mbedtls cert
      transients + USB host buffers all live in BSS alongside the GUICONTROLS
      Ctrl[] array. HDMIWEB reuses HDMIBTH's shrunk 96000-byte framebuffer
      pool (FRAMEBUFFER_POOL_SIZE below). Both FLASH_TARGET_OFFSET and
      HEAP_MEMORY_SIZE are provisional — tune against build_limits.txt /
      GetHighestHexAddress.py. Bump MagicKey when Option layout/defaults
      change so stale cached options get rewritten.  1536 KB from Route B's
      P3b (compiled SUB calls) on development. */
   /* +16 KB (2026-09-29): Route B's P5c left 832 bytes. */
   /* +16 KB (2026-10-10): ZMODEM SEND was 1.3 KB over. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash); the firmware ends at 1821.1 KB. */
   /* +48 KiB (2026-11-02): the firmware ends at 0x101CF91C (1854.28 KiB);
      reserve 1888 KiB, leaving 34532 bytes before flash storage. */
#ifdef USBWIFI
   /* Fork: HDMIUSBWIFI has no CYW43 firmware or driver, and ends at 1563.2 KB with TinyCC. */
#define FLASH_TARGET_OFFSET (1584 * 1024)
#else
#define FLASH_TARGET_OFFSET (1920 * 1024)
#endif
   /* The BASIC heap is separate from the 96 KiB HDMI framebuffer pool.
      TLS uses CallocMemory/FreeMemory: allocations go to PSRAM when present,
      otherwise to the BASIC heap (core/Memory.c, net/mbedtls_config.h). */
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +20 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~3.4 KB of RAM margin left for the stack. */
   /* +4 KB heap and +4 KB program (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~4 KB of RAM margin left for the stack.  The larger program size moves the flash layout and A:. */
   /* -4 KB (2026-11-26, Peter): threads left 840 bytes of RAM margin for the stack, 4.8 KB now (a stack margin, not the TLS tension
      above: the C heap between BSS and the stack gains the 4 KB). MAX_PROG_SIZE is pinned. */
#ifdef USBWIFI
/* HDMIUSBWIFI: the full HDMI framebuffer (153,600 bytes, HDMIUSB's, not HDMIWEB's 96,000), its TCP/IP and TLS being on
   the USB Wi-Fi adapter. 180 KB leaves about 16 KB of RAM margin above the C heap's 16 KB, for the data the adapter has
   sent that a program has not yet read: up to its TCP window, 23 KB, a connection (net/USBWiFi.c). */
#define HEAP_MEMORY_SIZE (180 * 1024)
#else
   /* -8 KiB (2026-11-02): __end__=0x2007D990 and the 0x2800 SDK heap
      extended to 0x20080190, 400 bytes past main RAM. At 200 KiB the heap
      ends at 0x2007E190, leaving 7792 bytes of additional RAM headroom. */
#define HEAP_MEMORY_SIZE (200 * 1024)
#endif
#define MAX_PROG_SIZE (156 * 1024) // (144 KB until 2026-10-01, 152 KB until 2026-10-02: each larger heap took 4 KB more of program; each move moved the flash layout and A:)
   /* Bumped 0x57EB1A44 -> 0x57EB1A45 when the factory default resolution
      changed from 1024x600 to 640x480@315000 so existing devices pick up
      the new default via ResetOptions on first boot. */
#ifdef USBWIFI
#define MagicKey 0x3B7F52C2 /* HDMIUSBWIFI: HDMIWEB's budget, its own options (a Pico Computer's) */
#else
#define MagicKey 0x59203D2B
#endif
#else
   /* HDMIUSB: full 153600-byte framebuffer pool (unlike HDMIBTH/HDMIWEB,
      which use the shrunk 96000-byte one) plus the TinyUSB host stack's
      BSS.  That combination left only 2412 bytes of C heap between
      __end__ and __StackLimit, which is fatal rather than merely tight:
      newlib's dlmalloc sizes its FIRST sbrk exactly but rounds every
      later arena growth up to sysconf(_SC_PAGESIZE) = 4096, and the SDK's
      _sbrk returns -1 as soon as a request crosses __StackLimit.  Below
      4096 bytes spare the arena can therefore never grow again, so the
      first allocation that does not fit the initial exact-sized chunk
      returns NULL and __wrap_malloc's check panics "Out of memory" ->
      _exit -> __breakpoint - which surfaces as a HardFault with CFSR=0
      and HFSR=DEBUGEVT (a BKPT, not a memory fault).  Launching a program
      from FM reaches it through the 256-byte littlefs file caches that
      lfs_file_opencfg_ takes from this heap.  156 -> 152 KB moves
      __end__ down to 0x2007E690 for 6512 bytes: one full page of arena
      growth plus ~2.4 KB.  Keep several KB of C-heap headroom here if
      BSS grows again; see [[heap-bss-overlap-on-rp2350]]. */
   /* +32 KB (2026-09-29): Route B (P1-P5) went 19.4 KB over; it had only
      been sized for HDMIWEB. */
   /* +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 4.1 KB over. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash); the firmware ends at 1390.3 KB. */
   /* +16 KB (2026-10-30): pm_try, the file and variable API, the mouse went
      0.4 KB over; the firmware ends at 1408.4 KB. */
   /* +16 KB (2026-11-04): editor F2 support exceeded 1424 KB.  This moves
      options and program slots, but the RP2350 A: drive stays at 4 MB. */
   /* (2026-12-23, fork RC9): 1504 KB left 1.5 KB, and M2P2HDMIUSB's 1600 KB 97 KB: both end at 1502.6 KB, so 1520 KB. */
#define FLASH_TARGET_OFFSET (1520 * 1024)
   /* -4 KB (2026-09-29): the 64 more global slots (MAXGLOBALVARS 544) put the
      C heap 872 bytes past the end of RAM. */
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +20 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~3.7 KB of RAM margin left for the stack. */
   /* +4 KB heap and +4 KB program (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~4 KB of RAM margin left for the stack.  The larger program size moves the flash layout and A:. */
   /* -4 KB (2026-11-26, Peter): threads left 1,140 bytes of RAM margin for the stack (5.1 KB now). MAX_PROG_SIZE is pinned. */
#define HEAP_MEMORY_SIZE (208 * 1024)
#define MAX_PROG_SIZE (152 * 1024) // (148 KB until 2026-10-02; moving it moves the flash layout and A:)
#if defined(MURMULATOR_M2P2) && defined(USBKEYBOARD)
#define MagicKey 0x4D324838
#else
#define MagicKey 0xDD887EB9
#endif
#endif
#else
#if defined(MURMULATOR_M2P2)
#define MagicKey 0x4D324837
#else
#define MagicKey 0xDDE329A1
#endif
   /* +48 KB (2026-09-29): Route B (P1-P5) went 29.4 KB over. */
   /* +16 KB (2026-10-25): SAVE PNG (PngEncoder.c) went 164 bytes over. */
   /* +176 KB (2026-10-30): TinyCC (RUN "file.c", core/tcc) is ~180 KB of
      flash; at 1104 KB the firmware ran 157 KB into the options. */
   /* +32 KB (2026-10-30): the TCC command, ELF RUN and C CSUBs went 2 KB over. */
   /* +32 KB (2026-10-30): <picomite/...> and the built-in PicoCFunctions.h (44 KB
      of text) went 22 KB over. */
   /* +32 KB (2026-10-30): the typed C API (<picomite/sprite.h>, audio.h, ...)
      went 2.7 KB over; the firmware ends at 1346.7 KB. */
   /* +16 KB (2026-10-30): the C API to FRAMEBUFFER and BLIT left 5.5 KB; the
      firmware ends at 1370.5 KB. */
   /* (2026-12-23, fork RC9): M2P2HDMI, with the program loader, ends at 1451.1 KB: 1472 KB in place of 1600. */
#if defined(MURMULATOR_M2P2)
#define FLASH_TARGET_OFFSET (1472 * 1024)
#else
#define FLASH_TARGET_OFFSET (1440 * 1024)
#endif
   /* -4 KB (2026-09-29): the 64 more global slots (MAXGLOBALVARS 544) put the
      C heap 1144 bytes past the end of RAM. */
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +20 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~3.4 KB of RAM margin left for the stack. */
   /* +4 KB heap and +4 KB program (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~4 KB of RAM margin left for the stack.  The larger program size moves the flash layout and A:. */
   /* -4 KB (2026-11-26, Peter): threads left 1,324 bytes of RAM margin for the stack (5.3 KB now). MAX_PROG_SIZE is pinned. */
#define HEAP_MEMORY_SIZE (216 * 1024)
#define MAX_PROG_SIZE (160 * 1024) // (156 KB until 2026-10-02; moving it moves the flash layout and A:)
#endif
#else // rp2350 VGA
#define MAXMODES 3
#ifdef PM_PIO_HDMI
#define MAX_CPU 504000
#elif defined(MURMULATOR_RP2350_VGA222)
#define MAX_CPU 404000 // the RGB222 scanout sets its own 378 MHz at boot
#else
#define MAX_CPU 496000 // 640x480 at 496 MHz (graphics/Screens.h)
#endif
#define MIN_CPU 252000
#ifdef USBKEYBOARD
   /* +32 KB (2026-09-29): Route B (P1-P5) went 19.5 KB over. */
   /* +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 3.9 KB over. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash).  Not linked here: estimated from the builds that were
      (243-254 KB over their old offsets), so the link check may ask for more. */
   /* +48 KiB (2026-11-02): VGAUSBRP2350 firmware ends at 1389.1 KiB
      (GCC 13.3.1); 1424 KiB leaves 34.9 KiB before flash storage. */
#define FLASH_TARGET_OFFSET (1456 * 1024)
   /* -4 KB (2026-09-07): the newlib C heap is the gap between __end__ (top of
      BSS) and __StackLimit, and TinyUSB 0.21 + CFG_TUH_TASK_QUEUE_SZ 64 pushed
      __end__ up until that gap fell well under 4096 bytes - below which
      dlmalloc can never grow the arena (it page-rounds every sbrk after the
      first, and the SDK's _sbrk is strict).  It also left the arena's top
      reaching into the region core0's 8 KB stack overflows into during a
      recursive FM directory copy, corrupting malloc and surfacing as a SILENT
      panic("Out of memory") - a bare "FAULT PC=..." with CFSR=0 and
      HFSR=80000000 (DEBUGEVT = the BKPT in _exit).  Heap moves only in 4 KB
      steps, so this is one full step.  See [[project_newlib_heap_page_cliff]]
      and [[project_core0_stack_overflow_fm]]. */
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +16 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~5.8 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~6.8 KB of RAM margin left for the stack. */
#ifdef PM_PIO_HDMI_Z0
/* USB VGA budget minus the same 52 KiB reserved for the PIO HDMI
   renderer in the non-USB build. Keep the Stage 12 program slot size.
   The USB flash offset above moves storage; use a distinct MagicKey. */
#define HEAP_MEMORY_SIZE (168 * 1024)
#define MAX_PROG_SIZE (168 * 1024)
#define MagicKey 0x5A325055 /* Z0P2 PIO HDMI + native USB host */
#else
#define HEAP_MEMORY_SIZE (220 * 1024)
#define MAX_PROG_SIZE (160 * 1024) // (pinned: it was the heap size, and moving it moves the flash layout and A:)
#define MagicKey 0xAD00562B
#endif
#else
   /* +48 KB (2026-09-29): Route B (P1-P5) went 30.7 KB over. */
   /* +16 KB (2026-10-25): SAVE PNG (PngEncoder.c) went 1.1 KB over. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash); the firmware ends at 1315.4 KB. */
   /* +16 KB (2026-10-30): the C API to FRAMEBUFFER and BLIT left 4.7 KB; the
      firmware ends at 1339.3 KB. */
#if defined(MURMULATOR_M2P2_VGA121) || defined(MURMULATOR_M2P2_VGA222) || defined(MURMULATOR_M1P2) || defined(PM_PIO_HDMI)
#define FLASH_TARGET_OFFSET (1392 * 1024)
#else
#define FLASH_TARGET_OFFSET (1408 * 1024)
#endif
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +16 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~5.5 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~6.5 KB of RAM margin left for the stack. */
#ifdef PM_PIO_HDMI
/* Seven planar lines and SIO tables; leave margin for the larger core1 stack. */
#define HEAP_MEMORY_SIZE (176 * 1024)
#else
#define HEAP_MEMORY_SIZE (228 * 1024)
#endif
#define MAX_PROG_SIZE (168 * 1024) // (pinned: it was the heap size, and moving it moves the flash layout and A:)
#define MagicKey 0x5B905FE2
#if defined(MURMULATOR_M2P2_VGA121)
/* M2P2 with direct 4-bit RGB121 output. */
#undef MagicKey
#define MagicKey 0x4D335641
#elif defined(MURMULATOR_M2P2_VGA222)
/* Different video family and flash layout from the original PicoMite build. */
#undef MagicKey
#define MagicKey 0x4D335637
#elif defined(PM_PIO_HDMI)
#undef MagicKey
#ifdef PM_PIO_HDMI_Z0
#define MagicKey 0x5A325048 /* Z0P2 PIO HDMI: distinct factory options */
#else
#define MagicKey 0x4D314832 /* M1P2 PIO HDMI: distinct factory options */
#endif
#elif defined(MURMULATOR_M1P2)
/* Murmulator 1.x: same layout as M2P2VGA, other factory pins. */
#undef MagicKey
#define MagicKey 0x4D305637
#endif
#endif
#endif

/* RP2040 configuration */
#else
#define MAXSUBFUN 256
#define MAXGLOBALVARS 240 // Configurable split
#define MAXLOCALVARS 240 // RC2's (Peter, 2026-09-29): 2880 bytes, leaving VGA 0.8 KB and VGAUSB 0.5 KB of RAM margin
#define MAXVARS (MAXGLOBALVARS + MAXLOCALVARS)
#define MAXMODES 2
#define MAX_CPU 378000
#define MIN_CPU 252000
#if defined(PM_PIO_HDMI)
/* RP2040: seven planar lines, Stage 4 tables and a larger video stack.
   Keep the M1P1 program slot and flash layout; verify RAM margin in MAP. */
#ifdef PM_PIO_HDMI_Z0P1
/* Provisional USB-host margin; keep the full host configuration. */
#define FLASH_TARGET_OFFSET (1024 * 1024)
#define MagicKey 0x5A315055 /* Z0P1 PIO HDMI + native USB host */
#define HEAP_MEMORY_SIZE (48 * 1024)
#else
#define FLASH_TARGET_OFFSET (960 * 1024)
#define MagicKey 0x4D314831 /* M1P1 PIO HDMI */
#define HEAP_MEMORY_SIZE (56 * 1024)
#endif
#define MAX_PROG_SIZE (100 * 1024)
#elif defined(MURMULATOR_M2P1) || defined(MURMULATOR_M1P1)
   /* ELF-enabled RP2040 Murmulator 2 / 1.x VGA build. Separate flash map
      from standard VGA; 16 KB-aligned, with space for the ELF loader. */
#define FLASH_TARGET_OFFSET (960 * 1024)
#ifdef MURMULATOR_M1P1
#define MagicKey 0x4D315031 /* M1P1: invalidate options of other layouts */
#else
#define MagicKey 0x4D325031 /* M2P1: invalidate options of other layouts */
#endif
   /* -4 KB (2026-11-07): the vga_nextgen scanout (whole byte-per-pixel
      lines, 5 x 900 bytes) needs ~3.1 KB more SRAM than the packed QVGA
      one it replaced. MAX_PROG_SIZE is pinned, so the flash layout stays. */
#define HEAP_MEMORY_SIZE (116 * 1024)
#define MAX_PROG_SIZE (100 * 1024)
#elif defined(USBKEYBOARD)
   /* +16 KB (2026-09-17): the hex-stripping reader for LIBRARY LOAD (FileIO.c).
      It fitted without this at +284 bytes, and the font handling then took all
      but 108 of them - which is no place to stop. */
   /* +16 KB (2026-09-25): symbols and their bindings (core/Symbols.c, S5/S6)
      went 1.4 KB over 848 KB. */
   /* +16 KB (2026-10-10, Peter): ZMODEM (misc/ZModem.c, 5.4 KB) went 2.2 KB over 864 KB. */
   /* +96 KB (2026-11-02): VGAUSB image ends at 0x100ECBD4 (946.96 KB),
      leaving 29,740 bytes before the relocated flash storage at 976 KB. */
#define FLASH_TARGET_OFFSET (1008 * 1024)
#define MagicKey 0x561C3FB7
   /* -4 KB (2026-09-07): same C-heap headroom fix as the three variants
      above - see the note there. VGAUSB's newlib C heap (__StackLimit -
      __end__) was 4732 bytes, only ~640 bytes clear of the 4096 page
      cliff below which dlmalloc can never grow the arena. */
   /* +20 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (116 * 1024)
#define MAX_PROG_SIZE (96 * 1024) // (pinned: it was the heap size, and moving it moves the flash layout and A:)
#else
   /* +16 KB (2026-09-14): PLAY BBC SOUND / PLAY BBC ENVELOPE (AudioBBC.c)
      overran the 800 KB limit by ~0.5 KB.
      -16 KB (2026-09-16): reverted - compiling misc/FileIO.c at -Os freed
      ~4.5 KB, so 800 KB fits again and the 16 KB goes back to the A: drive.
      That -Os boot-looped the RP2040 until the littlefs buffer alignment fix
      in FileIO.c (see the note by OPTIMIZED_SOURCES in CMakeLists.txt); the
      offset itself was never the fault. Margin here is thin, +1084 bytes, so
      the next across-the-board addition needs another 16 KB step. */
   /* +16 KB (2026-09-17): the hex-stripping reader for LIBRARY LOAD (FileIO.c)
      costs ~1.4 KB - the across-the-board addition the note above said would
      need a step. */
   /* +16 KB (2026-09-25): symbols and their bindings (core/Symbols.c, S5/S6)
      went ~1.1 KB over 816 KB. */
   /* +96 KiB (2026-11-02): the native C/ELF runtime expands the RP2040 VGA
      image to 909.1 KiB. 944 KiB leaves 34.9 KiB of flash headroom.
      This changes the locations of options, LIBRARY and the A: filesystem. */
#define FLASH_TARGET_OFFSET (960 * 1024)
   /* +20 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (120 * 1024)
#define MAX_PROG_SIZE (100 * 1024) // (pinned: it was the heap size, and moving it moves the flash layout and A:)
#define MagicKey 0x7E8A7646
#endif

#endif

/* VGA/HDMI display mode / framebuffer-size config -> graphics/Screens.h */
#include "Screens.h"

#endif /* PICOMITEVGA */

/* ============================================================================
 * Platform-specific configuration - PICOMITEWEB
 * ============================================================================ */
#ifdef PICOMITEWEB
#define MaxPcb 8

/* HDMIWEB also defines PICOMITEWEB (it reuses the entire WEB networking
   layer) but it is fundamentally a PICOMITEVGA/HDMI build: the display
   block above already owns MAX_CPU/MIN_CPU, MAXSUBFUN/MAXVARS, MagicKey,
   HEAP_MEMORY_SIZE and FLASH_TARGET_OFFSET. Skip the WebMite budget here
   so the two definitions don't collide; MaxPcb and the lwipopts include
   below are still shared. The PicoMitePicoCalc and the WebMite USB likewise: they are PICOMITE builds too, and their
   budgets are in the PICOMITE block. */
#if !defined(PICOMITEHDMIWEB) && !defined(PICOMITEPICOCALC) && !defined(PICOMITEWEBUSB)
#ifdef rp2350
#define MAX_CPU 472000 // (see the PICOMITE block)
#else
#define MAX_CPU 396000
#endif
#define MIN_CPU 126000

#ifdef rp2350
#define MagicKey 0x0D2C7BC0
#define MAXSUBFUN 512
#define MAXGLOBALVARS 576 // Configurable split (the total as before 192 locals: see above)
#define MAXLOCALVARS 192
#define MAXVARS (MAXGLOBALVARS + MAXLOCALVARS)
/* TLS (mbedtls) is enabled for ALL WiFi variants (RP2350 and RP2040) — see
   the IS_WEB block in CMakeLists.txt. The handshake working set (~20 KB at
   IN_CONTENT_LEN=8192) comes from this MMBasic heap, not static RAM (static
   footprint ~140 B with AES tables in ROM). RP2350 uses a 16 KB record buffer
   and has PSRAM as a heap fallback; RP2040 uses 8 KB and has no PSRAM, so the
   transient must fit the 88 KB heap below.
   PICOMITEWEB_TLS itself is set via target_compile_definitions in CMakeLists.txt
   so it's visible to every TU (including lwIP's altcp_tls_mbedtls.c which doesn't
   include configuration.h). Defining it here too would produce a redefine
   warning because -D and #define without a body resolve to different bodies. */
   /* -4 KB (2026-09-29): with Route B's code the link put the C heap 800 bytes
      past the end of RAM; -4 KB more for the 64 more global slots
      (MAXGLOBALVARS 576), 1056 bytes past it. */
   /* +44 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +16 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~5.3 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~6.1 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (312 * 1024)
#define MAX_PROG_SIZE (208 * 1024) // (see RB_STREAM_SLOTS)
   /* +16 KB (2026-09-26): the interrupt-pending counter (S1c) took this variant
      636 bytes over 1456 KB; it had been down to 188 bytes.  Peter chose the
      offset alone, so the A: drive is 16 KB smaller.  Moving the offset moves
      the option sector, so the first boot after the upgrade does a full clean. */
   /* +48 KB (2026-09-29): Route B (P1-P6) went 37.4 KB over. */
   /* +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 6.0 KB over. */
#define FLASH_TARGET_OFFSET (1872 * 1024)
#else
#define MagicKey 0x060A6882
#define MAXSUBFUN 256
#define MAXGLOBALVARS 240 // Configurable split
#define MAXLOCALVARS 192 // (not RC2's 240: this variant's RAM is 1.4 KB short of it)
#define MAXVARS (MAXGLOBALVARS + MAXLOCALVARS)
   /* +20 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (108 * 1024)
#define MAX_PROG_SIZE (88 * 1024) // (pinned: it was the heap size, and moving it moves the flash layout and A:)
   /* +16 KB (2026-09-29): 8.0 KB over (on development already, before P6). */
   /* +16 KB (2026-10-10, Peter): ZMODEM (misc/ZModem.c, 5.4 KB) went 3.9 KB over 1312 KB. */
   /* +96 KB (2026-11-02): WEB native-C build ends at 0x1015C744
      (1393.82 KiB); reserve 1424 KiB, leaving 30,908 bytes of margin. */
#define FLASH_TARGET_OFFSET (1440 * 1024)
#endif
#endif /* !PICOMITEHDMIWEB && !PICOMITEPICOCALC && !PICOMITEWEBUSB */

#include "lwipopts_examples_common.h"

#endif /* PICOMITEWEB */

/* ============================================================================
 * Platform-specific configuration - PICOMITE
 * ============================================================================ */
#ifdef PICOMITE

#define MIN_CPU 48000

#ifdef rp2350
#define MAXGLOBALVARS 576 // Configurable split (the total as before 192 locals: see the VGA block)
#define MAXLOCALVARS 192
#define MAXVARS (MAXGLOBALVARS + MAXLOCALVARS)
   /* RP2350 CPU speed limits (23 November 2026): measured on a PC3 (its core at a fixed 1.3 V) with the flash
      written in direct mode at its own clock (FileIO.c) and its read timing worked out from clk_sys (PicoMite.c's
      flash_m0_timing): A: writes, the flash and a PSRAM test good at every 12 MHz step from 378 to 456 MHz; at 468
      the CPU failed (a branch to a bad address in an interrupt) with the flash slowed to a crawl. So 444 MHz, a step
      below 456, for the builds without a display, PSRAM or not.
      504 MHz on every RP2350 build from 5 December 2026 (Peter): a Pico Computer 2 with its DVDD at 1.6 V from
      its own regulator runs 640x480 at 504 MHz. 472 MHz from 14 December 2026 (Peter): at 504 a PC3 v3.4 (its
      core from a 1.6 V regulator) faulted in a loadable program with its code in SRAM (the Dragon emulator), and
      ran it at 472 without a fault; 640x480 at 472 MHz takes 315 MHz's 75 Hz timing, with HSTX or the VGA PIO at
      clk_sys / 3 (graphics/Screens.h). Options saved above a build's limit come back at it (PicoMite.c's boot).
      The HDMI and VGA builds take 496 MHz since 22 December 2026, for a 60 Hz picture. A board
      on the RP2350's own regulator gets 1.60 V above 320 MHz (PicoMite.c); whether a chip runs at a given speed
      is for the user to find. */
#define MAX_CPU 472000
#define MAXSUBFUN 512

#if defined(PICOMITEWEBUSB) && defined(USBWIFI)
   /* PicoMite USB RP2350 with the WiFi on a USB Wi-Fi adapter (18 December 2026, Peter: "I would like the wifi
      functionality added to the PICOUSBRP2350 build. That will then cover users who want an LCD rather than hdmi"):
      the build below (USBKEYBOARD) with WEBUSBRP2350's shape (PICOMITE and PICOMITEWEB, and the option struct's), the
      network of net/USBWiFi.c and none of the CYW43's. It runs on a plain Pico 2, without PSRAM: its program, the Route
      B flash stream and the PSRAM reserve are the PicoMite USB RP2350's. Its own MagicKey, as the options have the
      network's now: they, and A:, start again on the first boot after the update, the flash offset having moved too. */
#define MagicKey 0x6B1E2E95
   /* +32 KB on the PicoMite USB RP2350's 1232: the network, 34 KB, from 1219.7 KB used to 1253.7 KB. -20 KB of heap on
      its 356: its RAM (12.4 KB, net/USBWiFi.c's 7.3 of it) and the C heap's 8 KB more (0x2800, every WiFi build's, for
      received data and the network's state), leaving 2.6 KB of RAM margin for the stack (3.0 KB before).
      1280 KB from 19 December 2026 (Peter: "Restore them, 1280 KB"): DRAW3D, TURTLE and TILEMAP(), which it had before
      the WiFi and the WiFi builds leave out (AllCommands.h), are 23.3 KB more; MM.SUPPLY is back too. */
   /* Fork: + TinyCC and the native C runtime (see the measured margins in docs/PicoMite-V8-RC9-build-and-flash.md) */
#define FLASH_TARGET_OFFSET (1600 * 1024)
#define HEAP_MEMORY_SIZE (336 * 1024)
#define MAX_PROG_SIZE (208 * 1024) // (see RB_STREAM_SLOTS)
#elif defined(PICOMITEWEBUSB)
   /* WebMite USB RP2350 (7 December 2026, docs/Loader_More_Builds_Review.md): the PicoMite USB RP2350 with WebMite's
      WiFi, lwIP and TLS and the loadable programs, as the PC3 is with HDMI. Peter: the PC3's 256 KB program, and so
      its 2.5 MB PSRAM reserve and no Route B flash stream (below). MIN_CPU as the WebMite's. The flash offset and the
      heap from the first build: 1666.9 KB used, so 1680 KB (13.2 KB spare); a 292 KB heap left 872 bytes of RAM for
      the stack, so 288 KB (about 4.9 KB). */
#undef MIN_CPU
#define MIN_CPU 126000
#define MagicKey 0x5EB1A35D
   /* +16 KB (2026-12-18, Peter: "move the flash offset for all affected"): the TFTP client (WEB TFTP GET and PUT,
      net/MMtftpclient.c) went 1956 bytes over 1680 KB; 196 bytes had been left. A: starts 16 KB higher, so the
      upgrade finds it unformatted. */
   /* -16 KB (2026-12-19, Peter: "review the flash offset for all web builds and reduce it where possible by 16K"): the
      TLS change (a0e79be: only the curves TLS servers use) gave back about 18 KB, so 1680 KB, with 16.0 KB left. Options and
      A: start again on the first boot after the update. */
   /* Fork: + TinyCC and the native C runtime (see the measured margins in docs/PicoMite-V8-RC9-build-and-flash.md) */
#define FLASH_TARGET_OFFSET (1984 * 1024)
#define HEAP_MEMORY_SIZE (288 * 1024)
#define MAX_PROG_SIZE (256 * 1024)
#elif defined(USBKEYBOARD)
#define MagicKey 0x3F43F5D6
   /* +48 KB (2026-09-29): Route B (P1-P5) went 30.7 KB over. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>).
      +48 KB (2026-11-02): the full PICOUSBRP2350 link ends at 0x1016E478
      (1465.12 KiB), leaving 39816 bytes before the option sector. */
#define FLASH_TARGET_OFFSET (1520 * 1024)
   /* Was 304 KB. Reduced by 4 KB to make headroom for the BSS growth
      from the cursor module (~650 bytes for user_cursor.pixels +
      state) and the click/cursor ownership tracking. Heap and BSS
      share the same SRAM block; growing BSS past the boundary
      silently corrupts heap-adjacent statics (see memory note
      "heap-bss-overlap-on-rp2350"). */
   /* -4 KB (2026-09-07): the newlib C heap is the gap between __end__ (top of
      BSS) and __StackLimit, and TinyUSB 0.21 + CFG_TUH_TASK_QUEUE_SZ 64 pushed
      __end__ up until that gap fell well under 4096 bytes - below which
      dlmalloc can never grow the arena (it page-rounds every sbrk after the
      first, and the SDK's _sbrk is strict).  It also left the arena's top
      reaching into the region core0's 8 KB stack overflows into during a
      recursive FM directory copy, corrupting malloc and surfacing as a SILENT
      panic("Out of memory") - a bare "FAULT PC=..." with CFSR=0 and
      HFSR=80000000 (DEBUGEVT = the BKPT in _exit).  Heap moves only in 4 KB
      steps, so this is one full step.  See [[project_newlib_heap_page_cliff]]
      and [[project_core0_stack_overflow_fm]]. */
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +20 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~2.9 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~3.6 KB of RAM margin left for the stack. */
   /* -8 KB (2026-11-02): with 360 KB, __end__=0x2007FB88 and the
      2048-byte .heap extends 904 bytes beyond main RAM (0x20080000).
      352 KB leaves 9336 bytes from __end__ to the RAM boundary,
      including enough space for newlib malloc's 4 KB allocation step. */
#define HEAP_MEMORY_SIZE (352 * 1024)
#define MAX_PROG_SIZE (208 * 1024) // (see RB_STREAM_SLOTS)
#elif defined(PICOMITEPICOCALC)
   /* PicoMitePicoCalc (3 December 2026, docs/PicoCalc_Build_Review.md): WEBRP2350's WiFi with the PicoMite
      RP2350's display stack, on an RP2350B board of 16 MB with PSRAM (the Pimoroni Pico Plus 2 W or the Waveshare
      RP2350B-Plus-W). Peter: the PC3's program (256 KB) and PSRAM reserve (2.5 MB), and so no Route B flash
      stream (below). MIN_CPU as the WebMite's. The flash offset and the heap are first guesses, to be set from
      the build's margins. */
#undef MIN_CPU
#define MIN_CPU 126000
#undef MAX_CPU
#define MAX_CPU 472000 // (see the PICOMITE block above)
#define MagicKey 0x51CA1C30
/* Fork: provisional flash budget for TCC/ELF; measure before release. */
#define FLASH_TARGET_OFFSET (2016 * 1024)
#define HEAP_MEMORY_SIZE (300 * 1024)
#define MAX_PROG_SIZE (256 * 1024)
#elif defined(PICOMITEBT)
   /* PICOMITEBT replaces USB CDC console with BLE Nordic UART Service over
      CYW43439. The CYW43 + btstack stack can't reliably keep up at very
      low CPU speeds during heavy bidirectional traffic (AutoSave, large
      pastes); enforce 200 MHz as the practical floor and cap at 396 MHz
      which is well within RP2350-A overclocking headroom. Bump MagicKey
      whenever default Option layout or CPU bounds change so cached
      options from older firmware get rewritten on next boot via
      ResetOptions(). */
#undef MIN_CPU
#define MIN_CPU 200000
#undef MAX_CPU
#define MAX_CPU 472000 // (see the PICOMITE block above)
#define MagicKey 0xEA885E8C
   /* +32 KB (2026-09-29): Route B (P1-P5) went 17.9 KB over. */
   /* +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 2.6 KB over. */
   /* +320 KiB (2026-11-02): TinyCC/native C/ELF grows the image to
      0x101B1754 (1733.83 KiB). 1776 KiB leaves 43180 bytes of margin. */
#define FLASH_TARGET_OFFSET (1792 * 1024)
   /* +40 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +20 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~4.1 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~4.9 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (336 * 1024)
#define MAX_PROG_SIZE (208 * 1024) // (see RB_STREAM_SLOTS)
#elif defined(PICOMITEBTH)
   /* PICOMITEBTH = PicoMite + USB CDC console + BLE HID host. Same CYW43
      + btstack memory pressure as PICOMITEBT, so mirror its CPU floor and
      flash/heap split. Distinct MagicKey ensures cached options from
      PICOMITEBT (or any earlier firmware) get rewritten on first boot. */
#undef MIN_CPU
#define MIN_CPU 200000
#undef MAX_CPU
#define MAX_CPU 472000 // (see the PICOMITE block above)
#define MagicKey 0x8D8086E7
   /* +32 KB (2026-09-29): Route B (P1-P5) went 15.7 KB over. */
   /* +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 0.8 KB over.
      +16 KB (2026-10-09): Bluetooth Classic keyboards (BTClassicKeyboard.c and
      btstack's hid_host.c) went 6.7 KB over.
      +16 KB (2026-10-10): the Bluetooth serial device on COM7 (BTSerial.c and
      btstack's rfcomm.c and sdp_client_rfcomm.c) is 12.8 KB on PicoMiteHDMIBTH;
      about 1.7 KB was spare.
      +16 KB (2026-10-13): main went 0.9 KB over after RC1; BLUETOOTH CONNECT
      SPEAKER | SERIAL | KEYBOARD adds 0.4 KB. */
   /* +320 KiB (2026-11-02): C/ELF runtime and TinyCC grow this image to
      0x101C5C30 (1815.05 KiB). 1856 KiB leaves 41936 bytes of headroom. */
#define FLASH_TARGET_OFFSET (1872 * 1024)
   /* +56 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +20 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~3.9 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~4.6 KB of RAM margin left for the stack. */
   /* -12 KB (2026-10-06, bt-audio): dual-mode btstack for Bluetooth speaker
      output (two HCI connections with 1 KB ACL buffers, A2DP/AVDTP/SDP, the
      SBC encoder) added 12.8 KB of BSS; ~4.0 KB of RAM margin left for the stack. */
   /* -4 KB (2026-10-09, Peter): Bluetooth Classic keyboards - a third HCI
      connection (2.3 KB), the HID descriptor buffer and the HID host took
      the margin to 1.1 KB. MAX_PROG_SIZE is pinned, so nothing in flash moves. */
   /* -4 KB (2026-10-26, Peter): the STEPPER changes of 25 Oct (69faf14..37c5d1c) took the RAM margin
      to -8 bytes; ~4 KB of RAM margin left for the stack. MAX_PROG_SIZE is pinned. */
#define HEAP_MEMORY_SIZE (316 * 1024)
#define MAX_PROG_SIZE (208 * 1024) // (see RB_STREAM_SLOTS)
#else
   /* +32 KB (2026-09-29): Route B (P1-P5) went 20.4 KB over. */
   /* +16 KB (2026-10-04): Route B's items 5, 7 and 8 and VAL, CHOICE, MM.INFO and
      BLIT went 5.0 KB over. */
   /* +272 KB (2026-10-30): TinyCC (RUN "file.c", TCC, C CSUBs, <picomite/...>,
      ~250 KB of flash); the firmware ends at 1401.4 KB. */
   /* +16 KB (2026-10-30): the C API to FRAMEBUFFER and BLIT went 1.4 KB over;
      the firmware ends at 1425.4 KB. */
#define FLASH_TARGET_OFFSET (1488 * 1024)
   /* See note above PICOUSBRP2350 HEAP_MEMORY_SIZE. */
   /* +44 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +16 KB (2026-10-02): the SUB/FUNCTION table's RAM (funtbl) given to the heap by the name index; ~6.0 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~7.0 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (364 * 1024)
#define MAX_PROG_SIZE (208 * 1024) // (see RB_STREAM_SLOTS)
#define MagicKey 0x196CA0F9
#endif

#else                     // RP2040
#define MAXGLOBALVARS 256 // Configurable split
#define MAXLOCALVARS 240 // RC2's (Peter, 2026-09-29): 2880 bytes of RAM (48 x 56-byte entries + g_hashlist)
#define MAXVARS (MAXGLOBALVARS + MAXLOCALVARS)
#define MAX_CPU 420000
#define MAXSUBFUN 256

#ifdef USBKEYBOARD
#define MagicKey 0xFEBB6748
   /* -16 KB (2026-09-16): compiling misc/FileIO.c at -Os freed ~4.5 KB, so
      912 KB fits again and the 16 KB goes back to the A: drive. */
   /* +16 KB (2026-09-17): the hex-stripping reader for LIBRARY LOAD (FileIO.c)
      costs ~1.4 KB and this variant had only 0.4 KB spare. Flash moves in 16 KB
      steps, so one step. */
   /* +16 KB (2026-09-25): symbols and their bindings (core/Symbols.c, S5/S6)
      went 2.9 KB over 928 KB. */
   /* +16 KB (2026-10-10, Peter): ZMODEM (misc/ZModem.c, 5.4 KB) went 3.2 KB over 944 KB. */
   /* +96 KB (2026-11-02): native C/ELF services bring the RP2040 PICOUSB
      flash image to 0x10101474 (1029.1 KB). Move the program/storage boundary
      to 1056 KB, leaving 27532 bytes for further firmware growth.
      This intentionally relocates options, LIBRARY and the A: filesystem. */
   /* +16 KB (2026-12-23, fork RC9): 7.9 KB left; the firmware ends at 1064.1 KB. */
#define FLASH_TARGET_OFFSET (1088 * 1024)
   /* -4 KB (2026-09-07): the newlib C heap is the gap between __end__ (top of
      BSS) and __StackLimit, and TinyUSB 0.21 + CFG_TUH_TASK_QUEUE_SZ 64 pushed
      __end__ up until that gap fell well under 4096 bytes - below which
      dlmalloc can never grow the arena (it page-rounds every sbrk after the
      first, and the SDK's _sbrk is strict).  It also left the arena's top
      reaching into the region core0's 8 KB stack overflows into during a
      recursive FM directory copy, corrupting malloc and surfacing as a SILENT
      panic("Out of memory") - a bare "FAULT PC=..." with CFSR=0 and
      HFSR=80000000 (DEBUGEVT = the BKPT in _exit).  Heap moves only in 4 KB
      steps, so this is one full step.  See [[project_newlib_heap_page_cliff]]
      and [[project_core0_stack_overflow_fm]]. */
   /* +24 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~3.9 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (152 * 1024)
#else
#ifdef PICOMITEMIN
   /* +16 KB (2026-09-26): the DO loop fast path (DoFastCompile in Commands.c)
      took this variant 712 bytes over 688 KB.  The program size drops 4 KB to
      pay for it (MAX_PROG_SIZE below): the program area and the three flash
      slots are each one program size, so the A: drive still starts at the
      same address and keeps its size.  The option sector moves, though, so
      the first boot after the upgrade does a full clean. */
   /* +16 KB more (2026-09-29, Peter "A"): P6 took it 1208 bytes over 704 KB.
      The same trade again: 4 KB less program size (MAX_PROG_SIZE 112 KB), so
      the A: drive starts where RC2's did, 1188 KB, and keeps its size. */
   /* +96 KiB (2026-11-02): native C/ELF services put the PICOMIN firmware
      end at 0x100C3A28 (782.54 KiB; GCC 13.3.1, Pico SDK 2.3.1).
      Reserve 816 KiB, leaving 34264 bytes before the flash storage.
      The new layout intentionally invalidates existing options, LIBRARY
      and A: contents; BASIC program capacity and heap are unchanged. */
#define FLASH_TARGET_OFFSET (832 * 1024)
#define MagicKey 0xAA12BB71
   /* +24 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~6.0 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (156 * 1024)
#else
   /* +8 KB (2026-09-26): removing the trace cache left 13 KB of RAM spare.
      The program area here is a fixed 120 KB (MAX_PROG_SIZE below), so the
      heap grows without moving anything in flash; about 5 KB stays spare. */
   /* +20 KB (2026-10-01): the variable table's records moved into the heap (compact-vars); ~4 KB of RAM margin left for the stack. */
   /* +4 KB (2026-10-02, Peter): libgcc's complex arithmetic left RAM; ~7.0 KB of RAM margin left for the stack. */
#define HEAP_MEMORY_SIZE (152 * 1024)
   /* +16 KB (2026-10-09, Peter): littlefs 2.5.1 -> 2.11.3 costs ~1.4 KB on the
      M0+ and took this variant 580 bytes over 912 KB.  The offset moves, so the
      first boot of beta 8 does a full clean (A: drive and options). */
   /* -16 KB (2026-09-26): back to 912 KB.  Removing the trace cache left 34 KB
      of flash spare, so the step taken on 2026-09-22 (below) returns to the
      A: drive with about 18 KB still spare.  Moving the offset again means
      the first boot after the upgrade does a full clean. */
   /* +16 KB (2026-09-22): this variant was down to 28 bytes, so anything
      at all broke it - the littlefs bound checks and the cold-start settle
      wait together needed 56.  Living on tens of bytes means every change
      turns into a hunt for a few, and the hunt costs more than the flash.
      Flash moves only in 16 KB steps, so this is one step, and it comes out
      of the A: drive.  Moving the offset relocates the option sector too, so
      the magic key check fails on the first boot after the upgrade and the
      board does a full clean - existing A: drives and options do not
      survive.  See [[project_flash_target_offset_alignment]]. */
   /* +96 KB (2026-11-02): the resident/native C API increased the RP2040
      PICO image to 997.1 KB (GCC 13.3.1, Pico SDK 2.3.1). Reserve 1024 KB
      for the firmware, leaving 26.9 KB before the flash storage boundary.
      This deliberately relocates options, LIBRARY and A:; old contents are
      not compatible with this flash layout. */
#define FLASH_TARGET_OFFSET (1040 * 1024)
#define MagicKey 0x956BD03E
#endif
#endif
#endif

#endif /* PICOMITE */

/* ============================================================================
 * Type definitions - Float types
 * ============================================================================ */
#define MMFLOAT double
#define FLOAT3D float
#define sqrt3d sqrtf
#define round3d roundf
#define fabs3d fabsf

/* ============================================================================
 * Memory configuration
 * ============================================================================ */
#if defined(PICOMITEMIN)
#define MAX_PROG_SIZE (108 * 1024) // 4 KB less for each 16 KB step of FLASH_TARGET_OFFSET above (A: keeps RC2's start)
#elif defined(PICOMITE) && !defined(rp2350)
#define MAX_PROG_SIZE (120 * 1024) // Maximum program size in bytes (adjust as needed     )
#elif !defined(MAX_PROG_SIZE)
#define MAX_PROG_SIZE HEAP_MEMORY_SIZE // (unless the variant sets its own above)
#endif
/* Measurement knob (CMake -DHEAPKB=n, docs/PC3_All_In_Build_Design_Review.md):
   the SRAM heap as n KB, to time a build with the PC3 design's smaller SRAM
   heap.  Only for the variants that set their own MAX_PROG_SIZE above (every
   RP2350 one does): there MAX_PROG_SIZE is a literal, so the flash layout and
   the A: drive stay put.  Not for a release. */
#ifdef HEAPKB
#undef HEAP_MEMORY_SIZE
#define HEAP_MEMORY_SIZE (HEAPKB * 1024)
#endif
#define SAVEDVARS_FLASH_SIZE 16384
#define FLASH_ERASE_SIZE 4096
#define MAXFLASHSLOTS 3
#define MAXRAMSLOTS 5
#ifdef rp2350
/* Image slots as seen by FLASH LOAD IMAGE, BLIT FLASH, TILEMAP and MM.INFO(FLASH ADDRESS):
   1..MAXFLASHSLOTS are the flash slots, the next MAXRAMSLOTS are the RAM slots 1..5 in
   PSRAM.  See ImageSlotAddress() in FileIO.c. */
#define MAXIMAGESLOTS (MAXFLASHSLOTS + MAXRAMSLOTS)
/* LIBRARY LOAD file$, RAM puts the library in the last RAM slot (image slot
   MAXIMAGESLOTS) and shadows the flash library until END or the next RUN.  The
   slot's last eight bytes hold this magic and the file's hash, so a repeat
   load of the same file skips the tokenising.  The magic changes with the
   image's format ("RLI2": the library's names are symbols). */
#define RAMLIB_MAGIC 0x32494C52u
#else
#define MAXIMAGESLOTS MAXFLASHSLOTS
#endif
#define MAXVARHASH MAXLOCALVARS // (unused: the local region is a stack since P6 F2)

/* ============================================================================
 * Static memory allocations
 * ============================================================================ */
#define MAXFORLOOPS 20      // Each entry uses 17 bytes
#define MAXDOLOOPS 20       // Each entry uses 12 bytes
#define MAXGOSUB 50         // Each entry uses 4 bytes
#define MAX_MULTILINE_IF 20 // Each entry uses 8 bytes
#define MAXTEMPSTRINGS 64   // Each entry takes up 4 bytes

/* ============================================================================
 * Operating characteristics - Strings and variables
 * ============================================================================ */
#define MAXVARLEN 32   // Maximum length of a variable name
#define MAXSTRLEN 255  // Maximum length of a string
#define STRINGSIZE 256 // Must be 1 more than MAXSTRLEN

   /* ============================================================================
    * Operating characteristics - Structures
    * Enable structures on platforms with sufficient memory (currently RP2350)
    * ============================================================================ */

#ifdef STRUCTENABLED
#define MAX_STRUCT_TYPES 32     // Maximum number of structure type definitions
#define MAX_STRUCT_MEMBERS 16   // Maximum members per structure
#define MAX_STRUCT_NEST_DEPTH 8 // Maximum nesting depth for nested structures
#endif

/* ============================================================================
 * Operating characteristics - Files and I/O
 * ============================================================================ */
#define MAXOPENFILES 10 // Maximum number of open files
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
#define MAXCOMPORTS 7 // Maximum number of COM ports (COM1-2 = UART, COM3-6 = USB CDC host where there is one, COM7 = Bluetooth serial device)
#elif defined(USBKEYBOARD)
#define MAXCOMPORTS 6 // Maximum number of COM ports (COM1-2 = UART, COM3-6 = USB CDC host)
#else
#define MAXCOMPORTS 2 // Maximum number of COM ports
#endif

#ifdef rp2350
#define MAXDIM 5 // Maximum number of dimensions to an array
#define PSRAMCSPIN PSRAMpin
   extern uint8_t PSRAMpin;
#else
#define MAXDIM 6 // Maximum number of dimensions to an array
#endif

/* Console buffer sizes */
#ifdef PICOMITEWEB
#define CONSOLE_RX_BUF_SIZE TCP_MSS
#else
#ifdef rp2350
#define CONSOLE_RX_BUF_SIZE 1024
#else
#define CONSOLE_RX_BUF_SIZE 256
#endif
#endif
#define CONSOLE_TX_BUF_SIZE 256

/* OPTION SYMBOLS ON|OFF typed at the command prompt: a testing switch (not
   saved) that stores the programs saved from then on with or without symbols,
   for A/B comparisons (Bas/bench stdset.py, symab.py, rtlist.py, rbstamp.py).
   Left out of a release, where OPTION SYMBOLS OFF is only the line at the top
   of a program that runs it without the symbol bindings (Symbols.c). */
// #define SYMBOLS_TEST_SWITCH

/* ============================================================================
 * Operating characteristics - Limits and maximums
 * ============================================================================ */
#define MAXERRMSG 64     // Max error msg size (MM.ErrMsg$ is truncated to this)

/* The clock in UTC (core/Zone.c, docs/Time_UTC_Plan.md 4.12). Every build has the core: OPTION TIMEZONE, the time
   and date relative to it, EPOCH(UTC) and DATETIME$(UTC). What uses much RAM or flash is behind a switch, set here
   build by build, so that a build can be tuned afterwards (Peter, 10 December 2026: "put any large ram or flash
   users behind a gate so we can tune retrospectively"):
     CLOCK_DST        OPTION TIMEZONE's daylight saving rule. On in every build (Peter, 10 December 2026: "switch
                      it on in every build"): it costs about 1 KB of flash (984 bytes on a PicoMitePC3, 1,096 on a
                      PicoMiteRP2040) and no RAM, and fits them all. A rule given to a build without it is an error.
     CLOCK_GPS_SET    A GPS sets the clock by itself, once a zone is given (core/Clock.c, ClockGPS). On in every
                      build.
   CLOCK_RTC_ALIGN and CLOCK_BOOT_NTP come with their code (the plan's steps 4 and 5). */
#define CLOCK_DST 1
#define CLOCK_GPS_SET 1
#define MAXSOUNDS 4      // Maximum simultaneous sounds
#define MAXKEYLEN 64     // Maximum key length
#define MAXPID 8         // Maximum PIDs
#define MAX_ARG_COUNT 75 // Max arguments to PRINT, INPUT, WRITE, ON, DIM, ERASE, DATA, READ
// Max arguments to a CSUB. Each slot costs about 40 bytes of CallCFunction's
// stack frame - arg[] + typ[] + i64[] + ff[], plus two argv[] entries in each
// of its two getcsargs - and that frame lives on the core0 stack, so the RP2040
// keeps the historical 10. Raising it is ABI-safe: AAPCS is caller-cleanup, so
// an existing blob compiled for fewer arguments simply ignores the extra stack
// words. Past ~16 the 256-byte program line runs out before the slots do.
#ifdef rp2350
#define MAX_CSUB_ARGS 16
#else
#define MAX_CSUB_ARGS 10
#endif
#define MAXCFUNCTION 20            // Maximum C functions
#define MAX3D 32                   // Maximum 3D objects.  struct3d[] is a pointer per slot, so an
                                   // unused one costs 4 bytes and nothing else - the mesh itself is
                                   // GetMemory'd when the object is created.  8 -> 12 for the Elite
                                   // port's station + 10-ship bubble, then 12 -> 32 when that bubble
                                   // grew to the 6502 Second Processor version's eighteen ships.
#define MAXCAM 3                   // Maximum cameras
#define MAX_3D_POLYGON_VERTICES 20 // Maximum vertices in a polygon
#define MAXBLITBUF 64              // Maximum blit buffers
#define MAXRESTORE 8               // Maximum restore points
#define MAXCOLLISIONS 4            // Maximum collision checks
#define MAXLAYER 4                 // Maximum layers
#define MAXCONTROLS 201            // Maximum GUI controls
#define MAXDEFINES 16              // Maximum defines

/* ============================================================================
 * Operating characteristics - Number formatting
 * ============================================================================ */
#define STR_AUTO_PRECISION 999  // Auto precision for numbers
#define STR_FLOAT_PRECISION 998 // Float precision indicator
#define STR_SIG_DIGITS 9        // Significant digits when converting MMFLOAT to string
#define STR_FLOAT_DIGITS 6      // Float digits when converting MMFLOAT to string

/* ============================================================================
 * Operating characteristics - Hardware
 * ============================================================================ */
#define NBRSETTICKS 4 // Number of SETTICK interrupts available

#ifdef rp2350
#define PIOMAX 3
#define NBRPINS 62
#define PSRAMbase 0x11000000
#define PSRAMblock (PSRAMbase + PSRAMsize + 0x60000)
/* The five RAM slots, and nothing more.  This was a fixed 0x1C0000 (1792 KB),
   which is 128 KB MORE than the 2 MB reserve leaves above PSRAMblock once the
   384 KB context-save area at its base is accounted for (2048 - 384 = 1664).
   Its one user is the memset behind RAM ERASE ALL, so that command ran off the
   end of the part - and the QMI window is 16 MB against an 8 MB chip, so the
   overrun aliased back to PSRAMbase and cleared the bottom of the heap.  Sized
   from the slots themselves it cannot drift again: five slots of MAX_PROG_SIZE
   is 1500 KB at the largest heap any variant has. */
#define PSRAMblocksize (MAXRAMSLOTS * MAX_PROG_SIZE)
/* Route B's compiled program (core/Stream.c) takes what the reserve has left
   above the RAM slots: 944 KB with HDMIWEB's 144 KB slots, and never less than
   RB_STREAM_SLOTS program sizes (a static assertion in FileIO.c; MAX_PROG_SIZE
   is 208 KB on the variants with a bigger heap for that).  It is nobody's
   slot, so a program that fills every RAM slot still runs compiled; RAM ERASE
   ALL (PSRAMblocksize) does not reach it. */
#define PSRAMstream (PSRAMblock + PSRAMblocksize)
/* The reserve off the top of the PSRAM: the context-save area, the RAM slots
   and the stream.  2 MB everywhere; 2.5 MB on the PC3 (Peter, 2026-10-11),
   whose 256 KB program needs 384 KB + 8 x 256 KB = 2432 KB of it.  Used by
   PicoMite.c (PSRAMsize), FileIO.c (the assertions) and psram.c (the clear). */
#if defined(PICOMITEPC3) || defined(PICOMITEPICOCALC) || (defined(PICOMITEWEBUSB) && !defined(USBWIFI))
#define PSRAM_RESERVE (2560 * 1024)
#else
#define PSRAM_RESERVE (2 * 1024 * 1024)
#endif
#define PSRAMstreamsize (PSRAM_RESERVE - 0x60000 - PSRAMblocksize)
/* The largest part used in full.  The heap's page map (PSRAMHEAPMAX, Memory.h)
   covers this less PSRAM_RESERVE and no more, so a bigger part (16 MB) is used
   as 8 MB and the rest left unused: psram_init() caps the measured size. */
#define PSRAM_PART_MAX (8 * 1024 * 1024)

#else
#ifndef PICOMITEWEB
#define PIOMAX 2
#define NBRPINS 44
#else
#define PIOMAX 2
#define NBRPINS 40
#endif
#endif

/* ============================================================================
 * Operating characteristics - Display and console
 * ============================================================================ */
#define MAXPROMPTLEN 49         // Max length of a prompt including terminating null
#define SCREENWIDTH 80          // Default screen width
#define SCREENHEIGHT 24         // Default screen height (can be changed with OPTION)
#define CONSOLE_BAUDRATE 115200 // Serial console baud rate

/* ============================================================================
 * Operating characteristics - Miscellaneous
 * ============================================================================ */
#define BREAK_KEY 3 // Default value (CTRL-C) for the break key
#define FNV_prime 16777619
#define FNV_offset_basis 2166136261
#define DISKCHECKRATE 500 // Check for SD card removal every 500ms
#if defined(PICOMITEPC3) || defined(PICOMITEPICOCALC) || (defined(PICOMITEWEBUSB) && !defined(USBWIFI)) || defined(HEAPKB)
   /* PC3: the program-text buffer (EDIT, LOAD, AUTOSAVE, LIBRARY LOAD and SAVE,
      the X/Y/ZMODEM program transfers) is 512 KB from PSRAM, room for a 256 KB
      program's source: GetTempMemory's SRAM search fails on it and falls
      through to GetPSMemory.  With the PSRAM not answering at boot the board
      is down to its SRAM heap and the old rule applies.  The HEAPKB timing
      builds take this rule too: with a small SRAM heap a program bigger than
      the heap could not be loaded otherwise (Elite failed to LOAD on the first
      HDMIWEB/HEAPKB=108 run). */
#define EDIT_BUFFER_SIZE (PSRAMsize ? (512u * 1024u) : (heap_memory_size - 3072 - 3 * HRes))
#else
#define EDIT_BUFFER_SIZE (heap_memory_size - 3072 - 3 * HRes)
#endif
   /* Subtracted from EDIT_BUFFER_SIZE when the editor is opening a FILE rather
      than the program in memory (see edit() in Editor.c).  The editor takes its
      buffer as ONE contiguous bottom-up GetTempMemory block, so any other heap
      page in use makes it fail with "Not enough System Heap memory".  b3 moved
      fm_panel_t.type_head off cmd_fm's stack, which was overflowing into the C
      heap, and onto the MMBasic heap - 1 KB per panel, 2 KB across cmd_fm's
      panels[2] - so EDIT launched from FM has that much less to work with than
      EDIT from the command line, and without this reserve it fails while the
      command line works.  The bytes cannot come from BSS instead: on the RP2350
      the stack grows down and BSS up into the same block, so moving the buffer
      there only relocates the pressure. */
#define FM_HEAP_RESERVE 2048

#ifdef rp2350
#define FreqDefault 200000
#define FAST_TIMER_PIN 2
#else
#define FreqDefault 200000
#endif

/* ============================================================================
 * Operating characteristics - Display configuration
 * ============================================================================ */
#define CONFIG_TITLE 0
#define CONFIG_LOWER 1
#define CONFIG_UPPER 2

#define silly_low 2000
#define silly_high -1

/* ============================================================================
 * Pin capability flags (bit flags)
 * ============================================================================ */
#define UNUSED (1 << 0)
#define ANALOG_IN (1 << 1)
#define DIGITAL_IN (1 << 2)
#define DIGITAL_OUT (1 << 3)
#define UART1TX (1 << 4)
#define UART1RX (1 << 5)
#define UART0TX (1 << 6)
#define UART0RX (1 << 7)
#define I2C0SDA (1 << 8)
#define I2C0SCL (1 << 9)
#define I2C1SDA (1 << 10)
#define I2C1SCL (1 << 11)
#define SPI0RX (1 << 12)
#define SPI0TX (1 << 13)
#define SPI0SCK (1 << 14)
#define SPI1RX (1 << 15)
#define SPI1TX (1 << 16)
#define SPI1SCK (1 << 17)
#define PWM0A (1 << 18)
#define PWM0B (1 << 19)
#define PWM1A (1 << 20)
#define PWM1B (1 << 21)
#define PWM2A (1 << 22)
#define PWM2B (1 << 23)
#define PWM3A (1 << 24)
#define PWM3B (1 << 25)
#define PWM4A (1 << 26)
#define PWM4B (1 << 27)
#define PWM5A (1 << 28)
#define PWM5B (1 << 29)
#define PWM6A (1 << 30)
#define PWM6B 2147483648ULL
#define PWM7A 4294967296ULL
#define PWM7B 8589934592ULL

#ifdef rp2350
#define PWM8A 17179869184ULL
#define PWM8B 34359738368ULL
#define PWM9A 68719476736ULL
#define PWM9B 137438953472ULL
#define PWM10A 274877906944ULL
#define PWM10B 549755813888ULL
#define PWM11A 1099511627776ULL
#define PWM11B 2199023255552ULL
#define FAST_TIMER 4398046511104ULL
#endif

/* ============================================================================
 * Hardware configuration macros
 * ============================================================================ */
#define HEARTBEATpin Option.heartbeatpin
#define PATH_MAX 1024

/* ============================================================================
 * QVGA PIO and state machine configuration
 * ============================================================================ */
#ifdef PM_PIO_HDMI
/* Contiguous eight-pin groups, but clock and RGB order differ by board. */
#ifdef PM_PIO_HDMI_Z0
#ifndef USBKEYBOARD
#error "PiZero PIO HDMI requires the native USB host keyboard build"
#endif
#ifdef rp2350
#define PM_PIO_HDMI_PIN_BASE 32
#define PM_PIO_HDMI_DATA_GPIO 32
#define PM_PIO_HDMI_CLOCK_GPIO 38
#else
#define PM_PIO_HDMI_PIN_BASE 22
#define PM_PIO_HDMI_DATA_GPIO 22
#define PM_PIO_HDMI_CLOCK_GPIO 28
#endif
#define PM_PIO_HDMI_RED_FIRST 1
#define PM_PIO_HDMI_INVERT_DATA 0
#else
#define PM_PIO_HDMI_PIN_BASE 6
#define PM_PIO_HDMI_CLOCK_GPIO 6
#define PM_PIO_HDMI_DATA_GPIO 8
#define PM_PIO_HDMI_RED_FIRST 0
#define PM_PIO_HDMI_INVERT_DATA 1
#endif
#define PM_PIO_HDMI_PIN_COUNT 8
#ifdef rp2350
/* PIO0 is entirely video; I2S uses PIO2 only when enabled. */
#define PM_PIO_HDMI_I2S_PIO 2
/* RP2350: 4..11 and 12 remain BASIC PIO/shared DMA/ADC. */
#define PM_PIO_HDMI_DMA_G_DATA 3
#define PM_PIO_HDMI_DMA_G_CTRL 2
#define PM_PIO_HDMI_DMA_R_DATA 14
#define PM_PIO_HDMI_DMA_R_CTRL 13
#else
/* RP2040: retain both ADC channels and both PIO TX/RX pairs.
   MEMORY SHARE and the unused third TX channel cannot be allocated. */
#define PM_PIO_HDMI_I2S_PIO 1
#define PM_PIO_HDMI_DMA_G_DATA 6
#define PM_PIO_HDMI_DMA_G_CTRL 3
#define PM_PIO_HDMI_DMA_R_DATA 11
#define PM_PIO_HDMI_DMA_R_CTRL 10
#define PM_PIO_HDMI_NO_MEMORY_SHARE 1
#endif
/* kHz, shared by boot, OPTION RESOLUTION/CPUSPEED and MM.INFO. */
#ifdef rp2350
#define PM_PIO_HDMI_VALID_SPEED(khz) ((khz) == 252000 || (khz) == 378000 || (khz) == 504000)
#define PM_PIO_HDMI_DEFAULT_SPEED 252000
#else
#define PM_PIO_HDMI_VALID_SPEED(khz) ((khz) == 252000 || (khz) == 378000)
#define PM_PIO_HDMI_DEFAULT_SPEED 252000
#endif
#endif
#define QVGA_PIO_NUM 0

#ifdef rp2350
#define QVGA_PIO (QVGA_PIO_NUM == 0 ? pio0 : (QVGA_PIO_NUM == 1 ? pio1 : pio2))
#define ScreenBuffer FRAMEBUFFER
#else
#define QVGA_PIO (QVGA_PIO_NUM == 0 ? pio0 : pio1)
#endif

#define QVGA_SM 0     // QVGA state machine
#define QVGA_I2S_SM 1 // I2S state machine when running VGA

/* ============================================================================
 * Compiler optimization attributes
 * ============================================================================ */
#define MIPS16 __attribute__((optimize("-Os")))
#define MIPS32 __attribute__((optimize("-O2")))
#define MIPS64 __attribute__((optimize("-O3")))

/* ============================================================================
 * DMA channel assignments
 * ============================================================================ */
#define QVGA_DMA_CB 0  // DMA control block of base layer
#define QVGA_DMA_PIO 1 // DMA copy data to PIO (raises IRQ0 on quiet)
#ifdef rp2350
/* Not 2: on the HDMI wireless builds (HDMIWEB, HDMIBTH, PC3) the scanout holds 0 and 1, so the radio's driver
   claims 2 and 3 (dma_claim_unused_channel), and ADC RUN would share the radio's transmit channel */
#define ADC_DMA 12
#else
#define ADC_DMA 2
#endif
#define PIO_TX_DMA 4
#define PIO_TX_DMA2 5
#ifndef PM_PIO_HDMI_NO_MEMORY_SHARE
#define PIO_TX_DMA3 6
#endif
#define ADC_DMA2 7
#define PIO_RX_DMA 8
#define PIO_RX_DMA2 9
#ifndef PM_PIO_HDMI_NO_MEMORY_SHARE
#define SHARE_DMA_DATA 10
#define SHARE_DMA_CTRL 11
#endif
#ifdef rp2350
/* OPTION SDCARD SDIO: the SD card in 4-bit SD mode on PIO1 (misc/SDIO.c, docs/SDIO_4bit_Design_Review.md), about
   7.2 KB of flash and 0.9 KB of RAM. In every RP2350 build but the PicoMitePicoCalc, whose SD card is fixed and
   so has no use for it. The two DMA channels are fixed, like the others above, and claimed at boot. */
/* Fork: nor in the PIO HDMI builds, whose scanout has DMA channels 13 and 14 (PM_PIO_HDMI_DMA_R_*). */
/* Nor in the Murmulator RGB222 VGA builds: their card has D0 on GP4 and D3 on GP5, where the driver needs D0 to D3 on
   consecutive pins, and its 0.9 KB of RAM is not there (M2P2VGA was 844 bytes over). */
#if !defined(PICOMITEPICOCALC) && !defined(PM_PIO_HDMI) && !defined(MURMULATOR_RP2350_VGA222)
#define SDIOCARD 1
#define SDIO_DMA_DATA 13
#define SDIO_DMA_CRC 14
#define SDIO_SELECTED (Option.SDIO) /* the saved option, where the driver is there to act on it */
// #define SDIO_DEBUG 1 /* builds in OPTION SDCARD SDIO TEST, a development aid described in misc/SDIO.c (about 1.5 KB) */
#endif
#endif
#ifndef SDIO_SELECTED
#define SDIO_SELECTED 0
#endif

/* ============================================================================
 * Timing and frequency configuration
 * ============================================================================ */
#define LOCALKEYSCANRATE 10
#define ADC_CLK_SPEED (Option.CPU_Speed * 500)

/* ============================================================================
 * Flash memory layout
 * ============================================================================ */
#define PROGSTART (FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + \
                   ((MAXFLASHSLOTS) * MAX_PROG_SIZE))
#ifdef rp2350
/* Route B's compiled program, on a board without PSRAM (core/Stream.c): a
   hidden area of RB_STREAM_SLOTS program sizes straight after the program's.
   A compiled program takes 1.4-2.9 times its program's size (Exile, the
   anchor, PETSCII Robots, Elite, 29 September), so three sizes compile every
   program the slots can hold.  After the program, not before it, because the
   flash slots are found from PROGSTART (FileIO.c).  The A: drive starts above
   it. */
#define RB_STREAM_SLOTS 3
#define RB_STREAM_FLASH (FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + \
                         ((MAXFLASHSLOTS + 1) * MAX_PROG_SIZE))
/* The PC3 has PSRAM by definition, so it keeps no flash stream: the area is
   empty and the system flash ends at the program (a board whose PSRAM does
   not answer runs its programs as text - RBSlotSize() is 0). */
#if defined(PICOMITEPC3) || defined(PICOMITEPICOCALC) || (defined(PICOMITEWEBUSB) && !defined(USBWIFI)) // (USBWIFI: PICOUSBRP2350's, which may have no PSRAM)
#define RB_STREAM_FLASH_SLOTS 0
#else
#define RB_STREAM_FLASH_SLOTS RB_STREAM_SLOTS
#endif
#if (defined(PICOMITEWEB) && !defined(PICOMITEHDMIWEB) && !defined(PICOMITEPICOCALC)) || \
    defined(PICOMITEBT) || defined(PICOMITEBTH) || \
    (defined(PICOMITEHDMIBTH) && !defined(PICOMITEPC3))
/* WEBRP2350, PICOBTRP2350, PICOBTHRP2350 and HDMIBTH use the remaining
   space below the fixed 3 MiB system limit. WEB and PICOBTH: 364 KiB;
   PICOBT: 444 KiB; HDMIBTH: 508 KiB at FLASH_TARGET_OFFSET=1824 KiB.
   The PSRAM stream uses PSRAMstreamsize and is unchanged.
   Keep the layout assertion effective if the system-area start moves. */
#define RB_STREAM_FLASH_SIZE \
    ((RB_STREAM_FLASH < FIXED_MAP_SYSTEM_TOP) ? (FIXED_MAP_SYSTEM_TOP - RB_STREAM_FLASH) : (RB_STREAM_SLOTS * MAX_PROG_SIZE))
#else
#define RB_STREAM_FLASH_SIZE (RB_STREAM_FLASH_SLOTS * MAX_PROG_SIZE)
#endif
#define TOP_OF_SYSTEM_FLASH (RB_STREAM_FLASH + RB_STREAM_FLASH_SIZE)
/* The fixed flash map of a 16 MB flash, the same on every RP2350 build so that
   the A: drive survives a change of build or an options reset (SetFlashMap in
   FileIO.c): the firmware and the areas above below 3 MB, a 1 MB MOD buffer,
   and the A: drive from 4 MB to the end of the flash. */
#define FIXED_MAP_FLASH_SIZE (16 * 1024 * 1024)
#define FIXED_MAP_SYSTEM_TOP (3072 * 1024)
#define FIXED_MAP_MODBUFF_SIZE (1024 * 1024)
#define FIXED_MAP_FLASH_STORE (FIXED_MAP_SYSTEM_TOP + FIXED_MAP_MODBUFF_SIZE)
#else
#define TOP_OF_SYSTEM_FLASH (FLASH_TARGET_OFFSET + FLASH_ERASE_SIZE + SAVEDVARS_FLASH_SIZE + \
                             ((MAXFLASHSLOTS + 1) * MAX_PROG_SIZE))
#endif

/* ============================================================================
 * Utility macros
 * ============================================================================ */
#define RoundUpK4(a) (((a) + (4096 - 1)) & (~(4096 - 1))) // Round up to nearest page size
#define use_hash

#ifndef likely
#define likely(x) __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#endif

/* ============================================================================
 * Platform detection macros
 * ============================================================================ */
#define LOWRAM (!defined(rp2350) && (defined(PICOMITEVGA) || defined(PICOMITEWEB)))
#define PICOMITERP2350 (defined(PICOMITE) && defined(rp2350))
#define WEBRP2350 (defined(rp2350) && defined(PICOMITEWEB))
#define BTRP2350 (defined(rp2350) && defined(PICOMITEBT))
/* PicoCalc support as a whole: the southbridge keyboard driver, the battery
 * and BIOS-version readers, the two backlight channels, TestPicoCalc() and the
 * OPTION ... PICOCALC configuration. Excluded from the cut-down MIN build,
 * which has no room for a platform it is never flashed onto - and excluding it
 * here is only half the job, so every site that names PICOCALC, CONFIG_PICOCALC
 * or "PicoCalc" outside this gate (the OPTION parser, OPTION LIST, the platform
 * listing) carries the same #if. */
#define PICOCALC ((defined(PICOMITE) || defined(PICOMITEWEB)) && !defined(USBKEYBOARD) && !defined(PICOMITEMIN))
/* KEYDOWN() served from the PicoCalc's own keyboard: CheckPicoCalcKeyboard()
 * keeps a held-key table and drains several FIFO events per poll instead of
 * one. Confined to the four variants a PicoCalc is actually built as - PICO,
 * WEB, PICORP2350, WEBRP2350 - so it stays out of the BT builds, whose keyboard
 * is BLE rather than the southbridge. Where this is false but PICOCALC is true
 * the driver behaves exactly as it did before: one event per poll, no held-key
 * tracking. */
#define PICOCALC_KEYDOWN (PICOCALC && !defined(PICOMITEBT) && !defined(PICOMITEBTH))
/* BLIT MEMORY332 (the RGB332 count+value RLE blitter) is only meaningful where
 * there is an RGB332 display: the RP2350 SPI-display PicoMite builds (PICO /
 * PICOUSB / PICOBT / PICOBTH RP2350, via the NEXTGEN buffered RGB332 panels)
 * and the HDMI builds (the R640x480x8 RGB332 mode). It does NOT apply to any
 * RP2040 build, to the VGA builds, or to WEBRP2350, so the command, its decoder
 * and its dispatch are compiled out on those. NEXTGEN itself is only defined
 * when PICOMITERP2350, which is exactly the non-VGA half of this gate. */
#define BLITMEMORY332 (PICOMITERP2350 || (defined(PICOMITEVGA) && defined(HDMI)))
   /* ============================================================================
    * Type definitions - MM operations enum
    * ============================================================================ */
   typedef enum
   {
      MMHRES,
      MMVRES,
      MMVER,
      MMI2C,
      MMFONTHEIGHT,
      MMFONTWIDTH,
#ifndef USBKEYBOARD
      MMPS2,
#else
   MMUSB,
#endif
      MMHPOS,
      MMVPOS,
      MMONEWIRE,
      MMERRNO,
      MMERRMSG,
      MMWATCHDOG,
      MMDEVICE,
      MMCMDLINE,
#ifdef PICOMITEWEB
      MMMESSAGE,
      MMADDRESS,
      MMTOPIC,
#endif
      MMFLAG,
      MMDISPLAY,
      MMWIDTH,
      MMHEIGHT,
      MMPERSISTENT,
      MMCODE,
#if !defined(PICOMITEWEB) || defined(USBWIFI) // (USBWIFI: the Pico 2's own GP29, as in core/Functions.c)
      MMSUPPLY,
#endif
      MMERRLINE, // appended (not inserted) so the ~() codes of the entries above stay stable
      MMEND
   } Operation;

   /* ============================================================================
    * External variables
    * ============================================================================ */
   extern const char *overlaid_functions[];

#ifdef __cplusplus
}
#endif

#endif /* __CONFIGURATION_H */

/*  @endcond */