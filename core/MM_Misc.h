/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

MM_Misc.h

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

#ifndef MISC_HEADER
#define MISC_HEADER

/* ============================================================================
 * Token table section
 * ============================================================================ */
#ifdef INCLUDE_TOKEN_TABLE
/* All other tokens (keywords, functions, operators) should be inserted in this table */
#endif

/* ============================================================================
 * Main header content
 * ============================================================================ */
#if !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE)

/* ============================================================================
 * Constants - Interrupt trigger conditions
 * ============================================================================ */
#define T_LOHI 1 // Trigger on low to high transition
#define T_HILO 2 // Trigger on high to low transition
#define T_BOTH 3 // Trigger on both transitions

#define NBRINTERRUPTS 10 // Number of interrupts that can be set

/* ============================================================================
 * Type definitions - Interrupt configuration
 * ============================================================================ */
struct s_inttbl
{
   int pin;    // Pin on which the interrupt is set
   int last;   // Last value of the pin (high or low)
   char *intp; // Pointer to the interrupt routine
   int lohi;   // Trigger condition (T_LOHI, T_HILO, T_BOTH)
};

/* ============================================================================
 * External variables - Interrupt management
 * ============================================================================ */
extern struct s_inttbl inttbl[NBRINTERRUPTS];
extern unsigned char *InterruptReturn;
extern int PauseInterrupted;

/* What check_interrupt() must do after each statement. It tests .any with a
   single load: zero means no interrupt can be due, so the scan is skipped.
   .count  interrupts signalled by their source (IntSignal) and not yet
           scanned for. Each scan consumes one, so interrupts that arrive
           together are served by consecutive statements.
   .poll   armed sources without a signal of their own (INT_POLL_ bits) */
#define INT_POLL_SCAN 1 // scan every statement while such a source is armed
#define INT_POLL_PINS 2 // interrupt pins are armed: scan when one has latched an edge
#define INT_TICK_SLICE 1 // .tick: the running thread's time slice is up, or a thread asked to give way
#ifdef USE_THREADS
extern uint64_t PauseStart; // PAUSE's start: the running thread's (cmd_pause; PauseTimer is the ms counter)
#endif
typedef union
{
   uint32_t any;
   struct
   {
      uint16_t count;
      uint8_t poll;
      uint8_t tick; // USE_THREADS: INT_TICK_ bits from the 1 ms tick (the threads' time slice); otherwise 0
   };
} IntReady_t;
extern volatile IntReady_t IntReady;
void IntSignal(void);
void IntPinArm(int pin);
void IntPinDisarm(int pin);
void IntPinsClear(void);

/* ============================================================================
 * External variables - Tick timer configuration
 * ============================================================================ */
extern int TickPeriod[NBRSETTICKS];
extern volatile int TickTimer[NBRSETTICKS];
extern unsigned char *TickInt[NBRSETTICKS];
extern volatile unsigned char TickActive[NBRSETTICKS];

/* ============================================================================
 * External variables - CPU and peripheral configuration
 * ============================================================================ */
extern unsigned int CurrentCpuSpeed;
extern unsigned int PeripheralBusSpeed;

/* ============================================================================
 * External variables - Input event handlers
 * ============================================================================ */
extern unsigned char *OnKeyGOSUB;
extern unsigned char *OnPS2GOSUB;
extern unsigned char EchoOption;

/* ============================================================================
 * External variables - MQTT and CSub completion
 * ============================================================================ */
extern char *MQTTInterrupt;
extern volatile bool MQTTComplete;
extern char *CSubInterrupt;
extern volatile bool CSubComplete;

/* ============================================================================
 * External variables - Options and settings
 * ============================================================================ */
extern int OptionErrorCheck;
extern MMFLOAT optionangle;
extern bool useoptionangle;
extern bool optionfastaudio;
extern bool optionlogging;
extern bool optionsuppressstatus;
extern bool optionfulltime;

/* ============================================================================
 * External variables - Time and date
 * ============================================================================ */
extern int64_t TimeOffsetToUptime;
extern uint32_t TimeSubSecondUs;
int KeyDownValue(int n); /* KEYDOWN(n), n checked: 0..8 */
void set_time_epoch(int64_t epoch, bool zero_ms);
void set_time_epoch_us(int64_t epoch_us);

/* ============================================================================
 * External variables - Persistent storage
 * ============================================================================ */
extern uint64_t __uninitialized_ram(_persistent);

/* ============================================================================
 * Function declarations - Interrupt handling
 * ============================================================================ */
int check_interrupt(void);
unsigned char *GetIntAddress(unsigned char *p);

/* ============================================================================
 * Function declarations - Memory and system
 * ============================================================================ */
uint32_t getFreeHeap(void);
static inline uint32_t __get_MSP(void);

/* ============================================================================
 * Function declarations - Address operations
 * ============================================================================ */
unsigned int GetPeekAddr(unsigned char *p);
unsigned int GetPokeAddr(unsigned char *p);

/* ============================================================================
 * Function declarations - Data operations
 * ============================================================================ */
void CrunchData(unsigned char **p, int c);

/* ============================================================================
 * Function declarations - Hardware disable
 * ============================================================================ */
void disable_sd(void);
void disable_systemspi(void);
void disable_systemi2c(void);
void disable_audio(void);

/* ============================================================================
 * Function declarations - Time and date utilities
 * ============================================================================ */
time_t get_epoch(int year, int month, int day, int hour, int minute, int second);
uint_fast64_t gettimefromepoch(int *year, int *month, int *day, int *hour, int *minute, int *second);
uint_fast64_t gettimeutc(int *year, int *month, int *day, int *hour, int *minute, int *second); // (the same, in UTC)

/* ============================================================================
 * Function declarations - Configuration
 * ============================================================================ */
void OtherOptions(void);
void printoptions(void);
void PinStatusText(int pin, char *s); // MM.INFO(PIN n)'s text, as LIST PINS prints it
void configure(unsigned char *p, bool noask);
/* Typed backend for MM.INFO and the native C API (no BASIC evaluation). */
int64_t MMInfoDiskSpace(int free_space);
const char *MMInfoDriveName(void);
int MMInfoModified(const char *file, char *out, int size);
#endif /* !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE) */

#endif /* MISC_HEADER */

/*  @endcond */