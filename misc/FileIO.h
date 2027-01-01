/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

FileIO.h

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

#ifndef __FILEIO_H
#define __FILEIO_H

#ifdef __cplusplus
extern "C"
{
#endif

/* ============================================================================
 * Includes
 * ============================================================================ */
#include "ff.h"

#ifdef rp2350
#include "upng.h"
#endif

#if defined(USBKEYBOARD) && defined(rp2350)
#define HAS_USB_MSC 1
#else
#define HAS_USB_MSC 0
#endif

/* ============================================================================
 * Constants - Flash storage regions
 * ============================================================================ */
#define SAVED_OPTIONS_FLASH 5
#define LIBRARY_FLASH 6
#define SAVED_VARS_FLASH 7
#define PROGRAM_FLASH 8
#define RoundUptoPage(a) ((((uint64_t)a) + (uint64_t)(255)) & (uint64_t)(~(255))) // round up to the nearest page

        /* ============================================================================
         * Constants - File types
         * ============================================================================ */
        typedef enum
        {
                NONEFILE,
                FLASHFILE,
                FATFSFILE,
                USBFILE
        } filetype_t;

        /* ============================================================================
         * Type definitions - File table union
         * ============================================================================ */
        typedef union uFileTable
        {
                unsigned int com;
                FIL *fptr;
                lfs_file_t *lfsptr;
        } u_file;

        /* ============================================================================
         * Type definitions - Options structure
         * ============================================================================ */
        typedef struct
        {
                int width;
                int height;
                int bitsPerPixel;
                int linesProcessed;
                bool success;
                char errorMsg[256];
        } BMP_Result;
        struct option_s
        {
                /* Basic settings */
                int Magic;
                char Autorun;
                char Tab;
                char Invert;
                char Listcase; // 8 bytes

                /* Memory configuration */
                unsigned int PROG_FLASH_SIZE;
                unsigned int HEAP_SIZE;

                /* Display dimensions */
#ifndef PICOMITEVGA
                char Height;
                char Width;
#else
        short d2;
#endif

                /* Display configuration */
                unsigned char DISPLAY_TYPE;
                char DISPLAY_ORIENTATION; // 12-20 bytes

                /* Security and communication */
                int PIN;
                int Baudrate;
                int8_t ColourCode;
                unsigned char MOUSE_CLOCK;
                unsigned char MOUSE_DATA;
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
                uint8_t audio_bluetooth; // OPTION AUDIO BLUETOOTH (the spare byte)
#else
                char spare;
#endif
                int CPU_Speed;
                unsigned int Telnet; // Also stores size of program flash (start of LIBRARY code)

                /* Color settings */
                int DefaultFC, DefaultBC; // Default colors
                short version;            // 40 bytes

                /* Keyboard configuration */
                unsigned char KEYBOARD_CLOCK;
                unsigned char KEYBOARD_DATA;
                unsigned char continuation;
                unsigned char LOCAL_KEYBOARD;
                unsigned char KeyboardBrightness;
                uint8_t special; // used for special board configurations

                /* Font and RTC */
                unsigned char DefaultFont;
                unsigned char KeyboardConfig;
                unsigned char RTC_Clock;
                unsigned char RTC_Data; // 60 bytes

                /* Platform-specific configuration */
#if PICOMITERP2350
                unsigned char LCD_CLK;
                unsigned char LCD_MOSI;
                unsigned char LCD_MISO;
                char dummy; // 64 bytes
#endif

#if defined(PICOMITE) && !defined(rp2350)
                char dummy[4]; // 64 bytes
#endif

#ifdef PICOMITEWEB
                uint16_t TCP_PORT;
                uint16_t ServerResponceTime;
#endif

#ifdef PICOMITEVGA
                int16_t X_TILE;
                int16_t Y_TILE;
#endif

                /* SPI LCD pins */
                unsigned char LCD_CD;
                unsigned char LCD_CS;
                unsigned char LCD_Reset;

                /* Touch screen configuration */
                unsigned char TOUCH_CS;
                unsigned char TOUCH_IRQ;
                char TOUCH_SWAPXY;
                unsigned char repeat;
                char disabletftp; // 72 bytes

                /* Touch calibration */
#ifndef PICOMITEVGA
                int TOUCH_XZERO;
                int TOUCH_YZERO;
                float TOUCH_XSCALE;
                float TOUCH_YSCALE; // 88 bytes
#else
        short Height;
        short Width;
        char dummy[12];
#endif

                /* GUI or HDMI configuration.
                   Layout rules (the saved-flash struct must stay
                   byte-compatible with prior firmwares for each variant):
                   * Touch-screen builds (GUICONTROLS, !PICOMITEVGA): this
                     4-byte slot holds MaxCtrls + spare3[3]. Unchanged.
                   * Legacy HDMI/VGA builds (PICOMITEVGA, !GUICONTROLS):
                     this slot holds the HDMI lane mapping. Unchanged.
                   * New mouse-GUI VGA/HDMI builds (both flags): we keep
                     the HDMI lane mapping in this slot for binary
                     compatibility, and stash MaxCtrls in the first byte
                     of extensions[] further down. */
#if defined(GUICONTROLS) && !defined(PICOMITEVGA)
                //                uint8_t MaxCtrls;
                unsigned char spare3[4];
#else
        uint8_t HDMIclock;
        uint8_t HDMId0;
        uint8_t HDMId1;
        uint8_t HDMId2;
#endif

                /* Flash and SD card */
                unsigned int FlashSize; // 96 bytes
                unsigned char SD_CS;
                unsigned char SYSTEM_MOSI;
                unsigned char SYSTEM_MISO;
                unsigned char SYSTEM_CLK;

                /* Display backlight and console */
                unsigned char DISPLAY_BL;
                unsigned char DISPLAY_CONSOLE;
                unsigned char TOUCH_Click;
                char LCD_RD; // Used for RD pin for SSD1963, 104 bytes

                /* Audio configuration */
                unsigned char AUDIO_L;
                unsigned char AUDIO_R;
                unsigned char AUDIO_SLICE;
                unsigned char SDspeed;
                unsigned char pinsx[3]; // General use storage for CFunctions

                /* Touch and display */
                unsigned char TOUCH_CAP;
                unsigned char SSD_DATA;
                unsigned char THRESHOLD_CAP;
                unsigned char audio_i2s_data;
                unsigned char audio_i2s_bclk;
                char LCDVOP;
                char I2Coffset;
                unsigned char NoHeartbeat;
                char Refresh;

                /* System I2C and RTC */
                unsigned char SYSTEM_I2C_SDA;
                unsigned char SYSTEM_I2C_SCL;
                unsigned char RTC;
                char PWM; // 124 bytes

                /* Interrupt pins */
                unsigned char INT1pin;
                unsigned char INT2pin;
                unsigned char INT3pin;
                unsigned char INT4pin;

                /* SD card pins */
                unsigned char SD_CLK_PIN;
                unsigned char SD_MOSI_PIN;
                unsigned char SD_MISO_PIN;

                /* Serial console */
                unsigned char SerialConsole; // 132 bytes
                unsigned char SerialTX;
                unsigned char SerialRX;

                /* Keyboard lock status */
                unsigned char numlock;
                unsigned char capslock; // 136 bytes

                /* Library flash size */
                unsigned int LIBRARY_FLASH_SIZE; // 140 bytes

                /* Audio pins */
                unsigned char AUDIO_CLK_PIN;
                unsigned char AUDIO_MOSI_PIN;
                unsigned char SYSTEM_I2C_SLOW;
                unsigned char AUDIO_CS_PIN; // 144 bytes

                /* Network configuration (PICOMITEWEB) */
#ifdef PICOMITEWEB
                uint16_t UDP_PORT;
                uint16_t UDPServerResponceTime;
                char hostname[28];
                char ipaddress[16];
                char mask[16];
                char gateway[16];
#else
        float mousespeed;
        unsigned char x[76]; // 229 bytes
#endif

                /* Miscellaneous pins and settings */
                unsigned short GPSBaudx;
                unsigned char GPSRX;
                unsigned char GPSTX;
                unsigned char heartbeatpin;
                unsigned char PSRAM_CS_PIN;
                unsigned char BGR;
                unsigned char NoScroll;
                unsigned char CombinedCS;
                unsigned char USBKeyboard;
                unsigned char VGA_HSYNC;
                unsigned char VGA_BLUE; // 236 bytes

                /* Additional audio pins */
                unsigned char AUDIO_MISO_PIN;
                unsigned char AUDIO_DCS_PIN;
                unsigned char AUDIO_DREQ_PIN;
                unsigned char AUDIO_RESET_PIN;

                /* SSD display pins */
                unsigned char SSD_DC;
                unsigned char SSD_WR;
                unsigned char SSD_RD;
                signed char SSD_RESET; // 244 bytes

                /* Display and reset settings */
                unsigned char BackLightLevel;
                unsigned char NoReset;
                unsigned char AllPins;
                unsigned char modbuff; // 248 bytes

                /* Keyboard repeat settings */
                short RepeatStart;
                short RepeatRate;
                int modbuffsize; // 256 bytes

                /* Function keys and network credentials */
                unsigned char F1key[MAXKEYLEN];
                unsigned char F5key[MAXKEYLEN];
                unsigned char F6key[MAXKEYLEN];
                unsigned char F7key[MAXKEYLEN];
                unsigned char F8key[MAXKEYLEN];
                unsigned char F9key[MAXKEYLEN];
                unsigned char SSID[MAXKEYLEN];
                unsigned char PASSWORD[MAXKEYLEN]; // 768 bytes

                /* Platform identification and extensions */
                unsigned char platform[32];
                uint8_t BACKLIGHT_KBD;           // *EB*
                uint8_t BACKLIGHT_LCD;           // *EB*
                uint16_t D4;                     // *EB*
                unsigned int GPSBaud;            // *EB*
                unsigned char pins[8];           // General use storage for CFunctions
                unsigned char wifi_country_code; //
                                                 // #if defined(GUICONTROLS) && defined(PICOMITEVGA)
                /* On mouse-GUI VGA/HDMI builds MaxCtrls rides at the
                   front of extensions[] because the offset-88 slot is
                   kept for the HDMI lane mapping (see above). Total
                   region size stays 79 bytes so the surrounding flash
                   layout (and the 7-XMODEM-block size) is unchanged. */
                uint8_t MaxCtrls;
                uint8_t Resolution;
                uint8_t VRes_reserved;
                bool Multi;
                uint8_t Compile; // OPTION COMPILE (RP2350): 0 OFF, 1 ON, 2 SHADOW; from extensions[] (V7)
#ifdef PICOMITEHDMIWEB
                /* HDMIWEB defines BOTH PICOMITEWEB and PICOMITEVGA, which were
                   previously mutually exclusive. Two slots near the top of the
                   struct that used to overlay each other now coexist, costing
                   +4 bytes: TCP_PORT/ServerResponceTime (PICOMITEWEB) and
                   X_TILE/Y_TILE (PICOMITEVGA). HDMIWEB also needs mousespeed
                   (+4, USB mouse + GUICONTROLS — the plain WebMite stores it in
                   the network-overlay region HDMIWEB uses for real WiFi config).
                   Both costs are reclaimed from the extensions[] spare pool:
                   mousespeed(4) + extensions[67] = 71, i.e. 4 fewer than the
                   normal extensions[75], so the whole struct stays exactly 896
                   bytes (== 7 XMODEM blocks). */
                float mousespeed;
#ifdef PICOMITEPC3
                /* OPTION RADIO (PC3 only), one byte from the extensions[] pool: 0 is
                   BOTH, bit 0 (RADIO_WIFI_OFF) leaves the WiFi down, bit 1
                   (RADIO_BT_OFF) leaves the Bluetooth host out, so every saved
                   option set from before reads as BOTH and the MagicKey stands. */
                uint8_t Radio;
                unsigned char extensions[49]; // (54 before DST and ClockFlags, 55 before SDIO, 56 before TimeZone, 57 before PrintScreenFormat, 58 before Radio)
#else
                unsigned char extensions[50]; // (55 before DST and ClockFlags, 56 before SDIO, 57 before TimeZone, 58 before PrintScreenFormat, 63 before Compile, 62 before CYW43_ON..CYW43_CLK)
#endif
#elif defined(PICOMITEPICOCALC)
                /* The PicoMitePicoCalc defines both PICOMITE and PICOMITEWEB, so two slots at 60 that overlay each
                   other elsewhere coexist: LCD_CLK..dummy (PICOMITERP2350) and TCP_PORT/ServerResponceTime
                   (PICOMITEWEB), 4 bytes more, taken back from extensions[] so the struct stays 896 bytes. */
                /* OPTION RADIO WEB | NONE, in the PC3's encoding (0 WEB, RADIO_WIFI_OFF | RADIO_BT_OFF NONE): NONE
                   is set at boot when no radio answers (PicoCalcRadioMissing). One byte from extensions[]. */
                uint8_t Radio;
        unsigned char extensions[53]; // (58 before DST and ClockFlags, 59 before SDIO, 60 before TimeZone)
#elif defined(PICOMITEWEBUSB)
                /* The WebMite USB RP2350 defines PICOMITE and PICOMITEWEB, so the two slots at 60 coexist as on the
                   PicoMitePicoCalc (4 bytes), and it has a USB mouse, so mousespeed, which the plain WebMite keeps in
                   the network overlay, is here as on HDMIWEB (4 bytes): both taken from extensions[] so the struct
                   stays 896 bytes. */
                float mousespeed;
        unsigned char extensions[50]; // (55 before DST and ClockFlags)
#else
        unsigned char extensions[58]; // 896 bytes == 7 XMODEM blocks (63 before DST and ClockFlags, 64 before SDIO, 65 before TimeZone, 66 before PrintScreenFormat, 71 before Compile, 70 before CYW43_ON..CYW43_CLK)
#endif
                /* The clock in UTC (core/Zone.c, docs/Time_UTC_Plan.md; Peter, 10 December 2026): OPTION TIMEZONE's
                   daylight saving rule, its two halves 16 bits each as Zone.c packs them (all 0: no rule), and the
                   clock's saved flags. Taken from the end of extensions[] in each arm above, so nothing that already
                   exists moves, and every option set saved before reads no rule and no flag. DST is at offset 880,
                   4-aligned (asserted below): OPTION DISK SAVE reads it as one word. */
                uint8_t DST[4];
                uint8_t ClockFlags;
#define CLOCK_ZONE_GIVEN 1 /* OPTION TIMEZONE has been given since the options were last reset (ZoneGiven) */
#define CLOCK_CHIP_UTC 2   /* the clock chip holds UTC */
#define TAB_TEN 4          /* (not the clock's) OPTION TAB 10, and Tab is 8: see TabStop */
                /* OPTION SDCARD SDIO (RP2350): 1 = the SD card is in 4-bit SD mode on PIO1, and then SD_CLK_PIN is
                   CLK, SD_MOSI_PIN is CMD, SD_MISO_PIN is D0 and SD_CS is D3 - the same wires as in SPI mode. Taken
                   from the end of extensions[] in each arm above, so nothing that already exists moves, and every
                   option set saved before reads 0 (SPI). */
                uint8_t SDIO;
                /* OPTION TIMEZONE (the WEB builds; Peter, 3 December 2026): hours from UTC as quarters, 6:2 fixed
                   point (Nepal's 5.75 is 23), TIMEZONE_OFF for none. In every build's options, taken from the end
                   of extensions[] in each arm above, so nothing that already exists moves, and every option set
                   saved before reads 0 (UTC), the default: as RC1 and RC2 keep it. (For some hours of 8 December
                   2026 the default was OFF and the zone was kept with its top bit flipped; Peter put it back the
                   same day, a board with no RTC and no zone having started in 2024 and failed every certificate:
                   OptionTimeZone below.) The PicoMitePicoCalc and the WebMiteRP2350USB set their clock by NTP at
                   boot in it (BootNTP), the loader's clock_ntp in every WEB build, and WEB NTP with no offset. */
                int8_t TimeZone;
#define TIMEZONE_OFF (-128)
                /* OPTION PRINTSCREEN FORMAT (RP2350): 1 = Print Screen and Ctrl-\ save a PNG, anything else
                   a BMP. Taken from the end of extensions[] in each arm above, so nothing that already
                   exists moves, and every option set saved before reads as BMP (extensions[] is zeroed). */
                uint8_t PrintScreenFormat;
                /* OPTION CYW43 PINS (RP2350 wireless builds): the radio's WL_ON,
                   WL_D, WL_CS and WL_CLK as pin numbers, all 0 for the board's own
                   (GP23, GP24, GP25, GP29). Taken from the end of extensions[] in
                   both arms above, so nothing that already exists moves; the bytes
                   are in every build, as spare ones where the option isn't. */
                uint8_t CYW43_ON;
                uint8_t CYW43_D;
                uint8_t CYW43_CS;
                uint8_t CYW43_CLK;
                /* Hash of the source file the library was last loaded from, so
                   LIBRARY LOAD can tell "already have this one" from "about to
                   replace somebody else's library".  Zero means not recorded - a
                   library put there by LIBRARY SAVE, or by a firmware predating
                   this field - and is treated as unknown, so it asks first.

                   Placed LAST in the 896 byte region and paid for by shrinking
                   extensions[] by the same 4 bytes, for two reasons.  Nothing
                   that already exists moves, which matters because CFunctions
                   reach into Option by offset and because bt_tlv after it holds
                   bonded keys.  And ending at 896 puts it at offset 892, which
                   is 4-aligned - worth having in a packed struct, where the
                   compiler would otherwise have to take it apart byte by byte. */
                uint32_t LIBRARY_HASH;
                // #else
                //                 unsigned char extensions[79];    // 896 bytes == 7 XMODEM blocks
                // #endif

#if defined(PICOMITEBT) || defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
                /* BLE bond storage. Two virtual flash banks of 1 KB each
                   backing the btstack TLV — keeps the LTK alive across
                   reboots by riding along with SaveOptions(). Living
                   inside Option means MMBasic's flash layout treats it
                   as part of the protected 4 KB options sector and
                   won't ever overwrite it. PICOMITEBTH / HDMIBTH store
                   bonded-keyboard LTKs in the same field. */
                unsigned char bt_tlv[2048];
#endif

                /* NOTE: To enable older CFunctions to run, any new options MUST be added at the end of the list */
        } __attribute__((packed));

        /* The options live in one flash sector and are shipped over XMODEM as
           exactly 7 blocks, so the size is not free to drift; and LIBRARY_HASH
           is only 4-aligned because it sits at the very end.  Both are worth
           asserting rather than believing - a new field added in the middle
           breaks them silently. */
#if !defined(PICOMITEBT) && !defined(PICOMITEBTH) && !defined(PICOMITEHDMIBTH)
        _Static_assert(sizeof(struct option_s) == 896, "struct option_s must stay 896 bytes");
#else
_Static_assert(sizeof(struct option_s) == 896 + 2048, "struct option_s must stay 896 bytes plus bt_tlv");
#endif
        _Static_assert(offsetof(struct option_s, LIBRARY_HASH) == 892, "LIBRARY_HASH must be the last 4 bytes of the 896");
        _Static_assert(offsetof(struct option_s, DST) == 880, "DST must stay at 880 (4-aligned), with ClockFlags after it");

        /* ============================================================================
         * WiFi regulatory domain (PICOMITEWEB) — index stored in Option.wifi_country_code
         * ============================================================================ */
        enum wifi_country_e
        {
                WIFI_COUNTRY_WORLDWIDE = 0,
                WIFI_COUNTRY_AUSTRALIA,
                WIFI_COUNTRY_AUSTRIA,
                WIFI_COUNTRY_BELGIUM,
                WIFI_COUNTRY_BRAZIL,
                WIFI_COUNTRY_CANADA,
                WIFI_COUNTRY_CHILE,
                WIFI_COUNTRY_CHINA,
                WIFI_COUNTRY_COLOMBIA,
                WIFI_COUNTRY_CZECH_REPUBLIC,
                WIFI_COUNTRY_DENMARK,
                WIFI_COUNTRY_ESTONIA,
                WIFI_COUNTRY_FINLAND,
                WIFI_COUNTRY_FRANCE,
                WIFI_COUNTRY_GERMANY,
                WIFI_COUNTRY_GREECE,
                WIFI_COUNTRY_HONG_KONG,
                WIFI_COUNTRY_HUNGARY,
                WIFI_COUNTRY_ICELAND,
                WIFI_COUNTRY_INDIA,
                WIFI_COUNTRY_ISRAEL,
                WIFI_COUNTRY_ITALY,
                WIFI_COUNTRY_JAPAN,
                WIFI_COUNTRY_KENYA,
                WIFI_COUNTRY_LATVIA,
                WIFI_COUNTRY_LIECHTENSTEIN,
                WIFI_COUNTRY_LITHUANIA,
                WIFI_COUNTRY_LUXEMBOURG,
                WIFI_COUNTRY_MALAYSIA,
                WIFI_COUNTRY_MALTA,
                WIFI_COUNTRY_MEXICO,
                WIFI_COUNTRY_NETHERLANDS,
                WIFI_COUNTRY_NEW_ZEALAND,
                WIFI_COUNTRY_NIGERIA,
                WIFI_COUNTRY_NORWAY,
                WIFI_COUNTRY_PERU,
                WIFI_COUNTRY_PHILIPPINES,
                WIFI_COUNTRY_POLAND,
                WIFI_COUNTRY_PORTUGAL,
                WIFI_COUNTRY_SINGAPORE,
                WIFI_COUNTRY_SLOVAKIA,
                WIFI_COUNTRY_SLOVENIA,
                WIFI_COUNTRY_SOUTH_AFRICA,
                WIFI_COUNTRY_SOUTH_KOREA,
                WIFI_COUNTRY_SPAIN,
                WIFI_COUNTRY_SWEDEN,
                WIFI_COUNTRY_SWITZERLAND,
                WIFI_COUNTRY_TAIWAN,
                WIFI_COUNTRY_THAILAND,
                WIFI_COUNTRY_TURKEY,
                WIFI_COUNTRY_UK,
                WIFI_COUNTRY_USA,
                WIFI_COUNTRY_COUNT
        };

#ifdef PICOMITEWEB
        uint32_t wifi_country_to_cyw43(unsigned char idx);
        const char *wifi_country_to_string(unsigned char idx);
        int wifi_country_from_string(const char *iso);
#endif

        /* ============================================================================
         * External variables - File tables and options
         * ============================================================================ */
        extern union uFileTable FileTable[MAXOPENFILES + 1];
        extern struct option_s Option;
        /* OPTION TIMEZONE: quarters of an hour from UTC (-48 to 56), or TIMEZONE_OFF; Option.TimeZone holds them as
           they are, so a fresh or reset record's 0 is UTC, the default, and RC1's and RC2's records read as they were
           saved. Anything else out of range reads as UTC: it can only be a zone saved by a build of 8 December 2026,
           when the top bit was flipped (such a build's "0" reads as OFF here, its OFF as 0: set it again). */
        static inline int OptionTimeZone(void)
        {
            int q = Option.TimeZone;
            return q == TIMEZONE_OFF ? TIMEZONE_OFF : (q < -48 || q > 56) ? 0 : q;
        }
        static inline void SetOptionTimeZone(int q) { Option.TimeZone = (int8_t)q; }
        extern bool SuppressOptionFlash;
        void BuildDefaultOptions(struct option_s *dst);
        extern unsigned char filesource[MAXOPENFILES + 1];
#ifdef PICOMITEWEB
        extern unsigned char WebPageFile[MAXOPENFILES + 1]; // MMtcpserver.c
#endif
        extern int FileCharPos[MAXOPENFILES + 1];

        /* ============================================================================
         * External variables - Flash and file system
         * ============================================================================ */
        extern unsigned char *CFunctionFlash, *CFunctionLibrary;
        extern const uint8_t *flash_option_contents;
        extern volatile uint32_t realflashpointer;
        extern int FlashLoad;
        extern int FatFSFileSystemSave;
        extern int FSerror;
        extern int lfs_FileFnbr;
        extern struct lfs_config pico_lfs_cfg;
        extern const uint8_t *flash_target_contents;
        extern int BMPfnbr;
        /* ============================================================================
         * External variables - Error handling
         * ============================================================================ */
        extern int OptionFileErrorAbort;

        /* ============================================================================
         * Function declarations - File operations
         * ============================================================================ */
        void MMfopen(unsigned char *fname, unsigned char *mode, int fnbr);
        void MMfclose(int fnbr);
        unsigned char MMfputc(unsigned char c, int fnbr);
        int MMfgetc(int filenbr);
        int MMfeof(int filenbr);
        void MMgetline(int filenbr, char *p);
        int ExistsFile(char *p);
        bool FileTry(bool (*fn)(void *), void *arg);
        extern bool SaveThroughTable;       // (the builds with the loader and a buffered panel)
        uint32_t RGB332GetColour(int i);    // SPI-LCD.c: a buffered panel's colour table, read
        void FileRename(char *from, char *to);
#define FileDelete(name) FileRename(name, NULL)
/* Print Screen's key code, 0x9D, and Ctrl-\ (0x1C, which any terminal can send)
   (ScreenShot, FileIO.c); not in the PicoMiteRP2040MIN, which has no room for
   it: there the tests compile to nothing.  PrtScrTake(c) is each console
   producer's test for OPTION PRINTSCREEN ON: such a key is taken, not queued,
   and the running program saves the screen (PrintScreenNow). */
#ifdef PICOMITEMIN
#define KEY_IS_PRTSCR(c) 0
#define ScreenShot() ((void)0)
#define PrtScrTake(c) 0
#else
#define KEY_IS_PRTSCR(c) ((c) == 0x9D || (c) == 0x1C)
        void ScreenShot(void);
        extern volatile bool PrintScreenOn, PrintScreenPending;
        bool PrtScrTakeKey(int c);
        void PrintScreenNow(void);
#define PrtScrTake(c) (PrintScreenOn && PrtScrTakeKey(c))
#endif
        int ExistsDir(char *p, char *q, int *filesystem);
        int FileSize(char *p);
        extern bool (*linecallback)(int *imagewidth, int *imageheight, uint32_t *linedata, int *linenumber);
        extern BMP_Result decodeBMP(bool topdown);
        void decodeBMPheader(int *width, int *height);
        bool onBMPSeek(int offset, bool origin);
        uint8_t *ImageSlotAddress(int slot);
        int LibraryImageValid(const unsigned char *lib);
        /* ============================================================================
         * Function declarations - File management
         * ============================================================================ */
        int FindFreeFileNbr(void);
        void CloseAllFiles(void);
        int ForceFileClose(int fnbr);
        void ErrorCheck(int fnbr);
        int FileEOF(int fnbr);
        /* LIBRARY LOAD "file.bas". The reader hands back the BASIC with every hex
           body removed and the binary those bodies became; the writer puts them in
           the library. Split so the hash can be checked before any flash is erased. */
        int FileLoadLibrary(unsigned char *fnames[], int nfiles, uint32_t *hashout, unsigned char **image,
                            unsigned char **binout, uint32_t *binlenout, int *nfixout, uint32_t skiphash);
        void SaveLibraryImage(unsigned char *pm, unsigned char *bin, uint32_t binlen, int nfix, unsigned char *base);
        /* ============================================================================
         * Function declarations - Character and string I/O
         * ============================================================================ */
        char FileGetChar(int fnbr);
        char FilePutChar(char c, int fnbr);
        //        void FilePutStr(int count, char *c, int fnbr);
        void FilePutData(char *c, int fnbr, int n);
#ifdef LOADER
        void FilePutRaw(char *c, int fnbr, int n); // FilePutData without LPT1:'s tabs: LptPut's
#endif
        int __not_in_flash_func(FileGetData)(int fnbr, void *buff, int count, unsigned int *read);

        /* ============================================================================
         * Function declarations - File positioning
         * ============================================================================ */
        void positionfile(int fnbr, int idx, bool noread);
        int filegetpos(int fnbr);

        /* ============================================================================
         * Function declarations - Program loading
         * ============================================================================ */
        int FileLoadProgram(unsigned char *fname, bool chain, bool crunch);
        int FileLoadCMM2Program(char *fname, bool message);

        /* ============================================================================
         * Function declarations - Options and configuration
         * ============================================================================ */
        void LoadOptions(void);
        /* Error-path variant: refresh from flash but preserve the live
           hardware reality (runtime CPU SPEED / RESOLUTION changes). */
        void ReloadOptionsKeepLive(void);
        void SaveOptions(void);
        void ResetOptions(bool startup);

/* ============================================================================
 * Function declarations - Flash operation safety wrappers
 * ============================================================================ */
#if defined(rp2350) || defined(PICOMITE) /* (PICOMITE: core 1 is kept out of the flash meanwhile, Core1Hold) */
        void safe_flash_range_erase(uint32_t flash_offs, size_t count);
        void safe_flash_range_program(uint32_t flash_offs, const uint8_t *data, size_t count);
        void safe_flash_do_cmd(const uint8_t *txbuf, uint8_t *rxbuf, size_t count);
#else
#define safe_flash_range_erase flash_range_erase
#define safe_flash_range_program flash_range_program
#define safe_flash_do_cmd flash_do_cmd
#endif
        uint32_t FlashSizeDetect(void); /* the flash chip's size: JEDEC ID, proved by address wrap-around */
        /* where the MOD buffer and the A: drive are in flash (offsets), set at boot */
        extern uint32_t ModBuffStart, ModBuffSize, FlashStoreStart;
        extern bool FixedFlashMap; /* the fixed map of a 16 MB flash on the RP2350 */
        void SetFlashMap(void);

        /* ============================================================================
         * Function declarations - Flash operations
         * ============================================================================ */
        void FlashWriteInit(int region);
        void FlashWriteBlock(void);
        void FlashWriteWord(unsigned int i);
        void FlashWriteByte(unsigned char b);
        void FlashWriteAlign(void);
        void FlashWriteAlignWord(void);
        void FlashWriteClose(void);
        void FlashSetAddress(int address);
        void ResetAllFlash(void);
        void ResetFlashStorage(int umount);

        /* ============================================================================
         * Function declarations - Saved variables
         * ============================================================================ */
        void ClearSavedVars(void);

        /* ============================================================================
         * Function declarations - Data compression
         * ============================================================================ */
        void CrunchData(unsigned char **p, int c);

        /* ============================================================================
         * Function declarations - SD card / USB drive
         * ============================================================================ */
        void CheckSDCard(void);
#if HAS_USB_MSC
        bool usb_msc_is_mounted(void);
        extern volatile BYTE USBDriveStat;
#endif

        /* ============================================================================
         * Function declarations - Interrupt control
         * ============================================================================ */
        void disable_interrupts_pico(void);
        void enable_interrupts_pico(void);
        extern volatile bool irqs_off_pico;

        /* ============================================================================
         * Function declarations - File system utilities
         * ============================================================================ */
        int drivecheck(char *p, int *waste);
        void getfullfilename(char *fname, char *q);
        bool HasExtension(const char *fname);
        void AppendDefaultExtension(char *fname, const char *ext);
        char *GetCWD(void);
        unsigned short hashversion(void);

        /* ============================================================================
         * Function declarations - Output
         * ============================================================================ */
        void MMPrintString(char *s);
        void CheckAbort(void);
        // Convert RGB888 to RGB121 with dithering
        uint8_t rgb888_to_rgb121_dither(int16_t r, int16_t g, int16_t b);

        // Convert RGB888 to RGB332 with dithering
        uint8_t rgb888_to_rgb332_dither(int16_t r, int16_t g, int16_t b);
        // Convert RGB888 to RGB222 with dithering
        uint8_t rgb888_to_rgb222_dither(int16_t r, int16_t g, int16_t b);

#ifdef __cplusplus
}
#endif

#endif /* __FILEIO_H */

/*  @endcond */