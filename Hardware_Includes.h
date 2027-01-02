/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

Hardware_Includes.h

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

/* ============================================================================
 * Project includes
 * ============================================================================ */
#include "AllCommands.h"
#include "Memory.h"

/* ============================================================================
 * Hardware SDK includes
 * ============================================================================ */
#include "hardware/watchdog.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"
#include "pico/util/datetime.h"

#ifdef PICOMITEVGA
#include "pico/multicore.h"
#endif

/* ============================================================================
 * File system includes
 * ============================================================================ */
#include "lfs.h"

/* ============================================================================
 * Configuration-dependent includes and declarations
 * ============================================================================ */
#if !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE)

/* ----------------------------------------------------------------------------
 * Touch software gestures — TOUCH(SWIPE/SWL/.../TAP/HOLD/DTAP/PINCH/EXPAND/
 * CONTRACT/ROTATE/CW/CCW/TTAP). The gesture state machine (Draw.c) and its
 * per-gesture latches cost static RAM, so they are compiled out on the most
 * memory-constrained builds: PICOMITEMIN and the RP2040 WebMite (PICOMITEWEB
 * without GUICONTROLS — the RP2350 WebMite carries GUICONTROLS and has the
 * RAM headroom). Basic TOUCH(X/Y/DOWN/UP/X2/Y2) is unaffected everywhere.
 * Gate all gesture code with #ifdef TOUCH_GESTURES.
 * -------------------------------------------------------------------------- */
#if !defined(PICOMITEMIN) && !(defined(PICOMITEWEB) && !defined(GUICONTROLS))
#define TOUCH_GESTURES
#endif

/* Standard library includes */
#include <stdio.h>
#include <stddef.h>

/* Project includes */
#include "Version.h"
#include "configuration.h"
#include "FileIO.h"
#include "ff.h"
#include "RGB121.h"

/* ============================================================================
 * Constants - Display configuration
 * ============================================================================ */
#define VCHARS 25		   // Number of lines in the DOS box (used in LIST)
#define FILENAME_LENGTH 12 // Maximum filename length

/* ============================================================================
 * Constants - Cursor timing
 * ============================================================================ */
#define CURSOR_OFF 350 // Cursor off time in ms
#define CURSOR_ON 650  // Cursor on time in ms

/* ============================================================================
 * Constants - Special characters
 * ============================================================================ */
#define TAB 0x09
#define BKSP 0x08
#define ENTER 0x0D
#define ESC 0x1B
#define DEL 0x7F

/* ============================================================================
 * Constants - Function keys
 * ============================================================================ */
#define F1 0x91
#define F2 0x92
#define F3 0x93
#define F4 0x94
#define F5 0x95
#define F6 0x96
#define F7 0x97
#define F8 0x98
#define F9 0x99
#define F10 0x9A
#define F11 0x9B
#define F12 0x9C

/* ============================================================================
 * Constants - Special control keys
 * ============================================================================ */
#define UP 0x80
#define DOWN 0x81
#define LEFT 0x82
#define RIGHT 0x83
#define UPSEL 0xA4
#define DOWNSEL 0xA1
#define LEFTSEL 0xA2
#define RIGHTSEL 0xA3
#define INSERT 0x84
#define HOME 0x86
#define END 0x87
#define PUP 0x88
#define PDOWN 0x89
#define NUM_ENT ENTER
#define SLOCK 0x8C
#define ALT 0x8B
#define SHIFT_TAB 0x9F
#define SHIFT_DEL 0xA0

/* ============================================================================
 * Constants - Display control
 * ============================================================================ */
#define DISPLAY_CLS 1
#define REVERSE_VIDEO 3
#define CLEAR_TO_EOL 4
#define CLEAR_TO_EOS 5
#define SCROLL_DOWN 6
#define DRAW_LINE 7

/* ============================================================================
 * Constants - Configuration
 * ============================================================================ */
#define CONFIG_TAB2 0b111
#define CONFIG_TAB4 0b001
#define CONFIG_TAB8 0b010

#define WPN 65 // Framebuffer page number

/* ============================================================================
 * Constants - GPIO
 * ============================================================================ */
#define GPIO_PIN_SET 1
#define GPIO_PIN_RESET 0

/* ============================================================================
 * Constants - SPI speeds
 * ============================================================================ */
#define SD_SLOW_SPI_SPEED 0
#define SD_FAST_SPI_SPEED 1
#define NONE_SPI_SPEED 4

/* ==============================================================================================================
 * RESET/RESTART CODES
 * ============================================================================================================== */
#define WATCHDOG_TIMEOUT 9998 // Reset caused by the watchdog timer
#define SCREWUP_TIMEOUT 9995  // Reset caused by the execute timer
#define SOFT_RESET 9993
#define POSSIBLE_WATCHDOG 9992
#define INVALID_CLOCKSPEED 9991
#define RESET_CLOCKSPEED 9990
#define RESET_FLASHSTORAGE 9989
#define RESET_PICOCALCINIT 9988
/* ============================================================================
 * Constants - Hardware pins
 * ============================================================================ */
#define KEYBOARDCLOCK 11
#define KEYBOARDDATA 12
#define ALARM_NUM 0
#define ALARM_IRQ TIMER_IRQ_0

/* ============================================================================
 * Constants - Random number generator
 * ============================================================================ */
#define STATE_VECTOR_LENGTH 624
#define STATE_VECTOR_M 397 // Changes to STATE_VECTOR_LENGTH require changes to this

/* ============================================================================
 * Constants - Miscellaneous
 * ============================================================================ */
#define nunaddr (0xA4 / 2)
#define NBRERRMSG 17 // Number of file error messages
#define NBRFONTS 0

/* ============================================================================
 * Macros - Utility functions
 * ============================================================================ */
#define RoundUptoInt(a) (((a) + (32 - 1)) & (~(32 - 1)))
#define CTRLKEY(a) ((a) & 0x1F)

/* Debug print macro */
#define dp(...)                          \
	{                                    \
		unsigned char s[140];            \
		sprintf((char *)s, __VA_ARGS__); \
		MMPrintString((char *)s);        \
		MMPrintString((char *)"\r\n");   \
	}

/* ============================================================================
 * Type definitions - Pin definition
 * ============================================================================ */
struct s_PinDef
{
	int pin;
	int GPno;
	char pinname[5];
	uint64_t mode;
	unsigned char ADCpin;
	unsigned char slice;
};
// Mouse report type enumeration
typedef enum
{
	MOUSE_TYPE_UNKNOWN = 0,
	MOUSE_TYPE_STANDARD_8BIT = 1, // 4 bytes: buttons, X, Y, wheel
	MOUSE_TYPE_HIGHRES_12BIT = 2, // 5 bytes: buttons, 12-bit X/Y packed, wheel
	MOUSE_TYPE_GAMING_16BIT = 3	  // 6+ bytes: buttons, 16-bit X, 16-bit Y, wheel, etc.
} mouse_report_type_t;

/* One Input field of the mouse report, captured from the report descriptor
   at enumeration. bit_offset is within the report payload, excluding any
   report-ID byte. */
typedef struct
{
	bool present;
	uint16_t bit_offset;
	uint8_t bit_size;
	bool is_signed;	   /* Logical Minimum < 0 on the declaring Input item */
	uint8_t report_id; /* report this field belongs to (0 = no IDs used) */
} mouse_field_t;

// Structure to hold mouse analysis results
typedef struct
{
	mouse_report_type_t type;
	uint8_t report_length;
	uint8_t x_bits;
	uint8_t y_bits;
	uint8_t button_count;
	bool has_wheel;
	bool has_pan;
	uint8_t wheel_byte_offset;
	bool uses_report_id; // <-- Add this
	uint8_t report_id;	 // <-- Add this
	/* General descriptor-driven layout: process_mouse_report() decodes by
	   bit extraction from these fields, so any single-pointer layout works
	   (arbitrary padding, field order, button counts, X/Y widths, report
	   IDs) — not just the three fixed types above, which are kept only as
	   a summary for print_mouse_info(). */
	bool layout_valid; /* X and Y found in one report */
	uint8_t min_len;   /* min payload bytes (excl. ID byte) to decode */
	mouse_field_t f_buttons; /* run of 1-bit buttons as one bitmap */
	mouse_field_t f_x, f_y, f_wheel, f_pan;
} mouse_info_t;

/* ============================================================================
 * Type definitions - USB multi-touch digitizer
 * ============================================================================
 * Windows Precision Touchscreen / generic multi-touch HID. Captured from
 * the report descriptor at enumeration; process_touch_report() then uses
 * these offsets to decode each input report.
 */
#define MAX_TOUCH_CONTACTS 10 /* HID spec allows more but 10 is the \
								 practical cap for consumer screens */

typedef struct
{
	bool valid; /* descriptor looked like a touch screen */
	bool uses_report_id;
	uint8_t report_id;			  /* touch reports often share endpoint with config */
	uint16_t report_length_bytes; /* total report length (incl. report-id byte) */
	uint8_t max_contacts;		  /* number of Finger collections found */

	/* Contact Count (Digitizer usage 0x54) — appears once per report. */
	uint16_t contact_count_bit_offset; /* relative to start of report payload */
	uint8_t contact_count_bits;

	/* The descriptor declares N identical "Finger" collections back-to-
	   back. We capture the first one's layout and the stride to step
	   between subsequent contacts. */
	uint16_t first_contact_bit_offset;
	uint16_t contact_stride_bits;

	/* Offsets WITHIN a single contact block (relative to its start). */
	uint8_t tip_switch_bit_offset;
	uint8_t in_range_bit_offset;
	uint8_t contact_id_bit_offset;
	uint8_t contact_id_bits;
	uint8_t x_bit_offset;
	uint8_t x_bits;
	uint8_t y_bit_offset;
	uint8_t y_bits;

	int32_t x_logical_max; /* for scaling raw → display coords */
	int32_t y_logical_max;

	/* Single-contact pointer fallback. Dual-mode digitizers emit the
	   multitouch Finger report (report_id above) only for 2+ contacts and
	   fall back to a Generic Desktop Mouse collection — its own report ID,
	   one button (= tip) + absolute X/Y — for a single finger. Captured so
	   single touches still register when the multitouch report never comes.
	   Devices with no such collection leave has_pointer_fallback=false. */
	/* Windows/HID "Device Configuration" → "Device Mode" (Input Mode, usage
	   0x52) Feature report. When present, a panel that defaults to mouse /
	   non-reporting mode is switched to multi-touch by writing 0x02 to this
	   feature (the standard hid-multitouch mechanism). Captured report ID. */
	bool has_input_mode;
	uint8_t input_mode_report_id;

	/* Windows touch "bring-up" Feature reports. Some panels (ILITEK ILI2132)
	   that declare no Input Mode only enter digitizer mode after the host
	   performs these GET_FEATURE reads, the way Windows does. Report IDs are
	   captured from the descriptor by usage (0x55 Contact Count Maximum,
	   0xC5 Microsoft certification blob) rather than hardcoded, so the
	   handshake works on any panel that carries them. 0 = not present. */
	uint8_t contact_count_max_report_id;
	uint8_t cert_blob_report_id;

	bool has_pointer_fallback;
	uint8_t pointer_report_id;
	uint16_t pointer_button_bit_offset; /* button 1 = tip, relative to payload */
	uint16_t pointer_x_bit_offset;
	uint8_t pointer_x_bits;
	uint16_t pointer_y_bit_offset;
	uint8_t pointer_y_bits;
	int32_t pointer_x_logical_max;
	int32_t pointer_y_logical_max;
	uint16_t pointer_report_length_bytes;
} touch_info_t;

typedef struct
{
	int16_t x;	   /* raw logical X (0..x_logical_max) */
	int16_t y;	   /* raw logical Y (0..y_logical_max) */
	uint8_t id;	   /* contact identifier, stable across reports for one finger */
	bool tip;	   /* finger touching surface */
	bool in_range; /* finger detected (may be hovering) */
} touch_contact_t;

typedef struct
{
	uint8_t count; /* live contacts in this report */
	touch_contact_t contacts[MAX_TOUCH_CONTACTS];
} touch_report_t;

/* ============================================================================
 * Type definitions - HID device
 * ============================================================================ */
typedef struct s_HID
{
	uint8_t Device_address;
	uint8_t Device_instance;
	uint8_t Device_type;
	uint8_t report_rate;
	int16_t report_timer;
	uint16_t vid;
	uint16_t pid;
	bool active;
	bool report_requested;
	bool notfirsttime;
	/* Touch digitizer-init handshake state (dual-mode panels only). Some
	   controllers — e.g. ILITEK ILI2132 — power up emitting the mouse-compat
	   report and only switch to the multi-touch digitizer report once the
	   host performs the Windows touch GET_FEATURE bring-up reads. Driven by
	   hid_app_task() + tuh_hid_get_report_complete_cb(). 0 = idle/done. */
	uint8_t touch_init_step;
	/* Wall-clock (us) the touch init handshake was last (re)started. Some
	   controllers (ILI2132) only stay in digitizer mode for a few seconds
	   after the bring-up reads, then revert — so the handshake is re-asserted
	   periodically as a keep-alive. */
	uint64_t touch_init_us;
	uint8_t motorleft;
	uint8_t motorright;
	uint8_t r, g, b;
	uint8_t sendlights;
	uint8_t report[65];
	mouse_report_type_t mouse_type;
	mouse_info_t mouse_info;
	touch_info_t touch_info;
	touch_report_t touch_report; /* most-recently decoded report */
} a_HID;

/* ============================================================================
 * Type definitions - Random number generator
 * ============================================================================ */
typedef struct tagMTRand
{
	unsigned long mt[STATE_VECTOR_LENGTH];
	int index;
} MTRand;

/* ============================================================================
 * External variables - Error handling and control
 * ============================================================================ */
extern int MMerrno;
extern int MMerrline;
extern int OptionErrorSkip;
extern int ExitMMBasicFlag;
extern unsigned char *InterruptReturn;
extern unsigned int _excep_peek;
extern uint32_t _excep_code;
extern uint8_t OptionVResreserved; /* runtime % of VRes reserved for OSK */
/* ============================================================================
 * External variables - Timing and counters
 * ============================================================================ */
extern volatile long long int mSecTimer;
extern volatile unsigned int PauseTimer;
extern volatile unsigned int IntPauseTimer;
extern volatile unsigned int Timer1, Timer2, Timer3, Timer4, Timer5;
extern volatile unsigned int diskchecktimer;
extern volatile unsigned int clocktimer;
// OPTION RTC AUTO ENABLE: the RTC is read at boot and then once a day; WEB NTP restarts the day
#define RTC_REREAD_MS (1000u * 60u * 60u * 24u)
extern volatile int ds18b20Timer;
extern volatile int CursorTimer;
extern volatile unsigned int SecondsTimer;
extern volatile int ClickTimer;
extern volatile unsigned int InkeyTimer;
extern volatile unsigned int I2CTimer;
extern volatile unsigned int GPSTimer;
extern volatile unsigned int WDTimer;
extern int ticks_per_second;
extern volatile unsigned int bufferupdatetimer;
#ifndef USBKEYBOARD
extern volatile unsigned int MouseTimer;
#endif

/* ============================================================================
 * External variables - Date and time
 * ============================================================================ */
extern volatile int day_of_week;

#ifndef rp2350
extern datetime_t rtc_t;
#endif

/* ============================================================================
 * External variables - Console buffers
 * ============================================================================ */
extern volatile char ConsoleRxBuf[CONSOLE_RX_BUF_SIZE];
extern volatile int ConsoleRxBufHead;
extern volatile int ConsoleRxBufTail;
extern volatile char ConsoleTxBuf[CONSOLE_TX_BUF_SIZE];
extern volatile int ConsoleTxBufHead;
extern volatile int ConsoleTxBufTail;

/* ============================================================================
 * External variables - Display and graphics
 * ============================================================================ */
extern volatile int DISPLAY_TYPE;
extern int MMCharPos, ConsoleLine;
extern unsigned char *StartEditPoint;
extern int StartEditChar;
extern int PromptFont, PromptFC, PromptBC;
extern volatile int ytileheight;
extern volatile int X_TILE, Y_TILE;
extern uint8_t screen320;
extern uint8_t *buff320;

/* ============================================================================
 * External variables - Hardware configuration
 * ============================================================================ */
extern unsigned char WatchdogSet;
extern unsigned char IgnorePIN;
extern MMFLOAT VCC;
extern uint32_t restart_reason;
/* Live clk_sys speed in kHz after a runtime change (CPUSpeedRuntime), 0 =
   still at boot speed. The error-path reload (ReloadOptionsKeepLive)
   re-asserts it into Option.CPU_Speed. */
extern volatile uint32_t LiveCPUSpeed;
/* The clock in UTC and OPTION TIMEZONE (docs/Time_UTC_Plan.md). core/Zone.c and Zone.h are the same files as the
   Colour Maximite 2's (the zone's arithmetic, the option's parser and text); what they ask of the platform is
   defined here and in core/Clock.c, the PicoMite's own half. */
#define ZONE_QUARTERS() OptionTimeZone() /* (FileIO.h: a saved value out of range reads as 0) */
#define ZONE_TEXT unsigned char
#include "Zone.h"
extern bool ClockIsUTC;                            /* the clock is known to hold UTC */
long long ClockUTC(void);                          /* the clock, in seconds since 1970, UTC */
bool ZoneGiven(void);                              /* OPTION TIMEZONE has been given, and is not OFF */
void ClockSetLocal(long long local, bool zero_ms); /* the clock set to a local time (TIME$ =, the clock chip) */
void ClockMove(long long secs);                    /* TIME$ = n: the clock moved by n seconds, in UTC */
extern uint64_t ClockNtpAt;                        /* time_us_64() when NTP last set the clock (0: it has not) */
void ClockGPS(long long utc, int ms, uint32_t age); /* a GPS's time, from a valid RMC sentence, for the clock */
#if PICOMITERP2350
/* The display type MODE 800 has put in force (SSD1963.c, cmd_mode), 0 = none (ReloadOptionsKeepLive). */
extern volatile int LiveDisplayType;
/* The buffered SSD1963 panels' 320x240 (SSD1963.c): entered and left, and whether MODE 320 is in force. */
void SSDBuff320(int on);
extern uint8_t Mode320;
#endif
extern int calibrate;

/* ============================================================================
 * External variables - Pulse functionality
 * ============================================================================ */
extern unsigned char PulsePin[];
extern unsigned char PulseDirection[];
extern int PulseCnt[];
extern int PulseActive;

/* ============================================================================
 * External variables - Pin definitions
 * ============================================================================ */
extern const struct s_PinDef PinDef[NBRPINS + 1];

/* ============================================================================
 * External variables - Audio
 * ============================================================================ */
extern uint16_t AUDIO_L_PIN, AUDIO_R_PIN, AUDIO_SLICE;
extern uint16_t AUDIO_WRAP;
void ResetAudioRate(void); // re-derive PWM wrap / I2S divider after a CPU clock change

/* ============================================================================
 * External variables - SD card
 * ============================================================================ */
extern uint16_t SD_CLK_PIN, SD_MOSI_PIN, SD_MISO_PIN, SD_CS_PIN;

/* ============================================================================
 * External variables - SPI
 * ============================================================================ */
extern unsigned char SPIatRisk;

#if PICOMITERP2350
extern uint16_t LCD_CLK_PIN, LCD_MOSI_PIN, LCD_MISO_PIN;
#endif

/* ============================================================================
 * External variables - Camera
 * ============================================================================ */
extern int CameraSlice;
extern int CameraChannel;
extern char id_out[];

/* ============================================================================
 * External variables - Memory management
 * ============================================================================ */
extern const uint8_t *flash_progmemory;
extern char __heap_start;
extern uint32_t heapend;

/* ============================================================================
 * External variables - File system
 * ============================================================================ */
extern lfs_t lfs;
extern lfs_dir_t lfs_dir;
extern struct lfs_info lfs_info;
extern int FatFSFileSystem;

/* ============================================================================
 * External variables - Multicore
 * ============================================================================ */
extern uint32_t core1stack[];
extern volatile bool mergedone;
/* Core 1 kept out of the flash while core 0 writes it (PicoMite.c, above UpdateCore, and graphics/HDMI.c). The PICOMITE
   builds' core 1 runs from the flash to draw; the HDMI builds' scans out from the SRAM but rebuilds the scan-out from the
   flash (HDMICore); the VGA builds' is all in the SRAM, and the others have none. */
#if defined(PICOMITE) || defined(HDMI)
extern volatile uint32_t Core1Busy, FlashHold;
extern void Core1Enter(void);   // core 1, before it runs from the flash: waits while core 0 writes it
extern void Core1Hold(void);    // core 0, before it writes the flash: returns once core 1 is out of it
extern void Core1Release(void); // core 0, when the flash can be read again
#else
#define Core1Hold()
#define Core1Release()
#endif

/* ============================================================================
 * External variables - Random number generation
 * ============================================================================ */
extern struct tagMTRand *g_myrand;

/* ============================================================================
 * External variables - HID devices
 * ============================================================================ */
extern volatile struct s_HID HID[4];

/* USB multi-touch -> generic touch-panel state. Defined in USBKeyboard.c;
   only valid when the USB-host stack is linked (USES_USB_HOST builds).
   Other variants must not reference them. */
#ifdef USBKEYBOARD
extern volatile bool usb_touch_present;
extern volatile bool usb_touch_active;
extern volatile int16_t usb_touch_x;
extern volatile int16_t usb_touch_y;
extern volatile uint64_t usb_touch_last_us;
extern volatile bool usb_touch_active2;
extern volatile int16_t usb_touch_x2;
extern volatile int16_t usb_touch_y2;
extern volatile uint8_t usb_touch_count;
extern volatile int16_t usb_touch_xn[MAX_TOUCH_CONTACTS];
extern volatile int16_t usb_touch_yn[MAX_TOUCH_CONTACTS];
#endif

#ifdef USBKEYBOARD
extern uint8_t Current_USB_devices;
extern bool USBenabled;
#else
extern bool mouse0;
extern int MOUSE_CLOCK, MOUSE_DATA;
#endif

/* ============================================================================
 * External variables - Platform-specific (RP2350)
 * ============================================================================ */
#ifdef rp2350
extern bool rp2350a;
extern uint32_t PSRAMsize;
extern const uint32_t MAP16DEF[16];
extern void stepper_poll_events(void);
#endif

/* The live colour map at full 24-bit width, for anything that has to write the
   colours down rather than scan them out - SAVE IMAGE.  Not inside the display
   conditionals: the file code needs it whichever display is built. */
extern uint32_t MapRGB[16], RemapRGB[16];   /* the live colour map at full width */
extern bool MapRGBValid;
void SetMapRGB(int slot, uint32_t colour);
void CommitMapRGB(void);
void ResetMapRGB(const uint32_t *src);

/* ============================================================================
 * External variables - VGA/HDMI display modes
 * ============================================================================ */
#ifdef PICOMITEVGA
extern volatile uint8_t transparent;
extern volatile uint8_t transparents;
extern volatile int RGBtransparent;
extern int QVGA_CLKDIV;

#ifndef HDMI
extern uint32_t remap[];
extern uint8_t map16[16];
extern uint16_t M_Foreground[16];
extern uint16_t M_Background[16];

#ifdef rp2350
extern uint16_t *tilefcols;
extern uint16_t *tilebcols;
#else
extern uint16_t __attribute__((aligned(256))) tilefcols[80 * 40];
extern uint16_t __attribute__((aligned(256))) tilebcols[80 * 40];
#endif
#else
extern uint32_t remap555[];
extern uint32_t remap332[];
extern uint16_t remap256[];
extern uint16_t map256[256];
extern uint32_t map16quads[16];
extern uint32_t map16pairs[16];
extern const uint32_t MAP256DEF[256];
extern volatile int32_t v_scanline;
/* Live HDMI scanout resolution, -1 until the first live RESOLUTION switch
   (definition in PicoMite.c). Shared with FileIO.c so the error-path reload
   (ReloadOptionsKeepLive) can re-assert it into Option.Resolution after
   refreshing the Option struct from flash. */
extern volatile int HDMIres;
extern uint16_t *tilefcols;
extern uint16_t *tilebcols;
extern uint8_t *tilefcols_w;
extern uint8_t *tilebcols_w;

extern int MODE_H_SYNC_POLARITY, MODE_V_TOTAL_LINES, MODE_ACTIVE_LINES, MODE_ACTIVE_PIXELS;
extern int MODE_H_ACTIVE_PIXELS, MODE_H_FRONT_PORCH, MODE_H_SYNC_WIDTH, MODE_H_BACK_PORCH;
extern int MODE_V_SYNC_POLARITY, MODE_V_ACTIVE_LINES, MODE_V_FRONT_PORCH, MODE_V_SYNC_WIDTH, MODE_V_BACK_PORCH;
#endif

extern int MODE1SIZE;
extern int MODE2SIZE;
extern int MODE3SIZE;
extern int MODE4SIZE;
extern int MODE5SIZE;

#else
#ifdef rp2350
extern uint16_t *tilefcols;
extern uint16_t *tilebcols;
#else
extern uint16_t tilefcols[];
extern uint16_t tilebcols[];
#endif
#endif

/* ============================================================================
 * External variables - WiFi/Web (PICOMITEWEB)
 * ============================================================================ */
#ifdef PICOMITEWEB
extern volatile int WIFIconnected;
extern volatile int LastWifiErr;
extern volatile int scantimer;
extern int startupcomplete;
#ifdef PICOMITEPC3
/* OPTION RADIO (misc/FileIO.h, Option.Radio): the radio chip is up whenever
   radioready is set; startupcomplete means the WiFi half is running too. */
extern int radioready;
#define RADIO_WIFI_OFF 1
#define RADIO_BT_OFF 2
#define PC3_WIFI_ON (!(Option.Radio & RADIO_WIFI_OFF))
#define PC3_BT_ON (!(Option.Radio & RADIO_BT_OFF))
/* The board has the radio chip: every board this firmware runs on but the two without one, the Pico Computer 2
   (HDMIUSBI2S) and the Olimex RP2350pc (RP2350PC), whose platforms say which they are. On those the WiFi half of
   OPTION RADIO is a USB Wi-Fi adapter (net/USBWiFi.c), and Bluetooth is a USB dongle's; the chip's four pins are
   never touched and the heartbeat is GP25. Unless a chip has been wired to one of them and given with OPTION CYW43 PINS
   (Option.CYW43_ON), and the boot has taken those pins (ReserveCYW43Pins, misc/Custom.c: not refused): then it is
   started as a PC3's is, and a chip that does not answer falls back to the adapter, as on a PC3 (PicoMite.c). Pins
   that were refused leave the board without a chip, not with one on the PC3's own GP23-GP25 and GP29, which are
   another option's here. RC7 left such a chip alone (a Pico Computer 2 with one on GP0-GP3, Back Shed, 23 December
   2026: "WiFi adapter not found", where RC5 and RC6 joined). */
#define PC3_HAS_CHIP ((Option.CYW43_ON && !cyw43_pins_refused) || \
                      (strcmp((char *)Option.platform, "HDMIUSBI2S") && strcmp((char *)Option.platform, "RP2350PC")))
#define PC3_RADIO_USED ((PC3_WIFI_ON || PC3_BT_ON) && PC3_HAS_CHIP) /* the chip is started */
#define PC3_HEARTBEAT_GP 25 /* OPTION RADIO NONE: the LED on GP25 instead of the chip's GPIO0 */
#endif
#ifdef PICOMITEPICOCALC
/* OPTION RADIO on the PicoMitePicoCalc: WEB or NONE (it has no Bluetooth host), in the PC3's encoding so that
   the PC3's NONE (the chip never started, its four pins ordinary I/O, the heartbeat on GP25) serves both. */
#define RADIO_WIFI_OFF 1
#define RADIO_BT_OFF 2
#define PC3_WIFI_ON (!(Option.Radio & RADIO_WIFI_OFF))
#define PC3_RADIO_USED PC3_WIFI_ON
#define PC3_HEARTBEAT_GP 25
#endif
extern int WebScanActive; // WEB SCAN is waiting for results: ProcessWeb polls with no connection
extern volatile int WifiJoining; // (net/WiFi.c) OPTION WIFI's network is being joined: ProcessWeb polls with no connection
bool WifiJoinFirst(void);        // (net/WiFi.c) ...and it is the first try, 30 s from the boot or WEB CONNECT
void WifiJoinWait(int say);      // (net/WiFi.c) that first try waited for, if there is one: the network is asked for
void WifiJoinStop(void);         // (net/WiFi.c) that join ended: a program joins a network of its own
void WifiJoinService(void);      // (net/WiFi.c) ProcessWeb's: that join goes on
extern int WifiJoinNTP;          // (net/WiFi.c) the boot's clock by NTP once that join has joined
#ifdef LOADER
extern volatile int LoaderActive; // (misc/Loader.c) a loadable program is running
#else
#define LoaderActive 0
#endif
extern volatile int WebInCallback; // inside the radio's poll, where lwIP's callbacks run: WebHeartbeat and ProcessWeb leave the chip alone
void WebHeartbeat(uint64_t timenow);
#endif

/* ============================================================================
 * Function declarations - Color conversion
 * ============================================================================ */
uint8_t RGB121(uint32_t c);
uint8_t RGB332(uint32_t c);
uint16_t RGB555(uint32_t c);
uint16_t RGB121pack(uint32_t c);

/* ============================================================================
 * Function declarations - PWM and hardware control
 * ============================================================================ */
int getslice(int pin);
void setpwm(int pin, int *PWMChannel, int *PWMSlice, MMFLOAT frequency, MMFLOAT duty);

/* ============================================================================
 * Function declarations - VGA/Graphics core
 * ============================================================================ */
void __not_in_flash_func(QVgaCore)(void);

#ifdef HDMI
void settiles(void);
void mapreset(void);
#else
#ifdef PICOMITEVGA
void VGArecovery(int pin);
#endif
#endif

/* ============================================================================
 * Function declarations - Display operations
 * ============================================================================ */
void clear320(void);

/* ============================================================================
 * Function declarations - I2S audio
 * ============================================================================ */
void start_i2s(int pio, int sm);

/* ============================================================================
 * Function declarations - Timing
 * ============================================================================ */
void uSec(int us);
void routinechecks(void);

/* ============================================================================
 * Function declarations - File I/O
 * ============================================================================ */
int BasicFileOpen(char *fname, int fnbr, int mode);
bool FileOpenMemoryFits(int drive); /* (FileIO.c) the memory BasicFileOpen will ask for is there: TFTP's open */
void FileClose(int fnbr);
int InitSDCard(void);
int SDCardConfigured(void);

/* ============================================================================
 * Function declarations - SPI
 * ============================================================================ */
void SPIClose(void);
void SPI2Close(void);

/* ============================================================================
 * Function declarations - Timer control
 * ============================================================================ */
void mT4IntEnable(int status);

/* ============================================================================
 * Function declarations - Console I/O
 * ============================================================================ */
int kbhitConsole(void);
void putConsole(int c, int flush);
int ConsoleTabs(void); // the columns from one of a tab's stops to the next on the console (PicoMite.c)
int ConsoleTab(void); // and the spaces that a tab is there now
int getConsole(void);
char SerialConsolePutC(char c, int flush);

/*
 * PICOMITEBT replaces USB CDC with an RFCOMM/SPP console. Existing call
 * sites use tud_cdc_write_flush() to push CDC output out immediately;
 * on PICOMITEBT we redirect that to the BT TX-ring flush. Declared here
 * so all TUs that use tud_cdc_write_flush() see the redirection
 * without each having to include BTConsole.h.
 */
#ifdef PICOMITEBT
void bt_console_flush(void);
#define tud_cdc_write_flush() bt_console_flush()
#endif

/* ============================================================================
 * Function declarations - Keyboard input
 * ============================================================================ */
int MMInkey(void);
void MMInkeyUnget(int c);
int MMgetchar(void);
char MMputchar(char c, int flush);
extern volatile int keytimer;
extern uint32_t repeattime;
extern const uint8_t UKkeyValue[], USkeyValue[], DEkeyValue[], FRkeyValue[], ESkeyValue[], BEkeyValue[];
/* ============================================================================
 * Function declarations - Program execution
 * ============================================================================ */
void CallExecuteProgram(char *p);
void CheckAbort(void);
void EditInputLine(void);

/* ============================================================================
 * Function declarations - Flash memory
 * ============================================================================ */
void SaveProgramToFlash(unsigned char *pm, int msg, int region);

/* ============================================================================
 * Function declarations - Output formatting
 * ============================================================================ */
void PRet(void);
void PInt(int64_t n);
void PIntComma(int64_t n);
void PIntH(unsigned long long int n);
void PIntB(unsigned long long int n);
void PIntBC(unsigned long long int n);
void PIntHC(unsigned long long int n);
void PFlt(MMFLOAT flt);
void PFltComma(MMFLOAT n);

void SRet(void);
void SInt(int64_t n);
void SIntComma(int64_t n);

/* ============================================================================
 * Function declarations - String output
 * ============================================================================ */
void MMPrintString(char *s);
void CleanText(char *s); // control characters as '.', in a text from outside
void SSPrintString(char *s);
void myprintf(char *s);

/* ============================================================================
 * Function declarations - Hardware initialization
 * ============================================================================ */
void InitReservedIO(void);

/* ============================================================================
 * Function declarations - Data buffers
 * ============================================================================ */
struct s_CommsRxDest;
unsigned int *GetReceiveDataBuffer(unsigned char *p, unsigned int *nbr, struct s_CommsRxDest *dest);

/* ============================================================================
 * Function declarations - Font management
 * ============================================================================ */
void UnloadFont(int);

/* ============================================================================
 * Function declarations - Random number generation
 * ============================================================================ */
void seedRand(unsigned long seed);
unsigned long genRandLong(MTRand *rand);
MMFLOAT genRand(MTRand *rand);

/* ============================================================================
 * Function declarations - Platform-specific (RP2350)
 * ============================================================================ */
#ifdef rp2350
void _Z10copy_wordsPKmPmm(uint32_t *s, uint32_t *d, int n);
#endif

/* ============================================================================
 * Function declarations - Mouse (non-USB keyboard builds)
 * ============================================================================ */
#ifndef USBKEYBOARD
void initMouse0(int sensitivity);
#endif

/* ============================================================================
 * Function declarations - USB keyboard builds
 * ============================================================================ */
#ifdef USBKEYBOARD
void clearrepeat(void);
void cmd_mouse(void);
#else
void clearrepeat(void);
#endif

/* ============================================================================
 * Bluetooth-host polling (PICOMITEBTH / PICOMITEHDMIBTH)
 * ============================================================================
 * These builds run the CYW43 and btstack on a polled async_context, like the
 * WiFi builds, and poll it from the same places ProcessWeb() is called.
 * btstack callbacks therefore run inside ProcessBT() and must never print or
 * wait (they post messages with bt_notice() instead), just as lwIP callbacks
 * use web_async_set_error(). */
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
void bt_keyboard_poll(void);
#define ProcessBT() bt_keyboard_poll()
#ifdef USBBLUETOOTH
#include "bluetooth/BTController.h"
#endif
#elif defined(PICOMITEBT)
void bt_console_process(void);
#define ProcessBT() bt_console_process()
#else
#define ProcessBT()
#endif

/* ============================================================================
 * Function declarations - WiFi/Web (PICOMITEWEB)
 * ============================================================================ */
#ifdef PICOMITEWEB
void ProcessWeb(int mode);
void WebConnect(void);
void WebConnectBoot(void); // (net/WiFi.c) the boot's: the join started and not waited for
void close_tcpclient(void);
/* Deferred error mechanism for lwIP / cyw43 callbacks.
   Callbacks must NOT call error() directly (longjmp out of lwIP corrupts its
   state machine and pbuf accounting). Instead, finish local cleanup, call
   web_async_set_error("..."), and return normally. The next call to
   web_async_check_error() (made after every cyw43_arch_poll / ProcessWeb)
   raises the deferred error from a safe stack frame.
   The message must not contain '%' — error() treats it as a placeholder. */
void web_async_set_error(const char *msg);
void web_async_check_error(void);

#ifdef PICOMITEWEB_TLS
/* TLS lifecycle. The opaque struct altcp_tls_config* is forward-declared
   rather than pulling lwip/altcp_tls.h into this header.
	 picomite_tls_init() — currently a no-op; retained for future hooks.
	 picomite_tls_get_client_config() — returns the lazily-created shared
	   client TLS config. With no CA loaded the config performs NO peer
	   verification (encrypted but not authenticated).
	 picomite_tls_set_ca(buf, len) — install a CA bundle (PEM with trailing
	   \0 in the len, or DER binary) and switch to MBEDTLS_SSL_VERIFY_REQUIRED.
	   Returns 0 on success, -1 on parse failure.
	 picomite_tls_clear_ca() — drop the CA and revert to no-verify default.
	 picomite_tls_verify_is_required() — true once a CA has been installed. */
struct altcp_tls_config;
void picomite_tls_init(void);
struct altcp_tls_config *picomite_tls_get_client_config(void);
int picomite_tls_set_ca(const unsigned char *ca_buf, size_t ca_len);
void picomite_tls_clear_ca(void);
bool picomite_tls_verify_is_required(void);
void picomite_tls_heap_wipe(void); /* InitHeap: TLS's state goes before the heap it is in */
#endif
#endif

/* ============================================================================
 * Platform-specific compatibility (MSVCC)
 * ============================================================================ */
#if defined(MSVCC)
#define mkdir _mkdir
#define rmdir _rmdir
#define chdir _chdir
#define getcwd _getcwd
#define kbhit _kbhit
#define getch _getch
#define ungetch _ungetch
#define putch _putch
#endif

#endif /* !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE) */

/* ============================================================================
 * Module includes - Peripheral and feature support
 * ============================================================================ */
#include "External.h"
#include "MM_Misc.h"
#include "Editor.h"
#include "Draw.h"
#include "XModem.h"
#include "MATHS.h"
#include "Onewire.h"
#include "I2C.h"
#include "SPI.h"
#include "Serial.h"
#include "SPI-LCD.h"

#ifndef PICOMITEVGA
#ifndef PICOMITEWEB
#include "SSD1963.h"
#include "Touch.h"
#include "GUI.h"
#endif
#endif

/* PICOMITEVGA is excluded here: HDMIWEB defines both PICOMITEWEB and
   PICOMITEVGA, but its display is HDMI (like HDMIBTH), not the SPI-LCD that
   SSD1963.h drives. SSD1963.h's `#define nop asm("NOP")` also collides with
   Include.h's `void nop()` (pulled in by every PICOMITEVGA TU). HDMIWEB still
   gets Touch.h / GUI.h from the PICOMITEVGA+GUICONTROLS block below. */
#if defined(PICOMITEWEB) && !defined(PICOMITEVGA)
#include "SSD1963.h"
#include "Touch.h"
#ifdef rp2350
#include "GUI.h"
#endif
#endif

/* VGA / HDMI builds with mouse-driven GUI controls pull in the same
   GUI/Touch headers as the touch-screen builds. Touch.h provides the
   GET_X_AXIS / TOUCH_ERROR constants and the extern decls of the touch
   state globals; on these builds the touch hardware drivers are not
   compiled — GUI.c supplies minimal stubs. */
#if defined(PICOMITEVGA) && defined(GUICONTROLS)
#include "Touch.h"
#include "GUI.h"
#endif

#include "GPS.h"
#include "Audio.h"
#include "PS2Keyboard.h"

/*  @endcond */